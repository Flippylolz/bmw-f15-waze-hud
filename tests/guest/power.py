"""Stop a disposable installer while its transaction is still open."""
from contextlib import ExitStack
import os
from pathlib import Path
import runpy
import signal
import sys
import tempfile

SELF = Path(__file__).resolve()
fixture = runpy.run_path(str(SELF.parents[1] / "bench_restart.py"))
installer = fixture["INSTALL"]
manage, check = fixture["manage"], fixture["check"]
parent = fixture["PARENT"]
old, older = fixture["package"]("first")
new, newer = fixture["package"]("second")
steps = ("copy", "draft", "switch", "resolve", "reverse", "inspect")
cuts = {"copy", "draft", "switch", "reverse"}

# Sibling fixtures outside the installer tree. Both files already have
# allocated bytes before the final overwrites, so no length changes are needed.
CONTROL, SAMPLE = "canary-control", "canary-sample"
BLOCK = 4096
BASE = b"F15 baseline control".ljust(BLOCK, b"c")
SYNCED = b"F15 fresh control".ljust(BLOCK, b"C")
BEFORE = b"F15 baseline sample".ljust(BLOCK, b"s")
AFTER = b"F15 fresh sample".ljust(BLOCK, b"S")


def sync(path):
    fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def overwrite(fd, data, *, fence):
    check(os.pwrite(fd, data, 0) == BLOCK)
    if fence:
        os.fsync(fd)
    check(os.pread(fd, BLOCK + 1, 0) == data)


def canary_prepare(stack):
    def create(name, data):
        fd = os.open(name, os.O_CREAT | os.O_EXCL | os.O_RDWR | os.O_NOFOLLOW, 0o600)
        stack.callback(os.close, fd)
        overwrite(fd, data, fence=True)
        return fd

    control = create(CONTROL, BASE)
    sample = create(SAMPLE, BEFORE)
    sync(".")
    # Keep every additional fence outside the transaction under test.
    overwrite(control, SYNCED, fence=True)
    return control, sample


def canary_update(control, sample):
    check(os.pread(control, BLOCK + 1, 0) == SYNCED)
    check(os.pread(sample, BLOCK + 1, 0) == BEFORE)
    overwrite(sample, AFTER, fence=False)
    # Keep both descriptors open through the immediately following cut.
    print("CANARY_READBACK_PASS", flush=True)


