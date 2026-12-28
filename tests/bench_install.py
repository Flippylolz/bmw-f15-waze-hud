"""Private disposable fixtures for the bench installer. No payload execution."""
from contextlib import redirect_stderr, redirect_stdout
import fcntl
import hashlib
import io
from itertools import product
import json
import os
from pathlib import Path
import runpy
import stat
import subprocess
import sys
import tempfile
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools" / "bench_install.py"
CODE = runpy.run_path(str(TOOL))
SCOPE = CODE["main"].__globals__
REFUSED = "REFUSED check the command, reviewed digest and private local folders"
UNKNOWN = "0" * 64


def check(*args, expect=REFUSED, cli=False):
    stdout, stderr = io.StringIO(), io.StringIO()
    args = list(map(str, args))
    with redirect_stdout(stdout), redirect_stderr(stderr):
        if cli:
            with patch.object(sys, "argv", [str(TOOL), *args]):
                try:
                    runpy.run_path(str(TOOL), run_name="__main__")
                except SystemExit as error:
                    result = error.code
        else:
            result = CODE["main"](args)
    refused = expect == REFUSED or expect.startswith(("BLOCKED ", "INTERRUPTED ", "BEFORE "))
    assert result == (2 if refused else 0)
    assert stdout.getvalue() == expect + "\n" and not stderr.getvalue()


def sha(body):
    return hashlib.sha256(body).hexdigest()


def package(folder, rev, version=6):
    source = folder / rev
    source.mkdir(mode=0o700)
    inventory = {1: CODE["LEGACY_FILES"], 2: CODE["PIPE_FILES"],
                 3: CODE["PROVIDER_FILES"], 4: CODE["CARD_FILES"],
                 5: CODE["STREAM_FILES"], 6: CODE["FILES"]}[version]
    data = {name: (rev + "\0" + name).encode("ascii") for name in inventory}
    files = {k: {"bytes": len(v), "sha256": sha(v)} for k, v in data.items()}
    manifest = json.dumps({"format": version, "files": files}, sort_keys=True, separators=(",", ":"))
    record = (manifest + "\n").encode("ascii")
    assert CODE["manifest"](data) == record
    assert (4096 < len(record) <= 5120) if version >= 5 else len(record) <= 4096
    for name, body in {**data, "manifest.json": record}.items():
        (source / name).write_bytes(body)
    return source, sha(record)


def snapshot(folder):
    return {p.relative_to(folder): (p.read_bytes() if p.is_file() else None,
                                   stat.S_IMODE(p.stat().st_mode))
            for p in folder.rglob("*")}


def cycle(parent, app, first, second, third):
    one, a = first
    two, b = second
    _, c = third
    untouched = snapshot(one)
    check("verify", parent, a)
    check("remove", parent, a, expect="ABSENT")
    check("rollback", parent, a)
    check("install", parent, one, a, expect="ACTIVE", cli=True)
    assert {p.name for p in app.iterdir()} == {a, "current"}
    assert (app / "current").read_bytes() == (a + "\n").encode("ascii")
    for folder in (app, app / a):
        assert stat.S_IMODE(folder.stat().st_mode) == 0o700
    for path in one.iterdir():
        installed = app / a / path.name
        assert path.read_bytes() == installed.read_bytes() and not path.samefile(installed)
        mode = 0o700 if path.name in ("f15-receiver", "f15-card") else 0o600
        assert stat.S_IMODE(installed.stat().st_mode) == mode
    initial = snapshot(parent)
    stamps = [CODE["stamp"](p.stat()) for p in (app, app / "current", app / a)]
    check("verify", parent, a, expect="VERIFIED")
    check("install", parent, *first, expect="ACTIVE")
    check("rollback", parent, a, expect="ACTIVE")
    check("rollback", parent, b)
    check("verify", parent, b)
    check("remove", parent, b, expect="ABSENT")
    assert snapshot(parent) == initial and snapshot(one) == untouched
    assert stamps == [CODE["stamp"](p.stat()) for p in (app, app / "current", app / a)]
    with patch.dict(SCOPE, MAX_BUILDS=1):
        check("install", parent, two, b)
    check("install", parent, *second, expect="ACTIVE")
    check("install", parent, *third, expect="ACTIVE")
    check("remove", parent, c)
    check("verify", parent, c, expect="VERIFIED")
    check("rollback", parent, a, expect="ACTIVE")
    check("verify", parent, a, expect="VERIFIED")
    check("verify", parent, b)
    check("install", parent, *second, expect="ACTIVE")
    check("rollback", parent, a, expect="ACTIVE")
    check("remove", parent, c, expect="REMOVED")
    check("remove", parent, c, expect="ABSENT")
    check("remove", parent, b, expect="REMOVED")
    assert snapshot(parent) == initial
    check("remove", parent, a, expect="REMOVED", cli=True)
    check("remove", parent, a, expect="ABSENT")
    assert not app.exists()


class Shim:
    def __init__(self, **ops):
        vars(self).update(ops)

    def __getattr__(self, name):
        return getattr(os, name)


