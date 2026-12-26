"""Run the offline checks in new per-run directories inside the build tree."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
NAMES = ("approach", "near", "turn", "next", "empty")
NETWORK_IMPORTS = {
    "socket", "socketpair", "getaddrinfo", "connect", "bind", "listen", "accept",
    "recv", "recvfrom", "send", "sendto", "sendmsg", "recvmsg", "execve",
    "posix_spawn", "execvp", "system", "popen", "fork",
}


def check_imports(binary):
    listing = subprocess.check_output(["nm", "-u", str(binary)], text=True)
    symbols = {row.split()[-1].split("@")[0].lstrip("_").split("$")[0]
               for row in listing.splitlines() if row.strip()}
    if not symbols:
        raise RuntimeError(f"No symbol information for {binary.name}")
    risky = symbols & NETWORK_IMPORTS
    if risky:
        raise RuntimeError(f"Unexpected imports in {binary.name}: {sorted(risky)}")


def run():
    build = (ROOT / sys.argv[1]).resolve()
    if build.parent != ROOT or not re.fullmatch(r"build(?:-[a-zA-Z0-9_]+)?", build.name):
        raise SystemExit("Use build or build-NAME inside the project.")
    env = {key: os.environ[key] for key in ("PATH", "LC_ALL", "LANG", "TMPDIR")
           if key in os.environ}
    env["CHS_SHM_DIR"] = "state-lab"
    if os.environ.get("F15_PROFILE") == "1":
        profiles = build / "profraw"
        profiles.mkdir(exist_ok=True)
        env["LLVM_PROFILE_FILE"] = str(profiles / "card-%m-%p.profraw")
    hashes = "".join(hashlib.sha256((ROOT / "fixtures" / (name + ".bgra")).read_bytes()).hexdigest()
                     + "  " + name + ".bgra\n" for name in sorted(NAMES))
    if (ROOT / "fixtures" / "inputs.sha256").read_text() != hashes:
        raise RuntimeError("The included synthetic input frames have changed.")
    suites = ("controls", "faults", "idrive", "suite", "host", "host98", "host_rescue",
              "deck_view", "vehicle_dispatch", "carplay", "carplay_host", "carplay_host98", "arbiter_compat",
              "receiver_reader", "receiver_writer", "provider", "banner_provider", "vehicle_guidance",
              "recovery", "recovery_io", "visual_review",
              "read_banner", "banner_geometry", "v6f1", "card_distance", "waze_flow", "waze_flow_faults",
              "waze_card_faults")
    if sys.argv[2:] == ["--window"]:
        # Exercise only test doubles and generated video. Never ask a CI machine
        # for a window. The actual program is inspected without launching it.
        for app in (build / "f15-window", build / "f15-window-fixture"):
            check_imports(app)
            symbols = subprocess.check_output(["nm", "-g", str(app)], text=True)
            for token in ("f15_provider_", "f15_banner_provider_", "f15_cp_", "f15_card_", "f15_maneuver_", "f15_display_", "f15_owner_",
                          "f15_rx_", "f15_read_", "f15_host_", "SCShareableContent", "AVCaptureDevice"):
                if token in symbols:
                    raise RuntimeError(f"Unexpected link in {app.name}: {token}")
            frameworks = subprocess.check_output(["otool", "-L", str(app)], text=True)
            if ("ScreenCaptureKit" in frameworks) != (app.name == "f15-window"):
                raise RuntimeError(f"Incorrect window sharing dependency in {app.name}")
        with tempfile.TemporaryDirectory(dir=build, prefix="window-tests-") as tmp:
            programs = ("standard", "window_sample", "window_source", "window_app", "window_fixture")
            # Keep the five-minute total. On instrumented builds the two
            # frame-heavy programs can borrow unused time from the others.
            instrumented = build.name == "build-memory" or "LLVM_PROFILE_FILE" in env
            deadline = time.monotonic() + 60 * len(programs)
            for name in programs:
                check_imports(build / name)
                if "LLVM_PROFILE_FILE" in env:
                    env["LLVM_PROFILE_FILE"] = str(profiles / (name + "-%m-%p.profraw"))
                limit = 120 if instrumented and name in ("standard", "window_app") else 60
                start = time.monotonic()
                remaining = deadline - start
                if remaining <= 0:
                    raise TimeoutError(f"Window test budget exhausted before {name}")
                subprocess.run([str(build / name)], check=True, env=env, cwd=tmp, timeout=min(limit, remaining))
                end = time.monotonic()
                if end > deadline:
                    raise TimeoutError(f"Window test budget exhausted during {name}")
                print(f"Window test {name} passed in {end - start:.1f} s", flush=True)
        return
    if sys.argv[2:] == ["--receiver"]:
        check_imports(build / "owner_trace")
        with tempfile.TemporaryDirectory(dir=build, prefix="pipe-suite-") as tmp:
            for exe in ("mac_decoder", "receiver_faults", "f15-receiver"):
                check_imports(build / exe)
                if "LLVM_PROFILE_FILE" in env:
                    env["LLVM_PROFILE_FILE"] = str(profiles / (exe + "-%m-%p.profraw"))
                cmd = ([sys.executable, "-I", "-B", str(ROOT / "tests" / "receiver_checks.py"), str(build)]
                       if exe == "f15-receiver" else [str(build / exe)])
                subprocess.run(cmd, check=True, env=env, cwd=tmp)
        return
    binaries = ("lab", "most", "profiles", "card", "replay", "menu_replay", "f15-card") + suites
    with ThreadPoolExecutor(max_workers=4) as pool:
        # Consume every result so a failed scan always fails the job.
        list(pool.map(check_imports, (build / exe for exe in binaries)))
    if sys.argv[2:] == ["--video"]:
        check_imports(build / "video-mac")
        with tempfile.TemporaryDirectory(dir=build, prefix="video-suite-") as tmp:
            env["CLUSTERHUD_HOME"] = "state-lab"
            subprocess.run([str(build / "video-mac"), str(ROOT / "fixtures"), str(build / "frames")],
                           check=True, env=env, cwd=tmp)
        return
    print(f"Link check passed for {len(binaries)} host binaries.", flush=True)
    with tempfile.TemporaryDirectory(dir=build, prefix="suite-") as temp:
        wd = Path(temp)
        (wd / "state-upstream").mkdir()
        (wd / "frames").mkdir()
        for exe in ("profiles", "most", *suites, "lab"):
            if "LLVM_PROFILE_FILE" in env:
                env["LLVM_PROFILE_FILE"] = str(profiles / (exe + "-%m-%p.profraw"))
            cmd = [str(build / exe)]
            env["CLUSTERHUD_HOME"] = "state-upstream" if exe != "lab" else "state-lab"
            if exe == "lab":
                cmd.extend([str(ROOT / "fixtures"), "frames"])
            test = subprocess.run(cmd, env=env, cwd=wd, text=True, capture_output=True)
            if test.returncode:
                sys.stderr.write(test.stdout + test.stderr)
                raise SystemExit(f"{exe} test failed ({test.returncode})")
            if exe == "most":
                print(test.stdout.strip().splitlines()[-1], "(upstream MOST simulation)")
            else:
                print(test.stdout.strip())
        records = [{"name": name, "bytes": int(size), "surface": int(surface)}
                   for name, size, surface in re.findall(
                       r"^(\w+)\s+(\d+) bytes\s+surface (\d+)\s+round trip OK$", test.stdout, re.M)]
        if (tuple(r["name"] for r in records) != NAMES[:4]
                or [r["surface"] for r in records] != [21, 22, 21, 22]
                or "both image areas cleared" not in test.stdout):
            raise RuntimeError("Unexpected capture sequence")
        records.append({"name": "empty", "bytes": 0, "surface": None})
        digests = []
        for name in NAMES:
            frame = wd / "frames" / (name + ".bgra")
            data = frame.read_bytes()
            if frame.stat().st_mode & 0o077:
                raise RuntimeError("Rendered frame permissions must be private")
            if len(data) != 286 * 150 * 4 or any(data) != (name != "empty"):
                raise RuntimeError(f"Invalid frame for {name}")
            digests.append(hashlib.sha256(data).hexdigest() + "  " + frame.name)
        expected = ROOT / "fixtures" / "expected.sha256"
        actual = "\n".join(digests) + "\n"
        if not expected.is_file() or expected.read_text() != actual:
            raise RuntimeError("Rendered frame hashes differ from the committed fixture manifest.")
        results = build / "frames"
        results.mkdir(exist_ok=True)
        for name in NAMES:
            shutil.copy(wd / "frames" / (name + ".bgra"), results / (name + ".bgra"))
        (results / "sequence.json").write_text(json.dumps(records, indent=2) + "\n")
        print("Five output hashes matched. Synthetic results written under", build.name + "/frames/.", flush=True)

        # These callers use generated input and separate temporary folders.
        # Keep receiver deadlines, video decoding and startup trials serial.
        def replay_suite(item):
            exe, script = item
            child_env = env.copy()
            if "LLVM_PROFILE_FILE" in child_env:
                child_env["LLVM_PROFILE_FILE"] = str(profiles / (exe + "-%m-%p.profraw"))
            with tempfile.TemporaryDirectory(dir=wd, prefix=exe + "-") as folder:
                subprocess.run([sys.executable, "-I", "-B", str(ROOT / "tests" / script), str(build)],
                               check=True, env=child_env, cwd=folder)

        callers = (("card", "card_checks.py"), ("f15-card", "waze_cli.py"),
                   ("replay", "replay_checks.py"), ("menu_replay", "menu_replay.py"))
        with ThreadPoolExecutor(max_workers=4) as pool:
            list(pool.map(replay_suite, callers))


if __name__ == "__main__":
    run()
