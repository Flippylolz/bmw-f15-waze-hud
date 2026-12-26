"""Binary contract for the desktop Waze pair tool. All images are generated."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zlib

HEADER = struct.Struct(">4sBBHQQQQQ")
FRAME_SIZE = 1440 * 540 * 4
SESSION = int.from_bytes(b"TESTPAIR", "big")
MARKER = b"private-example-street"
START = (1 << 40) + 32


def header(magic=b"F15W", version=1, flags=7, reserved=0, session=SESSION,
           times=(START, START + 10, START + 50, START + 100)):
    return HEADER.pack(magic, version, flags, reserved, session, *times)


def banner(right=True, split=False, *, top=19, underlay=None, cover=None, miles=False):
    """Draw a high-contrast turn and 100 m or mi label without SDK code or fonts."""
    buf = bytearray(underlay if underlay is not None else b"\x80" * FRAME_SIZE)
    buf[:len(MARKER)] = MARKER
    x, y, width, height = (880, top, 542, 144) if split else (122, 12, 487, 167)
    light, dark = b"\xff" * 4, b"\x00\x00\x00\xff"
    ink, bg = (dark, light) if split else (light, dark)

    def put(i, j, color=ink):
        start = ((y + j) * 1440 + x + i) * 4
        buf[start:start + len(color)] = color

    for j in range(height):
        put(0, j, bg * width)
    for j in range(68):
        for i in range(64):
            if (10 <= i < 18 and 22 <= j < 64 or 10 <= i < 48 and 22 <= j < 30
                    or 42 <= i <= 60 and i - 34 <= j <= 86 - i):
                put(28 + (i if right else 63 - i), 25 + j)
    for j in range(47):
        for i in range(22):
            if i >= 12 or 6 <= j + i // 2 < 16:
                put(118 + i, 35 + j)
    for j in range(-24, 25):
        for i in range(-19, 20):
            if (i / 19)**2 + (j / 24)**2 <= 1 and (i / 10)**2 + (j / 15)**2 >= 1:
                for center in (165, 209):
                    put(center + i, 58 + j)
    for j in range(36):
        for i in range(51):
            radius = (i - (15 if i < 25 else 35))**2 + (j - 14)**2
            if i < 10 or j >= 14 and i % 20 < 10 or j <= 14 and 25 <= radius <= 196:
                put(249 + i, 46 + j)
    if miles:
        for j in (*range(34, 44), *range(47, 82)):
            for i in range(308, 318) if j < 44 else range(309, 317):
                put(i, j)
    if cover:
        left, start, w, h = cover
        for j in range(start, start + h):
            put(left, j, bg * w)
    return bytes(buf)


def check_dashboard(run, full, expected):
    covers = ((10, 64, 102, 30),  # Clipped stem
              (10, 20, 102, 77),  # Hidden arrow
              (115, 22, 195, 70),  # Hidden distance
              (114, 25, 30, 65),  # Missing leading digit
              (200, 34, 12, 50))  # Last zero split into two fragments

    def position(top):
        for right in (False, True):
            clean = banner(right, True, top=top)
            assert run("--pair", data=header() + clean * 2) == expected[right], (top, right)
            opposite = banner(not right, True, top=top)
            run("--pair", "--supervised", data=header() + clean + opposite, status=3)
            # A second card vetoes even the very same turn and distance.
            for base in full:
                both = banner(right, True, top=top, underlay=base)
                run("--pair", "--supervised", data=header() + both * 2, status=3)
            for cover in covers:
                partial = banner(right, True, top=top, cover=cover)
                run("--pair", "--supervised", data=header() + partial * 2, status=3)

    # Each invocation uses a fresh process, its own pipes and synthetic times.
    # Only the later broken-pipe checks create reports in the test directory.
    with ThreadPoolExecutor(max_workers=2) as pool:
        list(pool.map(position, (5, 19, 37, 55)))


def check_png(data, right):
    assert data.startswith(b"\x89PNG\r\n\x1a\n")
    pos = 8
    for name in (b"IHDR", b"IDAT", b"IEND"):
        size, tag = struct.unpack_from(">I4s", data, pos)
        pos += 8
        chunk = data[pos:pos + size]
        crc, = struct.unpack_from(">I", data, pos + size)
        pos += size + 4
        assert tag == name and zlib.crc32(tag + chunk) == crc
        if tag == b"IHDR":
            assert struct.unpack(">IIBBBBB", chunk) == (286, 150, 8, 2, 0, 0, 0)
        elif tag == b"IDAT":
            raw = zlib.decompress(chunk)
        else:
            assert not size
    assert pos == len(data)
    stride = 286 * 3 + 1
    assert len(raw) == stride * 150 and not any(raw[::stride])
    rows = [raw[i + 1:i + stride:3] for i in range(0, len(raw), stride)]
    # Distinguish the turn by its vertical stem. Check each numeral and unit.
    assert (rows[100][51], rows[100][128]) == ((255, 0) if right else (0, 255))
    assert all(rows[50][x] == 255 for x in (167, 197, 243))
    assert any(rows[105][190:240])
    return raw


def broken_pipe(command, work, env, build_id, pair, *extra):
    reader, writer = os.pipe()
    os.close(reader)
    with os.fdopen(writer, "wb") as stream:
        result = subprocess.run([command, "--pair", *extra], input=pair, cwd=work, env=env, stdout=stream,
                                stderr=subprocess.PIPE, timeout=20)
    assert result.returncode == 1
    assert result.stderr == b"Card replay failed. Saved .f15-recovery/last-incident.json\n"
    folder = work / ".f15-recovery"
    report = folder / "last-incident.json"
    assert list(folder.iterdir()) == [report]
    assert not (folder.stat().st_mode | report.stat().st_mode) & 0o077
    record = json.loads(report.read_bytes())
    assert isinstance(record.pop("unix_seconds"), int)
    assert record == {"schema": 1, "build": build_id, "area": "card", "stage": "output",
                      "reason": "failure", "tick_ms": "0"}


def send_pair(fd, data, reject):
    try:
        with os.fdopen(fd, "wb") as pipe:
            pipe.write(data)
    except BrokenPipeError:
        # A bad header can be rejected without reading its two pictures.
        if not reject:
            raise


def exchange(cmd, data, reject, settings):
    if not data:
        return subprocess.run(cmd, input=data, **settings)
    # communicate(input=...) can write just 512 bytes per poll on macOS.
    # Keep a real pipe and drain replies while streaming each 6 MB pair.
    with ThreadPoolExecutor(max_workers=1) as pool:
        reader, writer = os.pipe()
        with os.fdopen(reader, "rb") as source:
            sent = pool.submit(send_pair, writer, data, reject)
            result = subprocess.run(cmd, stdin=source, **settings)
        # Close our read end before joining, even when the child stops early.
        sent.result()
        return result


def test(work):
    command = Path(sys.argv[1]).resolve() / "f15-card"
    env = dict(os.environ)
    if "LLVM_PROFILE_FILE" in env:
        profile = Path(env["LLVM_PROFILE_FILE"]).resolve().with_name("f15-card-%m-%p.profraw")
        env["LLVM_PROFILE_FILE"] = str(profile)

    def run(*options, data=b"", status=0):
        proc = exchange([command, *options], data, status == 2,
                        dict(capture_output=True, timeout=20, cwd=work, env=env))
        assert proc.returncode == status, (options, proc.returncode, proc.stderr)
        assert MARKER not in proc.stdout + proc.stderr
        if status == 3:
            assert not proc.stdout and not proc.stderr
        elif status:
            assert not proc.stdout and proc.stderr.startswith(b"Expected --version")
        else:
            assert not proc.stderr
        return proc.stdout

    run(status=2)
    run(MARKER.decode(), status=2)
    run("--pair", "extra", status=2)
    run("--supervised", status=2)
    run("--supervised", "--pair", status=2)
    run("--pair", "--supervised", "--supervised", status=2)
    for mode in ("--version", "--self-test", "--demo"):
        run(mode, "--supervised", status=2)
    version = re.fullmatch(rb"f15-card 1 ([0-9a-f]{16}) macOS bench\n", run("--version"))
    assert version
    assert run("--self-test") == b"F15 card passed.\n"
    demo = run("--demo")
    sample = Path(__file__).resolve().parents[1] / "docs" / "assets" / "f15-waze-turn.png"
    assert check_png(demo, True) == check_png(sample.read_bytes(), True)

    right, left, split = banner(), banner(False), banner(split=True)
    blank = bytes(FRAME_SIZE)
    assert HEADER.size == 48 and len(right) == FRAME_SIZE
    pair = header() + right * 2
    assert run("--pair", data=pair) == demo
    # Identical when the i is lost. Admission depends on independent units.
    for dashboard in (False, True):
        meters = header() + banner(split=dashboard) * 2
        miles = header() + banner(split=dashboard, miles=True) * 2
        assert run("--pair-metric", data=meters) == demo
        imperial = run("--pair-imperial", "--supervised", data=miles)
        assert imperial.startswith(b"\x89PNG") and imperial != demo
        assert not run("--pair-imperial", data=meters)
        run("--pair-metric", "--supervised", data=miles, status=3)
    # Keep the protected replay boundary aligned with banner_evidence.py.
    for route in (100, 125, 150):
        run("--pair-metric", data=header(times=(100, 150, route, 200)) + right * 2, status=2)
    assert run("--pair-metric", data=header(times=(100, 150, 151, 200)) + right * 2) == demo
    run("--pair-imperial", data=header(session=0) + right * 2, status=2)
    assert run("--pair", "--supervised", data=pair) == demo
    run("--pair", "--supervised", data=pair[:-1], status=2)
    run("--pair", "--supervised", data=header(times=(1, 1, 2, 1)) + right * 2, status=2)
    left_png = run("--pair", data=header() + left * 2)
    check_png(left_png, False)
    check_dashboard(run, (left, right), {False: left_png, True: demo})
    for first, second in ((right, left), (right, split), (blank, right), (left, blank), (blank, blank)):
        assert not run("--pair", data=header() + first + second)
        run("--pair", "--supervised", data=header() + first + second, status=3)
    # A previous sample at its exclusive expiry cannot confirm the new image.
    expired = header(times=(1, 1, 1201, 1201)) + right * 2
    assert not run("--pair", data=expired)
    run("--pair", "--supervised", data=expired, status=3)
    assert run("--pair", data=header(times=(1, 1, 1, 1200)) + right * 2) == demo
    # Distinct captures despite a wrapping low 32-bit word.
    assert run("--pair", data=header(times=(2**32-1, 2**32, 2**32+1, 2**32+2)) + right * 2) == demo

    for bad in (b"", pair[:47], pair[:48 + FRAME_SIZE], pair[:-1], pair + b"x", pair * 2):
        run("--pair", data=bad, status=2)
    for bad in (header(magic=b"F15V"), header(version=2), header(reserved=1), header(session=0),
                *(header(flags=f) for f in (0, 3, 5, 6, 15, 255))):
        run("--pair", data=bad + right * 2, status=2)
    for times in ((0, 1, 2, 2), (1, 0, 2, 2), (2, 1, 2, 3), (1, 1, 3, 2),
                  (2, 3, 1, 4), (1, 2, 2, 2), (1, 3, 2, 2),
                  (1, 1201, 1202, 1202), (1, 2, 2, 1202), (1, 1, 2**64-1, 2**64-1)):
        run("--pair", data=header(times=times) + right * 2, status=2)
    assert not (work / ".f15-recovery").exists()
    broken_pipe(command, work, env, version.group(1).decode(), pair)
    broken_pipe(command, work, env, version.group(1).decode(), pair, "--supervised")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp))
    print("Waze pair framing, evidence, timestamps, PNG pixels and private failure reporting passed.")
