"""Use disposable development archives. A changed st_dev exists only in this test."""
from contextlib import redirect_stderr, redirect_stdout
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import runpy
import stat
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent / "tools/recovery_copy.py"
CODE = runpy.run_path(str(TOOL))
MODULE = CODE["main"].__globals__
PREFLIGHT = CODE["CHECK"]["dashboard"].__globals__
FIX = runpy.run_path(str(HERE / "bench_preflight.py"))
NAMES = ("Transfer.zip", "Core.zip", "Layouts.zip", "Theme.zip")
BLOCKED = "recovery=unverified vehicle_install=blocked\n"


class FixtureVolume:
    """Keep actual opens, metadata, reads, writes and syncs on the temporary filesystem."""
    def __init__(self, sources):
        self.files = {p.stat().st_ino for p in sources}

    def __getattr__(self, name):
        return getattr(os, name)

    def location(self, info):
        if info.st_ino not in self.files:
            return info
        fields = {k: getattr(info, k) for k in dir(info) if k.startswith("st_")}
        fields["st_dev"] = info.st_dev + 1
        return SimpleNamespace(**fields)

    def stat(self, *args, **kwargs):
        return self.location(os.stat(*args, **kwargs))

    def fstat(self, fd):
        return self.location(os.fstat(fd))


def check(args, success=None, *, cli=False):
    stdout, stderr = io.StringIO(), io.StringIO()
    argv = list(map(str, args))
    with redirect_stdout(stdout), redirect_stderr(stderr):
        if cli:
            with patch.object(sys, "argv", [str(TOOL), *argv]):
                try:
                    runpy.run_path(str(TOOL), run_name="__main__")
                except SystemExit as error:
                    code = error.code
        else:
            code = CODE["main"](argv)
    separation = "different_filesystem" if success == "COPY_CREATED" else "unchecked"
    prefix = f"{success} archives=4 files=18 separation={separation} " if success else "UNVERIFIED "
    assert (code, stdout.getvalue(), stderr.getvalue()) == (0 if success else 2, prefix + BLOCKED, "")


def fixture(base, *, conflict=False):
    source, destination = base / "private source", base / "private destination"
    source.mkdir(0o700)
    destination.mkdir(0o700)
    data = FIX["fixture"]()
    if conflict:
        # A recorded absence in Core collides with a regular file in Theme.
        key = "Records/Core.json"
        record = json.loads(data[key])
        record["entries"][0]["path"] = "/local/private-marker.bin"
        data[key] = FIX["encode"](record)
    originals = FIX["originals"](data)
    transfer = FIX["pack"](data)
    paths = [source / f"private-{i}.zip" for i in range(4)]
    for path, body in zip(paths, (transfer, *originals)):
        path.write_bytes(body)
        path.chmod(0o600)
    paths[1].chmod(0o400)
    digest = sha256(transfer).hexdigest()
    create = ["create", destination, paths[0], digest, "--originals", *paths[1:]]
    verify = ["verify", destination, digest]
    return paths, create, verify, destination / "F15-recovery"


def state(paths):
    return [(CODE["stamp"](p.stat()), p.read_bytes()) for p in paths]


def reject_inputs(base):
    paths, create, verify, child = fixture(base)
    dest = child.parent
    before = state(paths)
    check([], cli=True)
    check(verify)
    check(create)  # No simulated volume. All four inputs share the destination filesystem.
    for original in paths:
        with patch.dict(MODULE, os=FixtureVolume(set(paths) - {original})):
            check(create)  # Even one archive on the destination volume is fatal.
    with patch.dict(MODULE, os=FixtureVolume(paths)):
        with patch.dict(PREFLIGHT, REFERENCE=FIX["CODE"]["REFERENCE"]):
            check(create)
        for bad in (create[:-1], [*create, "extra"], [*create[:4], "--other", *paths[1:]],
                    [*create[:3], "0" * 64, *create[4:]], [*create[:3], "Q", *create[4:]],
                    [*create[:5], *reversed(paths[1:])], ["unknown", *create[1:]]):
            check(bad)
        alias = base / "alias"
        alias.symlink_to(dest)
        for bad in (alias, "/", "", "relative", "file:///private", "//host/folder",
                    dest / ".." / dest.name, dest / "missing", "x" * 4097):
            check(["create", bad, *create[2:]])
        dest.chmod(0o750)
        check(create)
        dest.chmod(0o700)
        paths[0].chmod(0o640)
        check(create)
        paths[0].chmod(0o600)
        alias.unlink()
        alias.symlink_to(paths[0])
        check([*create[:2], alias, *create[3:]])
        alias.unlink()
        alias.symlink_to(paths[0].parent)
        check([*create[:2], alias / paths[0].name, *create[3:]])
        os.link(paths[3], base / "hard link")
        check(create)
        (base / "hard link").unlink()
        with patch.dict(PREFLIGHT, MAX_ORIGINAL=paths[3].stat().st_size - 1):
            check(create)
        assert not list(dest.iterdir())
        child.symlink_to(paths[0].parent)
        check(create)
        check(verify)
        assert child.is_symlink() and list(sorted(paths[0].parent.iterdir())) == paths
    assert [data for _, data in state(paths)] == [data for _, data in before]


