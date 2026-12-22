"""Use generated images only. No private references or backup files."""
from contextlib import redirect_stderr, redirect_stdout
import io
import os
from pathlib import Path
import runpy
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools/banner_evidence.py"
MAIN = runpy.run_path(str(TOOL))["main"]
LIMITS = "timing=unverified pair=withheld guidance=withheld\n"
FULL = b"P6\n1440 540\n255\n"
LEFT = b"P6\n# crop 110 0 1440 540\n560 280\n255\n"
RIGHT = b"P6\n# crop 876 0 1440 540\n564 280\n255\n"


def check(stream, expected=None, *, args=(), cli=False):
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err), \
            patch.object(sys, "argv", [str(TOOL), *args]), \
            patch.object(sys, "stdin", SimpleNamespace(buffer=stream)):
        if cli:
            try:
                runpy.run_path(str(TOOL), run_name="__main__")
            except SystemExit as error:
                code = error.code
        else:
            code = MAIN()
    assert code == (0 if expected else 2)
    prefix = f"SINGLE_IMAGE_ONLY {expected}" if expected else "INVALID"
    assert out.getvalue() == f"{prefix} {LIMITS}" and not err.getvalue()


def references(path):
    def example(data, expected=None, **options):
        path.write_bytes(data)
        before = path.stat()
        with path.open("rb") as stream:
            check(stream, expected, **options)
        assert path.stat().st_mtime_ns == before.st_mtime_ns
        assert path.read_bytes() == data

    # A leading whitespace byte, '#' or NUL can be part of the raster.
    full = b"\n#\x00" * (1440 * 540)
    left = b"\r\n\xff" * (560 * 280)
    right = b"\x00" * (564 * 280 * 3)
    full_ok = "region=full size=1440x540"
    example(FULL + full, full_ok, cli=True)
    example(b"P6\r\n1440\t540\r\n255\r\n" + full, full_ok)
    example(b"P6 1440 540 255 " + full, full_ok)
    padded = FULL.replace(b"P6", b"P6" + b" " * (128 - len(FULL)))
    example(padded + full, full_ok)
    example(padded.replace(b"P6", b"P6 ") + full)
    example(LEFT + left, "region=upper-left size=560x280")
    example(RIGHT + right, "region=upper-right size=564x280", cli=True)
    example(LEFT + left, args=("private-marker",), cli=True)

    for data in (b"", full, FULL + full[:-1], FULL + full + b"\n", (FULL + full) * 2,
                 LEFT + left + RIGHT + right, LEFT + right, RIGHT + left,
                 b"P6\n560 280\n255\n" + left, b"P6\n288 150\n255\n" + bytes(288 * 150 * 3),
                 b"P6\n# private-marker\n1440 540\n255\n" + full,
                 b"P6\n" + b"9" * 10000 + b" 540\n255\n" + full):
        example(data)
    for old, new in ((b"P6", b"P3"), (b"1440", b"1441"), (b"540", b"539"),
                     (b"255", b"65535"), (b"255", b"0"), (b"255\n", b"255")):
        example(FULL.replace(old, new) + full)
    for old, new in ((b"110", b"876"), (b" 0 ", b" 1 "), (b"1440", b"1280"),
                     (b"540", b"480"), (b"560", b"559"), (b"280", b"281"),
                     (b"crop", b"private-marker"), (b"255", b"254")):
        example(LEFT.replace(old, new) + left)
    example(RIGHT.replace(b"876", b"875") + right)


def unsafe(path):
    path.write_bytes(LEFT + bytes(560 * 280 * 3))
    alias = path.with_suffix(".alias")
    os.link(path, alias)
    with path.open("rb") as stream:
        check(stream)
    alias.unlink()
    reader, writer = os.pipe()
    os.close(writer)
    with os.fdopen(reader, "rb") as stream:
        check(stream)
    check(io.BytesIO())
    with path.open("rb") as stream:
        info = os.fstat(stream.fileno())
        offline = SimpleNamespace(st_mode=info.st_mode, st_nlink=1, st_flags=0x40000000)
        with patch.dict(MAIN.__globals__, os=SimpleNamespace(fstat=lambda fd: offline)):
            check(stream)
        assert stream.tell() == 0

    # Simulate incomplete reads, a late append and a same-size edit.
    for failure in ("header", "raster", "busy-header", "busy-raster", "extra", "edited", "error"):
        with path.open("rb") as stream:
            def read(count):
                assert 0 < count <= 65536
                block = stream.read(count)
                if failure == "error":
                    raise PermissionError("private-marker")
                if (failure == "busy-header" and count == len(LEFT)) or (failure == "busy-raster" and count > 128):
                    return None
                if failure == "header" and count == len(LEFT):
                    return block[:-1]
                if failure == "raster" and count > 128:
                    return block[:-1]
                if failure == "extra" and count == 1:
                    return b"x"
                if failure == "edited" and count == 1:
                    os.utime(path, ns=(info.st_atime_ns, info.st_mtime_ns - 1_000_000_000))
                return block

            check(SimpleNamespace(fileno=stream.fileno, read=read))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp) / "private-marker.ppm"
        references(file)
        unsafe(file)
        assert list(file.parent.iterdir()) == [file]
    print("Verified single-image P6 references and rejected malformed or changing input.")
