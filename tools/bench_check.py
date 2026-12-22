"""Opt-in Mac checks. Test a new build privately before an optional switch."""
from hashlib import sha256
import json
from pathlib import Path
import platform
import runpy
import subprocess
import sys
import tempfile


def require(condition):
    if not condition:
        raise ValueError


class PlaybackFailure(Exception):
    """Only predefined labels from a synthetic exchange may leave the test."""


CALLER_STOPS = {
    10: "eof", 11: "handshake", 12: "timer", 13: "pipe",
    14: "expiry", 15: "pixels", 16: "protocol",
}
RECEIVER_STAGES = ("setup", "source", "clock", "input", "decode", "encode",
                   "render", "output", "display", "shutdown")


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


def playback(receiver, caller, terminal, settings, *, stream=False):
    require(terminal in ("end", "factory", "yield"))
    try:
        test_session(receiver, caller, terminal, settings, stream=stream)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        if isinstance(error, subprocess.CalledProcessError):
            reason = CALLER_STOPS.get(error.returncode, "client")
        elif isinstance(error, subprocess.TimeoutExpired):
            reason = "timeout"
        elif isinstance(error, OSError):
            reason = "launch"
        else:
            reason = "receiver"
        # This is the disposable working directory, never the transfer or
        # install directory. No raw report, command line or paths are logged.
        stage = "unknown"
        try:
            with (Path(settings["cwd"]) / ".f15-recovery" / "last-incident.json").open("rb") as fp:
                report = json.loads(fp.read(512))
            if report["area"] == "carplay" and report["stage"] in RECEIVER_STAGES:
                stage = report["stage"]
        except (OSError, ValueError, TypeError, KeyError):
            pass
        mode = "stream" if stream else "smoke"
        raise PlaybackFailure(f"{mode} {terminal} {reason} {stage}") from None


def exercise(install, parent, expected, backup, stream):
    verify = install["manage"]
    require(verify("verify", parent, expected) == "VERIFIED")
    where = Path.cwd() / parent / install["APP"] / expected
    test = where / "receiver_check.c"
    require(test.is_file())
    if stream:
        require((where / "f15_provider.h").is_file())
    if backup:
        # Only the independently verified tool sees the private transfer.
        # No backup path, digest or data is forwarded to the receiver.
        inspect = runpy.run_path(str(where / "bench_preflight.py"))["main"]
        require(inspect(backup) == 0)
        require(verify("verify", parent, expected) == "VERIFIED")
    with tempfile.TemporaryDirectory(prefix="f15-self-test-") as working:
        folder = Path(working).resolve()
        caller = folder / "receiver-check"
        settings = {"cwd": folder, "env": {"PATH": "/usr/bin:/bin", "TMPDIR": str(folder)}}
        subprocess.run(["/usr/bin/cc", "-std=c99", "-DF15_TEST_COREVIDEO", str(test),
                        str(where / "libf15_carplay.a"), "-lc++", "-framework", "CoreFoundation",
                        "-framework", "CoreVideo", "-framework", "CoreMedia", "-framework", "VideoToolbox",
                        "-o", str(caller)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True, timeout=60, **settings)
        for terminal in ("end", "factory", "yield"):
            playback(where / "f15-receiver", caller, terminal, settings)
        if stream:
            for terminal in ("end", "factory"):
                playback(where / "f15-receiver", caller, terminal, settings, stream=True)
    require(verify("verify", parent, expected) == "VERIFIED")


def check(args):
    require(sys.platform == "darwin")
    stream = args[-1:] == ["--stream"]
    if stream:
        args = args[:-1]
    upgrade = args[:1] == ["--upgrade"]
    trial = args[:1] == ["--trial"]
    width = 5 if upgrade else 3 if trial else 2
    require(len(args) in (width, width + 3))
    rest = args[width:]
    require(not rest or rest[0] == "--backup")
    here = Path(__file__).absolute()
    script = here.with_name("bench_install.py")
    install = runpy.run_path(str(script))
    if not upgrade and not trial:
        exercise(install, args[0], args[1], rest[1:], stream)
        return stream, None

    manage = install["manage"]
    source, expected = args[width - 2:width]
    if upgrade:
        parent, previous = args[1:3]
        require(previous != expected and manage("verify", parent, previous) == "VERIFIED")
    # Keep the new build isolated. No live selector changes until the
    # self-test and cleanup have succeeded.
    with tempfile.TemporaryDirectory(prefix="f15-candidate-") as tmp:
        stage = str(Path(tmp).resolve())
        require(manage("install", stage, expected, source) == "ACTIVE")
        folder = Path(stage) / install["APP"] / expected
        meta = json.loads((folder / "build.json").read_bytes())
        require(meta["format"] == 3 and meta["arch"] == platform.machine())
        require(meta["target"] == "local-bench" and meta["vehicle"] is False)
        require(meta["installer_sha256"] == sha256(script.read_bytes()).hexdigest())
        require(meta["checker_sha256"] == sha256(here.read_bytes()).hexdigest())
        exercise(install, stage, expected, rest[1:], stream)
        require(manage("remove", stage, expected) == "REMOVED")
    if not upgrade:
        return stream, "TRIAL_PASSED"
    # Revalidate the source and compare the old selector under the install
    # lock. An intervening switch belongs to the other operator.
    require(manage("install", parent, expected, source, expected_active=previous) == "ACTIVE")
    require(manage("verify", parent, expected) == "VERIFIED")
    return stream, "UPGRADE_ACTIVE"


if __name__ == "__main__":
    try:
        streamed, status = check(sys.argv[1:])
    except PlaybackFailure as failure:
        raise SystemExit(f"Bench check failed. Synthetic session {failure}") from None
    except (Exception, KeyboardInterrupt):
        raise SystemExit("Bench check failed. Verify the active Mac build before retrying. Check both scripts, Command Line Tools and any requested transfer.") from None
    print("Mac bench passed. I420 and H.264, six displayed test images, three clears, route end, BMW priority and competing guidance.")
    if streamed:
        print("Provider stream passed. 300 I420 and 300 H.264 synthetic pictures at a target of 10 fps.")
    if status:
        print(status)
