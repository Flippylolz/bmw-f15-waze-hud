"""Verify the ZIP, test a real disposable install and consume the installed SDK."""
from contextlib import redirect_stdout
from hashlib import sha256
from html import escape
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import platform
import re
import runpy
import select
import signal
import subprocess
import sys
import tempfile
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "bench_package.py"
PACK = runpy.run_path(str(SCRIPT))
RULES = PACK["RULES"]
BANNER_PASSED = "Visible banner stream passed. 11 synthetic frames, 5 images, expiry and BMW priority."
PAIRED_PASSED = "Paired secondary passed. Five I420 pictures, two confirmed images, three clears and handback."


def check_script():
    # Build twice. Existing archives are accepted only when byte identical.
    log = StringIO()
    with redirect_stdout(log):
        runpy.run_path(str(SCRIPT), run_name="__main__")
        archive = PACK["package"]()
    digest = sha256(archive.read_bytes()).hexdigest()
    assert log.getvalue().count(digest) == 2
    with patch.object(platform, "machine", return_value="unknown"):
        try:
            runpy.run_path(str(SCRIPT), run_name="__main__")
        except SystemExit as exc:
            assert "Package refused" in str(exc)
        else:
            raise AssertionError("Unsupported architecture accepted")
    original = PACK["read"]

    def corrupt(body):
        # Preserve the Mach-O header and build ID. Only the signature
        # check can detect this single changed byte.
        return body[:4096] + bytes([body[4096] ^ 1]) + body[4097:]

    def swapped(body):
        return original(ROOT / "build-release" / "f15-receiver")

    def missing(symbol):
        return lambda body: body.replace(symbol, b"_stale")

    # No modified native data or stale cockpit can pass through the packager.
    for target, change in (("cockpit.html", b""), ("f15-receiver", b"__asan_"),
                           ("f15-card", b""), ("f15-card", b"__llvm_prf"),
                           ("f15-receiver", b"ScreenCaptureKit"), ("f15-card", b"SCShareableContent"),
                           ("libf15_carplay.a", b"f15_window"),
                           ("libf15_carplay.a", missing(b"_f15_banner_provider_finish")),
                           ("libf15_carplay.a", missing(b"_f15_card_open_units")),
                           ("libf15_carplay.a", missing(b"_f15_banner_provider_open_units")),
                           ("libf15_carplay.a", missing(b"_f15_maneuver_tick")),
                           ("libf15_carplay.a", missing(b"_f15_display_take")),
                           ("libf15_carplay.a", missing(b"_f15_display_retire_at")),
                           ("libf15_carplay.a", missing(b"_f15_owner_take")),
                           ("f15-card", corrupt), ("f15-receiver", corrupt), ("f15-card", swapped),
                           ("libf15_carplay.a", b"/private/var/"), (archive.name, b"other")):
        def altered(file):
            body = original(file)
            if file.name == target:
                if callable(change):
                    return change(body)
                return body + change if change else b"old"
            return body

        with patch.dict(PACK["package"].__globals__, read=altered):
            try:
                PACK["package"]()
            except ValueError:
                continue
            raise AssertionError("Invalid input accepted")
    with patch.object(subprocess, "run", side_effect=subprocess.TimeoutExpired("codesign", 15)):
        try:
            runpy.run_path(str(SCRIPT), run_name="__main__")
        except SystemExit as exc:
            assert "Package refused" in str(exc)
        else:
            raise AssertionError("Signature check timed out without refusing the build")
    return archive


def check_sdk(home, work):
    # Compile fresh consumers using only the verified flat header inventory.
    # The provider tests exercise the real archive in each dialect without
    # including a recognizer, a renderer or private C++ types.
    for cxx in (False, True):
        caller = work / "caller.o"
        language = ["c++", "-x", "c++", "-std=c++98"] if cxx else ["cc", "-std=c99"]
        executable = work / "client"
        for source in ("carplay_host.c", "card_caller.c", "banner_provider.c"):
            subprocess.run([*language, "-Wall", "-Wextra", "-Werror", "-pedantic-errors", "-I", str(home),
                            "-c", str(ROOT / "tests" / source), "-o", str(caller)], cwd=work, check=True)
            subprocess.run(["c++", str(caller), str(home / "libf15_carplay.a"), "-o", str(executable)],
                           cwd=work, check=True)
            subprocess.run([str(executable)], cwd=work, check=True)


def check_timing_labels(home, work):
    """Run the actual installed client's error paths against synthetic results."""
    obj = work / "timing.o"
    caller = work / "timing"
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                    "-I", str(home), "-c", str(ROOT / "tests" / "receiver_timing.c"),
                    "-o", str(obj)], cwd=work, check=True)
    subprocess.run(["c++", str(obj), str(home / "libf15_carplay.a"), "-o", str(caller)],
                   cwd=work, check=True)
    labels = runpy.run_path(str(PACK["CHECKER"]))["CALLER_STOPS"]
    assert labels[22] == "wake" and labels[23] == "refresh"
    for label in ("expiry", "dropped", "revoked", "wrong-deadline", "late-check", "visibility",
                  "eof", "pipe", "frame-eof", "frame-io", "finish-eof", "finish-io"):
        result = subprocess.run([str(caller), label], cwd=work, timeout=5, stdin=subprocess.DEVNULL,
                                capture_output=True)
        assert not result.stdout and not result.stderr
        assert labels.get(result.returncode) == label, (label, result.returncode)
    for probe, expected in (("pending-reply", "timer"), ("missing-picture", "protocol"),
                            ("expired-picture", "late-check"), ("complete-reply", "ok")):
        result = subprocess.run([str(caller), probe], cwd=work, timeout=5, stdin=subprocess.DEVNULL,
                                capture_output=True)
        assert not result.stdout and not result.stderr
        assert ("ok" if result.returncode == 0 else labels.get(result.returncode)) == expected, probe


def session_summary(result):
    # Never include the command line, package path, output or transfer digest
    # in an assertion. Only the generated labels are useful to a reviewer.
    code = re.fullmatch(r"Bench check failed\. Synthetic session (smoke|stream) (end|factory|yield|banner|paired) "
                        r"(eof|handshake|timer|pipe|expiry|pixels|protocol|client|timeout|launch|receiver|"
                        r"dropped|revoked|wrong-deadline|late-check|visibility|wake|refresh|"
                        r"frame-eof|frame-io|finish-eof|finish-io) "
                        r"(setup|source|clock|input|decode|encode|render|output|display|shutdown|unknown)\n",
                        result.stderr)
    if code:
        return "Synthetic exchange stopped. " + " ".join(code.groups())
    return "Mac check failed, exit " + str(result.returncode)


def banner_record(path):
    # Only the temporary installation used by this test. Never log the body.
    try:
        with path.open("rb") as stream:
            return stream.read(513)
    except OSError:
        return b""


