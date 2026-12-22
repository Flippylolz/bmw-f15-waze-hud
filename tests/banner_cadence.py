"""Exercise the local receiver with generated pictures and real clock intervals."""
from pathlib import Path
import runpy
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
ipc = runpy.run_path(str(ROOT / "tests" / "receiver_checks.py"))
fixture = runpy.run_path(str(ROOT / "tests" / "waze_cli.py"))
draw, now = fixture["banner"], ipc["now"]


def event(sender):
    line = b""
    while len(line) < len(b"expired\n"):
        line += sender.take(1)
        if line.endswith(b"\n"):
            return line
    raise AssertionError("Unexpected banner reply")


def run(cmd, cwd):
    # Begin without a result so no previous arrow could be held. The first
    # positive after idle needs a second original sample at the active rate.
    frames = {"": bytes(fixture["FRAME_SIZE"]), "R": draw(), "L": draw(False),
              "RD": draw(split=True), "LD": draw(False, True)}
    blank = [(333, "")] * 15 + [(1000, "")] * 2
    active = [(1000, "R")] + [(333, k) for k in (
        "R", "R", "RD", "RD", "LD", "LD", "L", "L", "", "L", "L", "R", "R")]
    elapsed = []
    counts = {"clear": 0, "bitmap": 0}
    last, due, deadline, withdrawals = "", 0, 0, 0
    with subprocess.Popen(cmd, cwd=cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, bufsize=0) as child:
        try:
            sender = ipc["Sender"](child)
            sender.expect(b"listening banner 1\n")
            for interval, label in blank + active:
                # Leave a previous turn to expire during one layout switch.
                # Its timer reply can already be in the pipe when the first
                # Dashboard observation is sent. Never count that as a clear.
                pause = last == "R" and label == "RD"
                if pause:
                    interval = 1300
                if due:
                    time.sleep(max(0, due + interval / 1000 - time.monotonic()))
                due = time.monotonic()
                route = now()
                # Generate a distinct synthetic observation and original capture.
                # Vary an ignored byte so no two input pictures are identical.
                view = memoryview(frames[label])
                change = len(elapsed)
                started = time.perf_counter_ns()
                sender.write(ipc["banner_record"](route=route, capture=now()))
                sender.write(view[:3].tobytes() + bytes((change,)))
                sender.write(view[4:])
                reply = event(sender)
                if reply == b"expired\n":
                    assert deadline and now() >= deadline, (change, deadline, now())
                    withdrawals += 1
                    last = ""
                    reply = event(sender)
                else:
                    assert not pause and (not deadline or route < deadline), (change, route, deadline)
                if label and label == last:
                    assert reply == b"bitmap\n", (change, reply)
                    sender.expect((route + 1200).to_bytes(8, "big"))
                    pixels = sender.take(286 * 150 * 4)
                    assert now() < route + 1200 and fixture["MARKER"] not in pixels
                    # Same independent 100 m reference as banner_session.cpp.
                    value = 2166136261
                    for byte in pixels:
                        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
                    assert value == (0xC03FAAAC if label[0] == "R" else 0xA90D232C)
                    counts["bitmap"] += 1
                else:
                    assert reply == b"clear\n", (change, reply)
                    counts["clear"] += 1
                elapsed.append((time.perf_counter_ns() - started) / 1e6)
                last = label
                deadline = route + 1200 if label else 0
            # Neither a heartbeat nor the absence of pictures renews the turn.
            sender.expect(b"expired\n")
            assert now() >= route + 1200
            sender.write(ipc["finish"](5))
            sender.expect(b"revoked\n")
            assert child.wait(timeout=6) == 0 and not child.stdout.read() and not child.stderr.read()
        finally:
            if child.poll() is None:
                child.kill()
    assert withdrawals >= 1 and counts == {"clear": 24, "bitmap": 7}
    return {**counts, "frames": len(elapsed), "expiries": withdrawals + 1,
            "median_ms": round(statistics.median(elapsed), 2),
            "p95_ms": round(sorted(elapsed)[-2], 2), "max_ms": round(max(elapsed), 2)}


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="f15-cadence-") as tmp:
        result = run([str(ROOT / "build" / "f15-receiver"), "--banner", "--announce"], tmp)
        assert not list(Path(tmp).iterdir())
        print("Synthetic Waze cadence passed at 333 ms, 1000 ms, then 333 ms. Expiry and revocation passed.")
        print("Local send through verification", result)
