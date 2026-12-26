"""Independent, in-memory display for a stalled paired SDK client. Local synthetic pipes only."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import os
from pathlib import Path
import runpy
import select
import struct
import subprocess
import sys
import tempfile
import time

MS = 1_000_000
IMAGE = 286 * 150 * 4
PART = 65_536
BLANK = bytes(IMAGE)
TIMES = struct.Struct("=QQQ")  # same-machine fixture, no portable wire format


def now():
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC)


def stall(until):
    # Negative control. Only this test worker stops servicing its timer.
    while (remaining := until - now()) > 0:
        time.sleep(remaining / 1e9)


class Screen:
    def __init__(self):
        self.writer = None
        self.front = bytearray(BLANK)


class Display:
    """One pipe, one drawing. Only this process controls the independent copy."""
    def __init__(self, process, screen, mode):
        self.process, self.screen = process, screen
        self.fd = process.stdout.fileno()
        os.set_blocking(self.fd, False)
        self.reserve = 0 if mode == b"U" else 50
        self.right = mode == b"R"
        self.live, self.shown = True, False
        self.staged = bytearray(BLANK)
        self.cutoff = self.deadline = self.fired = 0
        self.send(mode)
        assert self.read(1) == b"O"

    def send(self, command):
        assert self.process.stdin.write(command) == 1

    def withdraw(self):
        # The retired writer must never erase another overlay.
        self.live = False
        self.staged[:] = BLANK
        if self.screen.writer is self:
            self.screen.front[:] = BLANK
            self.screen.writer = None
        return now()

    def timer(self):
        if self.cutoff and not self.fired and now() >= self.cutoff:
            self.fired = self.withdraw()

    def ready(self, until):
        # Every wait, including a partial drawing, services the absolute timer.
        while True:
            self.timer()
            next_wake = min(self.cutoff, until) if self.cutoff and not self.fired else until
            remaining = next_wake - now()
            if remaining <= 0:
                if now() >= until:
                    self.timer()
                    return False
                continue
            if select.select([self.fd], [], [], remaining / 1e9)[0]:
                self.timer()
                return True

    def read(self, size):
        until = now() + 5000 * MS
        data = bytearray()
        while len(data) < size:
            assert self.ready(until)
            try:
                chunk = os.read(self.fd, size - len(data))
            except BlockingIOError:
                continue
            if not chunk:
                self.withdraw()
                raise RuntimeError("Unexpected client EOF")
            data.extend(chunk)
        return data

    def idle(self, until):
        assert not self.ready(until) and self.process.poll() is None

    def stage(self, partial=False):
        self.send(b"F" if partial else b"P")
        route, due, early = TIMES.unpack(self.read(TIMES.size))
        assert 0 < route <= now() // MS and due == route + 1200
        assert early == due - self.reserve
        self.deadline = (route + 1200) * MS
        self.cutoff = self.deadline - self.reserve * MS
        size = PART if partial else IMAGE
        frame = self.read(size)
        self.timer()
        assert self.live and any(frame)
        self.staged[:size] = frame
        assert self.screen.front == BLANK

    def commit(self, command=b"C", pause=False):
        self.send(command)
        if command == b"D":
            tail = self.read(IMAGE - PART)
            self.timer()
            if self.live:
                self.staged[PART:] = tail
        elif command == b"B":
            # A deliberately late copy still exists at the stalled source.
            old = self.read(IMAGE)
            assert old != BLANK
            self.timer()
            if self.live:
                self.staged[:] = old
        assert self.read(1) == b"+"
        self.timer()
        if not self.live or self.shown:
            return False
        if self.screen.writer is not None:
            self.withdraw()
            return False
        candidate = bytearray(self.staged)
        tip = 4 * (286 * 90 + (95 if self.right else 84))
        other = 4 * (286 * 90 + (84 if self.right else 95))
        assert candidate[tip] == 255 and not candidate[other]
        if pause:
            stall(self.deadline + 3 * MS)
        self.timer()  # final recheck after copying
        if not self.live:
            return False
        self.screen.front = candidate
        self.screen.writer = self
        self.shown = True
        return True

    def finish(self, loss=False):
        start = now()
        self.send(b"X" if loss else b"S")
        assert self.ready(start + 5000 * MS)
        assert os.read(self.fd, 1) == (b"" if loss else b"S")
        cleared = self.withdraw()
        assert self.process.wait(timeout=5) == (17 if loss else 0)
        return (cleared - start) // 1000


@contextmanager
def peer(binary, work, env, screen, mode=b"L"):
    child = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             cwd=work, bufsize=0, env=env)
    try:
        yield Display(child, screen, mode)
    finally:
        child.stdin.close()
        child.stdout.close()
        child.wait(timeout=5)


def exercise(case, binary, work, env):
    screen = Screen()
    result = {}
    with peer(binary, work, env, screen, b"U" if case == "raw" else b"L") as d:
        if case == "init":
            d.idle(now() + 1201 * MS)
            assert not d.fired and not d.shown and screen.front == BLANK
            d.finish()
            return result
        d.stage(case in ("fragment", "loss-fragment"))
        visible = case not in ("fragment", "loss-fragment", "copy-overrun") and not case.endswith("-before")
        if visible:
            assert d.commit() and screen.writer is d and screen.front != BLANK

        if case.startswith(("loss-", "stop-")):
            result["handoff"] = d.finish(case.startswith("loss-"))
            result["timer_first"] = int(bool(d.fired))
        elif case in ("bmw", "warning", "overlay", "overlay-before"):
            # A local priority observation arrives without any client calls.
            scheduled = now() + 20 * MS
            d.idle(scheduled)
            layer = bytes([{"bmw": 31, "warning": 62}.get(case, 93)]) * IMAGE
            if case.startswith("overlay"):
                # Another writer already holds the slot at callback time.
                screen.writer = case
                screen.front[:] = layer
                if visible:
                    result["priority"] = (d.withdraw() - scheduled) // 1000
                else:
                    assert not d.commit()
            else:
                result["priority"] = (d.withdraw() - scheduled) // 1000
                assert screen.front == BLANK
                screen.writer = case
                screen.front[:] = layer
            result["timer_first"] = int(bool(d.fired))
            assert not d.live and screen.front == layer and d.staged == BLANK
            d.idle(d.deadline + 3 * MS)
            assert d.fired and screen.front == layer
            assert not d.commit(b"B") and screen.front == layer
            d.finish()
            assert screen.writer == case and screen.front == layer
            return result
        else:
            if case == "copy-overrun":
                assert not d.commit(pause=True)
            elif case == "display-stall":
                stall(d.deadline + 20 * MS)
                assert screen.front != BLANK and not d.fired
                d.timer()
                result["forced"] = (d.fired - d.deadline) // 1000
            else:
                d.idle(d.deadline + 3 * MS)  # client alive, makes no progress
            assert d.fired >= d.cutoff and not d.live and screen.front == BLANK and d.staged == BLANK
            if case in ("raw", "reserved"):
                result["lag"] = (d.fired - d.cutoff + 999) // 1000
                result["margin"] = max(0, d.deadline - d.fired) // 1000
                result["residual"] = (max(0, d.fired - d.deadline) + 999) // 1000
            if case == "recovery":
                # A fresh pair shows a different turn on this same display.
                with peer(binary, work, env, screen, b"R") as new:
                    new.stage()
                    assert new.commit()
                    replacement = bytes(screen.front)
                    assert not d.commit(b"B") and screen.front == replacement
                    d.finish()
                    assert screen.writer is new and screen.front == replacement
                    new.finish()
            else:
                assert not d.commit(b"D" if case == "fragment" else b"B")
                d.finish()
        assert d.shown == visible and not d.live and d.staged == BLANK
        assert screen.writer is None and screen.front == BLANK
        return result


def run(build):
    binary = build / "display_isolation"
    runpy.run_path(str(Path(__file__).with_name("run.py")))["check_imports"](binary)
    env = {k: os.environ[k] for k in ("PATH", "LC_ALL", "LANG", "TMPDIR") if k in os.environ}
    if os.environ.get("F15_PROFILE") == "1":
        (build / "profraw").mkdir(exist_ok=True)
        env["LLVM_PROFILE_FILE"] = str(build / "profraw" / "display_isolation-%m-%p.profraw")
    cases = ("init", "raw", "reserved", "fragment", "recovery", "bmw", "warning",
             "overlay", "overlay-before", "stop-before", "stop-after", "loss-before", "loss-after",
             "loss-fragment", "copy-overrun", "display-stall")
    with tempfile.TemporaryDirectory(dir=build, prefix="isolation-") as work:
        with ThreadPoolExecutor(max_workers=len(cases)) as tasks:
            jobs = {k: tasks.submit(exercise, k, binary, work, env) for k in cases}
            results = {k: job.result() for k, job in jobs.items()}
        assert not list(Path(work).iterdir())
    raw, early = results["raw"], results["reserved"]
    print(f"Display isolation passed. {len(cases)} cases, {len(cases)+1} SDK clients.")
    print(f"Timer us. raw={raw['lag']} reserved_lag={early['lag']} "
          f"margin={early['margin']} residual={early['residual']}")
    for kind in ("stop", "loss"):
        print(f"{kind} request to clear us. before={results[kind+'-before']['handoff']} "
              f"after={results[kind+'-after']['handoff']}")
    priority = max(r.get("priority", 0) for r in results.values())
    first = sum(r.get("timer_first", 0) for r in results.values())
    print(f"Maximum scheduled priority to clear us. priority={priority} timer_first={first}")
    forced = results["display-stall"]["forced"]
    assert forced >= 20_000
    print(f"Forced display worker stall us past deadline. forced={forced}")


if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        raise SystemExit("Expected a build directory and enabled assertions.")
    run(Path(sys.argv[1]).resolve())
