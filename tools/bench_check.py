"""Supervise a Mac launch, test a candidate or rehearse an upgrade and rollback."""
from hashlib import sha256
import json
from pathlib import Path
import platform
import re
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
    24: "frame-eof", 25: "frame-io", 26: "finish-eof", 27: "finish-io",
}
RECEIVER_STAGES = ("setup", "source", "clock", "input", "decode", "encode",
                   "render", "output", "display", "shutdown")


def test_session(receiver, caller, terminal, settings, *, stream=False):
    if terminal == "banner":
        mode, command, timeout = "--banner", [str(caller)], 12
    else:
        mode = "--paired" if terminal == "paired" else "--pixels"
        command, timeout = [str(caller), terminal], 7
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
    require(terminal in ("end", "factory", "yield") or (terminal in ("banner", "paired") and not stream))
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


def host_info(where):
    """Check the verified build record before using any installed program."""
    def unique(pairs):
        record = dict(pairs)
        require(len(record) == len(pairs))
        return record

    meta = json.loads((where / "build.json").read_bytes(), object_pairs_hook=unique)
    version = json.loads((where / "manifest.json").read_bytes())["format"]
    require(type(meta["format"]) is int and meta["format"] == version)
    require(meta["host"] == "macOS" and meta["minimum"] == "14.0")
    require(meta["arch"] == platform.machine() and meta["arch"] in ("arm64", "x86_64"))
    require(meta["target"] == "local-bench" and meta["vehicle"] is False)
    return meta


def require_current(meta):
    here = Path(__file__).absolute()
    script = here.with_name("bench_install.py")
    require(meta["format"] == 6)
    require(meta.get("paired_secondary") is True and meta.get("checked_units") is True)
    require(meta["installer_sha256"] == sha256(script.read_bytes()).hexdigest())
    require(meta["checker_sha256"] == sha256(here.read_bytes()).hexdigest())


def exercise(install, parent, expected, backup, stream):
    where = Path.cwd() / parent / install["APP"] / expected
    with tempfile.TemporaryDirectory(prefix="f15-self-test-") as working:
        folder = Path(working).resolve()
        caller = folder / "receiver-check"
        banner_client = folder / "banner-session"
        version = None
        paired = False
        settings = {"cwd": folder, "env": {"PATH": "/usr/bin:/bin", "TMPDIR": str(folder)}}
        library = str(where / "libf15_carplay.a")
        frameworks = ["-framework", "CoreFoundation", "-framework", "CoreVideo",
                      "-framework", "CoreMedia", "-framework", "VideoToolbox"]

        def compile_client(command, output):
            subprocess.run([*command, *frameworks, "-o", str(output)], stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           check=True, timeout=60, **settings)

        def prepare(recheck):
            nonlocal version, paired
            meta = host_info(where)
            version = meta["format"]
            paired = version == 6 and meta.get("paired_secondary") is True
            require(version >= 2 and (not stream or version >= 3))
            if backup:
                # Only this verified tool sees the private transfer. Recheck
                # the retained files before compiling the synthetic clients.
                require(version >= 3)
                # Older kits can still check a transfer alone. Never forward
                # original archive paths to a preflight without that feature.
                if len(backup) > 2:
                    require_current(meta)
                preflight = runpy.run_path(str(where / "bench_preflight.py"))
                require(len(backup) == 2 or callable(preflight.get("originals")))
                require(preflight["main"](backup) == 0)
                recheck()
            test = where / "receiver_check.c"
            compile_client(["/usr/bin/cc", "-std=c99", "-DF15_TEST_COREVIDEO", str(test), library, "-lc++"], caller)
            if version >= 5:
                # Format 6 also requires the installed sender symbol at link time.
                command = ["/usr/bin/c++", "-std=c++14", str(where / "banner_session.cpp"), library]
                if version == 6:
                    command.extend(["-include", str(where / "f15_banner_provider.h"),
                                    "-Wl,-u,_f15_banner_provider_open"])
                compile_client(command, banner_client)

        with install["supervised_start"](parent, expected, prepare=prepare) as healthy:
            settings["pass_fds"] = (healthy.lock_fd,)
            for terminal in ("end", "factory", "yield"):
                playback(where / "f15-receiver", caller, terminal, settings)
            if stream:
                for terminal in ("end", "factory"):
                    playback(where / "f15-receiver", caller, terminal, settings, stream=True)
            if version >= 5:
                playback(where / "f15-receiver", banner_client, "banner", settings)
            if paired:
                playback(where / "f15-receiver", caller, "paired", settings)
            if version >= 4:
                proof = subprocess.run([str(where / "f15-card"), "--self-test"], stdin=subprocess.DEVNULL,
                                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True,
                                       timeout=15, **settings)
                require(proof.stdout == b"F15 card passed.\n")
            healthy()
    return version >= 5, paired


