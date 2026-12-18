"""Opt-in Mac test. Verify the installed files before launching synthetic checks."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile


def require(condition):
    if not condition:
        raise ValueError


def test_session(receiver, caller, terminal, settings):
    with subprocess.Popen([str(receiver), "--pixels", "--announce"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, **settings) as process:
        try:
            subprocess.run([str(caller), terminal], stdin=process.stdout, stdout=process.stdin,
                           stderr=subprocess.DEVNULL, check=True, timeout=7, **settings)
            process.stdin.close()
            require(process.wait(timeout=3) == 0 and not process.stdout.read(1))
        finally:
            if process.poll() is None:
                process.kill()


def check(args):
    require(len(args) == 2 and sys.platform == "darwin")
    parent, expected = args
    install = runpy.run_path(str(Path(__file__).with_name("bench_install.py")))
    verify = install["manage"]
    require(verify("verify", parent, expected) == "VERIFIED")
    where = Path.cwd() / parent / install["APP"] / expected
    test = where / "receiver_check.c"
    require(test.is_file())
    with tempfile.TemporaryDirectory(prefix="f15-self-test-") as working:
        folder = Path(working).resolve()
        caller = folder / "receiver-check"
        settings = {"cwd": folder, "env": {"PATH": "/usr/bin:/bin", "TMPDIR": str(folder)}}
        subprocess.run(["/usr/bin/cc", "-std=c99", str(test), str(where / "libf15_carplay.a"),
                        "-o", str(caller)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True, timeout=60, **settings)
        for terminal in ("end", "factory", "yield"):
            test_session(where / "f15-receiver", caller, terminal, settings)
    require(verify("verify", parent, expected) == "VERIFIED")


if __name__ == "__main__":
    try:
        check(sys.argv[1:])
    except (OSError, ValueError, KeyError, SyntaxError, ImportError, MemoryError, OverflowError,
            subprocess.SubprocessError, KeyboardInterrupt):
        raise SystemExit("Bench check failed. Keep both scripts together and verify the Mac build and Command Line Tools.") from None
    print("Mac bench passed. I420 and H.264, six synthetic pictures, three clears, route end, BMW priority and competing guidance.")
