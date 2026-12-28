"""Interrupt only a disposable child's local transactions. No vehicle files or network."""
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch

SELF = Path(__file__).resolve()
fixture = runpy.run_path(str(SELF.with_name("bench_install.py")))
rules, scope = fixture["CODE"], fixture["SCOPE"]
check, package, snapshot = fixture["check"], fixture["package"], fixture["snapshot"]


def child(action, at, parent, source, before, new):
    # Abrupt exits bypass Python's context managers, unlike raising inside
    # a monkey-patched write. No automatic cleanup can hide a torn copy.
    def stop(point):
        if point == at:
            os._exit(79)

    def write(fd, name, data, cleanup):
        point = "marker" if name.startswith(".f15-preparing-") else "copy"
        if at == point:
            with os.fdopen(os.open(name, os.O_CREAT | os.O_EXCL | os.O_WRONLY,
                                   0o600, dir_fd=fd), "wb", buffering=0) as part:
                assert part.write(data[:2]) == 2
                stop(point)
        if at == "cleanup" and point == "marker":
            raise OSError("stop while undoing an unselected candidate")
        rules["write"](fd, name, data, cleanup)

    def publish(parent_fd, temporary, target, name):
        rules["publish"](parent_fd, temporary, target, name)
        if name == new:
            stop("retained")
        elif name == ".next":
            stop("staged")
        elif name == rules["APP"]:
            stop("first")
        elif name.startswith(".f15-removing-"):
            stop("detached")

    def unlink(*args, **kwargs):
        if args[0] == ".next":
            stop("pending")
        os.unlink(*args, **kwargs)
        if args[0] == ".next":
            stop("discarded")
        stop("cleanup")
        stop("erase")

    def replace(*args, **kwargs):
        os.replace(*args, **kwargs)
        stop("selected")

    shim = fixture["Shim"](replace=replace, unlink=unlink)
    with patch.dict(scope, write=write, publish=publish, os=shim):
        if action == "start":
            with rules["supervised_start"](parent, before):
                raise AssertionError("Unexpected launch")
        elif action == "rollback":
            rules["manage"]("rollback", parent, new, expected_active=before)
        elif action == "remove":
            rules["manage"]("remove", parent, new)
        elif action == "abort":
            rules["abort_switch"](parent, before, new)
        elif action == "recover":
            rules["manage"]("recover", parent, before)
        else:
            rules["manage"]("install", parent, new, source,
                            expected_active=before if action == "upgrade" else None)
    raise AssertionError("Did not reach the interruption")


def interrupt(base, previous, candidate, action, point):
    source, new = candidate
    _, old = previous
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        parent = Path(tmp)
        app = parent / rules["APP"]
        unrelated = parent / ".f15-preparing-left-alone"
        unrelated.write_bytes(b"keep")
        if action in ("rollback", "remove", "only", "abort"):
            check("install", parent, *candidate, expect="ACTIVE")
        if action not in ("first", "only"):
            check("install", parent, *previous, expect="ACTIVE")
            blocked = action in ("abort", "recover")
            (app / "current").write_bytes(rules["selector"](old, 3 if blocked else 1))
            if blocked:
                pending = app / ".next"
                pending.write_bytes(rules["selector"](new if action == "abort" else old, 0))
                pending.chmod(0o600)
            original = snapshot(app / old)
        mode = "remove" if action == "only" else action
        bootstrap = "import runpy, sys; runpy.run_path(sys.argv[1])['child'](*sys.argv[2:])"
        result = subprocess.run([sys.executable, "-I", "-B", "-c", bootstrap, SELF,
                                 mode, point, parent, source, old, new], timeout=20)
        assert result.returncode == 79 and unrelated.read_bytes() == b"keep"
        if action == "only" or (action == "first" and point != "first"):
            assert not app.exists()
            check("remove", parent, new, expect="ABSENT")
            return
        if action == "first":
            check("verify", parent, new, expect="VERIFIED")
            check("status", parent, new, expect="READY 0/3")
            return
        assert snapshot(app / old) == original
        if action == "abort":
            if point == "pending":
                check("switch-status", parent, old, new, expect="INTERRUPTED BEFORE 3/3")
                check("abort-switch", parent, old, new, expect="SWITCH_ABORTED")
            check("switch-status", parent, old, new, expect="BLOCKED BEFORE 3/3")
            return
        if action == "recover":
            if point in ("pending", "staged"):
                check("status", parent, old, expect="INTERRUPTED 3/3")
            elif point == "selected":
                check("status", parent, old, expect="READY 0/3")
            else:
                check("status", parent, old, expect="BLOCKED 3/3")
            check("recover", parent, old, expect="RECOVERED")
            check("status", parent, old, expect="READY 0/3")
            return
        if point == "staged":
            if action == "start":
                check("status", parent, old, expect="INTERRUPTED 1/3")
                check("recover", parent, old, expect="RECOVERED")
                check("status", parent, old, expect="READY 0/3")
                return
            check("switch-status", parent, old, new, expect="INTERRUPTED BEFORE 1/3")
            check("abort-switch", parent, old, new, expect="SWITCH_ABORTED")
        if point == "selected":
            if action == "start":
                check("status", parent, old, expect="READY 2/3")
            else:
                count = 0 if action == "rollback" else 1
                check("switch-status", parent, old, new, expect=f"REQUESTED {count}/3")
        else:
            check("verify", parent, old, expect="VERIFIED")
            check("status", parent, old, expect="READY 1/3")
            if action in ("upgrade", "remove"):
                kept = point in ("retained", "marker", "staged")
                state = "BEFORE" if kept else "BEFORE MISSING"
                check("switch-status", parent, old, new, expect=f"{state} 1/3")


