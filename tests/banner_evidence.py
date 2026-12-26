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


def run(stream, args, cli):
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
    assert not err.getvalue()
    return code, out.getvalue()


def check(stream, expected=None, *, args=(), cli=False):
    prefix = f"SINGLE_IMAGE_ONLY {expected}" if expected else "INVALID"
    assert run(stream, args, cli) == (0 if expected else 2, f"{prefix} {LIMITS}")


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


def pair(stream, code=0, *, reason="", flags="declared", first="fresh", second="fresh",
         route="advanced", capture="advanced", window="open", pixels="identical", cli=False):
    if code == 2:
        detail = f"reason={reason} " if reason else ""
        expected = f"INVALID {detail}{LIMITS}"
    else:
        status = "PAIR_TIMING_ONLY" if code == 0 else "PAIR_BLOCKED"
        expected = (f"{status} flags={flags} first={first} second={second} "
                    f"route={route} capture={capture} window={window} "
                    f"pixels={pixels if code == 0 else 'skipped'} "
                    "evidence=unverified handover=unverified guidance=withheld\n")
    result = run(stream, ("--pair",), cli)
    assert result == (code, expected), (result, expected)


def pairs(path):
    # Use the independent binary CLI fixtures. Only the unused channel differs.
    fixtures = runpy.run_path(str(Path(__file__).with_name("waze_cli.py")))
    header, size = fixtures["header"], fixtures["FRAME_SIZE"]
    first = b"\x03\x02\x01\x00" * (size // 4)
    second = b"\x03\x02\x01\xff" * (size // 4)
    sample = header() + first + second
    for data in (b"", header(), sample[:-1], sample + b"\x00"):
        path.write_bytes(data)
        with path.open("rb") as stream:
            pair(stream, 2, reason="pair-size")
    path.write_bytes(sample)
    with path.open("rb") as stream:
        pair(stream, cli=True)
        stream.seek(1)
        pair(stream, 2)
    assert path.read_bytes() == sample
    # Differences in any B, G or R count, including the final short block.
    for offset in (0, 65536 + 1, size - 2):
        with path.open("r+b") as output:
            output.seek(48 + size + offset)
            output.write(b"\x04")
        with path.open("rb") as stream:
            pair(stream, pixels="different")
            assert stream.tell() == len(sample)
        with path.open("r+b") as output:
            output.seek(48 + size + offset)
            output.write(second[offset:offset+1])

    def example(prefix, code, **expected):
        with path.open("r+b") as output:
            output.write(prefix)
        before = path.stat()
        with path.open("rb") as stream:
            pair(stream, code, **expected)
        assert path.stat().st_mtime_ns == before.st_mtime_ns

    for prefix in (header(magic=b"F15B"), header(version=2), header(reserved=1),
                   header(session=0), header(flags=8), header(flags=255)):
        example(prefix, 2, reason="pair-header")
    for bits, names in enumerate(("waze+visibility+permission", "visibility+permission",
                                  "waze+permission", "permission", "waze+visibility",
                                  "visibility", "waze")):
        example(header(flags=bits), 1, flags="missing-" + names)

    limit = (1 << 64) - 1
    example(header(times=(1, 1, 1, 1200)), 1, route="repeated", window="blocked")
    for route in (100, 125, 150):
        example(header(times=(100, 150, route, 200)), 1, window="blocked",
                route="repeated" if route == 100 else "advanced", cli=True)
    example(header(times=(100, 150, 151, 200)), 0, cli=True)
    example(header(times=(9, 1100, 1101, 1208)), 0)
    example(header(times=(2**32-1, 2**32, 2**32+1, 2**32+2)), 0)
    example(header(times=(limit-1201, limit-1201, limit-1200, limit-2)), 0)
    # Individual clocks can be fresh, yet outside the common window.
    example(header(times=(9, 1100, 1101, 1209)), 1, window="expired", cli=True)
    example(header(times=(1, 1, 1501, 1501)), 1, window="expired")
    for times, changes in (
        ((0, 1, 2, 2), dict(first="missing")),
        ((1, 0, 2, 2), dict(first="missing")),
        ((1, 1, 0, 2), dict(second="missing", route="regressed")),
        ((1, 1, 2, 0), dict(second="missing", capture="regressed")),
        ((2, 1, 3, 3), dict(first="future-route")),
        ((1, 1, 3, 2), dict(second="future-route")),
        ((2, 2, 1, 3), dict(route="regressed")),
        ((1, 2, 2, 2), dict(capture="repeated")),
        ((1, 3, 2, 2), dict(capture="regressed")),
        ((1, 1201, 1202, 1202), dict(first="expired")),
        ((1, 1, 2, 1202), dict(second="expired")),
        ((1, 1, limit-1199, limit), dict(second="overflow")),
    ):
        example(header(times=times), 1, window="blocked", **changes)

    # A missing declaration skips image comparison. Truncation, a late append
    # or a same-size modification invalidates the whole summary.
    for failure in ("permission", "seek", "short", "late-short", "extra", "modified"):
        with path.open("r+b") as output:
            output.write(header(flags=3 if failure == "permission" else 7))
        with path.open("rb") as stream:
            def read(count):
                assert 0 < count <= 65536
                block = stream.read(count)
                if failure == "permission":
                    assert count in (48, 1)
                if failure == "short" and count == 65536:
                    return block[:-1]
                if failure == "late-short" and stream.tell() == len(sample) and count > 1:
                    return None
                if failure == "extra" and count == 1:
                    return b"x"
                if failure == "modified" and count == 1:
                    info = path.stat()
                    os.utime(path, ns=(info.st_atime_ns, info.st_mtime_ns - 1_000_000_000))
                return block

            def seek(offset):
                if failure == "seek":
                    raise OSError("private-marker")
                return stream.seek(offset)

            wrapped = SimpleNamespace(fileno=stream.fileno, read=read, tell=stream.tell, seek=seek)
            if failure == "permission":
                pair(wrapped, 1, flags="missing-permission")
            else:
                pair(wrapped, 2)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp) / "private-marker.ppm"
        references(file)
        unsafe(file)
        pairs(file)
        assert list(file.parent.iterdir()) == [file]
    print("Verified single P6 images, F15W timing and BGR comparisons. Rejected malformed or changing input.")
