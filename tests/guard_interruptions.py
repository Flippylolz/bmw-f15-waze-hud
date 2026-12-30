"""Kill disposable supervisors and recovery callers. Both retained builds are inert."""
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch

SELF = Path(__file__).resolve()
fixture = runpy.run_path(str(SELF.with_name("bench_install.py")))
rules, scope = fixture["CODE"], fixture["SCOPE"]
check, snapshot = fixture["check"], fixture["snapshot"]
# Committed count and staged count at each interrupted transition.
GUARDS = {"first": (0, 1), "reserve": (2, 3), "published": (3, 0), "neutral": (3, 2)}
# Expected surviving selectors at each hard exit.
CUTS = {
    "before-draft": "guard", "after-draft": "both", "first-sync": "both",
    "before-discard": "both", "after-discard": "rollback", "discard-sync": "rollback",
    "before-select": "rollback", "after-select": "selected",
    "before-sync": "selected", "after-sync": "selected",
}


def stop_guard(parent, active, mode):
    """Make this specific draft durable before exiting without cleanup."""
    closing = False

    def stage(folder, app, body, cleanup):
        rules["prepare_marker"](folder, app, body, cleanup)
        if closing or mode in ("first", "reserve"):
            os.fsync(app)
            os.fsync(folder)
            os._exit(79)

    with patch.dict(scope, prepare_marker=stage):
        with rules["supervised_start"](parent, active) as healthy:
            assert mode in ("published", "neutral")
            closing = True
            healthy(published=mode == "published")


def stop_rollback(parent, active, fallback, cut):
    app = Path(parent) / rules["APP"]
    phase = "guard"
    synced = set()

    def stop(point):
        if point == cut:
            os._exit(79)

    def publish(folder, temporary, target, name):
        nonlocal phase
        assert phase == "guard" and name == ".rollback"
        stop("before-draft")
        rules["publish"](folder, temporary, target, name)
        phase = "both"
        stop("after-draft")

    def discard(folder, name, stamp):
        nonlocal phase
        assert phase == "both" and name == ".next" and synced == {"app", "parent"}
        stop("before-discard")
        rules["discard"](folder, name, stamp)
        phase = "rollback"
        synced.clear()
        stop("after-discard")

    def replace(src, dst, **kwargs):
        nonlocal phase
        assert phase == "rollback" and "app" in synced
        assert (src, dst) == (".rollback", "current")
        stop("before-select")
        os.replace(src, dst, **kwargs)
        phase = "selected"
        stop("after-select")

    def sync(fd):
        info = os.fstat(fd)
        folder = next((name for name, path in (("app", app), ("parent", app.parent))
                       if os.path.samestat(info, path.stat())), None)
        if phase == "selected" and folder == "app":
            stop("before-sync")
        os.fsync(fd)
        if phase == "both" and folder:
            synced.add(folder)
            if len(synced) == 1:
                stop("first-sync")
        elif phase == "rollback" and folder == "app":
            synced.add(folder)
            stop("discard-sync")
        elif phase == "selected" and folder == "app":
            stop("after-sync")

    with patch.dict(scope, publish=publish, discard=discard, os=fixture["Shim"](replace=replace, fsync=sync)):
        rules["rollback_interrupted"](parent, active, fallback)


def child(parent, active, fallback, point):
    if point in GUARDS:
        stop_guard(parent, active, point)
    else:
        stop_rollback(parent, active, fallback, point)
    raise AssertionError("Missed interruption")


def interrupt(parent, active, fallback, point):
    script = "import runpy,sys; runpy.run_path(sys.argv[1])['child'](*sys.argv[2:])"
    result = subprocess.run([sys.executable, "-I", "-B", "-c", script, SELF, parent, active, fallback, point],
                            timeout=20, capture_output=True)
    assert result.returncode == 79 and not result.stdout and not result.stderr, (point, result.returncode)


def held(parent, active, fallback, mode, phase="guard"):
    before = snapshot(parent)
    app = parent / rules["APP"]
    count, pending = GUARDS[mode]
    assert (app / "current").read_bytes() == rules["selector"](active, count)
    if phase in ("guard", "both"):
        assert (app / ".next").read_bytes() == rules["selector"](active, pending)
    else:
        assert not os.path.lexists(app / ".next")
    if phase == "guard":
        assert not os.path.lexists(app / ".rollback")
        check("status", parent, active, expect=f"INTERRUPTED {count}/3")
    else:
        assert (app / ".rollback").read_bytes() == rules["selector"](fallback, 0)
        check("switch-status", parent, active, fallback, expect=f"INTERRUPTED ROLLBACK {count}/3")
        check("abort-switch", parent, active, fallback)
        check("recover", parent, active)
    fixture["no_launch"](parent, active)
    fixture["no_launch"](parent, fallback)
    check("rollback", parent, fallback)
    check("rollback-from", parent, active, fallback)
    assert snapshot(parent) == before


def exercise(base, mode, active, fallback):
    original = base / mode
    original.mkdir(mode=0o700)
    for build in (fallback, active):
        check("install", original, *build, expect="ACTIVE")
    active, fallback = active[1], fallback[1]
    failures = 0 if mode == "first" else 2
    for count in range(1, failures + 1):
        try:
            with rules["supervised_start"](str(original), active):
                raise InterruptedError
        except InterruptedError:
            pass
        check("status", original, active, expect=f"READY {count}/3")
    app = original / rules["APP"]
    builds = {pin: snapshot(app / pin) for pin in (active, fallback)}
    interrupt(original, active, fallback, mode)
    held(original, active, fallback, mode)

    for cut, phase in CUTS.items():
        # Every interruption starts with the same actual staged guard.
        with tempfile.TemporaryDirectory(dir=base) as tmp:
            parent = shutil.copytree(original, Path(tmp) / "parent")
            interrupt(parent, active, fallback, cut)
            if phase != "selected":
                held(parent, active, fallback, mode, phase)
                check("rollback-interrupted", parent, active, fallback, expect="ACTIVE", cli=True)
            check("switch-status", parent, active, fallback, expect="REQUESTED 0/3")
            check("status", parent, fallback, expect="READY 0/3")
            fixture["no_launch"](parent, active)
            final = snapshot(parent)
            check("rollback-interrupted", parent, active, fallback)
            assert snapshot(parent) == final
            with rules["supervised_start"](str(parent), fallback) as healthy:
                current = parent / rules["APP"] / "current"
                assert current.read_bytes() == rules["selector"](fallback, 1)
                healthy()
            check("status", parent, fallback, expect="READY 0/3")
            for pin, expected in builds.items():
                assert snapshot(parent / rules["APP"] / pin) == expected


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        root = Path(work).resolve()
        suspect, prior = (fixture["package"](root, rev) for rev in ("suspect", "prior"))
        for transition in GUARDS:
            exercise(root, transition, suspect, prior)
    print(f"Guard recovery passed. {len(GUARDS)} staged guard exits and "
          f"{len(GUARDS) * len(CUTS)} interrupted rollbacks.")