def guarded_install(base, parent, app, first, second):
    prior = package(base, "predecessor", version=2)
    _, old = prior
    _, a = first
    _, b = second

    def switch(build, active, command="install"):
        source, digest = build
        return CODE["manage"](command, str(parent), digest, str(source), expected_active=active)

    def unexpected(*args, **kwargs):
        raise AssertionError("Mutation before predecessor verification")

    def refuse(build, active, command="install"):
        before = snapshot(parent)
        guarded = Shim(mkdir=unexpected, replace=unexpected, unlink=unexpected, rmdir=unexpected)
        with patch.dict(SCOPE, os=guarded, write=unexpected):
            try:
                switch(build, active, command)
            except ValueError:
                pass
            else:
                raise AssertionError("Accepted invalid predecessor or command")
        assert snapshot(parent) == before

    # Neither a missing tree nor an empty one can serve as a predecessor.
    refuse(first, old)
    app.mkdir(mode=0o700)
    refuse(first, old)
    app.rmdir()
    check("install", parent, *prior, expect="ACTIVE")
    for wrong in ("", old.upper(), old + "\n", old.encode(), False, UNKNOWN):
        refuse(first, wrong)
    refuse(prior, old)
    for command in ("verify", "rollback", "remove"):
        refuse(first, old, command)
    # A matching selector alone cannot authorize an upgrade.
    receiver = app / old / "f15-receiver"
    original = receiver.read_bytes()
    receiver.write_bytes(b"changed")
    refuse(first, old)
    receiver.write_bytes(original)

    assert switch(first, old) == "ACTIVE"
    check("verify", parent, a, expect="VERIFIED")
    refuse(second, old)  # retained, but no longer active
    refuse(first, old)   # already selected by an earlier call
    assert switch(prior, a) == "ACTIVE"
    check("verify", parent, old, expect="VERIFIED")

    def interrupted(*args, **kwargs):
        if committed:
            os.replace(*args, **kwargs)
        raise KeyboardInterrupt

    before = snapshot(parent)
    for committed in (False, True):
        with patch.dict(SCOPE, os=Shim(replace=interrupted)):
            try:
                switch(second, old)
            except KeyboardInterrupt:
                pass
            else:
                raise AssertionError("Expected an interrupted switch")
        if not committed:
            assert snapshot(parent) == before
        check("verify", parent, b if committed else old, expect="VERIFIED")
    refuse(second, old)
    check("rollback", parent, old, expect="ACTIVE")
    for digest in (b, a, old):
        check("remove", parent, digest, expect="REMOVED")
    assert not app.exists()


def no_launch(parent, digest):
    start = runpy.run_path(str(TOOL))["supervised_start"]
    try:
        with start(str(parent), digest):
            raise AssertionError("Unexpected launch")
    except (ValueError, OSError):
        pass


def abrupt_start(parent, digest, phase):
    # Exit without unwinding the supervisor, either just before the atomic
    # rename or once the attempt is reserved. No fixture payload is run.
    abrupt = ("import os,runpy,sys\n"
              "supervise=runpy.run_path(sys.argv[1])['supervised_start']\n"
              "if sys.argv[4]=='stage': os.replace=lambda *args,**kwargs: os._exit(72)\n"
              "with supervise(sys.argv[2], sys.argv[3]): os._exit(73)\n")
    result = subprocess.run([sys.executable, "-I", "-B", "-c", abrupt, str(TOOL), str(parent), digest, phase],
                            timeout=15, capture_output=True)
    assert result.returncode == (72 if phase == "stage" else 73)
    assert not result.stdout and not result.stderr


def managed_starts(parent, app, first, second):
    start = CODE["supervised_start"]
    _, a = first
    _, b = second
    current = app / "current"
    chain = str(parent)
    no_launch(parent, a)
    check("install", parent, *first, expect="ACTIVE")
    check("status", parent, a, expect="READY 0/3", cli=True)
    check("recover", parent, a, expect="RECOVERED")
    check("status", parent, b)
    no_launch(parent, b)
    initial = snapshot(parent)

    # A supervised check holds the install lock, including during clean close.
    # Even a successful spawn or a context that exits normally is insufficient.
    try:
        with start(chain, a):
            assert current.read_bytes() == (a + " pending 1\n").encode()
            assert stat.S_IMODE(current.stat().st_mode) == 0o600
            no_launch(parent, a)
            for command in ("verify", "recover", "status", "rollback", "remove"):
                check(command, parent, a)
            check("install", parent, *second)
            other = subprocess.run([sys.executable, "-I", "-B", str(TOOL), "recover", chain, a],
                                   text=True, capture_output=True, timeout=15)
            assert other.returncode == 2 and other.stdout.strip() == REFUSED and not other.stderr
    except ValueError:
        pass
    else:
        raise AssertionError("Missing playback evidence was accepted")
    check("status", parent, a, expect="READY 1/3")

    abrupt_start(parent, a, "reserved")
    check("status", parent, a, expect="READY 2/3", cli=True)

    try:
        with start(chain, a) as healthy:
            healthy()
            raise KeyboardInterrupt
    except KeyboardInterrupt:
        pass
    check("status", parent, a, expect="BLOCKED 3/3", cli=True)
    blocked = snapshot(parent)
    no_launch(parent, a)
    check("verify", parent, a, expect="VERIFIED")
    check("recover", parent, b)
    check("install", parent, *first, expect="ACTIVE")
    check("rollback", parent, a, expect="ACTIVE")
    assert snapshot(parent) == blocked

    # An ordinary install must not silently forgive a blocked receiver.
    check("install", parent, *second, expect="ACTIVE")
    check("status", parent, b, expect="BLOCKED 3/3")
    no_launch(parent, b)
    check("rollback", parent, a, expect="ACTIVE")
    check("status", parent, a, expect="READY 0/3")
    check("remove", parent, b, expect="REMOVED")
    assert snapshot(parent) == initial

    for _ in range(3):
        try:
            with start(chain, a):
                raise RuntimeError("failed playback")
        except RuntimeError:
            pass
    check("status", parent, a, expect="BLOCKED 3/3")
    playback = app / a / "f15-receiver"
    original = playback.read_bytes()
    playback.write_bytes(b"modified")
    check("recover", parent, a)
    playback.write_bytes(original)
    assert snapshot(parent) == blocked
    check("recover", parent, a, expect="RECOVERED", cli=True)
    assert snapshot(parent) == initial

    # A reported success cannot erase an attempt after a retained file changed.
    try:
        with start(chain, a) as healthy:
            playback.write_bytes(b"altered during check")
            healthy()
    except ValueError:
        pass
    else:
        raise AssertionError("A changed installation passed clean close")
    playback.write_bytes(original)
    check("status", parent, a, expect="READY 1/3")
    with start(chain, a) as healthy:
        healthy()
        assert current.read_bytes() == (a + " pending 2\n").encode()
    assert snapshot(parent) == initial

    # Neither a renamed parent nor the same marker written to a replacement
    # directory can claim the supervised start's clean close.
    moved = parent.with_name("moved")
    try:
        with start(chain, a) as healthy:
            parent.rename(moved)
            parent.mkdir(mode=0o700)
            healthy()
    except ValueError:
        pass
    else:
        raise AssertionError("A moved parent cleared its pending attempt")
    assert not list(parent.iterdir())
    parent.rmdir()
    moved.rename(parent)
    check("status", parent, a, expect="READY 1/3")
    check("recover", parent, a, expect="RECOVERED")
    assert snapshot(parent) == initial

    # A malformed or incomplete record stays untouched even on recovery.
    for ending in (" pending 0\n", " pending 4\n", " pending 01\n", " pending 1", " pending",
                   " ", " pending 1\n\n", "\n1\n", " pending -1\n", " pending 1\0"):
        malformed = (a + ending).encode()
        current.write_bytes(malformed)
        no_launch(parent, a)
        check("recover", parent, a)
        check("status", parent, a)
        assert current.read_bytes() == malformed
    current.write_bytes((a + "\n").encode())
    assert snapshot(parent) == initial
    check("remove", parent, a, expect="REMOVED")


