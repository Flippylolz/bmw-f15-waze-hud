"""Run the offline checks in new per-run directories inside the build tree."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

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
              "receiver_reader", "receiver_writer", "provider", "vehicle_guidance", "recovery", "recovery_io",
              "read_banner", "banner_geometry", "v6f1", "card_distance", "waze_flow", "waze_flow_faults",
              "waze_card_faults")
    if sys.argv[2:] == ["--receiver"]:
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
    for exe in binaries:
        check_imports(build / exe)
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
        if "LLVM_PROFILE_FILE" in env:
            env["LLVM_PROFILE_FILE"] = str(profiles / "card-%m-%p.profraw")
        subprocess.run([sys.executable, "-I", "-B", str(ROOT / "tests" / "card_checks.py"), str(build)],
                       check=True, env=env, cwd=wd)
        if "LLVM_PROFILE_FILE" in env:
            env["LLVM_PROFILE_FILE"] = str(profiles / "f15-card-%m-%p.profraw")
        subprocess.run([sys.executable, "-I", "-B", str(ROOT / "tests" / "waze_cli.py"), str(build)],
                       check=True, env=env, cwd=wd)
        if "LLVM_PROFILE_FILE" in env:
            env["LLVM_PROFILE_FILE"] = str(profiles / "replay-%m-%p.profraw")
        subprocess.run([sys.executable, "-I", "-B", str(ROOT / "tests" / "replay_checks.py"), str(build)],
                       check=True, env=env, cwd=wd)
        if "LLVM_PROFILE_FILE" in env:
            env["LLVM_PROFILE_FILE"] = str(profiles / "menu_replay-%m-%p.profraw")
        subprocess.run([sys.executable, "-I", "-B", str(ROOT / "tests" / "menu_replay.py"), str(build)],
                       check=True, env=env, cwd=wd)


if __name__ == "__main__":
    run()
