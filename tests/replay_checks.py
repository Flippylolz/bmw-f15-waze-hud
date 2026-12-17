"""Check the real replay executable byte for byte, using only synthetic inputs."""
from pathlib import Path
import os
import runpy
import select
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
OUT = bytes(286 * 150 * 4)


def run(work):
    build = Path(sys.argv[1]).resolve()

    def replay(data, args=("i420", "10"), status=0, stats=None):
        proc = subprocess.run([str(build / "replay"), *args], input=data, capture_output=True, timeout=30, cwd=work)
        assert proc.returncode == status, (args, proc.returncode, proc.stderr)
        assert len(proc.stdout) % len(OUT) == 0
        if stats is not None:
            assert proc.stderr.splitlines()[-1].decode() == stats, proc.stderr
        return proc.stdout

    # Compare callback pixels against the standalone converter, with distinct
    # LLVM profiles for the two executables. Add a colour sample to catch U/V swaps.
    env = dict(os.environ)
    if "LLVM_PROFILE_FILE" in env:
        env["LLVM_PROFILE_FILE"] = str(Path(env["LLVM_PROFILE_FILE"]).with_name("card-%m-%p.profraw"))
    clips = {}
    cards = {}
    for name in ("approach", "near", "turn", "next", "empty"):
        source = (ROOT / "fixtures" / (name + ".bgra")).read_bytes()
        u, v = (131, 122) if name == "turn" else (128, 128)
        clips[name] = source[1::4] + bytes([u]) * 10800 + bytes([v]) * 10800
        cards[name] = subprocess.run([str(build / "card"), "i420", "pixels"], input=clips[name],
                                     env=env, capture_output=True, check=True, timeout=20, cwd=work).stdout
        assert len(cards[name]) == len(OUT)
        assert (cards[name] == OUT) == (name == "empty")
    assert len(set(cards.values())) == 5

    # A pipe can split a picture anywhere. Ensure the first output is available
    # before the caller sends a second input picture or signals EOF.
    command = [str(build / "replay"), "i420", "10"]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, cwd=work) as stream:
        try:
            data = clips["near"]
            stream.stdin.write(data[:19])
            stream.stdin.flush()
            stream.stdin.write(data[19:])
            stream.stdin.flush()
            first = bytearray()
            while len(first) < len(OUT):
                assert select.select([stream.stdout], [], [], 10)[0], "Replay did not flush its frame"
                part = os.read(stream.stdout.fileno(), len(OUT) - len(first))
                assert part
                first.extend(part)
            assert first == cards["near"]
            tail, notes = stream.communicate(input=clips["turn"], timeout=20)
            assert stream.returncode == 0 and tail == cards["turn"] + OUT
            assert b"frames=2 cards=2 blank=0 rejected=0 clears=1 output=3" in notes
        finally:
            if stream.poll() is None:
                stream.kill()

    # A viewer can disappear before the first picture. Exercise a real broken
    # pipe without creating an intermediate file or leaving a child process.
    broken_pipe = runpy.run_path(str(ROOT / "tests" / "card_checks.py"))["broken_pipe"]
    broken_pipe(command, clips["near"], "replay")

    sequence = ("empty", "approach", "near", "empty", "empty", "turn", "next", "empty")
    source = b"".join(clips[key] for key in sequence)
    expected = b"".join(cards[key] for key in sequence)
    for fps in ("1", "10", "29", "120"):
        assert replay(source, ("i420", fps),
                      stats="frames=8 cards=4 blank=4 rejected=0 clears=2 output=8") == expected

    # A final visible arrow gets an explicit blackout. No unnecessary tail
    # frame is added if the session has already been cleared.
    assert replay(clips["near"], stats="frames=1 cards=1 blank=0 rejected=0 clears=1 output=2") == (
        cards["near"] + OUT)
    assert replay(clips["empty"]) == OUT
    assert replay(clips["turn"] * 35, ("i420", "29")) == cards["turn"] * 35 + OUT
    assert not replay(b"", status=2)
    assert not replay(clips["next"][:-1], status=2)
    assert replay(clips["near"] + b"x", status=2) == cards["near"] + OUT
    assert replay(clips["near"] + clips["empty"] + b"x", status=2) == cards["near"] + OUT
    for args in ((), ("i420",), ("bgra", "1"), ("i420", "1", "x")):
        assert not replay(b"", args, 2)
    for fps in ("0", "", "-1", "1.5", " 30", "1a", "121", "99999999999999999"):
        assert not replay(b"", ("i420", fps), 2)

    # A dense but plausible banner cannot fit in a single F15 image.
    hard = bytearray(clips["approach"])
    hard[:88 * 288] = bytes(88 * 288)
    for y in range(1, 88):
        hard[y * 288 + 60:y * 288 + 222] = bytes(range(60, 222))
    assert replay(hard, status=4) == OUT
    assert replay(clips["approach"] + hard + clips["turn"], status=4,
                  stats="frames=3 cards=2 blank=1 rejected=1 clears=2 output=4") == (
        cards["approach"] + OUT + cards["turn"] + OUT)
    assert not (Path(work) / ".f15-recovery").exists()
    print("Stream replay passed at four rates with exact pixels, terminal clears, truncation and rejection recovery.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as private:
        run(private)