def banner_diagnosis(module, code, before, after):
    why = module["CALLER_STOPS"].get(code, "unknown")
    stage = "unknown"
    if before != after and 0 < len(after) <= 512:
        try:
            record = json.loads(after)
            if (isinstance(record, dict) and record.get("area") == "carplay"
                    and record.get("stage") in module["RECEIVER_STAGES"]):
                stage = record["stage"]
        except ValueError:
            pass
    return f"Installed banner exchange stopped. Client {why}, receiver {stage}"


def check_diagnostics(tool, args, work):
    module = runpy.run_path(str(tool))
    playback = module["playback"]
    prefix = "Bench check failed. Synthetic session "
    settings = {"cwd": work}
    folder = work / ".f15-recovery"
    folder.mkdir(mode=0o700)
    path = folder / "last-incident.json"
    assert not banner_record(path)
    known = b'{"area":"carplay","stage":"source"}'
    path.write_bytes(known)
    assert banner_diagnosis(module, 13, b"", banner_record(path)).endswith("pipe, receiver source")
    for record in (b"", known, b"bad", b"[]", b'{"area":"other","stage":"input"}',
                   b'{"area":"carplay","stage":"private-example.zip"}', known + b" " * 512):
        path.write_bytes(record)
        assert banner_diagnosis(module, -1, known, banner_record(path)) == (
            "Installed banner exchange stopped. Client unknown, receiver unknown")
    private = "private-example.zip"
    for error, why in (
            (OSError(private), "launch"), (ValueError(private), "receiver"),
            (subprocess.TimeoutExpired(private, 3), "timeout"),
            (subprocess.CalledProcessError(1, private), "client"),
            *((subprocess.CalledProcessError(n, private), label) for n, label in module["CALLER_STOPS"].items())):
        for area, step, safe in (("carplay", "output", "output"), ("carplay", private, "unknown"),
                                 ("other", "input", "unknown"), ("carplay", None, "unknown")):
            path.write_text(json.dumps({"area": area, "stage": step}) if step else "invalid")
            def fail(*args, **kwargs):
                raise error

            with patch.dict(playback.__globals__, test_session=fail):
                try:
                    playback("receiver", "caller", "end", settings, stream=True)
                except module["PlaybackFailure"] as exc:
                    assert str(exc) == f"stream end {why} {safe}"
                    result = subprocess.CompletedProcess(private, 1, private, prefix + str(exc) + "\n")
                    assert session_summary(result) == "Synthetic exchange stopped. " + str(exc)
                    result.stderr += private
                    assert session_summary(result) == "Mac check failed, exit 1"
                else:
                    raise AssertionError("Failure disappeared")
    # Two compilers run before the first reservation. A failure at either
    # receiver boundary counts once and never exposes the command line.
    for completed, terminal in ((0, "end"), (3, "banner"), (4, "paired")):
        replies = [None] * (2 + completed) + [subprocess.CalledProcessError(10, private)]
        with patch.object(sys, "argv", [str(tool), *args]), patch.object(subprocess, "Popen") as start, \
                patch.object(subprocess, "run", side_effect=replies):
            child = start.return_value.__enter__.return_value
            child.wait.return_value = 0
            child.stdout.read.return_value = b""
            child.poll.return_value = None
            try:
                runpy.run_path(str(tool), run_name="__main__")
            except SystemExit as exc:
                assert str(exc) == prefix + f"smoke {terminal} eof unknown"
                result = subprocess.CompletedProcess(private, 1, "", str(exc) + "\n")
                assert session_summary(result) == f"Synthetic exchange stopped. smoke {terminal} eof unknown"
            else:
                raise AssertionError("Unexpected CLI success")
    assert RULES["manage"]("status", *args) == "BLOCKED 3/3"
    assert RULES["manage"]("recover", *args) == "RECOVERED"


