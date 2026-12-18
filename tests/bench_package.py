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


def check_runner(target, expected, checker, home, work, stream):
    # Measure the source and exercise the exact distributed copy separately.
    tool = PACK["CHECKER"]
    args = [str(target), expected]
    with patch.object(sys, "argv", [str(tool), *args]):
        runpy.run_path(str(tool), run_name="__main__")
    for bad in ([], [str(target), "f" * 64]):
        with patch.object(sys, "argv", [str(tool), *bad]):
            try:
                runpy.run_path(str(tool), run_name="__main__")
            except SystemExit as exc:
                assert "Bench check failed" in str(exc)
            else:
                raise AssertionError("Invalid self-test invocation")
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
        result = subprocess.run(command, cwd=work, text=True, capture_output=True, timeout=90)
        assert result.returncode == 0 and result.stdout.startswith("Mac bench passed.") and not result.stderr
        probe = home / "receiver_check.c"
        original = probe.read_bytes()
        probe.write_bytes(original + b"\n")
        try:
            result = subprocess.run(command, cwd=work, text=True, capture_output=True, timeout=10)
            assert result.returncode != 0 and not result.stdout and "Bench check failed" in result.stderr
        finally:
            probe.write_bytes(original)
        # Also link and run a legacy caller with the published C objects.
        compare = work / "echo-check.o"
        legacy = work / "old-client"
        subprocess.run(["c++", "-std=c++98", "-x", "c++", "-Werror", "-Wall", "-Wextra",
                        "-pedantic-errors", "-c", str(probe), "-o", str(compare)], check=True)
        subprocess.run(["c++", str(compare), str(home / "libf15_carplay.a"), "-o", str(legacy)], check=True)
        for reason in ("end", "factory", "yield"):
            session(home / "f15-receiver", legacy, reason, {"cwd": work})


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
            assert done.returncode == 0 and done.stdout.strip() == wanted and not done.stderr, done

        (target / "unrelated").write_bytes(b"untouched")
        command("install", "ACTIVE")
        command("verify", "VERIFIED")
        command("install", "ACTIVE")
        metadata = json.loads((home / "build.json").read_text())
        assert metadata["arch"] == arch and metadata["vehicle"] is False
        assert metadata["format"] == json.loads((home / "manifest.json").read_text())["format"] == 2
        assert metadata["installer_sha256"] == sha256(installer.read_bytes()).hexdigest()
        assert metadata["checker_sha256"] == sha256(checker.read_bytes()).hexdigest()
        assert metadata["vendor_inventory_sha256"] == sha256((ROOT / "vendor/origins.json").read_bytes()).hexdigest()
        for guide in home.glob("*.md"):
            for dest in re.findall(r"\]\(([^)]+)\)", guide.read_text()):
                assert dest.startswith("https://") or (home / dest).is_file(), (guide.name, dest)
        assert (home / "cockpit.html").read_bytes() == (ROOT / "docs" / "cockpit.html").read_bytes()
        receiver = home / "f15-receiver"
        runpy.run_path(str(ROOT / "tests" / "run.py"))["check_imports"](receiver)
        version = subprocess.check_output([str(receiver), "--version"], cwd=work, timeout=10)
        assert version.decode() == "f15-receiver 1 " + metadata["build"] + " macOS bench\n"
        check_runner(target, expected, checker, home, work, stream)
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