def refused_first_publication(base, candidate):
    source, new = candidate
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        parent = Path(tmp)
        app = parent / rules["APP"]

        def refuse(src, temporary, dst, name):
            if name == app.name:
                raise OSError("first root move refused")
            rules["publish"](src, temporary, dst, name)

        with patch.dict(scope, publish=refuse):
            check("install", parent, source, new)
        assert not app.exists()
        held, = parent.iterdir()
        assert held.name.startswith(".f15-preparing-")
        assert (held / "current").read_bytes() == rules["selector"](new, 0)
        preserved = snapshot(held)
        check("verify", parent, new)
        check("remove", parent, new, expect="ABSENT")
        check("install", parent, source, new, expect="ACTIVE")
        assert snapshot(app) == preserved and snapshot(held) == preserved


def checked_rollback(base, previous, candidate, other):
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        parent = Path(tmp)
        app = parent / rules["APP"]
        for build in (previous, candidate, other):
            check("install", parent, *build, expect="ACTIVE")
        old, new, third = (pair[1] for pair in (previous, candidate, other))
        (app / "current").write_bytes(rules["selector"](third, 3))
        original = snapshot(parent)
        for expected, fallback in ((new, old), (third, third), (third, "0" * 64), (old, new)):
            check("rollback-from", parent, expected, fallback)
            assert snapshot(parent) == original
        check("switch-status", parent, third, "0" * 64, expect="BLOCKED BEFORE MISSING 3/3")
        check("rollback-from", parent, third, old, expect="ACTIVE", cli=True)
        check("status", parent, old, expect="READY 0/3")
        check("rollback-from", parent, third, old)
        # Rechecking an already selected rollback must not clear a new strike.
        (app / "current").write_bytes(rules["selector"](old, 1))
        check("rollback-from", parent, third, old)
        check("status", parent, old, expect="READY 1/3")
        # A concurrent same-account process can create an unexpected folder
        # after verification. Never overwrite it, even when it is empty.
        check("remove", parent, new, expect="REMOVED")

        def collision(src, temporary, dst, name):
            assert name == new
            os.mkdir(name, 0o700, dir_fd=dst)
            rules["publish"](src, temporary, dst, name)

        with patch.dict(scope, publish=collision):
            check("install", parent, *candidate)
        assert not list((app / new).iterdir())
        assert (app / "current").read_bytes() == rules["selector"](old, 1)
        check("verify", parent, old)  # the unexpected empty folder is unverified


def main():
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp).resolve()
        builds = [package(base, name) for name in ("before", "new", "other")]
        refused_first_publication(base, builds[1])
        checked_rollback(base, *builds)
        points = {
            "first": ("copy", "retained", "marker", "staged", "selected", "first"),
            "upgrade": ("copy", "retained", "marker", "staged", "selected", "cleanup"),
            "start": ("marker", "staged", "selected"),
            "rollback": ("marker", "staged", "selected"),
            "remove": ("detached", "erase"),
            "only": ("detached", "erase"),
            "abort": ("pending", "discarded"),
            "recover": ("pending", "discarded", "marker", "staged", "selected"),
        }
        for action, stops in points.items():
            for point in stops:
                interrupt(base, *builds[:2], action, point)
        print(f"Mac interruption review passed. {sum(map(len, points.values()))} hard exits, "
              "generation checks, stale rollback and publication conflict.")


if __name__ == "__main__":
    main()
