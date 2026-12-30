"""Reopen two inert installer revisions across seven independent processes.

Run with no arguments for a disposable local trial, or one named phase per
boot in the same private working directory. Never run either payload.
"""
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
from zipfile import ZipFile, ZipInfo

SELF = Path(__file__).resolve()
INSTALL = runpy.run_path(str(SELF.parents[1] / "tools/bench_install.py"))
manage = INSTALL["manage"]
start = INSTALL["supervised_start"]
PHASES = ("stage", "first", "second", "third", "blocked", "rollback", "audit")
PARENT = "bench-restart"
APP = Path(PARENT) / INSTALL["APP"]


def check(ok):
    if not ok:
        raise AssertionError("Unexpected installer state")


def package(revision):
    # Recompute the expected bytes and pins on each boot, independently of
    # the installed selector and manifests. Even executable slots are data.
    data = {name: (revision + "\0" + name).encode("ascii") for name in INSTALL["FILES"]}
    files = {name: {"bytes": len(body), "sha256": sha256(body).hexdigest()} for name, body in data.items()}
    text = json.dumps({"format": 6, "files": files}, sort_keys=True, separators=(",", ":"))
    manifest = (text + "\n").encode("ascii")
    check(manifest == INSTALL["manifest"](data))
    data["manifest.json"] = manifest
    return sha256(manifest).hexdigest(), data


def install(pin, files, previous=None):
    # The installer consumes a payload directory. Only use fixed member
    # names from our own stored ZIP. No external package is accepted.
    stream = BytesIO()
    with ZipFile(stream, "w") as archive:
        for name, body in files.items():
            archive.writestr(ZipInfo("payload/" + name), body)
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as source, ZipFile(stream) as archive:
        for name in files:
            (Path(source) / name).write_bytes(archive.read("payload/" + name))
        check(manage("install", PARENT, pin, source, expected_active=previous) == "ACTIVE")


def marker(pin, attempts):
    suffix = f" pending {attempts}" if attempts else ""
    check((APP / "current").read_bytes() == (pin + suffix + "\n").encode("ascii"))


def status(pin, attempts):
    state = "BLOCKED" if attempts == 3 else "READY"
    check(manage("status", PARENT, pin) == f"{state} {attempts}/3")
    marker(pin, attempts)


def refuse_rollback(active, target):
    try:
        manage("rollback", PARENT, target, expected_active=active)
    except ValueError:
        return
    raise AssertionError("Unexpected rollback")


def passed(phase):
    return "BENCH_" + phase.upper() + "_PASS"


def interrupted_rollback(name):
    """Run a separate two-build trial. Only the child changes cwd and installer hooks."""
    pid = os.fork()
    if pid:
        _, result = os.waitpid(pid, 0)
        cut = name in ("first", "second", "third", "blocked")
        check(os.waitstatus_to_exitcode(result) == (79 if cut else 0))
        return

    root = os.open(".", INSTALL["DIRECTORY"])
    if name == "stage":
        os.mkdir("rescue", 0o700)
        os.fsync(root)
    with INSTALL["directory"](root, "rescue") as folder:
        os.fchdir(folder)
        if name == "stage":
            os.mkdir(PARENT, 0o700)
            os.fsync(folder)
    os.close(root)
    prior, original = package("rescue-prior")
    new, candidate = package("rescue-candidate")
    rollback = INSTALL["rollback_interrupted"]

    def pending(*drafts):
        marker(new, 3)
        check(set(os.listdir(APP)) == {prior, new, "current", *drafts})
        for draft in drafts:
            target = new if draft == ".next" else prior
            check((APP / draft).read_bytes() == (target + "\n").encode("ascii"))

    class BeforeCommit:
        unsynced = None

        def __getattr__(self, attr):
            return getattr(os, attr)

        def fsync(self, fd):
            os.fsync(fd)
            if self.unsynced is not None:
                self.unsynced.discard(fd)

        def publish(self, parent, temporary, app, leaf):
            check(leaf == ".rollback" and self.unsynced is None)
            pending(".next")
            publish(parent, temporary, app, leaf)
            pending(".next", ".rollback")
            self.app = app
            self.unsynced = {parent, app}

        def unlink(self, leaf, *, dir_fd):
            check(leaf == ".next" and self.unsynced == set() and dir_fd == self.app)
            pending(".next", ".rollback")
            check(os.path.samestat(staged, (APP / leaf).stat()))
            os.unlink(leaf, dir_fd=dir_fd)
            self.unsynced = {dir_fd}

        def replace(self, src, dst, **fds):
            if name == "third":
                check((src, dst) == (".next", "current"))
                # Retain the completed close. On the next boot the installer
                # itself must sync both the rollback draft and the guard removal.
                os.fsync(fds["dst_dir_fd"])
                os.fsync(healthy.lock_fd)
            else:
                check((src, dst) == (".rollback", "current") and self.unsynced == set())
            pending(src)
            os._exit(79)  # before publication, without unwinding the parent lock

    if name == "stage":
        install(prior, original)
        install(new, candidate, prior)
        status(new, 0)
    elif name in ("first", "second", "third"):
        attempt = PHASES.index(name)
        status(new, attempt - 1)
        with start(PARENT, new) as healthy:
            marker(new, attempt)
            if attempt < 3:
                os._exit(79)
            healthy()
            manage.__globals__["os"] = BeforeCommit()
        raise AssertionError("Expected an interrupted close")
    elif name in ("blocked", "rollback"):
        draft = ".next" if name == "blocked" else ".rollback"
        pending(draft)
        staged = (APP / draft).stat()
        if name == "blocked":
            check(manage("status", PARENT, new) == "INTERRUPTED 3/3")
        else:
            check(INSTALL["switch_status"](PARENT, new, prior) == "INTERRUPTED ROLLBACK 3/3")
            try:
                INSTALL["abort_switch"](PARENT, new, prior)
            except ValueError:
                pass
            else:
                raise AssertionError("Ordinary switch abort discarded the rescue")
        try:
            with start(PARENT, new, prepare=lambda recheck: check(False)):
                raise AssertionError("Interrupted candidate started")
        except ValueError:
            pass
        pending(draft)
        check(os.path.samestat(staged, (APP / draft).stat()))
        if name == "blocked":
            publish = rollback.__globals__["publish"]
            hooks = BeforeCommit()
            rollback.__globals__.update(os=hooks, publish=hooks.publish)
        check(rollback(PARENT, new, prior) == "ACTIVE")
        check(os.path.samestat(staged, (APP / "current").stat()))
        status(prior, 0)
    else:
        check(name == "audit")
        try:
            rollback(PARENT, new, prior)
        except ValueError:
            pass
        else:
            raise AssertionError("Interrupted rollback replayed")
        status(prior, 0)
        check(INSTALL["switch_status"](PARENT, new, prior) == "REQUESTED 0/3")
        check(set(os.listdir(PARENT)) == {APP.name})
        check(set(os.listdir(APP)) == {prior, new, "current"})
    os._exit(0)


