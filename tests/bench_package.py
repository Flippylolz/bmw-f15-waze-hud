"""Verify the ZIP, test a real disposable install and consume the installed SDK."""
from contextlib import redirect_stdout
from hashlib import sha256
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import platform
import re
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "bench_package.py"
PACK = runpy.run_path(str(SCRIPT))
RULES = PACK["RULES"]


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
    # No modified native data or stale cockpit can pass through the packager.
    for target, suffix in (("cockpit.html", b""), ("f15-receiver", b"__asan_"),
                           ("libf15_carplay.a", b"/private/var/"), (archive.name, b"other")):
        def altered(file):
            body = original(file)
            if file.name == target:
                return body + suffix if suffix else b"old"
            return body

        with patch.dict(PACK["package"].__globals__, read=altered):
            try:
                PACK["package"]()
            except ValueError:
                continue
            raise AssertionError("Invalid input accepted")
    return archive


def check_sdk(home, work):
    # Compile fresh consumers using only the verified flat header inventory.
    for cxx in (False, True):
        caller = work / "caller.o"
        language = ["c++", "-x", "c++", "-std=c++98"] if cxx else ["cc", "-std=c99"]
        subprocess.run([*language, "-Wall", "-Wextra", "-Werror", "-pedantic-errors", "-I", str(home),
                        "-c", str(ROOT / "tests" / "carplay_host.c"), "-o", str(caller)], cwd=work, check=True)
        executable = work / "client"
        subprocess.run(["c++", str(caller), str(home / "libf15_carplay.a"), "-o", str(executable)],
                       cwd=work, check=True)
        subprocess.run([str(executable)], cwd=work, check=True)


def session_summary(result):
    # Never include the command line, package path, output or transfer digest
    # in an assertion. Only the generated labels are useful to a reviewer.
    code = re.fullmatch(r"Bench check failed\. Synthetic session (smoke|stream) (end|factory|yield) "
                        r"(eof|handshake|timer|pipe|expiry|pixels|protocol|client|timeout|launch|receiver) "
                        r"(setup|source|clock|input|decode|encode|render|output|display|shutdown|unknown)\n",
                        result.stderr)
    if code:
        return "Synthetic exchange stopped. " + " ".join(code.groups())
    return "Mac check failed, exit " + str(result.returncode)


def check_diagnostics(tool, args, work):
    module = runpy.run_path(str(tool))
    playback = module["playback"]
    prefix = "Bench check failed. Synthetic session "
    settings = {"cwd": work}
    folder = work / ".f15-recovery"
    folder.mkdir(mode=0o700)
    path = folder / "last-incident.json"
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
    # The installed CLI gets a static stage even when there is no report.
    with patch.object(sys, "argv", [str(tool), *args]), patch.object(subprocess, "Popen") as start, \
            patch.object(subprocess, "run", side_effect=[None, subprocess.CalledProcessError(10, private)]):
        start.return_value.__enter__.return_value.poll.return_value = None
        try:
            runpy.run_path(str(tool), run_name="__main__")
        except SystemExit as exc:
            assert str(exc) == prefix + "smoke end eof unknown"
        else:
            raise AssertionError("Unexpected CLI success")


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
        original(str(tool), run_name="__main__")
        assert log.getvalue().startswith(fixture["EXPECTED"][0] + "\nMac bench passed.")
        assert "Provider stream passed." in log.getvalue()
        assert start.call_count == 5 and launch.call_count == 6
        assert "-DF15_TEST_COREVIDEO" in launch.call_args_list[0].args[0]
        assert all(str(sample) not in str(c) and digest not in str(c)
                   for c in start.call_args_list + launch.call_args_list)
        assert [c.args[0][1:] for c in launch.call_args_list[1:]] == [
            ["end"], ["factory"], ["yield"], ["end", "stream"], ["factory", "stream"]]
        assert [c.kwargs["timeout"] for c in launch.call_args_list[1:]] == [7, 7, 7, 45, 45]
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


def check_candidate(checker, source, expected, work, stream):
    """A real trial, failed candidates and an intervening operator switch."""
    root = work / "upgrades"
    prior = work / "old-kit"
    for folder in (root, prior):
        folder.mkdir(mode=0o700)
    # Keep a version 2 rollback build. Only the format 3 candidate will run.
    retained = {name: (source / name).read_bytes() for name in RULES["PIPE_FILES"]}
    meta = json.loads(retained["build.json"])
    meta["format"] = 2
    retained["build.json"] = json.dumps(meta).encode()
    retained["manifest.json"] = RULES["manifest"](retained)
    for key, body in retained.items():
        (prior / key).write_bytes(body)
    old = sha256(retained["manifest.json"]).hexdigest()
    parent = str(root)
    manage = RULES["manage"]
    assert manage("install", parent, old, str(prior)) == "ACTIVE"
    app = root / RULES["APP"]
    before = (app / RULES["MARKER"]).stat().st_ino
    tool = PACK["CHECKER"]
    trial = ["--trial", str(source), expected]
    upgrade = ["--upgrade", parent, old, str(source), expected]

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

    with patch.object(subprocess, "run") as launch:
        for bad in (trial[:2], upgrade[:4], [*trial, "--bad"], [*upgrade[:2], expected, *trial[1:]],
                    [*upgrade[:2], "3" * 64, *trial[1:]], [*upgrade[:-1], "4" * 64],
                    ["--trial", str(prior), old]):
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
    execute([*upgrade, "--backup", str(work / "private-example.zip"), "d" * 64])
    unchanged()
    execute(trial, "TRIAL_PASSED")
    unchanged()

    runner = runpy.run_path(str(tool))["check"]
    probe = source / "receiver_check.c"
    original = probe.read_bytes()

    def replace_after_trial(*_args):
        probe.write_bytes(original + b"\n")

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
        return "VERIFIED"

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
        # Also run the distributed script with a relative source directory.
        completed = subprocess.run([sys.executable, "-I", "-B", str(checker), "--upgrade", parent,
                                    old, "payload", expected], cwd=checker.parent, text=True,
                                   capture_output=True, timeout=100, check=True)
        assert completed.stdout.splitlines()[-1] == "UPGRADE_ACTIVE" and not completed.stderr
        assert manage("verify", parent, expected) == "VERIFIED"
        assert manage("rollback", parent, old) == "ACTIVE"
    assert manage("remove", parent, expected) == "REMOVED"
    assert manage("remove", parent, old) == "REMOVED"
    assert not list(root.iterdir())
    print("Candidate checks passed. Verified trial, refused stale switch, upgraded and rolled back.")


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
        metadata = json.loads((home / "build.json").read_text())
        assert metadata["arch"] == arch and metadata["vehicle"] is False
        assert metadata["format"] == json.loads((home / "manifest.json").read_text())["format"] == 3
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
        receiver = home / "f15-receiver"
        runpy.run_path(str(ROOT / "tests" / "run.py"))["check_imports"](receiver)
        version = subprocess.check_output([str(receiver), "--version"], cwd=work, timeout=10)
        assert version.decode() == "f15-receiver 1 " + metadata["build"] + " macOS bench\n"
        check_runner(target, expected, checker, home, work, stream)
        check_candidate(checker, source, expected, work, stream)
        if stream:
            check_sdk(home, work)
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