def launch(install, args):
    # Keep stdout exclusively for the receiver protocol or one PNG. The
    # native rescue logger writes only fixed fields under the private parent.
    require(len(args) in (2, 3))
    parent, expected = args[:2]
    choice = args[2:]
    checked = choice in (["--card-metric"], ["--card-imperial"], ["--banner-metric"], ["--banner-imperial"])
    require(checked or choice in ([], ["--pixels"], ["--card"], ["--banner"], ["--paired"]))
    where = Path.cwd() / parent / install["APP"] / expected

    def prepare(recheck):
        # Format 4 added a neutral no-picture return, 5 the banner stream.
        meta = host_info(where)
        require(meta["format"] >= (5 if choice == ["--banner"] else 4))
        if checked:
            require(meta["format"] == 6 and meta.get("checked_units") is True)
        if choice == ["--paired"]:
            require(meta["format"] == 6 and meta.get("paired_secondary") is True)

    if choice and choice[0].startswith("--card"):
        command = [str(where / "f15-card"), choice[0].replace("--card", "--pair")]
        limit = 30
    else:
        command = [str(where / "f15-receiver"), *(choice or ["--stream"]), "--announce"]
        limit = None  # The receiver enforces its own input and output deadlines.
    with install["supervised_start"](parent, expected, prepare=prepare) as healthy:
        run = subprocess.run([*command, "--supervised"], cwd=parent, env={"PATH": "/usr/bin:/bin"},
                             pass_fds=(healthy.lock_fd,), timeout=limit)
        require(run.returncode in (0, 3))
        healthy(published=run.returncode == 0)


def trial(install, source, expected, backup, stream):
    manage = install["manage"]
    # Keep the new build isolated. No live selector changes until the
    # self-test and cleanup have succeeded.
    with tempfile.TemporaryDirectory(prefix="f15-candidate-") as tmp:
        stage = str(Path(tmp).resolve())
        require(manage("install", stage, expected, source) == "ACTIVE")
        folder = Path(stage) / install["APP"] / expected
        require_current(host_info(folder))
        banner, paired = exercise(install, stage, expected, backup, stream)
        require(banner and paired)
        require(manage("remove", stage, expected) == "REMOVED")
        require(not any(Path(stage).iterdir()))
    return banner, paired


def upgrade(install, parent, previous, source, expected, backup, stream):
    manage = install["manage"]
    require(previous != expected and manage("verify", parent, previous) == "VERIFIED")
    result = trial(install, source, expected, backup, stream)
    # Revalidate the source and compare the old selector under the install
    # lock. An intervening switch belongs to the other operator.
    require(manage("install", parent, expected, source, expected_active=previous) == "ACTIVE")
    require(manage("verify", parent, expected) == "VERIFIED")
    return result


def rehearse(install, prior, previous, source, expected, backup, stream):
    require(previous != expected and re.fullmatch("[0-9a-f]{64}", expected))
    manage = install["manage"]
    with tempfile.TemporaryDirectory(prefix="f15-rehearsal-") as tmp:
        parent = str(Path(tmp).resolve())

        def smoke(active):
            # Only the isolated candidate trial sees the backup or runs the
            # long stream. Each selected build must close its own reservation.
            exercise(install, parent, active, [], False)
            require(manage("status", parent, active) == f"READY 0/{install['MAX_STARTS']}")

        require(manage("install", parent, previous, prior) == "ACTIVE")
        smoke(previous)
        result = upgrade(install, parent, previous, source, expected, backup, stream)
        smoke(expected)
        require(manage("rollback", parent, previous, expected_active=expected) == "ACTIVE")
        require(manage("verify", parent, previous) == "VERIFIED")
        smoke(previous)
        require(manage("remove", parent, expected) == "REMOVED")
        require(manage("remove", parent, previous) == "REMOVED")
        require(not any(Path(parent).iterdir()))
    return result


def check(args):
    require(sys.platform == "darwin" and int(platform.mac_ver()[0].split(".")[0]) >= 14)
    script = Path(__file__).absolute().with_name("bench_install.py")
    install = runpy.run_path(str(script))
    if args[:1] == ["--run"]:
        launch(install, args[1:])
        return None
    stream = args[-1:] == ["--stream"]
    if stream:
        args = args[:-1]
    require(len(args) >= 2)
    modes = {"--trial": (3, trial, "TRIAL_PASSED"),
             "--upgrade": (5, upgrade, "UPGRADE_ACTIVE"),
             "--rehearse": (5, rehearse, "REHEARSAL_PASSED")}
    width, action, status = modes.get(args[0], (2, exercise, None))
    require(len(args) in (width, width + 3, width + 7))
    rest = args[width:]
    require(not rest or rest[0] == "--backup")
    require(len(rest) < 7 or rest[3] == "--originals")
    inputs = args[1:width] if status else args[:width]
    banner, paired = action(install, *inputs, rest[1:], stream)
    return stream, status, banner, paired


if __name__ == "__main__":
    try:
        outcome = check(sys.argv[1:])
    except PlaybackFailure as failure:
        raise SystemExit(f"Bench check failed. Synthetic session {failure}") from None
    except (Exception, KeyboardInterrupt):
        raise SystemExit("Bench check failed. Check installer status, active Mac build, scripts, Command Line Tools and any requested transfer before retrying.") from None
    if outcome is not None:
        streamed, status, banner, paired = outcome
        if status == "REHEARSAL_PASSED":
            print("Mac rehearsal passed. Isolated candidate trial and short supervised checks before upgrade,",
                  "after upgrade and after rollback. Temporary installs removed.")
            if streamed:
                print("The long stream ran once in the isolated candidate trial.")
        print("Mac bench passed. I420 and H.264, six displayed test images, three clears, route end, BMW priority and competing guidance.")
        if streamed:
            print("Provider stream passed. 300 I420 and 300 H.264 synthetic pictures at a target of 10 fps.")
        if banner:
            print("Visible banner stream passed. 11 synthetic frames, 5 images, expiry and BMW priority.")
        if paired:
            print("Paired secondary passed. Five I420 pictures, two confirmed images, three clears and handback.")
        if status:
            print(status)