def canary_recover():
    # Require the fresh, synchronized value. The other write may or may not
    # have reached the image. Never delete unrecognized or mixed evidence.
    folder = os.open(".", os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        installer["private"](os.fstat(folder), 0o700)
        check(installer["read"](folder, CONTROL, BLOCK) == SYNCED)
        value = installer["read"](folder, SAMPLE, BLOCK)
        check(value in (BEFORE, AFTER))
        for name in (CONTROL, SAMPLE):
            os.unlink(name, dir_fd=folder)
        os.fsync(folder)
    finally:
        os.close(folder)
    print("CANARY_UNSYNCED_LOST" if value == BEFORE else "CANARY_UNSYNCED_RETAINED", flush=True)


def phase(name, guest):
    def barrier():
        check(name in cuts)
        print(f"POWER_{name.upper()}_BARRIER", flush=True)
        if guest:
            signal.alarm(30)
            while True:
                signal.pause()  # QEMU must disappear with this process still inside the call.
        os._exit(79)  # process-only equivalent for native CI

    def write(*args):
        nonlocal written
        installer["write"](*args)
        written += 1
        if written == 3:
            check(len(newer) > written)
            canary_update(*canary)
            barrier()

    def staged(folder, app, body, cleanup):
        installer["prepare_marker"](folder, app, body, cleanup)
        # Force the complete draft to be visible on the next boot. This
        # deliberately exercises one allowed outcome of losing a staged write.
        os.fsync(app)
        os.fsync(folder)
        barrier()

    class AfterRename:
        def __getattr__(self, attr):
            return getattr(os, attr)

        def replace(self, *args, **kwargs):
            check(args == (".next", "current"))
            os.replace(*args, **kwargs)
            barrier()  # no explicit directory sync between this rename and the cut

    def selected(*args, **kwargs):
        installer["select_build"](*args, **kwargs)
        barrier()  # sync succeeded, caller has no receipt yet

    def pending():
        check(installer["abort_switch"](parent, old, new) == "SWITCH_ABORTED")
        check(installer["switch_status"](parent, old, new) == "BEFORE 0/3")

    check(os.getuid() == os.geteuid() != 0 and name in steps)
    installer["private"](os.stat("."), 0o700)
    if name == "copy":
        os.mkdir("power", 0o700)
        sync(".")
    os.chdir("power")
    installer["private"](os.stat("."), 0o700)
    scope = manage.__globals__
    written = 0
    if name == "copy":
        os.mkdir(parent, 0o700)
        sync(".")
        fixture["install"](old, older)
        fixture["status"](old, 0)
        scope["write"] = write
    elif name == "draft":
        check(installer["switch_status"](parent, old, new) == "BEFORE MISSING 0/3")
        fixture["status"](old, 0)
        canary_recover()
        scope["prepare_marker"] = staged
    elif name == "switch":
        check(not any(os.path.lexists(name) for name in (CONTROL, SAMPLE)))
        check(installer["switch_status"](parent, old, new) == "INTERRUPTED BEFORE 0/3")
        try:
            with fixture["start"](parent, old):
                raise AssertionError("Unexpected launch with staged switch")
        except ValueError:
            pass
        pending()
        scope["os"] = AfterRename()
    elif name == "resolve":
        # A rename without a sync/receipt has no guaranteed post-crash side.
        # Only the reviewed pair may decide. Never blindly repeat the write.
        state = installer["switch_status"](parent, old, new)
        check(state in ("BEFORE 0/3", "INTERRUPTED BEFORE 0/3", "REQUESTED 0/3"))
        print("OBSERVED_" + state.split(" 0/3")[0].replace(" ", "_"), flush=True)
        if state == "INTERRUPTED BEFORE 0/3":
            pending()
        if state != "REQUESTED 0/3":
            fixture["install"](new, newer, old)
        check(installer["switch_status"](parent, old, new) == "REQUESTED 0/3")
        fixture["status"](new, 0)
    elif name == "reverse":
        fixture["status"](new, 0)
        scope["select_build"] = selected
        manage("rollback", parent, old, expected_active=new)
    else:
        check(installer["switch_status"](parent, new, old) == "REQUESTED 0/3")
        fixture["refuse_rollback"](new, old)
        fixture["status"](old, 0)
        for pin, files in ((old, older), (new, newer)):
            check({p.name: p.read_bytes() for p in (fixture["APP"] / pin).iterdir()} == files)
    if name in ("copy", "draft", "switch"):
        with ExitStack() as stack:
            if name == "copy":
                canary = canary_prepare(stack)
            fixture["install"](new, newer, old)
    check(name not in cuts)
    print(f"POWER_{name.upper()}_PASS", flush=True)


def local():
    import subprocess
    with tempfile.TemporaryDirectory(prefix="f15-cuts-") as work:
        for name in steps:
            result = subprocess.run([sys.executable, "-I", "-B", SELF, "child", name],
                                    cwd=work, timeout=60, capture_output=True, text=True)
            suffix = "BARRIER" if name in cuts else "PASS"
            # A native process exit preserves the running kernel's page cache.
            prefix = {"copy": "CANARY_READBACK_PASS\n", "draft": "CANARY_UNSYNCED_RETAINED\n",
                      "resolve": "OBSERVED_REQUESTED\n"}.get(name, "")
            check(result.returncode == (79 if name in cuts else 0))
            check(result.stdout == f"{prefix}POWER_{name.upper()}_{suffix}\n" and not result.stderr)
    print("Native interruptions passed at copy, draft, rename and synced rollback.")


if __name__ == "__main__":
    if len(sys.argv) == 1:
        local()
    elif len(sys.argv) == 3 and sys.argv[1] in ("child", "guest"):
        phase(sys.argv[2], sys.argv[1] == "guest")
    else:
        raise SystemExit("Expected the disposable installer test or a single interruption phase.")
