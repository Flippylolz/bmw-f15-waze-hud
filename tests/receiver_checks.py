"""Use real pipes and clocks. All video and session data here are synthetic."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import runpy
import select
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
SESSION = int.from_bytes(b"demoROUT", "big")
SCREEN = struct.pack(">4B4H2h", 1, 1, 1, 1, 288, 150, 286, 150, 0, 0)
SAVED = b"Receiver stopped. Saved .f15-recovery/last-incident.json\n"
UNSAVED = b"Receiver stopped. Recovery log unavailable.\n"
PIPE = subprocess.PIPE


def now():
    # On a Mac, Python's monotonic_ns() can use a different clock.
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1_000_000


def record(kind, flag=0, body=b"", *, stamp=None, size=None, session=SESSION, stream=111):
    return struct.pack(">4sBBHQQI", b"F15\x01", kind, flag, stream, session,
                       now() if stamp is None else stamp, len(body) if size is None else size) + body


def environment(binary):
    env = dict(os.environ)
    if "LLVM_PROFILE_FILE" in env:
        target = Path(env["LLVM_PROFILE_FILE"]).with_name(binary + "-%m-%p.profraw")
        env["LLVM_PROFILE_FILE"] = str(target)
    return env


def incident(work, build_id, expected):
    folder = work / ".f15-recovery"
    report = folder / "last-incident.json"
    assert list(folder.iterdir()) == [report]
    assert not (folder.stat().st_mode | report.stat().st_mode) & 0o077
    raw = report.read_bytes()
    assert b"demoROUT" not in raw and str(SESSION).encode() not in raw and b"private" not in raw
    data = json.loads(raw)
    assert set(data) == {"schema", "build", "unix_seconds", "area", "stage", "reason", "tick_ms"}
    assert data["schema"] == 1 and data["area"] == "carplay" and data["build"] == build_id
    assert data["tick_ms"].isdigit() and isinstance(data["unix_seconds"], int)
    assert data["stage"] == expected, data
    assert data["reason"] in {"invalid", "failure", "unverified", "timeout"}
    report.unlink()
    folder.rmdir()


class Sender:
    def __init__(self, process):
        self.proc = process
        self.continuity = None
        os.set_blocking(process.stdin.fileno(), False)

    def write(self, data):
        deadline = time.monotonic() + 5
        view = memoryview(data)
        while view:
            fd = self.proc.stdin.fileno()
            assert select.select([], [fd], [], max(0, deadline - time.monotonic()))[1], "pipe write stalled"
            sent = os.write(fd, view)
            assert sent > 0
            view = view[sent:]

    def take(self, size):
        deadline = time.monotonic() + 5
        actual = bytearray()
        while len(actual) < size:
            fd = self.proc.stdout.fileno()
            assert select.select([fd], [], [], max(0, deadline - time.monotonic()))[0], "no receiver reply"
            part = os.read(fd, size - len(actual))
            assert part, ("unexpected EOF", size, len(actual))
            actual.extend(part)
        return bytes(actual)

    def expect(self, data):
        actual = self.take(len(data))
        assert actual == data, (actual[:20], data[:20], len(actual))

    def open(self, mode=1):
        self.write(record(1, mode))
        self.expect(b"plan normal\n" if mode in (1, 3) else b"plan full\n")

    def ready(self, mode=1):
        self.open(mode)
        observed = now()
        self.write(record(2, 1 if mode in (1, 3) else 2, SCREEN, stamp=observed))
        self.expect(b"ready\n")
        time.sleep(0.004)  # capture must follow readiness by at least one tick
        return observed

    def frame(self, body):
        time.sleep(0.004)
        self.write(record(3, 1, body))


def next_receipt(sender, mode=1):
    time.sleep(0.005)
    stamp = now()
    sender.write(record(2, mode, SCREEN, stamp=stamp))
    return stamp


def check_paired(live, frames, blank):
    """Only newly observed, equal full crops can leave the paired pipe."""
    for mode in (1, 2):
        with live(paired=True, supervised=True) as s:
            s.ready(mode)
            body, _ = frames["approach"]
            stamp = now()
            s.write(record(3, 1, body, stamp=stamp))
            s.expect(b"clear\n")
            s.write(record(3, 1, body, stamp=stamp))
            assert not select.select([s.proc.stdout], [], [], 0.01)[0]
            s.frame(body)  # newer image, no new independent route / screen
            s.expect(b"clear\n")
            for name in ("approach", "near", "turn", "next"):
                image, pixels = frames[name]
                next_receipt(s, mode)
                s.frame(image)
                s.expect(b"clear\n")
                observation = next_receipt(s, mode)
                s.frame(image)
                s.expect(b"bitmap\n" + struct.pack(">Q", observation + 1200) + pixels)
            if mode == 1:
                # Status alone cannot renew a displayed pair. Keep the route
                # evidence current while the picture source falls silent.
                time.sleep(0.50)
                next_receipt(s, mode)
                s.expect(b"clear\n")
                assert now() >= observation + 1200
                next_receipt(s, mode)
                s.frame(image)
                s.expect(b"clear\n")
            else:
                next_receipt(s, mode)
                s.frame(blank)
                s.expect(b"clear\n")
                next_receipt(s, mode)
                s.frame(image)
                s.expect(b"clear\n")
            s.write(record(6))
            s.expect(b"yield\n")
    # A handback before a confirmed pair cannot certify a healthy launch.
    with live(paired=True, supervised=True, expected=3) as s:
        s.ready()
        s.frame(frames["turn"][0])
        s.expect(b"clear\n")
        s.write(record(4))
        s.expect(b"end\n")
    print("Paired secondary passed. Eight byte-exact I420 confirmations, changed distances, stale receipts, expiry and handback.")


def banner_record(kind=1, *, flags=7, session=SESSION, route=None, capture=None,
                  geometry=(1440, 540, 5760), magic=b"F15B", version=1, reserved=0):
    stamp = now()
    return struct.pack(">4s4B3QHHI", magic, version, kind, flags, reserved, session,
                       stamp if route is None else route, stamp if capture is None else capture, *geometry)


def finish(kind=2, **options):
    return banner_record(kind, flags=0, route=0, capture=0, geometry=(0, 0, 0), **options)


def check_banners(live):
    """Require each full picture, each observation and the original deadline."""
    data = runpy.run_path(str(ROOT / "tests" / "waze_cli.py"))
    draw = data["banner"]
    right, dashboard, left = draw(), draw(split=True), draw(False, True)
    blank = bytes(len(right))
    count = 286 * 150 * 4

    def picture(sender, image, expect=None, *, age=0, imperial=False):
        time.sleep(0.003)
        capture = now()
        route = capture - age
        prefix = banner_record(route=route, capture=capture)
        sender.write(prefix[:13])
        sender.write(prefix[13:])
        sender.write(image)
        if expect is None:
            sender.expect(b"clear\n")
        else:
            sender.expect(b"bitmap\n" + struct.pack(">Q", route+1200))
            pixels = sender.take(count)
            assert now() < route+1200 and data["MARKER"] not in pixels
            assert tuple(pixels[4*(100*286+x)] for x in (51, 128)) == expect
            if not imperial:
                assert all(pixels[4*(50*286+x)] == 255 for x in (167, 197, 243))
            else:
                assert any(pixels[4*(50*286+145):4*(50*286+285)])
        return capture

    # Keep one unit setting across the session. A hidden suffix must
    # immediately withdraw a live mile reading and break the next pair.
    for family in ("metric", "imperial"):
        miles = draw(miles=True, split=True)
        imperial = family == "imperial"
        good, bad = (miles, dashboard) if imperial else (dashboard, miles)
        with live(banner=True, family=family, supervised=True) as s:
            for _ in range(2):
                picture(s, good)
                picture(s, good, (255, 0), imperial=imperial)
                picture(s, bad)
                picture(s, bad)
            s.write(finish())
            s.expect(b"end\n")
        with live(banner=True, family=family, reject="input") as s:
            last = picture(s, good)
            time.sleep(0.003)
            s.write(banner_record(capture=now(), route=last))
    # Independent route time controls the deadline, even when pictures
    # arrive much later. A switch, blank or expiry needs a fresh pair.
    with live(banner=True, supervised=True) as s:
        picture(s, right, age=120)
        picture(s, right, (255, 0), age=120)
        picture(s, dashboard)
        picture(s, dashboard, (255, 0))
        picture(s, left)
        picture(s, left, (0, 255))
        picture(s, blank)
        picture(s, left)
        last = picture(s, left, (0, 255))
        # A partial next header cannot freeze the previous turn.
        s.write(b"F15")
        s.expect(b"expired\n")
        assert now() >= last+1200
        s.write(banner_record()[3:])
        s.write(left)
        s.expect(b"clear\n")
        picture(s, left, (0, 255))
        s.write(finish(3))
        s.expect(b"factory\n")
    for kind, token in enumerate((b"end\n", b"factory\n", b"yield\n", b"revoked\n"), start=2):
        with live(banner=True, supervised=True, expected=3) as s:
            s.write(finish(kind))
            s.expect(token)
        with live(banner=True) as s:
            picture(s, right)
            picture(s, right, (255, 0))
            s.write(finish(kind))
            s.expect(token)

    for bad in (dict(session=0), dict(kind=0), dict(kind=6), dict(magic=b"F15W"),
                dict(version=2), dict(reserved=1), dict(capture=0), dict(route=0),
                dict(capture=2**64-1), dict(geometry=(288, 150, 1152)),
                dict(geometry=(1440, 540, 5764)), *(dict(flags=f) for f in (0, 3, 5, 6, 15, 255))):
        with live(banner=True, reject="input") as s:
            s.write(banner_record(**bad))
    with live(banner=True, reject="input") as s:
        s.write(banner_record(route=now()-1200))
    with live(banner=True, reject="input") as s:
        s.write(banner_record(kind=3))  # never accept a payload on a terminal
    for duplicate in (True, False):
        with live(banner=True, reject="input") as s:
            picture(s, left)
            last = picture(s, left, (0, 255))
            time.sleep(0.003)
            # Reject replayed captures and a regressing route immediately.
            # There is no payload. Waiting for one would emit expired first.
            s.write(banner_record(capture=last if duplicate else now(),
                                  route=last if duplicate else last-1))
    for mismatched in (finish(session=SESSION+1), banner_record(session=SESSION+1)):
        with live(banner=True, reject="input") as s:
            picture(s, right)
            s.write(mismatched)
    with live(banner=True, reject="input") as s:
        picture(s, right)
        picture(s, right, (255, 0))
        s.write(banner_record() + data["MARKER"])
        s.proc.stdin.close()
    with live(banner=True, reject="input") as s:
        s.write(banner_record(route=now()-800) + b"partial")
    with live(banner=True, reject="source") as s:
        picture(s, left)
        s.expect(b"expired\n")  # no second sample, then retire the idle source
    print("Visible banners passed. Both layouts, honest clocks, rejection, expiry and four handbacks.")


def run(build, work, receiver=None):
    executable = str(receiver or build / "f15-receiver")
    command = [executable, "--stream"]
    settings = dict(cwd=work, env=environment("f15-receiver"))
    version = subprocess.check_output([executable, "--version"], timeout=10, **settings)
    info = re.fullmatch(rb"f15-receiver 1 ([0-9a-f]{16}) macOS bench\n", version)
    assert info, version
    build_id = info[1].decode()
    for args in ([], ["--unknown"], ["--banner"], ["--banner", "--supervised"], ["--paired"],
                 ["--banner-metric"], ["--banner-imperial"], ["--banner-other", "--announce"],
                 ["--stream", "--pixels"], ["--version", "--announce"],
                 ["--stream", "--announce", "other"], ["--stream", "other", "--supervised"]):
        result = subprocess.run([executable, *args], input=b"", capture_output=True, timeout=10, **settings)
        assert result.returncode > 0 and not result.stdout
    for read, write in ((PIPE, subprocess.DEVNULL), (subprocess.DEVNULL, PIPE)):
        result = subprocess.run(command, stdin=read, stdout=write, stderr=PIPE, timeout=10, **settings)
        assert result.returncode > 0 and result.stderr == SAVED
        incident(work, build_id, "setup")
    # A missing consumer and a stalled consumer must both fail promptly.
    # Fill the output pipe before launch to avoid assuming its capacity.
    for closed in (False, True):
        reader, writer = os.pipe()
        try:
            if closed:
                os.close(reader)
            else:
                os.set_blocking(writer, False)
                try:
                    while os.write(writer, bytes(4096)):
                        pass
                except BlockingIOError:
                    pass
            result = subprocess.run(command, input=record(1, 1), stdout=writer, stderr=PIPE,
                                    timeout=5, **settings)
            assert result.returncode > 0 and result.stderr == SAVED
            incident(work, build_id, "output")
        finally:
            os.close(writer)
            if not closed:
                os.close(reader)

    @contextmanager
    def live(*, pixels=False, reject=None, blocked=False, announce=True, supervised=False, expected=0,
             banner=False, paired=False, family=None):
        args = [executable, "--pixels"] if pixels else command
        if banner:
            args = [executable, "--banner-" + family if family else "--banner"]
        if paired:
            args = [executable, "--paired"]
        if announce:
            args = [*args, "--announce"]
        if supervised:
            args = [*args, "--supervised"]
        with subprocess.Popen(args, stdin=PIPE, stdout=PIPE, stderr=PIPE, bufsize=0, **settings) as proc:
            sender = None
            try:
                sender = Sender(proc)
                if announce:
                    sender.expect(b"listening paired 1\n" if paired else
                                  f"listening {family or 'banner'} 1\n".encode() if banner else b"listening 1\n")
                yield sender
                # Keep the writer open unless a test explicitly signals EOF.
                status = proc.wait(timeout=6)
                assert (status > 0 if reject else status == expected), status
                assert not proc.stdout.read(), "unexpected extra output"
                notes = proc.stderr.read()
                assert notes == ((UNSAVED if blocked else SAVED) if reject else b""), notes
            except (AssertionError, OSError, subprocess.TimeoutExpired) as exc:
                # Never dump raw bytes from the stream into a failure log.
                report = work / ".f15-recovery/last-incident.json"
                stage = "unavailable"
                details = ""
                if report.is_file():
                    info = json.loads(report.read_bytes())
                    recorded = info.get("stage")
                    if recorded in ("setup", "input", "source", "output", "clock", "decode", "render"):
                        stage = recorded
                    # Report only synthetic indices and relative times. A queued
                    # receipt can still be unread when the previous one expires.
                    if sender and sender.continuity and str(info.get("tick_ms", "")).isdigit():
                        index, prior, latest = sender.continuity
                        tick = int(info["tick_ms"])
                        details = (f", frame {index}, ages at incident in ms "
                                   f"previous={tick-prior}, latest={tick-latest}")
                raise AssertionError(f"Child exit {proc.poll()}, incident stage {stage}{details}") from exc
            finally:
                if proc.poll() is None:
                    proc.kill()
        if reject and not blocked:
            incident(work, build_id, reject)

    check_banners(live)
    # Original callers still get the plan as the first reply. A startup
    # announcement does not make an already stale route observation fresh.
    with live(announce=False) as s:
        s.open()
        s.write(record(4))
        s.expect(b"end\n")
    with live(supervised=True, expected=3) as s:
        s.open()
        s.write(record(4))
        s.expect(b"end\n")
    with live(reject="input") as s:
        s.write(record(1, 1, stamp=now()-1200))
    # Preserve different chroma samples so a plane swap cannot pass.
    source = (ROOT / "fixtures" / "turn.bgra").read_bytes()
    turn = source[1::4] + bytes([131]) * 10800 + bytes([122]) * 10800
    blank = bytes([160]) * 43200 + bytes([128]) * 21600
    pixels = subprocess.check_output([str(build / "card"), "i420", "pixels"], cwd=work, input=turn,
                                     env=environment("card"), stderr=PIPE, timeout=10)
    assert len(pixels) == 171600 and any(pixels)
    with live(pixels=True, supervised=True) as s:
        observed = s.ready()
        captured = now()
        data = record(3, 1, turn, stamp=captured)
        for start, end in ((0, 3), (3, 27), (27, 38), (38, len(data))):
            s.write(data[start:end])
            if end < len(data):
                assert not select.select([s.proc.stdout], [], [], 0.015)[0]
        s.expect(b"bitmap\n" + struct.pack(">Q", observed + 1200) + pixels)
        s.write(record(3, 1, blank, stamp=captured))  # duplicate can't erase or replace
        s.frame(turn)
        s.expect(b"bitmap\n" + struct.pack(">Q", observed + 1200) + pixels)
        s.frame(blank)
        s.expect(b"clear\n")
        s.write(record(4))
        s.expect(b"end\n")
    with live() as s:
        s.ready(2)
        s.frame(turn)
        s.expect(b"bitmap\n")
        s.write(record(5))
        s.expect(b"factory\n")

    # Keep one route active past two expiry windows. The first three
    # pictures cross the reported 0.2 mi distance. Repeated content comes
    # from fresh captures and must remain visible. Refreshing screen
    # observations alone is covered separately by the stalled-picture test.
    frames = {}
    for name in ("approach", "near", "turn", "next"):
        source = (ROOT / "fixtures" / (name + ".bgra")).read_bytes()
        body = source[1::4] + bytes([128]) * 21600
        expected = subprocess.check_output([str(build / "card"), "i420", "pixels"], cwd=work, input=body,
                                           env=environment("card"), stderr=PIPE, timeout=10)
        assert len(expected) == 171600 and any(expected)
        frames[name] = body, expected
    assert len({v for _, v in frames.values()}) == len(frames)
    check_paired(live, frames, blank)
    with live(pixels=True) as s:
        start = observed = s.ready()
        for i, name in enumerate(("approach",) * 3 + ("near",) * 5 + ("turn",) * 4 + ("next",) * 2):
            # Schedule real captures against one clock. Avoid charging two
            # pipe round trips and two full sleeps to a single observation.
            # The fragmented case above requires two displays per receipt.
            prior = observed
            if i:
                time.sleep(max(0, start + 190*i - now()) / 1000)
                observed = next_receipt(s)
            s.continuity = (i, prior, observed)
            body, expected = frames[name]
            s.frame(body)
            s.expect(b"bitmap\n" + struct.pack(">Q", observed + 1200) + expected)
        assert now() - start > 2400
        s.continuity = None
        s.frame(blank)
        s.expect(b"clear\n")
        s.write(record(5))
        s.expect(b"factory\n")
    print("Presentation continuity passed. Four distance cards across two expiry windows, then clear and takeover.")

    # A competing guidance display takes precedence over the shared map.
    # Exercise it before first content, after a bitmap, and after reopening.
    for step in (0, 1, 2):
        with live() as s:
            s.ready()
            if step:
                s.frame(turn)
                s.expect(b"bitmap\n")
            if step == 2:
                s.frame(blank)
                s.expect(b"clear\n")
                s.frame(turn)
                s.expect(b"bitmap\n")
            s.write(record(6))
            s.expect(b"yield\n")

    # The encoder helper produces length-prefixed Annex B. Preserve that
    # length verbatim as the last four bytes of each receiver frame header.
    video = subprocess.check_output([str(build / "mac_decoder"), "--emit"], cwd=work,
                                    env=environment("mac_decoder"), timeout=20)
    # One independent intra-coded test picture at two advancing, synthetic
    # capture times. Repeating bytes tests the decoder, never source freshness.
    with live(paired=True) as s:
        s.ready(3)
        size, = struct.unpack_from(">I", video)
        first = video[4:4+size]
        s.frame(first)
        s.expect(b"clear\n")
        observed = next_receipt(s)
        s.frame(first)
        s.expect(b"bitmap\n" + struct.pack(">Q", observed + 1200))
        assert any(s.take(171600))
        s.write(record(5))
        s.expect(b"factory\n")
    with live() as s:
        s.ready(3)
        for event in (b"bitmap\n", b"clear\n"):
            size, = struct.unpack_from(">I", video)
            assert 0 < size <= len(video) - 4
            time.sleep(0.004)
            s.write(record(3, 1)[:-4] + video[:size+4])
            video = video[size+4:]
            s.expect(event)
        assert not video
        s.frame(b"")
        s.expect(b"end\n")
    assert not list(work.iterdir())

    # A partial frame holds the pipe open. A valid observation keeps the
    # session active but cannot refresh the capture or hold its pixels.
    with live(reject="source") as s:
        s.ready()
        start = now()
        s.write(record(3, 1, turn, stamp=start))
        s.expect(b"bitmap\n")
        time.sleep(0.6)
        s.write(record(2, 1, SCREEN) + record(3, 1, b"private", size=len(turn)))
        s.expect(b"clear\n")
        assert now() - start >= 1200
        # Without another heartbeat the process must now terminate itself.

    for broken in (b"private", record(1, 1)[:-1]):
        with live(reject="input") as s:
            s.write(broken)
            s.proc.stdin.close()
    for args in (dict(session=0), dict(stream=0), dict(stamp=0), dict(stamp=2**64 - 1), dict(size=1)):
        with live(reject="input") as s:
            s.write(record(1, 1, **args))
    for kind, flag in ((0, 0), (1, 0), (1, 5), (2, 1), (3, 1), (4, 0), (5, 0)):
        with live(reject="input") as s:
            s.write(record(kind, flag))
    with live(reject="input") as s:
        s.write(b"private" * 4)
    with live(reject="input") as s:
        s.open()
        s.write(record(3, 1, size=len(turn)))  # not yet confirmed
    with live(reject="input") as s:
        s.open()
        s.write(record(2, 1, SCREEN)[:-1])
        s.proc.stdin.close()
    for mode, observation in ((2, SCREEN), (1, SCREEN[:-1]+b"\x01")):
        with live(reject="source") as s:
            s.ready()
            s.write(record(2, mode, observation))
    for kind, flag, size in ((1, 1, 0), (2, 1, 0), (2, 3, 16), (3, 1, len(turn)-1),
                             (3, 2, len(turn)), (3, 1, 1 << 30), (4, 1, 0), (5, 0, 1), (9, 0, 0)):
        with live(reject="input") as s:
            s.ready()
            s.write(record(kind, flag, size=size))
    with live(reject="input") as s:
        s.ready()
        s.write(record(3, 1, b"private", size=len(turn)))
        s.proc.stdin.close()
    with live(reject="input") as s:
        s.ready()
        s.write(record(2, 1, SCREEN, session=SESSION+1))
    with live(reject="input") as s:
        s.ready(4)
        s.write(record(3, 1, size=(1 << 20)+1))
    with live(reject="decode") as s:
        s.ready(4)
        s.frame(b"\x00\x00\x00\x01\x65\xaa")  # IDR without SPS or PPS
    occupied = work / ".f15-recovery"
    occupied.write_bytes(b"private")
    with live(reject="input", blocked=True) as s:
        s.write(b"private" * 4)
    assert occupied.read_bytes() == b"private"
    print("Receiver pipes passed. Verified I420 pixels, H.264, fragmentation, expiry, takeover and private incidents.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as private:
        run(Path(sys.argv[1]).resolve(), Path(private))