def check_supervision(checker, source, target, expected, home, work):
    """Run the actual installed receiver and banner tool under the same lock."""
    tool = PACK["CHECKER"]
    parent = str(target)
    args = ["--run", parent, expected]
    cmd = [sys.executable, "-I", "-B", str(checker), *args]
    manage = RULES["manage"]
    check = runpy.run_path(str(tool))["check"]

    def status(count):
        assert manage("status", parent, expected) == f"{'BLOCKED' if count == 3 else 'READY'} {count}/3"

    def denied(arguments):
        try:
            check(arguments)
        except (ValueError, subprocess.SubprocessError, KeyboardInterrupt):
            return
        raise AssertionError("Unexpected launch")

    def sample(body, success, option="--card"):
        result = subprocess.run([*cmd, option], input=body, capture_output=True, timeout=40, cwd=work)
        assert not any(value in result.stderr for value in (os.fsencode(work), expected.encode(), b"Traceback"))
        if success:
            assert not result.returncode and not result.stderr
        else:
            assert result.returncode and not result.stdout and b"Bench check failed." in result.stderr
        return result.stdout

    def pipe(mode, deliver, interrupt=False):
        ipc = runpy.run_path(str(ROOT / "tests" / "receiver_checks.py"))
        banner = mode == ["--banner"]
        paired = mode == ["--paired"]
        # Generate the expected pixels before the live exchange. The receiver
        # has only 120 ms to write the entire frame, even on a cold first run.
        if deliver:
            raw = (ROOT / "fixtures" / "turn.bgra").read_bytes()
            frame = raw[1::4] + bytes([131]) * 10800 + bytes([122]) * 10800
            if mode:
                picture = subprocess.check_output([str(ROOT / "build" / "card"), "i420", "pixels"],
                                                  cwd=work, input=frame, timeout=10)
        with subprocess.Popen([*cmd, *mode], cwd=work, bufsize=0, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE) as proc:
            try:
                sender = ipc["Sender"](proc)
                sender.expect(b"listening paired 1\n" if paired else
                              b"listening banner 1\n" if banner else b"listening 1\n")
                if interrupt:
                    # The child has inherited the lock. Lose only this test's
                    # supervisor and verify that the orphan still excludes recovery.
                    proc.kill()
                    assert proc.wait(timeout=5) == -signal.SIGKILL
                try:
                    manage("recover", parent, expected)
                except BlockingIOError:
                    pass
                else:
                    raise AssertionError("Management succeeded during a supervised session")
                if deliver:
                    stamp = sender.ready()
                    sender.frame(frame)
                    if paired:
                        sender.expect(b"clear\n")
                        stamp = ipc["next_receipt"](sender)
                        sender.frame(frame)
                    sender.expect(b"bitmap\n")
                    if mode:
                        sender.expect((stamp + 1200).to_bytes(8, "big"))
                        sender.expect(picture)
                elif not banner:
                    sender.open()
                # The banner stream can end cleanly before the first image.
                end = b"F15B\x01\x02\0\0" + (1).to_bytes(8, "big") + bytes(24)
                sender.write(end if banner else ipc["record"](4))
                sender.expect(b"end\n")
                assert proc.wait(timeout=10) == (-signal.SIGKILL if interrupt else 0)
                for channel in (proc.stdout, proc.stderr):
                    assert select.select([channel], [], [], 5)[0] and not channel.read(1)
            finally:
                if proc.poll() is None:
                    proc.kill()

    def banner_exchange():
        # A separate consumer drives the supervised CLI through the installed
        # C++ SDK. Its verified pixels and BMW handback must clear a strike.
        client = work / "installed-banner-session"
        subprocess.run(["/usr/bin/c++", "-std=c++14", str(home / "banner_session.cpp"),
                        str(home / "libf15_carplay.a"), "-framework", "CoreFoundation",
                        "-framework", "CoreVideo", "-framework", "CoreMedia", "-framework", "VideoToolbox",
                        "-o", str(client)], cwd=work, check=True, timeout=60)
        report = target / ".f15-recovery" / "last-incident.json"
        previous = banner_record(report)
        with subprocess.Popen([*cmd, "--banner"], cwd=work, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE) as proc:
            try:
                trial = subprocess.run([str(client)], stdin=proc.stdout, stdout=proc.stdin,
                                       stderr=subprocess.DEVNULL, cwd=work, timeout=12)
                proc.stdin.close()
                receiver = proc.wait(timeout=5)
                if trial.returncode or receiver:
                    module = runpy.run_path(str(tool))
                    raise AssertionError(banner_diagnosis(module, trial.returncode,
                                                         previous, banner_record(report)))
                assert not proc.stdout.read(1) and not proc.stderr.read(1)
            finally:
                if proc.poll() is None:
                    proc.kill()

    status(0)
    with patch.object(subprocess, "run") as call:
        for incompatible in (patch.object(platform, "machine", return_value="unknown"),
                             patch.object(platform, "mac_ver", return_value=("13.6", (), ""))):
            with incompatible:
                denied(args)
                denied(args[1:])
        status(0)
        for bad in (args[:2], [*args, "--stream"], [*args, "--pixels", "--card"],
                    [*args, "--banner", "--pixels"], [*args[:2], "f" * 64]):
            denied(bad)
        for info in ({"format": 5, "paired_secondary": True}, {"format": 6},
                     {"format": 6, "paired_secondary": 1}, {"format": 6, "paired_secondary": False}):
            with patch.dict(check.__globals__, host_info=lambda _: info):
                denied([*args, "--paired"])
        for info in ({"format": 5, "checked_units": True}, {"format": 6},
                     {"format": 6, "checked_units": 1}, {"format": 6, "checked_units": False}):
            with patch.dict(check.__globals__, host_info=lambda _: info):
                for option in ("--card-metric", "--card-imperial", "--banner-metric", "--banner-imperial"):
                    denied([*args, option])
        status(0)
        call.assert_not_called()
        for option, tail, limit in (([], ["--stream", "--announce"], None),
                                    (["--pixels"], ["--pixels", "--announce"], None),
                                    (["--paired"], ["--paired", "--announce"], None),
                                    (["--banner"], ["--banner", "--announce"], None),
                                    (["--banner-metric"], ["--banner-metric", "--announce"], None),
                                    (["--banner-imperial"], ["--banner-imperial", "--announce"], None),
                                    (["--card-metric"], ["--pair-metric"], 30),
                                    (["--card-imperial"], ["--pair-imperial"], 30),
                                    (["--card"], ["--pair"], 30)):
            call.return_value.returncode = 0
            log = StringIO()
            with patch.object(sys, "argv", [str(tool), *args, *option]), redirect_stdout(log):
                runpy.run_path(str(tool), run_name="__main__")
            assert not log.getvalue()
            exe = "f15-card" if limit else "f15-receiver"
            assert call.call_args.args[0] == [str(home / exe), *tail, "--supervised"]
            assert call.call_args.kwargs["timeout"] == limit
            assert call.call_args.kwargs["env"] == {"PATH": "/usr/bin:/bin"}
            assert len(call.call_args.kwargs["pass_fds"]) == 1
        call.return_value.returncode = -9
        denied(args)
        status(1)
        call.return_value.returncode = 3
        assert check(args) is None
        assert check([*args, "--banner"]) is None
        status(1)
        call.side_effect = subprocess.TimeoutExpired("synthetic", 60)
        denied(args[1:])  # Compilation is not a launch.
        call.side_effect = [None, subprocess.TimeoutExpired("banner", 60)]
        denied(args[1:])  # The second compiler is also outside the guard.
        status(1)
        call.side_effect = KeyboardInterrupt
        denied([*args, "--banner"])
        status(2)
        call.side_effect = subprocess.TimeoutExpired("synthetic", 30)
        denied([*args, "--card"])
        status(3)
    assert manage("install", parent, expected, str(source)) == "ACTIVE"
    with patch.object(subprocess, "run") as call:
        denied(args)
        denied([*args, "--banner"])
        denied(args[1:])
        call.assert_not_called()
    status(3)
    assert manage("recover", parent, expected) == "RECOVERED"
    # A missing self-test proof is a failed attempt even after all pipe
    # exchanges. No raw child output must make it through the check.
    with patch.dict(check.__globals__, playback=lambda *a, **k: None), patch.object(subprocess, "run") as call:
        call.return_value.stdout = b"invalid"
        denied(args[1:])
        status(1)
    waze = runpy.run_path(str(ROOT / "tests" / "waze_cli.py"))
    header = waze["header"]()
    good = header + waze["banner"](split=True) * 2
    assert not sample(header + bytes(2 * waze["FRAME_SIZE"]), True)
    pipe([], False)
    pipe(["--banner"], False)
    status(1)
    try:
        banner_exchange()
    except subprocess.TimeoutExpired:
        raise AssertionError("Installed banner exchange timed out") from None
    except (OSError, subprocess.SubprocessError):
        raise AssertionError("Installed banner build or launch failed") from None
    status(0)
    sample(b"short", False)
    status(1)
    pipe(["--pixels"], True)
    status(0)
    sample(b"short", False)
    status(1)
    pipe(["--paired"], False)
    status(1)
    pipe(["--paired"], True)
    status(0)
    sample(b"short", False)
    status(1)
    assert not sample(good, True, "--card-imperial")
    status(1)
    waze["check_png"](sample(good, True, "--card-metric"), True)
    status(0)
    miles = header + waze["banner"](split=True, miles=True) * 2
    assert not sample(miles, True, "--card-metric")
    assert sample(miles, True, "--card-imperial").startswith(b"\x89PNG")
    waze["check_png"](sample(good, True), True)
    status(0)
    for n in (1, 2, 3):
        sample(b"stop", False)
        status(n)
    sample(good, False)
    status(3)
    assert manage("recover", parent, expected) == "RECOVERED"
    status(0)
    # A clean child exit cannot clear a reservation after its supervisor died.
    for n, mode in enumerate(([], ["--pixels"], ["--banner"]), 1):
        pipe(mode, False, interrupt=True)
        status(n)
    for option in ([], ["--pixels"], ["--card"], ["--banner"], ["--paired"]):
        denied([*args, *option])
    assert manage("recover", parent, expected) == "RECOVERED"
    status(0)
    print("Guard passed. Private receiver, banner replay, three failed starts, lock and recovery.")


