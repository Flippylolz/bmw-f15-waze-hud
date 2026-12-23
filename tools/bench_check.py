"""One supervised Mac launch, or test a build before an optional switch."""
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
    17: "dropped", 18: "revoked", 19: "wrong-deadline", 20: "late-check",
    21: "visibility", 22: "wake", 23: "refresh",
}
RECEIVER_STAGES = ("setup", "source", "clock", "input", "decode", "encode",
                   "render", "output", "display", "shutdown")


def test_session(receiver, caller, terminal, settings, *, stream=False):
    if terminal == "banner":
        mode, command, timeout = "--banner", [str(caller)], 12
    else:
        mode, command, timeout = "--pixels", [str(caller), terminal], 7
        if stream:
            command.append("stream")
            timeout = 45
    with subprocess.Popen([str(receiver), mode, "--announce"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, **settings) as process:
        try:
            subprocess.run(command, stdin=process.stdout, stdout=process.stdin,
                           stderr=subprocess.DEVNULL, check=True, timeout=timeout, **settings)
            process.stdin.close()
            require(process.wait(timeout=3) == 0 and not process.stdout.read(1))
        finally:
            if process.poll() is None:
                process.kill()


def playback(receiver, caller, terminal, settings, *, stream=False):
    require(terminal in ("end", "factory", "yield") or (terminal == "banner" and not stream))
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
    require(verify("status", parent, expected).startswith("READY "))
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
        library = str(where / "libf15_carplay.a")
        frameworks = ["-framework", "CoreFoundation", "-framework", "CoreVideo",
                      "-framework", "CoreMedia", "-framework", "VideoToolbox"]

        def compile_client(command, output):
            subprocess.run([*command, *frameworks, "-o", str(output)], stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           check=True, timeout=60, **settings)

        # A compiler or toolchain failure isn't a failed receiver launch.
        compile_client(["/usr/bin/cc", "-std=c99", "-DF15_TEST_COREVIDEO", str(test), library, "-lc++"], caller)
        banner = where / "banner_session.cpp"
        banner_client = folder / "banner-session"
        version = json.loads((where / "manifest.json").read_bytes())["format"]
        if version >= 5:
            # The format 5 client uses the low-level wire protocol. For 6,
            # also compile the installed header and require the sender symbol
            # at link time. A stale archive must fail before reserving a start.
            command = ["/usr/bin/c++", "-std=c++14", str(banner), library]
            if version == 6:
                command.extend(["-include", str(where / "f15_banner_provider.h"),
                                "-Wl,-u,_f15_banner_provider_open"])
            compile_client(command, banner_client)
        with install["supervised_start"](parent, expected) as healthy:
            settings["pass_fds"] = (healthy.lock_fd,)
            for terminal in ("end", "factory", "yield"):
                playback(where / "f15-receiver", caller, terminal, settings)
            if stream:
                for terminal in ("end", "factory"):
                    playback(where / "f15-receiver", caller, terminal, settings, stream=True)
            if version >= 5:
                playback(where / "f15-receiver", banner_client, "banner", settings)
            if (where / "f15-card").is_file():
                proof = subprocess.run([str(where / "f15-card"), "--self-test"], stdin=subprocess.DEVNULL,
                                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True,
                                       timeout=15, **settings)
                require(proof.stdout == b"F15 card passed.\n")
            healthy()
    require(verify("verify", parent, expected) == "VERIFIED")
    return version >= 5


def launch(install, args):
    # Keep stdout exclusively for the receiver protocol or one PNG. The
    # native rescue logger writes only fixed fields under the private parent.
    require(len(args) in (2, 3))
    parent, expected = args[:2]
    choice = args[2:]
    require(choice in ([], ["--pixels"], ["--card"], ["--banner"]))
    require(install["manage"]("status", parent, expected).startswith("READY "))
    where = Path.cwd() / parent / install["APP"] / expected
    # Format 4 added a neutral no-picture return and 5 added the banner
    # stream. Reject incompatible choices before reserving a start.
    require((where / "f15-card").is_file())
    if choice == ["--banner"]:
        require((where / "f15_card_stream.h").is_file())
    if choice == ["--card"]:
        command = [str(where / "f15-card"), "--pair"]
        limit = 30
    else:
        command = [str(where / "f15-receiver"), *(choice or ["--stream"]), "--announce"]
        limit = None  # The receiver enforces its own input and output deadlines.
    with install["supervised_start"](parent, expected) as healthy:
        run = subprocess.run([*command, "--supervised"], cwd=parent, env={"PATH": "/usr/bin:/bin"},
                             pass_fds=(healthy.lock_fd,), timeout=limit)
        require(run.returncode in (0, 3))
        healthy(published=run.returncode == 0)


def check(args):
    require(sys.platform == "darwin")
    here = Path(__file__).absolute()
    script = here.with_name("bench_install.py")
    install = runpy.run_path(str(script))
    if args[:1] == ["--run"]:
        launch(install, args[1:])
        return None
    stream = args[-1:] == ["--stream"]
    if stream:
        args = args[:-1]
    upgrade = args[:1] == ["--upgrade"]
    trial = args[:1] == ["--trial"]
    width = 5 if upgrade else 3 if trial else 2
    require(len(args) in (width, width + 3))
    rest = args[width:]
    require(not rest or rest[0] == "--backup")
    if not upgrade and not trial:
        banner = exercise(install, args[0], args[1], rest[1:], stream)
        return stream, None, banner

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
        require(meta["format"] == json.loads((folder / "manifest.json").read_bytes())["format"] == 6)
        require(meta["arch"] == platform.machine())
        require(meta["target"] == "local-bench" and meta["vehicle"] is False)
        require(meta["installer_sha256"] == sha256(script.read_bytes()).hexdigest())
        require(meta["checker_sha256"] == sha256(here.read_bytes()).hexdigest())
        banner = exercise(install, stage, expected, rest[1:], stream)
        require(banner)
        require(manage("remove", stage, expected) == "REMOVED")
    if not upgrade:
        return stream, "TRIAL_PASSED", banner
    # Revalidate the source and compare the old selector under the install
    # lock. An intervening switch belongs to the other operator.
    require(manage("install", parent, expected, source, expected_active=previous) == "ACTIVE")
    require(manage("verify", parent, expected) == "VERIFIED")
    return stream, "UPGRADE_ACTIVE", banner


if __name__ == "__main__":
    try:
        outcome = check(sys.argv[1:])
    except PlaybackFailure as failure:
        raise SystemExit(f"Bench check failed. Synthetic session {failure}") from None
    except (Exception, KeyboardInterrupt):
        raise SystemExit("Bench check failed. Check installer status, active Mac build, scripts, Command Line Tools and any requested transfer before retrying.") from None
    if outcome is not None:
        streamed, status, banner = outcome
        print("Mac bench passed. I420 and H.264, six displayed test images, three clears, route end, BMW priority and competing guidance.")
        if streamed:
            print("Provider stream passed. 300 I420 and 300 H.264 synthetic pictures at a target of 10 fps.")
        if banner:
            print("Visible banner stream passed. 11 synthetic frames, 5 images, expiry and BMW priority.")
        if status:
            print(status)
