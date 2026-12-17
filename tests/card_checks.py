"""Verify the standalone converter, including every pixel of its PNGs."""
from pathlib import Path
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]


def verify_png(png, pixels, width):
    assert png[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8
    for name in (b"IHDR", b"IDAT", b"IEND"):
        size, tag = struct.unpack_from(">I4s", png, pos)
        pos += 8
        data = png[pos:pos + size]
        crc, = struct.unpack_from(">I", png, pos + size)
        pos += size + 4
        assert tag == name and zlib.crc32(tag + data) == crc
        if tag == b"IHDR":
            assert struct.unpack(">IIBBBBB", data) == (width, 150, 8, 2, 0, 0, 0)
        elif tag == b"IDAT":
            scan = zlib.decompress(data)
            assert len(scan) == (width * 3 + 1) * 150
            for y in range(150):
                start = (width * 3 + 1) * y
                assert scan[start] == 0
                row = pixels[width * y * 4:width * (y + 1) * 4]
                rgb = bytearray(width * 3)
                for k in range(3):
                    rgb[k::3] = row[2 - k::4]
                assert scan[start + 1:start + 1 + width * 3] == rgb
        else:
            assert not size
    assert pos == len(png)


def broken_pipe(command, frame, area):
    """A closed pipe must not kill the process or leak its input into a log."""
    for writable in (True, False):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / ".f15-recovery"
            if not writable:
                folder.write_bytes(b"occupied")
            reader, writer = os.pipe()
            os.close(reader)
            with os.fdopen(writer, "wb") as broken:
                result = subprocess.run(command, input=frame, stdout=broken, stderr=subprocess.PIPE,
                                        cwd=tmp, timeout=20)
            assert result.returncode == 1
            if area == "replay":
                assert b"clears=1 output=0" in result.stderr
            if writable:
                assert b"Saved .f15-recovery/last-incident.json" in result.stderr
                report = folder / "last-incident.json"
                assert list(folder.iterdir()) == [report]
                assert not folder.stat().st_mode & 0o077 and not report.stat().st_mode & 0o077
                data = json.loads(report.read_bytes())
                assert set(data) == {"schema", "build", "unix_seconds", "area", "stage", "reason", "tick_ms"}
                assert data["schema"] == 1 and data["area"] == area and data["tick_ms"] == "0"
                assert data["stage"] == "output" and data["reason"] == "failure"
            else:
                assert b"Recovery log unavailable." in result.stderr
                assert folder.read_bytes() == b"occupied"


def run(work):
    build = Path(sys.argv[1]).resolve()

    def convert(data, fmt="bgra", mode="pixels", status=0):
        proc = subprocess.run([str(build / "card"), fmt, mode], input=data, capture_output=True, cwd=work)
        assert proc.returncode == status, (fmt, mode, proc.returncode, proc.stderr)
        assert proc.stdout or status
        if status:
            assert not proc.stdout
        return proc.stdout, proc.stderr

    for name in ("approach", "near", "turn", "next", "empty"):
        frame = (ROOT / "fixtures" / (name + ".bgra")).read_bytes()
        expected = (build / "frames" / (name + ".bgra")).read_bytes()
        raw, note = convert(frame)
        assert raw == expected
        png, second = convert(frame, mode="png")
        assert note == second
        verify_png(png, expected, 286)
        verify_png(convert(frame, mode="source")[0], frame, 288)

    first = (ROOT / "fixtures" / "approach.bgra").read_bytes()
    grey = bytearray(first)
    grey[0::4] = first[1::4]
    grey[2::4] = first[1::4]
    yuv = first[1::4] + bytes([128]) * (288 * 150 // 2)
    result = convert(yuv, "i420")
    assert result == convert(grey) and any(result[0])
    # A bright scan line through the banner used to keep a partial arrow
    # and remove the street. Neither input format should show that fragment.
    for row in (30, 33, 36):
        broken = bytearray(first)
        broken[row*288*4:(row+1)*288*4] = bytes([255]) * (288*4)
        assert not any(convert(broken)[0])
        broken_yuv = broken[1::4] + bytes([128]) * (288 * 150 // 2)
        assert not any(convert(broken_yuv, "i420")[0])
    verify_png(convert(yuv, "i420", "png")[0], result[0], 286)
    convert(yuv[:-1], "i420", status=2)
    convert(yuv + b"0", "i420", status=2)
    convert(yuv, "i420", "source", status=2)
    convert(first[:-1], status=2)
    convert(first + first, status=2)
    convert(first, "rgb", status=2)
    convert(first, "bgra", "unrecognised", status=2)
    assert not any(convert(bytes(len(first)))[0])
    # A valid-looking black rectangle with too much high-entropy foreground.
    hard = bytearray(b"\x90\x90\x90\xff" * (288 * 150))
    hard[:88 * 288 * 4] = bytes(88 * 288 * 4)
    for y in range(1, 87):
        for x in range(60, 222):
            start = (y * 288 + x) * 4
            hard[start:start + 4] = bytes((x, y, 210, 255))
    convert(hard, status=4)
    assert not (Path(work) / ".f15-recovery").exists()
    broken_pipe([str(build / "card"), "bgra", "pixels"], first, "card")
    print("Converter checks passed for BGRA, I420, 11 PNGs, malformed and oversized frames.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as private:
        run(private)