def check_host_gate(source, work):
    """Even a matching manifest cannot turn a foreign build into a Mac receiver."""
    origin = work / "wrong-host"
    parent = work / "host-check"
    origin.mkdir(mode=0o700)
    parent.mkdir(mode=0o700)
    data = {n: (source / n).read_bytes() for n in RULES["FILES"]}
    meta = json.loads(data["build.json"])
    manage = RULES["manage"]
    check = runpy.run_path(str(PACK["CHECKER"]))["check"]
    invalid = [json.dumps({**meta, key: value}).encode() for key, value in (
        ("format", 5), ("format", 6.0), ("host", "other"), ("minimum", "13.0"),
        ("arch", "other"), ("vehicle", True), ("vehicle", 0), ("target", "other"))]
    invalid.append(b'{"vehicle":true,' + data["build.json"][1:])
    for metadata in invalid:
        data["build.json"] = metadata
        record = RULES["manifest"](data)
        for name, body in {**data, "manifest.json": record}.items():
            (origin / name).write_bytes(body)
        expected = sha256(record).hexdigest()
        args = [str(parent), expected]
        assert manage("install", *args, str(origin)) == "ACTIVE"
        with patch.object(subprocess, "run") as launch:
            for command in (args, ["--run", *args], ["--trial", str(origin), expected]):
                try:
                    check(command)
                except ValueError:
                    pass
                else:
                    raise AssertionError("Incompatible metadata accepted")
            launch.assert_not_called()
        assert manage("status", *args) == "READY 0/3"
        assert manage("remove", *args) == "REMOVED"


def check_runner(target, expected, checker, home, work, stream):
    # Measure the source and exercise the exact distributed copy separately.
    tool = PACK["CHECKER"]
    args = [str(target), expected]
    check_diagnostics(tool, args, work)
    with patch.object(sys, "argv", [str(tool), *args]):
        runpy.run_path(str(tool), run_name="__main__")
    for bad in ([], [str(target), "f" * 64], [*args, "--invalid", "test", "test"],
                [*args, "--stream", "--stream"], [*args, "--stream", "--backup", "file", "digest"]):
        with patch.object(sys, "argv", [str(tool), *bad]):
            try:
                runpy.run_path(str(tool), run_name="__main__")
            except SystemExit as exc:
                assert "Bench check failed" in str(exc)
            else:
                raise AssertionError("Invalid self-test invocation")
    # A synthetic archive cannot actually match the published dashboard.
    # Exercise that refusal before compiling the client, then supply a
    # synthetic reference only within the installed checker's test module.
    fixture = runpy.run_path(str(ROOT / "tests" / "bench_preflight.py"))
    sample = work / "private-example.zip"
    sample.write_bytes(fixture["pack"](fixture["fixture"]()))
    digest = sha256(sample.read_bytes()).hexdigest()
    request = [*args, "--backup", str(sample), digest]
    original = runpy.run_path
    runner = original(str(tool))["check"]
    def simulated(path):
        module = original(path)
        if Path(path).name == "bench_preflight.py":
            module["main"].__globals__["REFERENCE"] = fixture["SYNTHETIC"]
        return module
    with patch.object(subprocess, "run") as launch:
        for checksum, code in ((digest, 1), ("f" * 64, 2)):
            log = StringIO()
            with redirect_stdout(log):
                try:
                    runner([*request[:-1], checksum])
                except ValueError:
                    assert log.getvalue() == fixture["EXPECTED"][code] + "\n"
                else:
                    raise AssertionError("Unverified transfer accepted")
        launch.assert_not_called()
    log = StringIO()
    with patch.object(runpy, "run_path", simulated), redirect_stdout(log):
        runner(request)
    assert log.getvalue() == fixture["EXPECTED"][0] + "\n"
    assert sha256(sample.read_bytes()).hexdigest() == digest
    # Check flag handling independently of the timed run below. Neither
    # the receiver nor the owner receives the private path or its digest.
    log = StringIO()
    with patch.object(runpy, "run_path", simulated), redirect_stdout(log), \
            patch.object(sys, "argv", [str(tool), *request, "--stream"]), \
            patch.object(subprocess, "Popen") as start, patch.object(subprocess, "run") as launch:
        proc = start.return_value.__enter__.return_value
        proc.wait.return_value = 0
        proc.stdout.read.return_value = b""
        launch.return_value.stdout = b"F15 card passed.\n"
        original(str(tool), run_name="__main__")
        assert log.getvalue().startswith(fixture["EXPECTED"][0] + "\nMac bench passed.")
        assert "Provider stream passed." in log.getvalue()
        assert BANNER_PASSED in log.getvalue().splitlines()
        assert PAIRED_PASSED in log.getvalue().splitlines()
        assert start.call_count == 7 and launch.call_count == 10
        assert "-DF15_TEST_COREVIDEO" in launch.call_args_list[0].args[0]
        compiler = launch.call_args_list[1].args[0]
        assert compiler[:3] == ["/usr/bin/c++", "-std=c++14", str(home / "banner_session.cpp")]
        assert compiler[3] == str(home / "libf15_carplay.a")
        assert compiler[4:7] == ["-include", str(home / "f15_banner_provider.h"), "-Wl,-u,_f15_banner_provider_open"]
        assert compiler[7:-1] == launch.call_args_list[0].args[0][6:-1]
        assert all("pass_fds" not in c.kwargs for c in launch.call_args_list[:2])
        assert all(str(sample) not in str(c) and digest not in str(c)
                   for c in start.call_args_list + launch.call_args_list)
        exchanges = launch.call_args_list[2:-1]
        assert [c.args[0][1:] for c in exchanges] == [
            ["end"], ["factory"], ["yield"], ["end", "stream"], ["factory", "stream"], [], ["paired"]]
        assert [c.kwargs["timeout"] for c in launch.call_args_list[2:]] == [7, 7, 7, 45, 45, 12, 7, 15]
        assert start.call_args_list[-2].args[0] == [str(home / "f15-receiver"), "--banner", "--announce"]
        assert start.call_args.args[0] == [str(home / "f15-receiver"), "--paired", "--announce"]
        assert exchanges[-2].args[0] == [compiler[-1]]
        assert exchanges[-1].kwargs["stdin"] is proc.stdout and exchanges[-1].kwargs["stdout"] is proc.stdin
        locks = {c.kwargs["pass_fds"] for c in start.call_args_list + launch.call_args_list[2:]}
        assert len(locks) == 1 and len(locks.pop()) == 1
        assert launch.call_args.args[0] == [str(home / "f15-card"), "--self-test"]
    session = runpy.run_path(str(tool))["test_session"]
    with patch.object(subprocess, "Popen") as start:
        child = start.return_value.__enter__.return_value
        child.poll.return_value = None
        with patch.object(subprocess, "run", side_effect=subprocess.TimeoutExpired("synthetic", 7)):
            try:
                session("fake", "test", "end", {})
            except subprocess.TimeoutExpired:
                child.kill.assert_called_once_with()
            else:
                raise AssertionError("Missing timeout")
    if stream:
        # A partial extraction must never print the local working path.
        incomplete = work / "incomplete-private-copy"
        incomplete.mkdir(mode=0o700)
        alone = incomplete / "bench_check.py"
        alone.write_bytes(checker.read_bytes())
        failure = subprocess.run([sys.executable, "-I", "-B", str(alone), *args],
                                 cwd=work, text=True, capture_output=True, timeout=10)
        assert failure.returncode != 0 and not failure.stdout
        assert failure.stderr.startswith("Bench check failed.") and "Traceback" not in failure.stderr
        assert str(work) not in failure.stderr and incomplete.name not in failure.stderr
        command = [sys.executable, "-I", "-B", str(checker), *args]
        refused = subprocess.run([*command, "--backup", str(sample), digest], cwd=work, text=True,
                                 capture_output=True, timeout=15)
        assert refused.returncode != 0 and refused.stdout == fixture["EXPECTED"][1] + "\n"
        assert refused.stderr.startswith("Bench check failed.") and "Traceback" not in refused.stderr
        assert str(sample) not in refused.stderr and digest not in refused.stderr
        result = subprocess.run([*command, "--stream"], cwd=work, text=True, capture_output=True, timeout=170)
        assert result.returncode == 0, session_summary(result)
        assert result.stdout.startswith("Mac bench passed.") and not result.stderr
        assert "Provider stream passed. 300 I420 and 300 H.264" in result.stdout
        assert BANNER_PASSED in result.stdout.splitlines()
        assert PAIRED_PASSED in result.stdout.splitlines()
        probe = home / "receiver_check.c"
        original = probe.read_bytes()
        probe.write_bytes(original + b"\n")
        try:
            result = subprocess.run(command, cwd=work, text=True, capture_output=True, timeout=10)
            assert result.returncode != 0 and not result.stdout and "Bench check failed" in result.stderr
        finally:
            probe.write_bytes(original)
        # Also run the pure C path from a C++98 caller without Apple frameworks.
        compare = work / "echo-check.o"
        legacy = work / "old-client"
        subprocess.run(["c++", "-std=c++98", "-x", "c++", "-Werror", "-Wall", "-Wextra",
                        "-pedantic-errors", "-c", str(probe), "-o", str(compare)], check=True)
        subprocess.run(["c++", str(compare), str(home / "libf15_carplay.a"), "-o", str(legacy)], check=True)
        for reason in ("end", "factory", "yield"):
            session(home / "f15-receiver", legacy, reason, {"cwd": work})


