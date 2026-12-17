"""Black-box checks for the real command. All reports here are invented."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def report(rows, *, declared=None, limited=False):
    count = rows if declared is None else declared
    header = f"Engine: {count} code" + ("" if count == 1 else "s")
    if limited:
        header += " (pending/confirmed only)"
    # Active, Pending, Stored, Unknown, and overlapping status masks.
    kinds = (1, 4, 8, 2, 13, 12, 255)
    lines = [f"{0xDA0000+i:06X}  status {kinds[i % len(kinds)]:02X}" for i in range(rows)]
    return ("\n".join([header, *lines]) + "\n").encode("ascii")


def check(binary, work):
    def invoke(data, status, expected=b"", error=b"", *, args=(), stdin=None, stdout=subprocess.PIPE):
        process = subprocess.run(
            [str(binary), *args], input=data, stdin=stdin, stdout=stdout, stderr=subprocess.PIPE,
            cwd=work, timeout=10)
        if (process.returncode, process.stdout, process.stderr) != (status, expected, error):
            raise AssertionError(f"Unexpected menu output or exit status ({process.returncode})")
        if any(work.iterdir()):
            raise AssertionError("Replay left an unexpected file")

    def verified(data, scope, rows):
        pages = max(1, (rows + 3) // 4)
        wrap = "verified" if pages > 1 else "disabled"
        expected = (f"menu=verified source=imported scope={scope} rows={rows} "
                    f"pages={pages} wrap={wrap} reads=1\n")
        invoke(data, 0, expected.encode("ascii"))

    verified(report(0).rstrip(), "empty", 0)
    for count in range(1, 33):
        verified(report(count), "complete", count)
    verified(report(5).replace(b"\n", b"\r\n"), "complete", 5)
    verified(report(8).rstrip(), "complete", 8)
    verified(report(0, limited=True), "partial", 0)
    verified(report(3, limited=True), "partial", 3)
    verified(report(0, declared=1), "partial", 0)
    verified(report(6, declared=12), "partial", 6)
    verified(report(1) + b"More codes may exist\n", "partial", 1)
    verified(report(33), "partial", 32)
    verified(report(128), "partial", 32)
    verified(report(128, declared=129) + b"More codes returned; first 128 shown\n", "partial", 32)

    bad = b"Invalid EngineCodes report.\n"
    for malformed in (b"", b"synthetic private data", report(1) + b"\0",
                      report(1).replace(b"status 01", b"status 00"),
                      report(1)[:-2], report(1) + b"extra input", report(2, declared=1),
                      report(2).replace(b"DA0001", b"DA0000"), report(129), b"x" * 8192):
        invoke(malformed, 2, error=bad)
    size_error = b"Unreadable input or report exceeds 8192 bytes.\n"
    invoke(report(1).ljust(8193, b"X"), 2, error=size_error)
    usage = b"Redirect one EngineCodes report to standard input. No arguments.\n"
    invoke(b"", 2, error=usage, args=("synthetic-private-argument",))

    master, slave = os.openpty()
    try:
        invoke(None, 2, error=usage, stdin=slave)
    finally:
        os.close(slave)
        os.close(master)
    # A write-only descriptor cannot serve as input. With its reader closed,
    # the same pipe also exercises broken-output handling without a disk file.
    reader, writer = os.pipe()
    os.close(reader)
    try:
        invoke(None, 2, error=size_error, stdin=writer)
        invoke(report(5), 1, None, b"Menu verification or output failed.\n", stdout=writer)
    finally:
        os.close(writer)


if __name__ == "__main__":
    build = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=build, prefix="menu-") as tmp:
        check(build / "menu_replay", Path(tmp))
    print("EngineCodes menu replay passed. Verified 1–8 pages, wrap, privacy and input/output failures.")