def staged_starts(parent, app, first, second):
    _, a = first
    _, b = second
    staged = app / ".next"
    clean = (a + "\n").encode()
    check("install", parent, *second, expect="ACTIVE")
    check("install", parent, *first, expect="ACTIVE")
    baseline = snapshot(parent)

    abrupt_start(parent, a, "stage")
    before = snapshot(parent)
    check("status", parent, a, expect="INTERRUPTED 0/3", cli=True)
    no_launch(parent, a)
    check("recover", parent, b)
    check("rollback", parent, b)
    check("remove", parent, b)
    assert snapshot(parent) == before
    check("recover", parent, a, expect="RECOVERED", cli=True)
    assert snapshot(parent) == baseline

    # Partial writes, a pending version switch and impossible transitions
    # are not recoverable guard records, even with a trusted active digest.
    for body in (b"", b"partial", clean, (a + " pending 2\n").encode(), (b + "\n").encode()):
        staged.write_bytes(body)
        staged.chmod(0o600)
        before = snapshot(parent)
        for command in ("status", "recover"):
            check(command, parent, a)
        no_launch(parent, a)
        assert snapshot(parent) == before
        staged.unlink()

    for attempts in (1, 2, 3):
        (app / "current").write_bytes((a + f" pending {attempts}\n").encode())
        staged.write_bytes(clean)
        staged.chmod(0o644)
        check("recover", parent, a)
        staged.chmod(0o600)
        check("status", parent, a, expect=f"INTERRUPTED {attempts}/3")
        no_launch(parent, a)
        receiver = app / b / "f15-receiver"
        original = receiver.read_bytes()
        receiver.write_bytes(b"changed")
        check("recover", parent, a)
        assert staged.read_bytes() == clean
        receiver.write_bytes(original)
        check("recover", parent, a, expect="RECOVERED")
        assert snapshot(parent) == baseline

    check("remove", parent, b, expect="REMOVED")
    check("remove", parent, a, expect="REMOVED")


