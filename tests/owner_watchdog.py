"""Supervise synthetic sources and one consumer using private anonymous pipes."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def run(build):
    binary = build / "owner_watchdog"
    runpy.run_path(str(ROOT / "tests" / "run.py"))["check_imports"](binary)
    env = {k: os.environ[k] for k in ("PATH", "LC_ALL", "LANG", "TMPDIR") if k in os.environ}
    if os.environ.get("F15_PROFILE") == "1":
        profiles = build / "profraw"
        profiles.mkdir(exist_ok=True)
        env["LLVM_PROFILE_FILE"] = str(profiles / "owner_watchdog-%m-%p.profraw")
    sources = []
    consumer = None
    with tempfile.TemporaryDirectory(dir=build, prefix="watchdog-") as work:
        try:
            for i in range(10):
                sources.append(subprocess.Popen(
                    [binary, "--producer", str(i)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                    cwd=work, env=env))
            pipes = [pipe for src in sources for pipe in (src.stdout, src.stdin)]
            fds = [pipe.fileno() for pipe in pipes]
            consumer = subprocess.Popen([binary, *map(str, fds)], pass_fds=fds, cwd=work, env=env)
            for pipe in pipes:
                pipe.close()
            if consumer.wait(timeout=8):
                raise RuntimeError("The watchdog consumer failed")
            for i, src in enumerate(sources):
                if src.wait(timeout=2) != (17 if i in (1, 2) else 0):
                    raise RuntimeError(f"Unexpected synthetic source exit in case {i}")
            if any(Path(work).iterdir()):
                raise RuntimeError("The in-memory watchdog unexpectedly wrote a file")
        finally:
            for child in [consumer, *sources]:
                if child and child.poll() is None:
                    child.kill()
                    child.wait()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Expected a build directory.")
    run(Path(sys.argv[1]).resolve())
