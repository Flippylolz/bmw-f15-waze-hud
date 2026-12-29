"""Real ENOSPC on the isolated Arm Linux lab disk only. No host fill mode."""
import errno
import os
from pathlib import Path
import runpy
import stat
import sys

HERE = Path(__file__).resolve().parent
LAB = runpy.run_path(str(HERE.parent / "bench_restart.py"))
check, manage = LAB["check"], LAB["manage"]
parent, app = LAB["PARENT"], LAB["APP"]
before, original = LAB["package"]("prior")
active, selected = LAB["package"]("candidate")
extra, candidate = LAB["package"]("reserve-candidate")
LIMIT = 192 * 1024 * 1024
RESERVE = "synthetic-reservation"


def guest():
    # The Linux init has already checked the disk sentinel before mount.
    check(sys.platform == "linux" and os.uname().machine == "armv7l" and os.getppid() == 1)
    check(os.getuid() == os.geteuid() == os.getgid() == os.getegid() == 65534)
    check(Path.cwd() == Path("/state/run") and Path("/f15-lab").is_file())
    disk = os.stat("/dev/vda")
    check(stat.S_ISBLK(disk.st_mode) and disk.st_rdev == os.stat(".").st_dev != os.stat("/").st_dev)
    LAB["INSTALL"]["private"](os.stat("."), 0o700)
    volume = os.statvfs(".")
    block = volume.f_frsize
    check(block in (1024, 2048, 4096) and LIMIT * 3 // 4 < volume.f_blocks * block <= LIMIT)
    return block


def sync(path="."):
    fd = os.open(path, os.O_DIRECTORY | os.O_RDONLY | os.O_NOFOLLOW)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def reserve():
    # No caller-supplied path, size, disk or descriptor. Even a bad free-space
    # estimate cannot allocate beyond this guest's fixed 192 MiB volume.
    block = guest()
    fd = os.open(RESERVE, os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | os.O_WRONLY, 0o600)
    try:
        check(os.fstat(fd).st_dev == os.stat(".").st_dev)
        offset, step = 0, LIMIT
        while step >= block:
            try:
                os.posix_fallocate(fd, offset, step)
            except OSError as exc:
                if exc.errno != errno.ENOSPC:
                    raise
                step = step // (2 * block) * block
            else:
                offset += step
                step = min(step, LIMIT - offset)
        os.fsync(fd)
        check(block <= offset < LIMIT and os.fstat(fd).st_size == offset)
    finally:
        os.close(fd)
    sync()


def exhausted():
    block = guest()
    st = os.lstat(RESERVE)
    LAB["INSTALL"]["private"](st, 0o600)
    check(stat.S_ISREG(st.st_mode) and st.st_nlink == 1 and st.st_dev == os.stat(".").st_dev)
    check(block <= st.st_size < LIMIT and not st.st_size % block and st.st_blocks * 512 >= st.st_size)
    check(os.statvfs(".").f_bavail == 0)


def inspect():
    LAB["status"](active, 1)
    check(set(os.listdir(parent)) == {app.name})
    check(set(os.listdir(app)) == {before, active, "current"})
    for root, files in ((app / before, original), (app / active, selected), (Path("source"), candidate)):
        check({item.name: item.read_bytes() for item in root.iterdir()} == files)


def denied(label, action):
    try:
        action()
    except OSError as exc:
        if exc.errno != errno.ENOSPC:
            raise
    else:
        raise AssertionError("Expected the real installer to report ENOSPC")
    exhausted()
    inspect()
    print("SPACE_FULL_" + label, flush=True)


def exhaust():
    guest()
    os.mkdir(parent, 0o700)
    sync()
    LAB["install"](before, original)
    LAB["install"](active, selected, before)
    # Prepare the third source completely before measuring installer failure.
    os.mkdir("source", 0o700)
    for name, body in candidate.items():
        with (Path("source") / name).open("xb", buffering=0) as item:
            check(item.write(body) == len(body))
            os.fsync(item.fileno())
    sync("source")
    sync()
    reported = False

    def close():
        nonlocal reported
        with LAB["start"](parent, active) as healthy:
            LAB["marker"](active, 1)
            reserve()
            exhausted()
            healthy()
            reported = True

    def start():
        with LAB["start"](parent, active):
            raise AssertionError("Launched without a durable reservation")

    denied("CLOSE", close)
    check(reported)
    denied("INSTALL", lambda: manage("install", parent, extra, "source", expected_active=active))
    denied("START", start)
    denied("ROLLBACK", lambda: manage("rollback", parent, before, expected_active=active))


def phase(name):
    guest()
    if name == "exhaust":
        exhaust()
    elif name == "rollback":
        exhausted()
        inspect()
        os.unlink(RESERVE)
        sync()
        check(os.statvfs(".").f_bavail > 0)
        check(manage("rollback", parent, before, expected_active=active) == "ACTIVE")
        LAB["status"](before, 0)
    else:
        check(name == "verify" and not os.path.lexists(RESERVE))
        LAB["refuse_rollback"](active, before)
        LAB["status"](before, 0)
        check(LAB["INSTALL"]["switch_status"](parent, active, before) == "REQUESTED 0/3")
    print(f"SPACE_{name.upper()}_PASS", flush=True)


if __name__ == "__main__":
    check(len(sys.argv) == 2 and sys.argv[1] in ("exhaust", "rollback", "verify"))
    phase(sys.argv[1])