def check_setup_lock(parent, expected, fallback, work):
    """Try another managed rollback during preflight and each compiler invocation."""
    run = subprocess.run
    load = runpy.run_path
    check = load(str(PACK["CHECKER"]))["check"]
    attempts = []

    def competing_rollback(stage):
        conflict = run([sys.executable, "-I", "-B", str(PACK["INSTALLER"]), "rollback", parent, fallback],
                       cwd=work, capture_output=True, timeout=15)
        assert conflict.returncode == 2 and conflict.stdout.startswith(b"REFUSED ") and not conflict.stderr
        attempts.append(stage)

    def preflight(args):
        competing_rollback("preflight")
        return 0

    def installed(path):
        return {"main": preflight} if Path(path).name == "bench_preflight.py" else load(path)

    def compile_client(command, **kwargs):
        competing_rollback(command[0])
        if command[0] == "/usr/bin/c++":
            raise subprocess.TimeoutExpired("synthetic", 60)

    with patch.object(runpy, "run_path", installed), patch.object(subprocess, "run", side_effect=compile_client):
        try:
            check([parent, expected, "--backup", "synthetic", "0" * 64])
        except subprocess.TimeoutExpired:
            pass
        else:
            raise AssertionError("Unexpected launch after setup failed")
    assert attempts == ["preflight", "/usr/bin/cc", "/usr/bin/c++"]
    assert RULES["manage"]("status", parent, expected) == "READY 0/3"


