"""Pair a synthetic banner owner with the real local receiver over two anonymous pipes."""
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ipc = runpy.run_path(str(ROOT / "tests/receiver_checks.py"))


def references():
    # Use the checked-in synthetic PNG instead of asking the reader under test
    # what it expects. Mirror just the arrow box for the left turn.
    check_png = runpy.run_path(str(ROOT / "tests/waze_cli.py"))["check_png"]
    raw = check_png((ROOT / "docs/assets/f15-waze-turn.png").read_bytes(), True)
    stride = 286 * 3 + 1
    rgb = [raw[i+1:i+stride] for i in range(0, len(raw), stride)]
    assert all(row[::3] == row[1::3] == row[2::3] for row in rgb)
    rows = [row[::3] for row in rgb]
    left = [row[:40] + row[40:140][::-1] + row[140:] if 20 <= y < 120 else row
            for y, row in enumerate(rows)]
    gray = b"".join(left + rows)
    bgra = bytearray(len(gray)*4)
    bgra[0::4] = bgra[1::4] = bgra[2::4] = gray
    bgra[3::4] = gray.translate(b"\0" + b"\xff"*255)
    return bgra


def exercise(build, work, case, build_id):
    with subprocess.Popen([build / "f15-receiver", "--banner", "--announce"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          cwd=work, env=ipc["environment"]("f15-receiver")) as receiver:
        try:
            subprocess.run([build / "banner_owner_session", case], stdin=receiver.stdout,
                           stdout=receiver.stdin, env=ipc["environment"]("banner_owner_session"),
                           cwd=work, timeout=15, check=True)
            receiver.stdin.close()
            status = receiver.wait(timeout=5)
            assert not receiver.stdout.read()
            if case in {"interrupted", "lost"}:
                assert status == 1 and receiver.stderr.read() == ipc["SAVED"]
                ipc["incident"](work, build_id, "input")
            else:
                assert status == 0 and not receiver.stderr.read()
        finally:
            if receiver.poll() is None:
                receiver.kill()


def run(build, stream):
    check = runpy.run_path(str(ROOT / "tests/run.py"))["check_imports"]
    for binary in ("banner_owner_session", "f15-receiver"):
        check(build / binary)
    if os.environ.get("F15_PROFILE") == "1":
        profiles = build / "profraw"
        profiles.mkdir(exist_ok=True)
        os.environ["LLVM_PROFILE_FILE"] = str(profiles / "owner-%m-%p.profraw")
    with tempfile.TemporaryDirectory(dir=build, prefix="owner-") as tmp:
        work = Path(tmp)
        reference = work / "turns.bgra"
        reference.write_bytes(references())
        version = subprocess.check_output([build / "f15-receiver", "--version"], text=True,
                                          env=ipc["environment"]("f15-receiver"), cwd=work, timeout=5)
        cases = ["end", "factory", "yield", "revoked", "lost", "interrupted"]
        if stream:
            cases.append("stream")
        for case in cases:
            exercise(build, work, case, version.split()[2])
            assert list(work.iterdir()) == [reference]
    print("Banner owner passed. Exact pixels, expiry, four handbacks and withdrawal before and during writes.")
    if stream:
        print("Sustained stream passed. 16 captures at 333 ms with eight shared route deadlines.")


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[2:] not in ([], ["--stream"]):
        raise SystemExit("Expected build directory and optional --stream.")
    run(Path(sys.argv[1]).resolve(), bool(sys.argv[2:]))