def interrupted_switches(parent, app, first, second, third):
    """Kill a real installer between staging and rename. Never execute the payload."""
    _, a = first
    _, b = second
    _, c = third
    marker = app / "current"
    staged = app / ".next"
    check("install", parent, *third, expect="ACTIVE")
    check("install", parent, *first, expect="ACTIVE")
    for _ in range(3):
        abrupt_start(parent, a, "reserved")
    check("status", parent, a, expect="BLOCKED 3/3")
    current = CODE["stamp"](marker.stat())

    def interrupt(*args):
        stop = ("import os,runpy,sys\n"
                "install=runpy.run_path(sys.argv[1])['main']\n"
                "os.replace=lambda *args,**kwargs: os._exit(74)\n"
                "install(sys.argv[2:])\n")
        result = subprocess.run([sys.executable, "-I", "-B", "-c", stop, str(TOOL), *map(str, args)],
                                timeout=15, capture_output=True)
        assert result.returncode == 74 and not result.stdout and not result.stderr

    interrupt("install", parent, *second)
    held = snapshot(parent)
    body = staged.read_bytes()
    assert body == CODE["selector"](b, 3)
    check("switch-status", parent, a, b, expect="INTERRUPTED BEFORE 3/3", cli=True)
    for args in ((a,), (b, a), (a, a), (a, c), (c, b), (a, UNKNOWN), (a, b.upper())):
        check("abort-switch", parent, *args)
        check("switch-status", parent, *args)
    for command in ("status", "recover", "rollback", "verify"):
        check(command, parent, a)
    no_launch(parent, a)
    with CODE["locked"](str(parent), a):
        check("abort-switch", parent, a, b)
        check("switch-status", parent, a, b)
    for bad in (b"", b"partial", body[:-1], CODE["selector"](a, 0), CODE["selector"](b, 2)):
        staged.write_bytes(bad)
        check("abort-switch", parent, a, b)
        check("switch-status", parent, a, b)
        assert staged.read_bytes() == bad
    staged.write_bytes(body)
    for version in (a, b, c):
        payload = app / version / "f15-receiver"
        original = payload.read_bytes()
        payload.write_bytes(b"changed")
        check("abort-switch", parent, a, b)
        check("switch-status", parent, a, b)
        payload.write_bytes(original)
    # Even a byte-identical staged record must retain its identity.
    def exchange(*args):
        result = CODE["pending_switch"](*args)
        replacement = parent / "replacement"
        replacement.write_bytes(body)
        replacement.chmod(0o600)
        replacement.replace(staged)
        return result

    with patch.dict(SCOPE, pending_switch=exchange):
        check("switch-status", parent, a, b)
    assert snapshot(parent) == held
    check("abort-switch", parent, a, b, expect="SWITCH_ABORTED", cli=True)
    del held[staged.relative_to(parent)]
    assert snapshot(parent) == held and CODE["stamp"](marker.stat()) == current
    check("status", parent, a, expect="BLOCKED 3/3")
    check("switch-status", parent, a, b, expect="BLOCKED BEFORE 3/3")
    check("switch-status", parent, b, a, expect="BLOCKED REQUESTED 3/3")
    check("switch-status", parent, c, b)
    check("abort-switch", parent, a, b)

    # A rollback stages a clean selector, but cancelling that rollback
    # must never clear the currently blocked build.
    interrupt("rollback", parent, b)
    assert staged.read_bytes() == CODE["selector"](b, 0)
    check("switch-status", parent, a, b, expect="INTERRUPTED BEFORE 3/3")
    check("abort-switch", parent, a, b, expect="SWITCH_ABORTED")
    assert snapshot(parent) == held and CODE["stamp"](marker.stat()) == current
    no_launch(parent, a)
    check("rollback", parent, b, expect="ACTIVE")
    check("abort-switch", parent, a, b)
    check("status", parent, b, expect="READY 0/3")
    for digest in (a, c, b):
        check("remove", parent, digest, expect="REMOVED")


def no_image_starts(parent, app, first):
    start = CODE["supervised_start"]
    _, digest = first
    check("install", parent, *first, expect="ACTIVE")
    initial = snapshot(parent)
    record = app / "current"
    for attempts in (0, 1, 2):
        baseline = snapshot(parent)
        with start(str(parent), digest) as healthy:
            assert os.path.samestat(os.fstat(healthy.lock_fd), parent.stat())
            healthy(published=False)
            assert record.read_bytes() == (digest + f" pending {attempts + 1}\n").encode()
            check("recover", parent, digest)
        assert snapshot(parent) == baseline
        check("status", parent, digest, expect=f"READY {attempts}/3")
        # A second callback, a non-boolean flag, or an interruption after a
        # no-image report must keep the entire pending attempt on disk.
        try:
            with start(str(parent), digest) as healthy:
                if attempts == 0:
                    healthy(False)
                    healthy(True)
                elif attempts == 1:
                    healthy(0)
                else:
                    healthy(False)
                    raise KeyboardInterrupt
        except (ValueError, KeyboardInterrupt):
            pass
        else:
            raise AssertionError("Invalid close accepted")

    check("status", parent, digest, expect="BLOCKED 3/3")
    no_launch(parent, digest)
    staged = app / ".next"
    # A same-build staged return from 3 to 2 can be explicitly recovered.
    # A jump from 3 to 1 could never be produced by a no-image completion.
    staged.write_bytes((digest + " pending 1\n").encode())
    staged.chmod(0o600)
    check("status", parent, digest)
    check("recover", parent, digest)
    assert staged.read_bytes() == (digest + " pending 1\n").encode()
    staged.write_bytes((digest + " pending 2\n").encode())
    check("status", parent, digest, expect="INTERRUPTED 3/3")
    check("recover", parent, digest, expect="RECOVERED")
    assert snapshot(parent) == initial
    check("remove", parent, digest, expect="REMOVED")


def interrupted_starts(parent, app, first):
    start = CODE["supervised_start"]
    _, digest = first
    check("install", parent, *first, expect="ACTIVE")

    def interrupted(*args, **kwargs):
        if committed:
            os.replace(*args, **kwargs)
        raise KeyboardInterrupt

    def power_error(fd):
        if stat.S_ISDIR(os.fstat(fd).st_mode):
            raise OSError
        os.fsync(fd)

    for committed in (False, True):
        with patch.dict(SCOPE, os=Shim(replace=interrupted)):
            try:
                with start(str(parent), digest):
                    raise AssertionError("Launched after interrupted reservation")
            except KeyboardInterrupt:
                pass
        assert not (app / ".next").exists()
        check("status", parent, digest, expect=f"READY {int(committed)}/3")
    with patch.dict(SCOPE, os=Shim(fsync=power_error)):
        try:
            with start(str(parent), digest):
                raise AssertionError("Launched without syncing directory")
        except OSError:
            pass
    check("status", parent, digest, expect="READY 2/3")

    # A failed clear keeps the third attempt. A later interrupted removal
    # must restore the blocked selector byte for byte.
    committed = False
    replace = os.replace

    def stop_after_start(*args, **kwargs):
        if (app / "current").read_bytes().endswith(b" pending 3\n"):
            interrupted(*args, **kwargs)
        replace(*args, **kwargs)

    with patch.dict(SCOPE, os=Shim(replace=stop_after_start)):
        try:
            with start(str(parent), digest) as healthy:
                healthy()
        except KeyboardInterrupt:
            pass
    check("status", parent, digest, expect="BLOCKED 3/3")
    blocked = snapshot(parent)
    with patch.dict(SCOPE, os=Shim(rmdir=interrupted)):
        check("remove", parent, digest)
    assert snapshot(parent) == blocked
    no_launch(parent, digest)
    check("remove", parent, digest, expect="REMOVED")
    assert not app.exists()