def check_rehearsal(work, execute, upgrade, prior):
    """Keep the real selector, supervision and preflight. Simulate only the native sessions."""
    _, parent, old, source, expected = upgrade
    rehearsal = ["--rehearse", str(prior), old, source, expected]
    load = runpy.run_path
    fixture = load(str(ROOT / "tests" / "bench_preflight.py"))
    data = fixture["fixture"]()
    archives = fixture["originals"](data)
    transfer = fixture["pack"](data)
    paths = [work / name for name in ("transfer.zip", "Core.zip", "Layouts.zip", "Theme.zip")]
    for path, body in zip(paths, (transfer, *archives)):
        path.write_bytes(body)
    digest = sha256(transfer).hexdigest()
    backup = ["--backup", str(paths[0]), digest, "--originals", *map(str, paths[1:])]
    checks, actions = [], []
    intervene = False
    supports_originals = True

    def observe(command, root, active, *args, **kwargs):
        actions.append((command, root, active, kwargs.get("expected_active")))
        if intervene and command == "rollback":
            # Another switch wins between the final check and rollback.
            assert RULES["manage"]("rollback", root, old) == "ACTIVE"
        return RULES["manage"](command, root, active, *args, **kwargs)

    def simulated(path, **kwargs):
        module = load(path, **kwargs)
        if Path(path).name == "bench_install.py":
            module["manage"] = observe
        if Path(path).name == "bench_preflight.py":
            checks.append(Path(path).parent)
            module["main"].__globals__["REFERENCE"] = fixture["SYNTHETIC"]
            if not supports_originals:
                del module["originals"]
        return module

    with patch.object(runpy, "run_path", simulated), patch.object(subprocess, "Popen") as start, \
            patch.object(subprocess, "run") as call:
        child = start.return_value.__enter__.return_value
        child.wait.return_value = 0
        child.stdout.read.return_value = b""
        call.return_value.stdout = b"F15 card passed.\n"
        for bad in (rehearsal[:-1], [*rehearsal[:-1], old], [*rehearsal[:-1], "invalid"],
                    [*rehearsal, *backup[3:]], [*rehearsal, *backup[:-1]],
                    [*rehearsal, *backup[:3], "--invalid", *backup[4:]], [parent, old, *backup]):
            execute(bad)
        assert not checks and not actions
        # A bad original may never silently downgrade to a transfer-only check.
        for mode in (["--trial", source, expected], upgrade):
            assert execute([*mode, *backup[:-1], backup[-2]]) == fixture["EXPECTED"][2] + "\n"
        local = work / "local-check"
        local.mkdir(mode=0o700)
        assert RULES["manage"]("install", str(local), expected, source) == "ACTIVE"
        request = [str(local), expected, *backup]
        supports_originals = False
        assert not execute(request)
        call.assert_not_called()
        start.assert_not_called()
        supports_originals = True
        log = StringIO()
        with redirect_stdout(log):
            assert load(str(PACK["CHECKER"]))["check"](request) == (False, None, True, True)
        assert log.getvalue() == fixture["ORIGINAL_MATCH"] + "\n"
        assert RULES["manage"]("remove", str(local), expected) == "REMOVED"
        call.reset_mock()
        start.reset_mock()
        actions.clear()
        checks.clear()
        report = execute([*rehearsal, *backup, "--stream"], "REHEARSAL_PASSED")
        assert report.splitlines()[0] == fixture["ORIGINAL_MATCH"]
        assert "The long stream ran once in the isolated candidate trial." in report
        root, stage = [where for verb, where, _, before in actions if verb == "install" and before is None]
        assert root != stage and parent not in (root, stage)
        assert checks == [Path(stage) / RULES["APP"] / expected]
        assert [(verb, active, before) for verb, where, active, before in actions if where == root] == [
            ("install", old, None), ("status", old, None), ("verify", old, None),
            ("install", expected, old), ("verify", expected, None), ("status", expected, None),
            ("rollback", old, expected), ("verify", old, None), ("status", old, None),
            ("remove", expected, None), ("remove", old, None)]
        runs = [Path(c.args[0][0]).parent for c in start.call_args_list]
        app = Path(root) / RULES["APP"]
        assert runs == [app / old] * 4 + checks * 7 + [app / expected] * 5 + [app / old] * 4
        assert not Path(root).exists() and not Path(stage).exists()
        for value in (digest, old, expected, *map(str, paths)):
            assert value not in report
        for value in (digest, *map(str, paths)):
            assert all(value not in str(c) for c in start.call_args_list + call.call_args_list)
        assert "Provider stream" not in execute(rehearsal, "REHEARSAL_PASSED")
        intervene = True
        execute(rehearsal)
        assert actions[-1][0] == "rollback" and not Path(actions[-1][1]).exists()
    assert [p.read_bytes() for p in paths] == [transfer, *archives]


