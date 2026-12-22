"""Opt-in Mac test. Verify the installed files before launching synthetic checks."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile


def require(condition):
    if not condition:
        raise ValueError


def test_session(receiver, caller, terminal, settings, *, stream=False):
    command = [str(caller), terminal]
    if stream:
        command.append("stream")
    with subprocess.Popen([str(receiver), "--pixels", "--announce"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, **settings) as process:
        try:
            subprocess.run(command, stdin=process.stdout, stdout=process.stdin,
                           stderr=subprocess.DEVNULL, check=True, timeout=45 if stream else 7, **settings)
            process.stdin.close()
            require(process.wait(timeout=3) == 0 and not process.stdout.read(1))
        finally:
            if process.poll() is None:
                process.kill()


def check(args):
    stream = args[-1:] == ["--stream"]
    if stream:
        args = args[:-1]
    require(len(args) in (2, 5) and sys.platform == "darwin")
    parent, expected = args[:2]
    install = runpy.run_path(str(Path(__file__).with_name("bench_install.py")))
    verify = install["manage"]
    require(verify("verify", parent, expected) == "VERIFIED")
    where = Path.cwd() / parent / install["APP"] / expected
    test = where / "receiver_check.c"
    require(test.is_file())
    if stream:
        require((where / "f15_provider.h").is_file())
    if len(args) == 5:
        # Only the independently verified tool sees the private transfer.
        # No backup path, digest or data is forwarded to the receiver.
        require(args[2] == "--backup")
        inspect = runpy.run_path(str(where / "bench_preflight.py"))["main"]
        require(inspect(args[3:]) == 0)
        require(verify("verify", parent, expected) == "VERIFIED")
    with tempfile.TemporaryDirectory(prefix="f15-self-test-") as working:
        folder = Path(working).resolve()
        caller = folder / "receiver-check"
        settings = {"cwd": folder, "env": {"PATH": "/usr/bin:/bin", "TMPDIR": str(folder)}}
        subprocess.run(["/usr/bin/cc", "-std=c99", str(test), str(where / "libf15_carplay.a"),
                        "-o", str(caller)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True, timeout=60, **settings)
        for terminal in ("end", "factory", "yield"):
            test_session(where / "f15-receiver", caller, terminal, settings)
        if stream:
            for terminal in ("end", "factory"):
                test_session(where / "f15-receiver", caller, terminal, settings, stream=True)
    require(verify("verify", parent, expected) == "VERIFIED")
    return stream


if __name__ == "__main__":
    try:
        streamed = check(sys.argv[1:])
    except (OSError, ValueError, KeyError, SyntaxError, ImportError, MemoryError, OverflowError,
            subprocess.SubprocessError, KeyboardInterrupt):
        raise SystemExit("Bench check failed. Verify the Mac build, both scripts, Command Line Tools and any requested backup check.") from None
    print("Mac bench passed. I420 and H.264, six synthetic pictures, three clears, route end, BMW priority and competing guidance.")
    if streamed:
        print("Provider stream passed. 300 I420 and 300 H.264 synthetic pictures at a target of 10 fps.")