def conflict(base):
    paths, create, _, child = fixture(base, conflict=True)
    with patch.dict(MODULE, os=FixtureVolume(paths)):
        check(create)
    assert not child.exists()


def round_trip(base):
    paths, create, verify, child = fixture(base)
    before = state(paths)
    with patch.dict(MODULE, os=FixtureVolume(paths)):
        check(create, "COPY_CREATED")
        check(create)  # Existing destination is never replaced.
    assert state(paths) == before
    assert stat.S_IMODE(child.stat().st_mode) == 0o700
    assert {p.name for p in child.iterdir()} == set(NAMES) | {"COMPLETE"}
    assert all(stat.S_IMODE(p.stat().st_mode) == 0o600 for p in child.iterdir())
    assert [(child / name).read_bytes() for name in NAMES] == [data for _, data in before]
    paths[0].parent.rename(base / "disconnected")
    copied = sorted(child.iterdir())
    saved = state(copied)
    check(verify, "COPY_VERIFIED")
    check([*verify[:2], "0" * 64])
    assert state(copied) == saved
    for path, (_, body) in zip(copied, saved):
        path.write_bytes(body[:-1] + bytes([body[-1] ^ 1]))
        check(verify)
        path.write_bytes(body)
        path.chmod(0o644)
        check(verify)
        path.chmod(0o600)
    child.chmod(0o755)
    check(verify)
    child.chmod(0o700)
    extra = child / ".extra"
    extra.touch()
    check(verify)
    extra.unlink()
    saved_file = base / "outside"
    os.link(copied[0], saved_file)
    check(verify)
    saved_file.unlink()
    copied[0].rename(saved_file)
    copied[0].symlink_to(saved_file)
    check(verify)
    copied[0].unlink()
    os.mkfifo(copied[0], 0o600)
    check(verify)


def frozen(base):
    paths, create, verify, child = fixture(base)
    volume = FixtureVolume(paths)

    def disconnect(*args, **kwargs):
        paths[0].parent.rename(base / "disconnected")
        os.mkdir(*args, **kwargs)

    volume.mkdir = disconnect
    with patch.dict(MODULE, os=volume):
        check(create, "COPY_CREATED")
    assert child.exists() and not any(p.exists() for p in paths)
    check(verify, "COPY_VERIFIED")


def flush_failures(base):
    for at in range(1, 9):
        folder = base / str(at)
        folder.mkdir()
        paths, create, verify, child = fixture(folder)
        volume = FixtureVolume(paths)
        count = 0

        def fail(fd):
            nonlocal count
            count += 1
            if count == at:
                raise OSError("private-marker")
            os.fsync(fd)

        volume.fsync = fail
        with patch.dict(MODULE, os=volume):
            check(create)
        assert count == at
        if at >= 7:
            assert (child / "COMPLETE").read_bytes() == b""
        else:
            assert not (child / "COMPLETE").exists()
        check(verify)


def interrupted(base):
    for failure in ("early", "readback", "marker"):
        folder = base / failure
        folder.mkdir()
        paths, create, verify, child = fixture(folder)

        def faulty(fd, name, body):
            if name == "Core.zip" and failure == "early":
                raise OSError("private-marker")
            if name == "COMPLETE" and failure == "marker":
                raise KeyboardInterrupt
            CODE["write"](fd, name, body)
            if name == "Theme.zip" and failure == "readback":
                (child / name).write_bytes(b"damaged")

        with patch.dict(MODULE, os=FixtureVolume(paths), write=faulty):
            check(create)
        assert child.exists() and not (child / "COMPLETE").exists()
        check(verify)
        with patch.dict(MODULE, os=FixtureVolume(paths)):
            check(create)
        assert not (child / "COMPLETE").exists()


if __name__ == "__main__":
    with patch.dict(PREFLIGHT, REFERENCE=FIX["SYNTHETIC"]):
        for exercise in (reject_inputs, conflict, round_trip, frozen, interrupted, flush_failures):
            with tempfile.TemporaryDirectory(prefix="f15-recovery-copy-") as tmp:
                exercise(Path(tmp).resolve())
    print("Private recovery copy checks passed with synthetic ZIPs and simulated filesystem separation.")
