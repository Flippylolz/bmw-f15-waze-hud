"""Rehearse the offline installer and recovery across Arm Linux cold boots."""
import argparse
from base64 import b64encode
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
KIT = runpy.run_path(str(ROOT / "tools/background_kit.py"))
PAIR = KIT["PAIR"]
VM = runpy.run_path(str(ROOT / "tests/guest/vm.py"))
read = PAIR["read_entry"]


def require(ok, why):
    if not ok:
        raise SystemExit(why)


def pinned(work, folder, digest):
    """Only materialize our own enumerated sources and the two checked objects."""
    source = KIT["inputs"](ROOT)
    if folder is None:
        products = KIT["build_arm"](source)
    else:
        try:
            checked, products = PAIR["verified_snapshot"](Path(os.path.abspath(folder)), digest)
        except (OSError, ValueError):
            raise SystemExit("Cannot verify the kit against the separate digest.") from None
        require(source == checked, "The sealed sources differ from this checkout.")
    data = PAIR["bench_bytes"](source, products)
    identity = sha256(data).hexdigest()
    require(digest is None or digest == identity, "Arm kit identity mismatch.")
    print("Externally pinned kit" if digest else "Rebuilt from checkout", identity, flush=True)
    for name in PAIR["PRODUCTS"]:
        print(name, sha256(products[name]).hexdigest(), flush=True)
    kit = work / "kit"
    with ZipFile(BytesIO(data)) as archive:
        for name in (*source, *products, "QUALIFICATION.json", "SHA256SUMS"):
            path = kit / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(archive.read("f15-arm-bench/" + name))
    return kit, identity, products