def unsafe(base, parent, app, source, digest):
    check(cli=True)
    check("install", parent, digest)
    check("execute", parent, digest)
    check("update", parent, source, digest)
    for wrong in ("", "x", "A" * 64, digest + "\n", UNKNOWN, "../" + digest):
        check("install", parent, source, wrong)
    alias = base / "linked"
    alias.symlink_to(base)
    for wrong in ("/", "", "remote://x", "x" * 4097, "//remote/tree", parent / "..",
                  alias / parent.name, base / "missing", parent / "personal.txt"):
        check("install", wrong, source, digest)
    for wrong in (parent, base, alias / source.name):
        check("install", parent, wrong, digest)
    parent.chmod(0o755)
    check("install", parent, source, digest)
    parent.chmod(0o700)
    with CODE["root"](str(parent)) as (other, _):
        fcntl.flock(other, fcntl.LOCK_EX | fcntl.LOCK_NB)
        check("install", parent, source, digest)
    for shim in (Shim(geteuid=lambda: 0), Shim(getuid=lambda: os.getuid() + 1)):
        with patch.dict(SCOPE, os=shim):
            check("install", parent, source, digest)

    assert not app.exists()
    app.symlink_to(source)
    check("install", parent, source, digest)
    app.unlink()
    app.mkdir(mode=0o700)
    (app / "personal.txt").write_bytes(b"untouched")
    check("install", parent, source, digest)
    check("remove", parent, digest)
    assert (app / "personal.txt").read_bytes() == b"untouched"
    (app / "personal.txt").unlink()
    app.rmdir()


def bad_source(parent, app, source, digest):
    manifest = source / "manifest.json"
    original = manifest.read_bytes()
    for bad in (b"", b"x" * 5121, original + b"\n", original.replace(b'"bytes":', b'"bytes":0,"bytes":'),
                original.replace(b'"format":6', b'"format":5'), original.replace(b"LICENSE", b"../name")):
        assert bad != original
        manifest.write_bytes(bad)
        check("install", parent, source, sha(bad))
    manifest.write_bytes(original)
    target = source / "f15-receiver"
    backup = target.read_bytes()
    target.write_bytes(b"x" * len(backup))
    check("install", parent, source, digest)
    target.unlink()
    check("install", parent, source, digest)
    target.mkdir()
    check("install", parent, source, digest)
    target.rmdir()
    outside = parent / "personal.txt"
    target.symlink_to(outside)
    check("install", parent, source, digest)
    target.unlink()
    os.link(outside, target)
    check("install", parent, source, digest)
    target.unlink()
    os.mkfifo(target)
    check("install", parent, source, digest)
    target.unlink()
    target.write_bytes(backup)
    extra = source / ".unexpected"
    extra.touch()
    check("install", parent, source, digest)
    extra.unlink()
    with patch.dict(SCOPE, MAX_BUNDLE=len(backup)):
        check("install", parent, source, digest)
    assert not app.exists()


def altered(parent, app, first, second, third):
    one, a = first
    _, b = second
    check("install", parent, *first, expect="ACTIVE")
    check("install", parent, *second, expect="ACTIVE")
    baseline = snapshot(app)
    marker = app / "current"
    for bad in (b"", b"bad", b"x" * 65, b"\xff" * 64 + b"\n", (UNKNOWN + "\n").encode()):
        marker.write_bytes(bad)
        check("verify", parent, b)
        check("remove", parent, a)
        assert marker.read_bytes() == bad
    marker.write_bytes((b + "\n").encode())
    marker.chmod(0o640)
    check("verify", parent, b)
    marker.chmod(0o600)
    saved = parent / "stored"
    (app / a).rename(saved)
    (app / a).symlink_to(saved)
    check("remove", parent, a)
    (app / a).unlink()
    saved.rename(app / a)
    for path in (app / "personal.txt", app / b / ".hidden", app / ".next"):
        path.write_bytes(b"unchanged")
        check("install", parent, *third)
        check("remove", parent, a)
        assert path.read_bytes() == b"unchanged"
        path.unlink()
    old = app / a / "f15-receiver"
    old.chmod(0o600)
    check("verify", parent, b)
    old.chmod(0o700)
    os.link(old, saved)
    check("rollback", parent, a)
    saved.unlink()
    old.write_bytes(b"modified")
    modified = snapshot(app)
    check("remove", parent, a)
    check("install", parent, *first)
    check("install", parent, *third)
    check("rollback", parent, a)
    check("verify", parent, b)
    assert snapshot(app) == modified
    old.write_bytes((one / old.name).read_bytes())
    assert snapshot(app) == baseline
    check("remove", parent, a, expect="REMOVED")
    check("remove", parent, b, expect="REMOVED")


