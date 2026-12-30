"""Operator-directed rollback with a complete but interrupted guard draft."""
import errno
import fcntl
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch

fixture = runpy.run_path(str(Path(__file__).with_name("bench_install.py")))
rules, scope = fixture["CODE"], fixture["SCOPE"]
check, package, snapshot = fixture["check"], fixture["package"], fixture["snapshot"]
selector = rules["selector"]


def stage(parent, prior, candidate):
    parent.mkdir(mode=0o700)
    check("install", parent, *prior, expect="ACTIVE")
    check("install", parent, *candidate, expect="ACTIVE")
    app = parent / rules["APP"]
    (app / "current").write_bytes(selector(candidate[1], 2))
    next_file = app / ".next"
    next_file.write_bytes(selector(candidate[1], 3))
    next_file.chmod(0o600)
    return app


def refused(parent, prior, candidate, other):
    fallback, active = prior[1], candidate[1]
    app = stage(parent, prior, candidate)
    current, draft = app / "current", app / ".next"
    command = ("rollback-interrupted", parent, active, fallback)

    def deny(*args):
        before = snapshot(parent)
        check(*(args or command))
        assert snapshot(parent) == before

    for a, b in ((fallback, active), (active, active), (active, other[1]),
                 (active, "a"), ("a", fallback), ("X"*64, fallback)):
        deny(*command[:2], a, b)
    deny(*command[:-1])
    deny(*command, "extra")
    original = draft.read_bytes()
    draft.unlink()
    deny()
    for data in (b"", b"partial", selector(active, 2), selector(other[1], 0), selector(fallback, 2),
                 selector(active, 4), selector(fallback, 0)[:-1], selector(active, 1)+b"x"):
        draft.write_bytes(data)
        draft.chmod(0o600)
        deny()
    draft.unlink()
    draft.symlink_to(current)
    deny()
    draft.unlink()
    os.link(current, draft)
    deny()
    draft.unlink()
    draft.write_bytes(original)
    draft.chmod(0o644)
    deny()
    draft.chmod(0o600)
    for pin in (fallback, active):
        path = app / pin / "f15-receiver"
        old = path.read_bytes()
        path.write_bytes(b"changed")
        deny()
        path.write_bytes(old)
    fd = os.open(parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        deny()
    finally:
        os.close(fd)
    check("status", parent, active, expect="INTERRUPTED 2/3")
    fixture["no_launch"](parent, active)
    check(*command, expect="ACTIVE", cli=True)
    check("switch-status", parent, active, fallback, expect="REQUESTED 0/3")
    deny()  # a completed rollback cannot be replayed


FAULTS = ("guard-sync", "no-space", "file-sync", "before-stage", "after-stage",
          "app-sync", "parent-sync", "before-discard", "after-discard", "discard-sync",
          "before-commit", "after-commit", "commit-sync")


def failures(base, prior, candidate):
    """Report each error even when the kernel has already changed the directory."""
    fallback, active = prior[1], candidate[1]
    for cut in FAULTS:
        parent = base / cut
        app = stage(parent, prior, candidate)
        current, draft, rescue = app / "current", app / ".next", app / ".rollback"
        command = ("rollback-interrupted", parent, active, fallback)
        saved = snapshot(app)
        seen = []

        def error(point):
            if cut == point:
                seen.append(point)
                raise OSError(errno.ENOSPC if cut == "no-space" else errno.EIO, point)

        def publish(*args):
            assert args[-1] == ".rollback"
            error("before-stage")
            rules["publish"](*args)
            error("after-stage")

        class Fault:
            def __getattr__(self, attr):
                return getattr(os, attr)

            def open(self, name, flags, *args, **kwargs):
                if flags & os.O_CREAT:
                    error("no-space")
                return os.open(name, flags, *args, **kwargs)

            def unlink(self, name, **kwargs):
                if name == ".next":
                    error("before-discard")
                os.unlink(name, **kwargs)
                if name == ".next":
                    error("after-discard")

            def replace(self, *args, **kwargs):
                assert args == (".rollback", "current")
                error("before-commit")
                os.replace(*args, **kwargs)
                error("after-commit")

            def fsync(self, fd):
                if os.path.samestat(os.fstat(fd), parent.stat()):
                    error("parent-sync")
                elif not os.path.samestat(os.fstat(fd), app.stat()):
                    error("file-sync")
                elif not draft.exists():
                    error("discard-sync" if rescue.exists() else "commit-sync")
                else:
                    error("app-sync" if rescue.exists() else "guard-sync")
                os.fsync(fd)

        with patch.dict(scope, os=Fault(), publish=publish):
            check(*command)
        assert seen == [cut]
        if cut in ("after-commit", "commit-sync"):
            check("switch-status", parent, active, fallback, expect="REQUESTED 0/3")
            check(*command)
        else:
            assert current.read_bytes() == selector(active, 2)
            if cut in ("guard-sync", "no-space", "file-sync", "before-stage"):
                assert snapshot(app) == saved
                check("status", parent, active, expect="INTERRUPTED 2/3")
            else:
                assert rescue.read_bytes() == selector(fallback, 0)
                assert draft.exists() == (cut in ("after-stage", "app-sync", "parent-sync", "before-discard"))
                check("switch-status", parent, active, fallback, expect="INTERRUPTED ROLLBACK 2/3")
                check("abort-switch", parent, active, fallback)
                check("recover", parent, active)
            fixture["no_launch"](parent, active)
            check(*command, expect="ACTIVE")
        check("status", parent, fallback, expect="READY 0/3")
        check("verify", parent, fallback, expect="VERIFIED")
        assert not draft.exists() and not rescue.exists()


def ordinary_upgrade(parent, prior, candidate):
    """A real upgrade staged at zero strikes is never evidence of a guard rollback."""
    parent.mkdir(mode=0o700)
    check("install", parent, *prior, expect="ACTIVE")
    stop = ("import os,runpy,sys\n"
            "install=runpy.run_path(sys.argv[1])['main']\n"
            "os.replace=lambda *args,**kwargs: os._exit(74)\n"
            "install(sys.argv[2:])\n")
    args = ("install", parent, *candidate)
    process = subprocess.run([sys.executable, "-I", "-B", "-c", stop, str(fixture["TOOL"]), *map(str, args)],
                             capture_output=True, timeout=20)
    assert process.returncode == 74 and not process.stdout and not process.stderr
    old, new = prior[1], candidate[1]
    assert (parent / rules["APP"] / ".next").read_bytes() == selector(new, 0)
    saved = snapshot(parent)
    check("rollback-interrupted", parent, old, new, cli=True)
    check("switch-status", parent, old, new, expect="INTERRUPTED BEFORE 0/3")
    assert snapshot(parent) == saved
    check("abort-switch", parent, old, new, expect="SWITCH_ABORTED")
    check("status", parent, old, expect="READY 0/3")


def invalid_rescue(parent, prior, candidate, other):
    fallback, active = prior[1], candidate[1]
    app = stage(parent, prior, candidate)
    rescue = app / ".rollback"
    for data in (b"", selector(active, 0), selector(fallback, 1),
                 selector(other[1], 0), selector(fallback, 0)[:-1]):
        rescue.write_bytes(data)
        rescue.chmod(0o600)
        saved = snapshot(parent)
        for command in ("rollback-interrupted", "switch-status", "abort-switch"):
            check(command, parent, active, fallback)
        assert snapshot(parent) == saved
    rescue.write_bytes(selector(fallback, 0))
    rescue.chmod(0o644)
    check("rollback-interrupted", parent, active, fallback)
    rescue.chmod(0o600)
    (app / ".next").write_bytes(selector(active, 2))
    check("rollback-interrupted", parent, active, fallback)
    (app / ".next").unlink()
    check("switch-status", parent, active, fallback, expect="INTERRUPTED ROLLBACK 2/3")
    check("rollback-interrupted", parent, active, fallback, expect="ACTIVE")


def changed(base, prior, candidate):
    """A draft replaced after review cannot be silently consumed, even with identical bytes."""
    active, fallback = candidate[1], prior[1]
    for name in (".next", "current"):
        parent = base / name
        app = stage(parent, prior, candidate)
        path = app / name
        old = snapshot(app)

        def replace(*args):
            rules["write"](*args)
            other = parent / "synthetic"
            other.write_bytes(path.read_bytes())
            other.chmod(0o600)
            os.replace(other, path)

        with patch.dict(scope, write=replace):
            check("rollback-interrupted", parent, active, fallback)
        assert snapshot(app) == old and list(parent.iterdir()) == [app]
        fixture["no_launch"](parent, active)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="f15-guard-") as directory:
        root = Path(directory).resolve()
        old = package(root, "reviewed", version=1)
        new = package(root, "candidate")
        other = package(root, "other")
        refused(root/"refuse", old, new, other)
        ordinary_upgrade(root/"upgrade", old, new)
        invalid_rescue(root/"invalid", old, new, other)
        failures(root, old, new)
        changed(root, old, new)
    print("Interrupted rollback passed. Legacy fallback, ordinary upgrade, invalid inputs, "
          f"changed records and {len(FAULTS)} I/O errors.")