def build(work, folder, digest, scratch=False, pressure=False, cache_loss=False):
    require(not (cache_loss and (scratch or pressure)), "Incompatible cache profile.")
    env = {k: os.environ[k] for k in ("PATH", "HOME", "TMPDIR", "ZIG_GLOBAL_CACHE_DIR") if k in os.environ}
    if pressure:
        require(not (scratch or folder or digest), "The space test has no Arm kit or scratch mode.")
        files = {path: read(ROOT, path) for path in VM["SPACE_INPUTS"]}
    else:
        kit, identity, products = pinned(work, folder, digest)
        if scratch:
            harness = runpy.run_path(str(ROOT / "tests/guest/scratch_run.py"))
            clients = work / "scratch"
            clients.mkdir(mode=0o700)
            require(harness["snapshot"](clients, kit, identity) == products, "Scratch kit mismatch.")
            files = {**products, **harness["link"](clients, products, False)}
        else:
            files = strict_inputs(work, kit, identity, products, env)
    programs = [("init.c", "init")]
    if not scratch and not pressure:
        programs.append(("storage.c", "storage-test"))
    for code, exe in programs:
        (work / code).write_bytes(read(ROOT, "tests/guest/" + code))
        flags = ["-DF15_CACHE_TEST"] if cache_loss and code == "init.c" else []
        subprocess.run(["zig", "cc", *flags, "-target", "arm-linux-musleabi", "-mcpu=cortex_a15", "-Os", "-g0",
                        "-static", "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                        code, "-o", exe], cwd=work, env=env, check=True, timeout=300)
        files[exe] = read(work, exe)
    return files


def strict_inputs(work, kit, identity, products, env):
    for name in ("selector", "pilot"):
        subprocess.run([sys.executable, "-I", "-B", ROOT / "tests" / (name + "_restart.py"),
                        kit, identity, "--arm-out", work / name], cwd=ROOT, env=env, check=True, timeout=300)
    files = {path: read(ROOT, path) for path in VM["BENCH"]}
    files["pilot-restart"] = read(work / "pilot", "pilot-restart")
    for role, lib in zip(("select", "restore"), PAIR["PRODUCTS"]):
        base = work / "selector" / role
        exe = role + "-restart"
        files[exe] = read(base, exe)
        files[lib] = read(base, lib)
        require(files[lib] == products[lib], "Arm product changed while linking.")
    return files


def local_docker():
    # The fixture cannot start or reconfigure an engine. Resolve the current
    # context once and reject remote or ambiguous transports.
    require(not os.environ.get("DOCKER_HOST"), "Unset DOCKER_HOST and select a local context.")
    context = subprocess.check_output(["docker", "context", "show"], text=True, timeout=15).strip()
    require(re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_.-]*", context), "Invalid Docker context.")
    endpoint = subprocess.check_output(["docker", "context", "inspect", "--format",
                                        "{{.Endpoints.docker.Host}}", context], text=True, timeout=15).strip()
    require(endpoint.startswith("unix:///"), "Use a local Docker socket.")
    return ["docker", "--context", context]


def container(engine, image, cache_loss=False):
    require(re.fullmatch(r"sha256:[a-f0-9]{64}", image), "Supply the immutable local tools image ID.")
    # Fixed checkout sources only. No path, package content or user data is executable here.
    program = read(ROOT, "tests/guest/vm.py").decode("ascii")
    if cache_loss:
        program += "\n" + read(ROOT, "tests/guest/cache_disk.py").decode("ascii") + "\nmain(VolatileDisk)\n"
    else:
        program += "\nmain()\n"
    return [*engine, "run", "--rm", "--pull=never", "--network=none", "--read-only",
            "--user=65534:65534", "--cap-drop=ALL", "--security-opt=no-new-privileges",
            "--pids-limit=64", "--memory=1g", "--tmpfs",
            "/scratch:rw,nosuid,nodev,noexec,size=512m,mode=700,uid=65534,gid=65534",
            "-i", image, "timeout", "--kill-after=5", "780", "python3", "-I", "-B", "-c", program]


def check_receipt(lines, scratch=False, pressure=False, cache_loss=False):
    # A success exit alone cannot demonstrate that the guest actually ran.
    require(lines and lines[0].startswith("QEMU emulator version ") and " vmlinuz-" in lines[0],
            "Missing guest identification.")
    rows = iter(lines[1:])
    profile, finish = VM["profile"](scratch, pressure, cache_loss)
    steps = [(suite, phase) for suite, phases in profile.items() for phase in phases]
    for index, (suite, phase) in enumerate(steps):
        if suite == "space" and phase == "exhaust":
            for failure in VM["SPACE_ERRORS"]:
                require(next(rows, None) == failure, "Missing disk-full outcome.")
        if suite == "power" and phase == "copy":
            require(next(rows, None) == "CANARY_READBACK_PASS", "Missing pre-cut readback.")
        if suite == "power" and phase == "draft":
            require(next(rows, None) in ("CANARY_UNSYNCED_LOST", "CANARY_UNSYNCED_RETAINED"),
                    "Missing post-cut canary result.")
        if phase == "resolve":
            require(next(rows, None) in ("OBSERVED_BEFORE", "OBSERVED_INTERRUPTED_BEFORE", "OBSERVED_REQUESTED"),
                    "No confirmed rename result.")
        suffix = "BARRIER" if phase in VM["BARRIERS"] else "PASS"
        label = ("SCRATCH_" if scratch else "") + f"{suite}_{phase}_{suffix}".upper()
        if cache_loss:
            if index < 2:
                evidence = "LAB_CACHE_VISIBLE" if index == 0 else "LAB_CACHE_LOST"
                require(next(rows, None) == evidence, "Missing direct readback.")
            fields = re.fullmatch(rf"CACHE_{label} pending=(0|[1-9][0-9]{{0,5}}) changed=(0|[1-9][0-9]{{0,5}})",
                                  next(rows, ""))
            require(fields, "Missing cache boundary.")
            pending, changed = map(int, fields.groups())
            require(0 <= changed <= pending <= 393216, "Invalid 512-byte sector count.")
            require(index or changed == 8, "Missing or unexpected loss at the control cut.")
            require(index != len(steps) - 1 or changed == 0, "Unsaved data after unmount.")
        journal = "replayed" if index else "fresh"
        end = "clean" if index == len(steps) - 1 else "cut"
        require(next(rows, None) == f"{label} journal={journal} end={end}", "Missing or out-of-order VM phase.")
    require(list(rows) == [finish], "Missing or ambiguous final audit.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    choose = parser.add_mutually_exclusive_group(required=True)
    choose.add_argument("--build-only", action="store_true", help="Compile and verify the callers without Docker")
    choose.add_argument("--image", help="Full image ID built locally from tests/guest/Dockerfile")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--cache-loss", action="store_true", help="Discard unflushed virtual disk writes at VM stops")
    mode.add_argument("--pressure", action="store_true", help="Run the independent three-boot disk-full test")
    mode.add_argument("--scratch", action="store_true", help="Run the independent six-boot POSIX file-sync fixture")
    parser.add_argument("--kit", type=Path, help="Optional trusted extracted Arm kit directory")
    parser.add_argument("--sha256", help="Independently recorded full Arm kit ZIP SHA-256")
    parser.add_argument("--footprint", type=int, nargs=2, metavar=("FILES", "BYTES"), default=[512, 83886080])
    args = parser.parse_args()
    require(not (args.pressure and (args.kit or args.sha256)), "The space test has no Arm kit.")
    require((args.kit is None) == (args.sha256 is None), "Use both --kit and --sha256 or neither.")
    count, size = args.footprint
    require(1 <= count <= 1024 and count <= size <= 96 * 1024 * 1024, "Invalid synthetic footprint.")
    if not args.build_only:
        command = container(local_docker(), args.image, args.cache_loss)
    with tempfile.TemporaryDirectory(prefix="f15-guest-") as directory:
        files = build(Path(directory).resolve(), args.kit, args.sha256, args.scratch, args.pressure, args.cache_loss)
    if args.build_only:
        print("Prepared synthetic Linux boot inputs. No guest execution.")
        return
    print("Local tools", args.image, flush=True)
    print(f"Synthetic reference files={count} bytes={size}", flush=True)
    body = {"files": {name: b64encode(data).decode("ascii") for name, data in files.items()},
            "footprint": [count, size], "scratch": args.scratch, "pressure": args.pressure, "cache_loss": args.cache_loss}
    # No shell, host mount, Docker socket, user environment or workspace in the container.
    try:
        result = subprocess.run(command, input=json.dumps(body).encode("ascii"), stdout=subprocess.PIPE, timeout=810)
    except subprocess.TimeoutExpired:
        raise SystemExit("Local Docker client exceeded the lab deadline.") from None
    lines = result.stdout.decode("ascii").splitlines()
    require(result.returncode == 0, f"Offline VM rehearsal failed after {len(lines)} output lines.")
    check_receipt(lines, args.scratch, args.pressure, args.cache_loss)
    print("\n".join(lines), flush=True)


if __name__ == "__main__":
    main()