def failures(parent, app, first, second):
    def fail(*args, **kwargs):
        raise OSError("private test detail")

    def denied(name, **kwargs):
        if name == "CARPLAY-LICENSE":
            fail()
        return os.unlink(name, **kwargs)

    def swapped(name, flags, *args, **kwargs):
        return os.open("build.json" if name == "cockpit.html" else name, flags, *args, **kwargs)

    def interrupt(fd):
        raise KeyboardInterrupt

    def interrupt_after_commit(*args, **kwargs):
        os.replace(*args, **kwargs)
        raise KeyboardInterrupt

    def denied_last(name, **kwargs):
        if name.startswith(".f15-removing-"):
            fail()
        return os.rmdir(name, **kwargs)

    for shim in (Shim(fsync=fail), Shim(fsync=interrupt), Shim(replace=fail), Shim(open=swapped)):
        with patch.dict(SCOPE, os=shim):
            check("install", parent, *first)
        assert not app.exists()

    _, a = first
    _, b = second
    check("install", parent, *first, expect="ACTIVE")
    before = snapshot(app)
    held = set(parent.glob(".f15-removing-*"))
    with patch.dict(SCOPE, os=Shim(rmdir=denied_last)):
        check("remove", parent, a)
    leftover, = set(parent.glob(".f15-removing-*")) - held
    assert not app.exists() and not list(leftover.iterdir())
    # Older installers could leave an empty live root. It must still be
    # tolerated without ever treating it as an installed version.
    app.mkdir(mode=0o700)
    check("verify", parent, a)
    check("remove", parent, a, expect="ABSENT")
    check("rollback", parent, a)
    check("install", parent, *first, expect="ACTIVE")
    assert snapshot(app) == before
    # A failure syncing the new directory, its entry or the installation
    # parent must leave the selected generation intact.
    for level in (None, app, parent):
        reached = []

        def unsynced(fd):
            info = os.fstat(fd)
            if (stat.S_ISDIR(info.st_mode) and
                    (level is None or os.path.samestat(info, level.stat()))):
                reached.append(True)
                fail()
            os.fsync(fd)

        with patch.dict(SCOPE, os=Shim(fsync=unsynced)):
            check("install", parent, *second)
        assert reached and snapshot(app) == before
    with patch.dict(SCOPE, os=Shim(replace=fail)):
        check("install", parent, *second)
    assert snapshot(app) == before
    for shim in (Shim(unlink=denied), Shim(rmdir=fail)):
        with patch.dict(SCOPE, os=shim):
            check("remove", parent, a)
        assert snapshot(app) == before
        check("verify", parent, a, expect="VERIFIED")

    with patch.dict(SCOPE, os=Shim(replace=interrupt_after_commit)):
        check("install", parent, *second)
    check("verify", parent, b, expect="VERIFIED")
    check("rollback", parent, a, expect="ACTIVE")
    check("remove", parent, b, expect="REMOVED")

    # An unexpected replacement in staging must survive cleanup and never be selected.
    def tamper(fd, name, body, cleanup):
        CODE["write"](fd, name, body, cleanup)
        if name.startswith(".f15-preparing-"):
            (app / b / "cockpit.html").write_bytes(b"new local data")

    with patch.dict(SCOPE, write=tamper):
        check("install", parent, *second)
    assert (app / b / "cockpit.html").read_bytes() == b"new local data"
    assert (app / "current").read_text() == a + "\n"
    check("verify", parent, a)


def switch_results(base, first, second):
    """A refused rollback may already be visible. Check it without retrying."""
    _, a = first
    _, b = second
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        parent = Path(tmp)
        app = parent / CODE["APP"]
        check("switch-status", parent, b, a)
        assert not app.exists()
        check("install", parent, *first, expect="ACTIVE")
        check("switch-status", parent, a, b, expect="BEFORE MISSING 0/3")
        check("install", parent, *second, expect="ACTIVE")
        selected = app / CODE["MARKER"]

        def metadata():
            return {p.relative_to(parent): CODE["stamp"](p.stat())
                    for p in (app, *app.rglob("*"))}

        def deny(*args, **kwargs):
            raise AssertionError("switch-status tried to modify the installation")

        # A committed rollback resets the counter even when the final sync
        # fails. Reading a result must never reset a blocked build itself.
        for after, attempts, expected in ((False, 0, "BEFORE 0/3"),
                                          (False, 3, "BLOCKED BEFORE 3/3"),
                                          (True, 3, "REQUESTED 0/3")):
            if attempts and not after:
                for _ in range(attempts):
                    abrupt_start(parent, b, "reserved")
            assert selected.read_bytes() == CODE["selector"](b, attempts)

            def fault(fd):
                if stat.S_ISDIR(os.fstat(fd).st_mode) == after:
                    raise OSError("simulated sync refusal")
                os.fsync(fd)

            with patch.dict(SCOPE, os=Shim(fsync=fault)):
                check("rollback", parent, a)
            assert selected.read_bytes() == CODE["selector"](a if after else b, 0 if after else attempts)
            before = metadata()
            with patch.dict(SCOPE, os=Shim(replace=deny, unlink=deny, fsync=deny, mkdir=deny),
                            write=deny):
                check("switch-status", parent, b, a, expect=expected)
            check("switch-status", parent, b, a, expect=expected, cli=True)
            assert metadata() == before

        # Model a selection changing between the two inventory reads.
        versions = CODE["versions"]
        reads = []

        def changed(*args, **kwargs):
            row = versions(*args, **kwargs)
            reads.append(row)
            return (b, row[1], row[2]) if len(reads) == 2 else row

        with patch.dict(SCOPE, versions=changed):
            check("switch-status", parent, b, a)
        assert len(reads) == 2 and metadata() == before

        # Refuse even a byte-identical replacement between observations.
        original = selected.read_bytes()
        replacement = parent / "replacement"
        replacement.write_bytes(original)
        replacement.chmod(0o600)

        def exchanged(*args, **kwargs):
            row = versions(*args, **kwargs)
            if replacement.exists():
                replacement.replace(selected)
            return row

        with patch.dict(SCOPE, versions=exchanged):
            check("switch-status", parent, b, a)
        assert not replacement.exists() and selected.read_bytes() == original
        abrupt_start(parent, a, "reserved")
        before = metadata()
        check("switch-status", parent, b, a, expect="REQUESTED 1/3")
        check("switch-status", parent, a, b, expect="BEFORE 1/3")
        check("status", parent, a, expect="READY 1/3")
        assert metadata() == before
        check("verify", parent, a, expect="VERIFIED")
        check("remove", parent, b, expect="REMOVED")
        check("remove", parent, a, expect="REMOVED")