def phase(name):
    check(os.getuid() == os.geteuid() != 0)
    INSTALL["private"](os.stat("."), 0o700)
    interrupted_rollback(name)
    prior, original = package("prior")
    new, candidate = package("candidate")
    check(prior != new)
    if name == "stage":
        os.mkdir(PARENT, 0o700)
        install(prior, original)
        status(prior, 0)
        install(new, candidate, prior)
        status(new, 0)
        # Persist creation of the fixture parent. The installer is responsible
        # for syncing its own payloads, selections and start reservations.
        fd = os.open(".", os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)
    elif name in ("first", "second", "third"):
        attempt = PHASES.index(name)
        status(new, attempt - 1)
        with start(PARENT, new):
            marker(new, attempt)
            print(passed(name), flush=True)
            os._exit(0)  # no healthy close, exception cleanup or supervisor unwind
    elif name == "blocked":
        status(new, 3)
        try:
            with start(PARENT, new):
                raise AssertionError("Fourth start admitted")
        except ValueError:
            pass
        status(new, 3)
    elif name == "rollback":
        status(new, 3)
        refuse_rollback(new, "0" * 64)
        status(new, 3)
        check(manage("rollback", PARENT, prior, expected_active=new) == "ACTIVE")
        check(manage("verify", PARENT, prior) == "VERIFIED")
        refuse_rollback(new, prior)  # replay after the predecessor changed
        status(prior, 0)
    else:
        check(name == "audit")
        status(prior, 0)
        check(INSTALL["switch_status"](PARENT, new, prior) == "REQUESTED 0/3")
        check(set(os.listdir(PARENT)) == {APP.name})
        check(set(os.listdir(APP)) == {prior, new, "current"})
        for pin, files in ((prior, original), (new, candidate)):
            check({p.name: p.read_bytes() for p in (APP / pin).iterdir()} == files)
    print(passed(name), flush=True)


def local():
    import subprocess
    with tempfile.TemporaryDirectory(prefix="f15-bench-restart-") as work:
        for name in PHASES:
            result = subprocess.run([sys.executable, "-I", "-B", SELF, name], cwd=work,
                                    check=True, capture_output=True, text=True, timeout=60)
            check(result.stdout == passed(name) + "\n" and not result.stderr)
            print(passed(name), flush=True)


if __name__ == "__main__":
    if len(sys.argv) == 1:
        local()
    elif len(sys.argv) == 2 and sys.argv[1] in PHASES:
        phase(sys.argv[1])
    else:
        raise SystemExit("Expected one restart phase or no arguments.")