def check_candidate(checker, source, expected, work, stream):
    """A real trial, failed candidates and an intervening operator switch."""
    root = work / "upgrades"
    root.mkdir(mode=0o700)
    parent = str(root)
    manage = RULES["manage"]
    app = root / RULES["APP"]
    tool = PACK["CHECKER"]
    legacy = runpy.run_path(str(tool))["check"]

    def predecessor(version, inventory):
        prior = work / f"retained-{version}"
        prior.mkdir(mode=0o700)
        retained = {name: (source / name).read_bytes() for name in inventory}
        meta = json.loads(retained["build.json"])
        meta["format"] = version
        meta.pop("paired_secondary")
        meta.pop("checked_units")
        retained["build.json"] = json.dumps(meta).encode()
        retained["manifest.json"] = RULES["manifest"](retained)
        for key, body in retained.items():
            (prior / key).write_bytes(body)
        digest = sha256(retained["manifest.json"]).hexdigest()
        assert manage("install", parent, digest, str(prior)) == "ACTIVE"
        # The synthetic old payloads have real file inventories. Do not rely
        # on the executables from the current kit to simulate old behavior.
        with patch.object(subprocess, "run") as call:
            call.return_value.stdout = b"F15 card passed.\n"
            call.return_value.returncode = 0
            log = StringIO()
            with patch.object(sys, "argv", [str(tool), parent, digest]), redirect_stdout(log), \
                    patch.object(subprocess, "Popen") as start:
                child = start.return_value.__enter__.return_value
                child.wait.return_value = 0
                child.stdout.read.return_value = b""
                runpy.run_path(str(tool), run_name="__main__")
            assert "Mac bench passed." in log.getvalue()
            assert (BANNER_PASSED in log.getvalue()) == (version == 5)
            assert PAIRED_PASSED not in log.getvalue()
            assert start.call_count == (4 if version == 5 else 3)
            assert call.call_count == {2: 4, 4: 5, 5: 7}[version]
            assert all("f15_banner_provider" not in str(c) for c in call.call_args_list)
            call.reset_mock()
            unsupported = {2: ("--banner", "--card"), 4: ("--banner",), 5: ()}[version]
            for mode in (*unsupported, "--paired", "--card-metric", "--banner-imperial"):
                try:
                    legacy(["--run", parent, digest, mode])
                except ValueError:
                    continue
                raise AssertionError("Unsupported legacy launch mode")
            call.assert_not_called()
            if version >= 4:
                modes = [[], ["--pixels"], ["--card"]]
                if version == 5:
                    modes.append(["--banner"])
                for mode in modes:
                    assert legacy(["--run", parent, digest, *mode]) is None
                    assert call.call_args.args[0][-1] == "--supervised"
            assert manage("status", parent, digest) == "READY 0/3"
        return prior, digest

    _, pipes = predecessor(2, RULES["PIPE_FILES"])
    prior, card = predecessor(4, RULES["CARD_FILES"])
    prior_stream, old = predecessor(5, RULES["STREAM_FILES"])
    check_setup_lock(parent, old, card, work)
    trial = ["--trial", str(source), expected]
    upgrade = ["--upgrade", parent, old, str(source), expected]
    before = (app / RULES["MARKER"]).stat().st_ino

    def unchanged():
        assert manage("verify", parent, old) == "VERIFIED"
        assert (app / RULES["MARKER"]).stat().st_ino == before
        assert not (app / expected).exists()

    def execute(args, status=None):
        log = StringIO()
        with patch.object(sys, "argv", [str(tool), *args]), redirect_stdout(log):
            try:
                runpy.run_path(str(tool), run_name="__main__")
            except SystemExit as exc:
                assert status is None and "Bench check failed." in str(exc)
                assert str(work) not in str(exc) and "passed" not in log.getvalue()
            else:
                assert status is not None and log.getvalue().splitlines()[-1] == status
                assert BANNER_PASSED in log.getvalue().splitlines()
                assert PAIRED_PASSED in log.getvalue().splitlines()
        return log.getvalue()

    check_rehearsal(work, execute, upgrade, prior_stream)
    unchanged()
    with patch.object(subprocess, "run") as launch:
        for bad in (trial[:2], upgrade[:4], [*trial, "--bad"], [*upgrade[:2], expected, *trial[1:]],
                    [*upgrade[:2], "3" * 64, *trial[1:]], [*upgrade[:-1], "4" * 64],
                    ["--trial", str(prior), card], ["--trial", str(prior_stream), old]):
            execute(bad)
            unchanged()
        with patch.object(platform, "machine", return_value="unknown"):
            execute(upgrade)
        read_script = Path.read_bytes
        for path in (tool, PACK["INSTALLER"]):
            def mismatched(p):
                return read_script(p) + (b"\n" if p == path else b"")
            with patch.object(Path, "read_bytes", mismatched):
                execute(upgrade)
        launch.assert_not_called()
    # No compiler, decoder or backup error may change the selected build.
    with patch.object(subprocess, "run", side_effect=subprocess.TimeoutExpired("synthetic", 60)):
        execute(upgrade)
    unchanged()
    # A banner timeout occurs after the short secondary routes. There must
    # be no promotion, permanent strike or success receipt from this trial.
    replies = [None] * 5 + [subprocess.TimeoutExpired("banner", 12)]
    with patch.object(subprocess, "Popen") as start, patch.object(subprocess, "run", side_effect=replies):
        child = start.return_value.__enter__.return_value
        child.wait.return_value = 0
        child.stdout.read.return_value = b""
        execute(upgrade)
        assert start.call_args.args[0][1:] == ["--banner", "--announce"]
    unchanged()
    assert manage("status", parent, old) == "READY 0/3"
    execute([*upgrade, "--backup", str(work / "private-example.zip"), "d" * 64])
    unchanged()
    execute(trial, "TRIAL_PASSED")
    unchanged()

    runner = runpy.run_path(str(tool))["check"]
    probe = source / "receiver_check.c"
    original = probe.read_bytes()

    def replace_after_trial(*_args):
        probe.write_bytes(original + b"\n")
        return True, True

    try:
        with patch.dict(runner.__globals__, exercise=replace_after_trial):
            try:
                runner(upgrade)
            except ValueError:
                unchanged()
            else:
                raise AssertionError("A changed candidate was activated")
    finally:
        probe.write_bytes(original)

    def switch_while_testing(*_args):
        assert manage("install", parent, expected, str(source)) == "ACTIVE"
        return True, True

    # Model another successful operator taking over after the initial check.
    # The original trial must never claim or undo the other operator's switch.
    with patch.dict(runner.__globals__, exercise=switch_while_testing):
        try:
            runner(upgrade)
        except ValueError:
            assert manage("verify", parent, expected) == "VERIFIED"
        else:
            raise AssertionError("A stale promotion succeeded")
    assert manage("rollback", parent, old) == "ACTIVE"
    assert manage("remove", parent, expected) == "REMOVED"
    execute(upgrade, "UPGRADE_ACTIVE")
    assert manage("verify", parent, expected) == "VERIFIED"
    assert manage("rollback", parent, old) == "ACTIVE"
    assert manage("verify", parent, old) == "VERIFIED"
    if stream:
        # Also exercise a direct upgrade from format 4 using the distributed
        # script with a relative source directory. Retain both predecessors.
        assert manage("rollback", parent, card) == "ACTIVE"
        completed = subprocess.run([sys.executable, "-I", "-B", str(checker), "--upgrade", parent,
                                    card, "payload", expected], cwd=checker.parent, text=True,
                                   capture_output=True, timeout=100, check=True)
        assert completed.stdout.splitlines()[-1] == "UPGRADE_ACTIVE" and not completed.stderr
        assert manage("verify", parent, expected) == "VERIFIED"
        assert manage("rollback", parent, card) == "ACTIVE"
        assert manage("verify", parent, card) == "VERIFIED"
        assert manage("rollback", parent, old) == "ACTIVE"
    assert manage("remove", parent, expected) == "REMOVED"
    assert manage("remove", parent, pipes) == "REMOVED"
    assert manage("remove", parent, card) == "REMOVED"
    assert manage("remove", parent, old) == "REMOVED"
    assert not list(root.iterdir())
    print("Candidate checks passed. Verified trial, refused stale switch, upgraded and rolled back.")


def check_native_rehearsal(checker, source, expected, work):
    """Run the exact packaged CLI and both real receivers, without an old binary download."""
    # A documentation-only change gives the first selection a distinct digest.
    # This exercises the full lifecycle, not compatibility with an old executable.
    prior = work / "earlier payload"
    prior.mkdir(mode=0o700)
    items = {name: (source / name).read_bytes() for name in RULES["FILES"]}
    items["BENCH_INSTALL.md"] += b"\nSynthetic rehearsal predecessor.\n"
    items["manifest.json"] = RULES["manifest"](items)
    for name, body in items.items():
        (prior / name).write_bytes(body)
    previous = sha256(items["manifest.json"]).hexdigest()
    assert previous != expected
    done = subprocess.run([sys.executable, "-I", "-B", str(checker), "--rehearse",
                           str(prior), previous, "payload", expected],
                          cwd=checker.parent, text=True, capture_output=True, timeout=180)
    assert done.returncode == 0 and not done.stderr, (done.returncode, done.stderr)
    lines = done.stdout.splitlines()
    assert lines[-1] == "REHEARSAL_PASSED"
    assert BANNER_PASSED in lines and PAIRED_PASSED in lines
    assert not any(value in done.stdout for value in (str(work), previous, expected, "OFFLINE_MATCH"))
    assert {p.name: p.read_bytes() for p in prior.iterdir()} == items
    print("Native Mac rehearsal passed. Two manifests, real playback, guarded rollback and cleanup.")