def uncertain_publication(base, first, second):
    """Cleanup must never delete a generation after current points to it."""
    _, a = first
    _, b = second
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        parent = Path(tmp)
        app = parent / CODE["APP"]
        check("install", parent, *first, expect="ACTIVE")
        original = snapshot(parent)

        # Allocating the detached stack can fail. Do so before committing.
        with patch.object(CODE["ExitStack"], "pop_all", side_effect=MemoryError):
            check("install", parent, *second)
        assert snapshot(parent) == original

        for committed in (False, True):
            attempted = False

            def interrupted(*args, **kwargs):
                nonlocal attempted
                attempted = True
                if committed:
                    os.replace(*args, **kwargs)
                raise KeyboardInterrupt

            def listing(fd):
                if attempted:
                    raise OSError("uncertain rename outcome")
                return os.listdir(fd)

            with patch.dict(SCOPE, os=Shim(replace=interrupted, listdir=listing)):
                check("install", parent, *second)
            assert attempted and (app / a).is_dir() and (app / b).is_dir()
            if committed:
                check("switch-status", parent, a, b, expect="REQUESTED 0/3")
                check("verify", parent, b, expect="VERIFIED")
                check("rollback", parent, a, expect="ACTIVE")
            else:
                check("switch-status", parent, a, b, expect="INTERRUPTED BEFORE 0/3")
                no_launch(parent, a)
                check("abort-switch", parent, a, b, expect="SWITCH_ABORTED")
            check("verify", parent, a, expect="VERIFIED")
            check("remove", parent, b, expect="REMOVED")
            assert snapshot(parent) == original

        def replaced(*args, **kwargs):
            os.replace(*args, **kwargs)
            (app / ".next").write_bytes(b"unrelated")
            raise KeyboardInterrupt

        with patch.dict(SCOPE, os=Shim(replace=replaced)):
            check("install", parent, *second)
        assert (app / ".next").read_bytes() == b"unrelated"
        assert (app / "current").read_bytes() == CODE["selector"](b, 0)
        assert (app / b / "manifest.json").read_bytes() == (second[0] / "manifest.json").read_bytes()
        no_launch(parent, b)


def interrupted_removals(parent, app, first, second):
    _, a = first
    _, b = second
    for sole in (True, False):
        check("install", parent, *first, expect="ACTIVE")
        if not sole:
            check("install", parent, *second, expect="ACTIVE")
        baseline = snapshot(parent)

        # Exercise the window after the OS completes a deletion but before
        # control returns to the next Python statement.
        names = sorted(path.name for path in first[0].iterdir())
        if sole:
            names.append("current")
        for at, error in product(names, (KeyboardInterrupt, OSError)):
            def after_unlink(name, **kwargs):
                os.unlink(name, **kwargs)
                if name == at:
                    raise error

            with patch.dict(SCOPE, os=Shim(unlink=after_unlink)):
                check("remove", parent, a)
            assert snapshot(parent) == baseline
            check("verify", parent, a if sole else b, expect="VERIFIED")

        def after_rmdir(name, **kwargs):
            os.rmdir(name, **kwargs)
            if sole and name != a:
                # The second removal discards our own empty, detached root.
                assert name.startswith(".f15-removing-")
                return
            assert (name == a) if sole else name.startswith(".f15-removing-")
            raise KeyboardInterrupt

        with patch.dict(SCOPE, os=Shim(rmdir=after_rmdir)):
            check("remove", parent, a)
        assert not (app / a).exists()
        check("remove", parent, a, expect="ABSENT")
        if sole:
            assert not app.exists()
            check("install", parent, *first, expect="ACTIVE")
            assert snapshot(parent) == baseline
            check("remove", parent, a, expect="REMOVED")
        else:
            check("verify", parent, b, expect="VERIFIED")
            check("remove", parent, b, expect="REMOVED")
        assert not app.exists()


def replaced_during_removal(base, first):
    # An interrupted removal may no longer own the original folder or file.
    # Preserve replacement data and never select an incomplete generation.
    _, a = first
    for replace_directory in (False, True):
        with tempfile.TemporaryDirectory(dir=base) as tmp:
            parent = Path(tmp)
            app = parent / CODE["APP"]
            moved = parent / "saved"
            check("install", parent, *first, expect="ACTIVE")

            def replace_while_open(name, **kwargs):
                os.unlink(name, **kwargs)
                if name == "current":
                    retired, = parent.glob(".f15-removing-*")
                    build = retired / a
                    if replace_directory:
                        build.rename(moved)
                        build.mkdir(mode=0o700)
                    (build / "f15-receiver").write_bytes(b"unrelated")
                    raise KeyboardInterrupt

            with patch.dict(SCOPE, os=Shim(unlink=replace_while_open)):
                check("remove", parent, a)
            retired, = parent.glob(".f15-removing-*")
            build = retired / a
            replacement = build / "f15-receiver"
            assert replacement.read_bytes() == b"unrelated" and not (retired / "current").exists()
            assert not app.exists()
            check("verify", parent, a)
            if replace_directory:
                assert not list(moved.iterdir()) and list(build.iterdir()) == [replacement]
            else:
                assert (build / "manifest.json").read_bytes() == (first[0] / "manifest.json").read_bytes()


