"""Exercise the guest scratch fixture natively in a disposable private tree."""

import os
from pathlib import Path
import stat
import subprocess
import tempfile


# Compile the actual fixture with two local fault points. Only the fixture
# can return status 1. A probe setup error or wrong result has its own status.
PROBE = r'''
#define _POSIX_C_SOURCE 200112L
#ifdef __linux__
#define _FILE_OFFSET_BITS 64
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int sync_error;
static const char *foreign;
static int probe_sync(int fd) {
    if (!sync_error) return fsync(fd);
    errno = EIO;
    return -1;
}
static int probe_stat(const char *leaf, struct stat *info) {
    int result = lstat(leaf, info);
    if (!result && foreign && !strcmp(leaf, foreign)) info->st_uid ^= 1;
    return result;
}
#undef lstat
#define lstat probe_stat
#define fsync probe_sync
#include "scratch.c"

#define OP(s) (!strcmp(op, s))
int main(int argc, char **argv) {
    const char *op = argv[1], *name = argv[2];
    unsigned n = (unsigned)atoi(argv[3]);
    unsigned char bytes[112], expected[112];
    if (n > sizeof bytes) return 90;
    memset(expected, 'N', sizeof expected);
    if (OP("owner")) foreign = name;
    lab_begin();
    for (int i = 4; i < argc; ++i) lab_enter(argv[i], 0);
    if (OP("mkdir")) {
        lab_enter(name, 1);
        lab_leave();
    } else if (OP("count") || OP("owner")) {
        if (lab_count() != n) return 91;
    } else if (OP("present")) {
        if (lab_present(name) != (int)n) return 92;
    } else if (OP("read")) {
        lab_read(name, bytes, n);
        if (memcmp(bytes, expected, n)) return 93;
    } else if (OP("create") || OP("collision")) {
        int fd = lab_create(name);
        if (OP("collision")) return fd == -1 && errno == EEXIST ? 0 : 94;
        if (fd < 0 || close(fd)) return 95;
    } else if (OP("orphan")) {
        lab_publish(name, "marker", n);
    } else if (OP("flush") || OP("readonly")) {
        int fd = open(name, OP("flush") ? O_WRONLY : O_RDONLY);
        if (fd < 0) return 96;
        lab_flush(fd, "marker", expected, n);
        if (close(fd)) return 97;
    } else {
        int fd = lab_create(name);
        memcpy(bytes, expected, n);
        if (OP("bad-write")) bytes[0] ^= 1;
        if (fd < 0 || write(fd, bytes, n) != (ssize_t)n) return 98;
        sync_error = OP("sync");
        if (!OP("unflushed")) lab_flush(fd, name, expected, n);
        if (close(fd)) return 99;
        if (OP("swap-source") && rename("draft-2-1", name)) return 100;
        if (OP("swap-target") && rename("draft-2-1", "marker")) return 101;
        if (OP("edit-source") || OP("edit-target")) {
            fd = open(OP("edit-source") ? name : "marker", O_WRONLY);
            if (fd < 0 || write(fd, "X", 1) != 1 || close(fd)) return 102;
        }
        if (OP("fork")) {
            int status;
            pid_t child = fork();
            if (child < 0) return 103;
            if (child > 0) {
                if (waitpid(child, &status, 0) != child || !WIFEXITED(status)) return 104;
                return WEXITSTATUS(status);
            }
        }
        sync_error = OP("final-sync");
        if (!OP("write")) lab_publish(name, "marker", 112);
    }
    for (int i = 4; i < argc; ++i) lab_leave();
    return 0;
}
'''

TRIAL = ("trial",)
PILOT = ("pilot",)
CASE = (*TRIAL, "case-0-0-1")


def snapshot(root):
    """Include the alias targets. Never open pipes or follow links."""
    result = {}
    for entry in (root, *root.rglob("*")):
        s = entry.lstat()
        content = None
        if stat.S_ISREG(s.st_mode):
            content = entry.read_bytes()
        elif stat.S_ISLNK(s.st_mode):
            content = os.readlink(entry)
        result[entry] = (s.st_ino, s.st_uid, s.st_gid, s.st_mode, s.st_nlink,
                         s.st_mtime_ns, s.st_ctime_ns, content)
    return result


