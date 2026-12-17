"""Synthetic local trees only. Exercise the checker without printing any fixture paths."""
from contextlib import redirect_stderr, redirect_stdout
import io
import os
from pathlib import Path
import runpy
import sys
import tempfile
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools" / "backup_check.py"
CHECK = runpy.run_path(str(TOOL))
SCOPE = CHECK["main"].__globals__
REFUSED = "UNVERIFIED unsafe, empty or incomplete input\n"


def check(args, status=2, summary=REFUSED, *, cli=False):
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
            result = CHECK["main"](args)
    assert result == status and stdout.getvalue() == summary and not stderr.getvalue()


def comparison(folder):
    a, b = folder / "first", folder / "second"
    for tree in (a, b):
        (tree / "empty").mkdir(parents=True)
        (tree / "group").mkdir()
        (tree / "group/private").write_bytes(b"synthetic")
        (tree / ".hidden").write_bytes(b"x")
        (tree / "zero").touch()
    matched = "MATCH source_files=3 source_bytes=10 copy_files=3 copy_bytes=10 missing=0 extra=0 changed=0\n"
    with patch.dict(SCOPE, BLOCK=3):
        check([a, b], 0, matched)
    original = {f: CHECK["stamp"](f.stat()) for t in (a, b) for f in t.rglob("*")}
    check([a, b], 0, matched, cli=True)
    assert original == {f: CHECK["stamp"](f.stat()) for t in (a, b) for f in t.rglob("*")}
    (b / "group/private").write_bytes(b"different")  # same size
    check([a, b], 1, "DIFFER source_files=3 source_bytes=10 copy_files=3 copy_bytes=10 "
          "missing=0 extra=0 changed=1\n")
    (b / "group/private").write_bytes(b"short")
    (b / "empty").rename(b / "extra")
    (b / ".hidden").rename(b / ".renamed")
    (b / "zero").unlink()
    (b / "zero").mkdir()
    check([a, b], 1, "DIFFER source_files=3 source_bytes=10 copy_files=2 copy_bytes=6 "
          "missing=2 extra=2 changed=2\n", cli=True)
    check([a, a])
    check([a, a / "group"])
    check([a / "group", a])
    check([a, a / "group/private"])
    check([a, folder / "missing"], cli=True)
    check([a, ""])
    check([a, "x" * 4097])
    check([a, "file:///example"])
    check(["//example/folder", b])
    check(["/", b])
    check([a / ".." / "second", a])
    check([], cli=True)
    with patch.dict(SCOPE, MAX_DEPTH=0):
        check([a, b])
    with patch.dict(SCOPE, MAX_ENTRIES=1):
        check([a, b])
    target = folder / "link"
    target.symlink_to(a)
    check([target, b])
    check([target / "group", b])


def unsafe(folder):
    a, b = folder / "left", folder / "right"
    a.mkdir()
    b.mkdir()
    (a / "data").write_bytes(b"x")
    check([a, b])
    (b / "empty").touch()
    check([a, b])
    (b / ".DS_Store").write_bytes(b"x")
    (b / "Thumbs.db").write_bytes(b"x")
    check([a, b])
    (b / "data").write_bytes(b"x")
    # A repeated object identity is refused even if its link count is one.
    seen = {CHECK["stamp"]((a / "data").stat())[:2]}
    with CHECK["root"](str(a)) as (fd, _):
        try:
            CHECK["Tree"](fd, seen, contents=False)
        except ValueError:
            pass
        else:
            raise AssertionError("Reused file was accepted")
    pointer = a / "alias"
    pointer.symlink_to(b / "data")
    check([a, b])
    pointer.unlink()
    pointer.symlink_to(b)
    check([a, b])
    pointer.unlink()
    os.link(b / "data", pointer)
    check([a, b])
    pointer.unlink()
    os.mkfifo(pointer)
    check([a, b])


def races(folder):
    a, b = folder / "source", folder / "copy"
    a.mkdir()
    b.mkdir()
    for tree in (a, b):
        (tree / "one").write_bytes(b"alpha")
        (tree / "two").write_bytes(b"bravo")

    class Shim:
        def __init__(self, **ops):
            vars(self).update(ops)

        def __getattr__(self, name):
            return getattr(os, name)

    def substituted(name, flags, **kwargs):
        return os.open("two" if name == "one" else name, flags, **kwargs)

    def other_root(name, flags, **kwargs):
        return os.open(b.name if name == a.name else name, flags, **kwargs)

    def inaccessible(fd):
        raise PermissionError("fixture name must not escape")

    def changed_read(fd, size):
        data = os.read(fd, size)
        if data:
            os.fchmod(fd, os.fstat(fd).st_mode ^ 0o100)
        return data

    def changed_directory(fd, size):
        (a / "new").touch()
        return os.read(fd, size)

    for shim in (Shim(open=substituted), Shim(open=other_root),
                 Shim(scandir=inaccessible), Shim(read=lambda fd, n: b""),
                 Shim(read=lambda fd, n: b"x" * n), Shim(read=changed_read),
                 Shim(read=changed_directory)):
        with patch.dict(SCOPE, os=shim):
            check([a, b])

    def after_scan(*args, contents):
        if not contents:
            (b / "two").write_bytes(b"new")
        return CHECK["snapshots"](*args, contents=contents)

    with patch.dict(SCOPE, snapshots=after_scan):
        check([a, b])

    class Placeholder:
        st_flags = 0x40000000

    with patch.dict(SCOPE, os=Shim(stat=lambda *args, **kwargs: Placeholder())):
        check([a, b])


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp).resolve()
        comparison(base)
        unsafe(base)
        races(base)
    print("Private backup checks passed for synthetic matches, mismatches and unsafe inputs.")