def previous_builds(base, parent, app, newer):
    legacy = package(base, "old", version=1)
    pipes = package(base, "pipes", version=2)
    provider = package(base, "provider", version=3)
    card = package(base, "card", version=4)
    stream = package(base, "stream", version=5)
    builds = (legacy, pipes, provider, card, stream, newer)
    for build in builds:
        check("install", parent, *build, expect="ACTIVE")
    for _, digest in builds:
        check("rollback", parent, digest, expect="ACTIVE")
        check("verify", parent, digest, expect="VERIFIED")
    baseline = snapshot(parent)
    # Neither a partial addition nor a full fallback to the previous file
    # list is valid with the original manifest for a different format.
    for rev, extras in enumerate((
        ("f15_receiver_reader.h", "f15_receiver_writer.h", "receiver_check.c", "PIPE_SDK.md"),
        ("f15_provider.h", "PROVIDER.md", "bench_preflight.py", "PREFLIGHT.md"),
        ("f15_card.h", "WAZE_F15.md", "WAZE-LICENSE", "WAZE-FONT-LICENSE", "WAZE-NOTICE",
         "F15-LICENSE", "F15-NOTICE", "f15-card"),
        ("f15_card_stream.h", "banner_session.cpp", "banner_fixture.hpp", "startup_model.py",
         "banner_evidence.py", "STARTUP_MODEL.md", "BANNER_EVIDENCE.md", "BANNER_STREAM.md"),
        ("f15_banner_provider.h", "BANNER_PROVIDER.md", "handover.html", "startup.html"),
    ), 1):
        older, _ = builds[rev - 1]
        updated, _ = builds[rev]
        assert set(p.name for p in updated.iterdir()) == set(p.name for p in older.iterdir()) | set(extras)
        saved = {name: (updated / name).read_bytes() for name in extras}
        for name in extras:
            (older / name).write_bytes(b"unexpected")
            check("install", parent, *builds[rev - 1])
            (older / name).unlink()
            (updated / name).unlink()
            check("install", parent, *builds[rev])
        for name, body in saved.items():
            (updated / name).write_bytes(body)
        record = (older / "manifest.json").read_bytes()
        changed = record.replace(f'"format":{rev}'.encode(), f'"format":{rev+1}'.encode())
        (older / "manifest.json").write_bytes(changed)
        check("install", parent, older, sha(changed))
        (older / "manifest.json").write_bytes(record)
        assert snapshot(parent) == baseline
    # Verify a retained sender's extra files even when an older version is active.
    check("rollback", parent, stream[1], expect="ACTIVE")
    for name in set(CODE["FILES"]) - set(CODE["STREAM_FILES"]):
        extra = app / newer[1] / name
        body = extra.read_bytes()
        extra.write_bytes(body + b"bad")
        check("verify", parent, stream[1])
        check("rollback", parent, newer[1])
        assert (app / "current").read_text() == stream[1] + "\n"
        extra.write_bytes(body)
    check("rollback", parent, newer[1], expect="ACTIVE")
    for _, digest in builds:
        check("remove", parent, digest, expect="REMOVED")
    assert not app.exists()


def manifest_bounds():
    # At most 13 of these 46 byte counts can need seven digits when all
    # others need six. Even at that boundary, keep the format 5 read cap.
    large, medium = b"x" * 1_000_000, b"x" * 100_000
    data = {name: large if i < 13 else medium for i, name in enumerate(CODE["FILES"])}
    assert len(data) == 46 and sum(map(len, data.values())) <= CODE["MAX_BUNDLE"]
    record = CODE["manifest"](data)
    assert 5100 < len(record) <= 5120
    for version in range(1, 7):
        assert CODE["manifest_limit"](version) == (5120 if version >= 5 else 4096)
    with patch.dict(SCOPE, manifest_limit=lambda version: len(record) - 1):
        try:
            CODE["manifest"](data)
        except ValueError:
            return
        raise AssertionError("Installer produced a manifest beyond its read limit")


if __name__ == "__main__":
    manifest_bounds()
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp).resolve()
        parent = base / "private"
        parent.mkdir(mode=0o700)
        (parent / "personal.txt").write_bytes(b"synthetic")
        app = parent / "f15-carplay-bench"
        first, second, third = (package(base, name) for name in ("alpha", "beta", "gamma"))
        originals = [snapshot(root) for root, _ in (first, second, third)]
        guarded_install(base, parent, app, first, second)
        guarded_stream = package(base, "guard-stream", version=5)
        managed_starts(parent, app, package(base, "guard-card", version=4), guarded_stream)
        managed_starts(parent, app, guarded_stream, second)
        staged_starts(parent, app, first, second)
        interrupted_switches(parent, app, first, second, third)
        switch_results(base, first, second)
        uncertain_publication(base, first, second)
        no_image_starts(parent, app, first)
        interrupted_starts(parent, app, first)
        previous_builds(base, parent, app, first)
        interrupted_removals(parent, app, first, second)
        replaced_during_removal(base, first)
        unsafe(base, parent, app, *first)
        bad_source(parent, app, *first)
        cycle(parent, app, first, second, third)
        altered(parent, app, first, second, third)
        failures(parent, app, first, second)
        assert (parent / "personal.txt").read_bytes() == b"synthetic"
        assert [snapshot(root) for root, _ in (first, second, third)] == originals
    print("Private bench install, upgrade, rollback, removal and refusal checks passed.")