def check_install(archive, *, stream):
    arch, expected, raw = PACK["assemble"]()
    assert raw == archive.read_bytes()
    with tempfile.TemporaryDirectory(prefix="f15-installed-") as tmp:
        base = Path(tmp).resolve()
        target, extracted, work = base / "private", base / "delivery", base / "tests"
        for folder in (target, extracted, work):
            folder.mkdir(mode=0o700)
        prefix = "f15-bench/"
        expected_files = {"payload/" + name for name in (*RULES["FILES"], "manifest.json")}
        expected_files.update(("bench_install.py", "bench_check.py"))
        with zipfile.ZipFile(BytesIO(raw)) as z:
            assert z.testzip() is None
            assert sorted(z.namelist()) == sorted(prefix + name for name in expected_files)
            (extracted / "payload").mkdir(mode=0o700)
            for name in expected_files:
                info = z.getinfo(prefix + name)
                assert info.external_attr >> 16 == 0o100600
                (extracted / name).write_bytes(z.read(info))
        installer = extracted / "bench_install.py"
        checker = extracted / "bench_check.py"
        assert installer.read_bytes() == PACK["INSTALLER"].read_bytes()
        assert checker.read_bytes() == PACK["CHECKER"].read_bytes()
        source = extracted / "payload"
        home = target / RULES["APP"] / expected

        def command(verb, wanted):
            extra = [str(source)] if verb == "install" else []
            done = subprocess.run([sys.executable, "-I", "-B", str(installer), verb, str(target), *extra, expected],
                                  cwd=work, text=True, capture_output=True, timeout=20)
            assert done.returncode == 0 and done.stdout.strip() == wanted and not done.stderr, (verb, done.returncode)

        (target / "unrelated").write_bytes(b"untouched")
        command("install", "ACTIVE")
        command("verify", "VERIFIED")
        command("install", "ACTIVE")
        for base_dir in (source, home):
            for name in ("f15-card", "f15-receiver"):
                subprocess.run(["/usr/bin/codesign", "--verify", "--strict", "--all-architectures", base_dir / name],
                               check=True, timeout=15, capture_output=True)
        metadata = json.loads((home / "build.json").read_text())
        assert metadata["arch"] == arch and metadata["vehicle"] is False
        assert metadata["format"] == json.loads((home / "manifest.json").read_text())["format"] == 6
        assert metadata["paired_secondary"] is True and metadata["checked_units"] is True
        assert 4096 < (home / "manifest.json").stat().st_size <= 5120
        # A local release must not send readers to different code on main.
        guide = (home / "BENCH_INSTALL.md").read_text()
        assert all(f"]({name})" in guide for name in ("BANNER_PROVIDER.md", "handover.html", "startup.html"))
        provider = (home / "BANNER_PROVIDER.md").read_text()
        assert "](f15_banner_provider.h)" in provider
        assert "matching source `tests/banner_provider.c" in provider
        waze = (home / "WAZE_F15.md").read_text()
        assert "matching source `docs/WINDOW_REVIEW.md" in waze
        assert "matching source `src/f15_delivery.c" in waze
        assert all("bmw-f15-waze-hud/blob/main/" not in doc.read_text()
                   for doc in home.glob("*.md"))
        assert len(RULES["FILES"]) == 46
        assert {file.name for file in home.iterdir() if file.stat().st_mode & 0o111} == {"f15-receiver", "f15-card"}
        for folder, files in (("tools", ("startup_model.py", "banner_evidence.py")),
                              ("src", ("f15_card_stream.h", "f15_banner_provider.h")),
                              ("docs", ("handover.html", "startup.html")),
                              ("tests", ("banner_session.cpp", "banner_fixture.hpp"))):
            for name in files:
                assert (home / name).read_bytes() == (ROOT / folder / name).read_bytes()
        assert (home / "f15_card.h").read_bytes() == (ROOT / "src" / "f15_card.h").read_bytes()
        for prefix, directory, names in (("F15", "f15", ("LICENSE", "NOTICE")),
                                         ("WAZE", "ftojke", ("LICENSE", "NOTICE", "FONT-LICENSE"))):
            for name in names:
                assert (home / (prefix + "-" + name)).read_bytes() == (ROOT / "vendor" / directory / name).read_bytes()
        assert (home / "bench_preflight.py").read_bytes() == (ROOT / "tools" / "bench_preflight.py").read_bytes()
        assert (home / "f15_provider.h").read_bytes() == (ROOT / "src" / "f15_provider.h").read_bytes()
        assert metadata["installer_sha256"] == sha256(installer.read_bytes()).hexdigest()
        assert metadata["checker_sha256"] == sha256(checker.read_bytes()).hexdigest()
        assert metadata["vendor_inventory_sha256"] == sha256((ROOT / "vendor/origins.json").read_bytes()).hexdigest()
        for guide in home.glob("*.md"):
            for dest in re.findall(r"\]\(([^)]+)\)", guide.read_text()):
                if dest.startswith("https://"):
                    continue
                name, separator, anchor = dest.partition("#")
                document = home / name if name else guide
                assert document.parent == home and document.is_file(), (guide.name, dest)
                if separator:
                    titles = re.findall(r"^#{1,6} (.+)$", document.read_text(), re.M)
                    anchors = {re.sub(r"[^\w -]", "", t.lower()).replace(" ", "-") for t in titles}
                    assert anchor in anchors, (guide.name, dest)
        assert (home / "cockpit.html").read_bytes() == (ROOT / "docs" / "cockpit.html").read_bytes()
        clusterhud = ROOT / "vendor" / "clusterhud"
        credits = (clusterhud / "LICENSE").read_bytes() + b"\n" + (clusterhud / "NOTICE").read_bytes()
        assert (home / "CLUSTERHUD-LICENSE").read_bytes() == credits
        assert (home / "SOURCES.md").read_text().count("](CLUSTERHUD-LICENSE)") == 2
        assert escape(credits.decode(), quote=False) in (home / "cockpit.html").read_text()
        receiver = home / "f15-receiver"
        runpy.run_path(str(ROOT / "tests" / "run.py"))["check_imports"](receiver)
        version = subprocess.check_output([str(receiver), "--version"], cwd=work, timeout=10)
        assert version.decode() == "f15-receiver 1 " + metadata["build"] + " macOS bench\n"
        card = home / "f15-card"
        runpy.run_path(str(ROOT / "tests" / "run.py"))["check_imports"](card)
        assert subprocess.check_output([str(card), "--version"], cwd=work, timeout=10).decode() == (
            "f15-card 1 " + metadata["build"] + " macOS bench\n")
        check_host_gate(source, work)
        check_supervision(checker, source, target, expected, home, work)
        check_runner(target, expected, checker, home, work, stream)
        check_candidate(checker, source, expected, work, stream)
        if stream:
            check_sdk(home, work)
            check_timing_labels(home, work)
            check_native_rehearsal(checker, source, expected, work)
            checks = runpy.run_path(str(ROOT / "tests" / "receiver_checks.py"))
            (work / "pipes").mkdir()
            checks["run"](ROOT / "build", work / "pipes", receiver)
        command("verify", "VERIFIED")
        command("remove", "REMOVED")
        command("remove", "ABSENT")
        assert list(target.iterdir()) == [target / "unrelated"]
        assert (target / "unrelated").read_bytes() == b"untouched"
    print("Installed Mac bench passed. Verified archive, build ID, private activation and clean removal.")


if __name__ == "__main__":
    check_install(check_script(), stream="--stream" in sys.argv)