def check(work):
    probe = work / "probe"
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                    "-I", str(Path(__file__).resolve().parent), "-x", "c", "-", "-o", str(probe)],
                   check=True, input=PROBE, text=True, cwd=work,
                   env=dict(os.environ, TMPDIR=str(work), CLANG_MODULE_CACHE_PATH=str(work)))
    tree = work / "tree"
    root = tree / "state"
    root.mkdir(mode=0o700, parents=True)
    case = root.joinpath(*CASE)
    marker = case / "marker"
    draft = case / "draft-2-0"
    other = tree / "other"

    def run(op, name="", n=0, at=CASE, *, reject=False, changes=False):
        before = None if changes else snapshot(tree)
        result = subprocess.run([probe, op, name, str(n), *at], cwd=root,
                                capture_output=True, timeout=5)
        if result.returncode != int(reject) or result.stdout or result.stderr:
            raise AssertionError((op, name, n, at, result))
        if not changes and snapshot(tree) != before:
            raise AssertionError(("unexpected mutation", op, name, at))

    run("count", at=())
    root.chmod(0o750)
    run("mkdir", "trial", at=(), reject=True)
    root.chmod(0o700)
    run("owner", ".", at=(), reject=True)
    other.mkdir(mode=0o700)
    (root / "trial").symlink_to(other)
    run("mkdir", CASE[-1], at=TRIAL, reject=True)
    (root / "trial").unlink()
    other.rmdir()
    run("mkdir", "trial", at=(), changes=True)
    run("mkdir", "pilot", at=(), changes=True)
    run("mkdir", CASE[-1], at=TRIAL, changes=True)
    run("count", n=2, at=())
    for at, name in [((), "../escape"), ((), "other"), (TRIAL, "case-2-0-1"),
                     (TRIAL, "case-0-1-4"), (PILOT, "case-0-0-1"), (CASE, "trial")]:
        run("mkdir", name, at=at, reject=True)
    case.chmod(0o755)
    run("create", "marker", reject=True)
    case.chmod(0o700)
    run("owner", CASE[-1], at=TRIAL, n=1, reject=True)
    for at, name in [((), "marker"), (TRIAL, "prior"), (CASE, "../marker"),
                     (CASE, "draft-2-4"), (CASE, "draft-0-1"), (CASE, "spent-1-2"),
                     (PILOT, "spent-0-2"), (PILOT, "spent-1-7"), (PILOT, "marker")]:
        run("create", name, at=at, reject=True)
    for name, size in [("spent-1-1", 48), ("spent-2-6", 96)]:
        run("write", name, size, PILOT, changes=True)
        run("read", name, size, PILOT)
        run("create", name, at=PILOT, reject=True)
    run("present", "marker", 0)
    run("write", "marker", 112, changes=True)
    run("present", "marker", 1)
    run("read", "marker", 112)
    run("read", "marker", 111, reject=True)
    run("flush", "marker", 112)
    run("readonly", "marker", 112, reject=True)
    run("owner", "marker", 1, reject=True)
    run("create", "marker", reject=True)
    run("write", "draft-1-0", 112, changes=True)
    run("create", "draft-1-0", reject=True)
    run("flush", "draft-1-0", 112, reject=True)

    def seed(path, size, mode=0o600):
        path.write_bytes(b"O" * size)
        path.chmod(mode)

    for name, size in [("draft-3-3", 56), ("draft-2-1", 112)]:
        seed(case / name, size)
        run("collision", name)
        run("orphan", name, 112, reject=True)
    for path, sizes in [(marker, (0, 111, 113)), (draft, (0, 55, 57, 111, 113)),
                        (case / "prior", (31, 33)), (case / "unexpected", (112,)),
                        (root / "pilot" / "spent-1-3", (47, 49, 95, 97))]:
        for size in sizes:
            seed(path, size)
            run("create", draft.name if path.parent == case else "spent-1-4",
                at=CASE if path.parent == case else PILOT, reject=True)
            path.unlink()
        if path == marker:
            seed(marker, 112)
    run("write", "prior", 32, changes=True)
    run("read", "prior", 32)
    run("create", "prior", reject=True)
    seed(other, 112)
    for path in (draft, marker):
        path.unlink(missing_ok=True)
        for make in (lambda: path.symlink_to(other), lambda: os.link(other, path),
                     lambda: os.mkfifo(path, 0o600), lambda: seed(path, 112, 0o640)):
            make()
            run("create", draft.name, reject=True)
            path.unlink()
    # No existing marker. Even a complete, flushed draft must stay separate.
    run("publish", draft.name, 112, reject=True, changes=True)
    if marker.exists() or draft.read_bytes() != b"N" * 112:
        raise AssertionError("missing target")
    draft.unlink()
    seed(marker, 112)
    for op, size in [("publish", 56), ("unflushed", 112), ("sync", 112), ("fork", 112)]:
        before = snapshot(marker)
        run(op, draft.name, size, reject=True, changes=True)
        if snapshot(marker) != before or draft.read_bytes() != b"N" * size:
            raise AssertionError(op)
        draft.unlink()
    # A same-size error before the first readback must never become the baseline.
    for size in (56, 112):
        before = snapshot(marker)
        run("bad-write", draft.name, size, reject=True, changes=True)
        if snapshot(marker) != before or draft.read_bytes() != b"O" + b"N" * (size - 1):
            raise AssertionError("corrupt draft replaced old marker")
        draft.unlink()
    # Exchange one inode for a byte-identical file after the initial flush.
    swap = case / "draft-2-1"
    for op, path, byte in [("swap-source", draft, b"N"), ("swap-target", marker, b"O")]:
        swap.write_bytes(byte * 112)
        swap.chmod(0o600)
        inode = swap.stat().st_ino
        run(op, draft.name, 112, reject=True, changes=True)
        if (path.stat().st_ino != inode or swap.exists() or
                draft.read_bytes() != b"N" * 112 or marker.read_bytes() != b"O" * 112):
            raise AssertionError(op)
        draft.unlink()
    # Keep both inodes and lengths, changing one byte after the flush.
    for op, first, old in [("edit-source", b"X", b"O"), ("edit-target", b"N", b"X")]:
        inode = marker.stat().st_ino
        run(op, draft.name, 112, reject=True, changes=True)
        if (marker.stat().st_ino != inode or draft.read_bytes() != first + b"N" * 111
                or marker.read_bytes() != old + b"O" * 111):
            raise AssertionError(op)
        draft.unlink()
    # A sync error after rename must be reported even though replacement is visible.
    for op in ("publish", "final-sync"):
        seed(marker, 112)
        with marker.open("rb") as old:
            run(op, draft.name, 112, reject=op == "final-sync", changes=True)
            if draft.exists() or marker.read_bytes() != b"N" * 112 or old.read() != b"O" * 112:
                raise AssertionError(op)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="f15-scratch-") as directory:
        check(Path(directory).resolve())
    print("Guest scratch storage checks passed.")
