"""Reopen a disposable one-use pilot ledger from fresh native processes.

With a matching extracted kit and trusted ZIP digest, also link the Arm Linux
caller. --arm-out writes only the caller into a new directory. Its guest must
supply the identical verified guidance library, glibc and private scratch.
"""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
PAIR = runpy.run_path(str(ROOT / "tools/arm_pair.py"))
RUN = runpy.run_path(str(ROOT / "tests/portable_run.py"))
CLIENT = runpy.run_path(str(ROOT / "tools/arm_clients.py"))
GUIDANCE = PAIR["PRODUCTS"][0]
CALLER = "pilot-restart"


def snapshot(work, kit, digest):
    files, products = {}, {}
    identity = sha256(b"synthetic native pilot fixture").digest()
    if kit:
        files, products = PAIR["verified_snapshot"](Path(os.path.abspath(kit)), digest)
        identity = sha256(products[GUIDANCE]).digest()
    # Compile only reviewed checkout code. Compare the kit to the same copy
    # before building and never run its scripts or use its include paths.
    for path in ["src/" + name for name in PAIR["INPUTS"]["src"]] + ["tests/provider_layout.h"]:
        data = PAIR["read_entry"](ROOT, path)
        if kit and files[path] != data:
            raise SystemExit("Pilot source does not match the reviewed kit.")
        (work / Path(path).name).write_bytes(data)
    pin = "#define F15_CANDIDATE_BYTES " + ",".join(map(str, identity)) + '\n#line 1 "pilot_restart.c"\n'
    source = PAIR["read_entry"](ROOT, "tests/pilot_restart.c")
    (work / "client.c").write_bytes(pin.encode("ascii") + source)
    return products


def native(work):
    flags = ["-O1", "-Wall", "-Wextra", "-Werror", "-pedantic-errors", "-ffp-contract=off"]
    sources = ["client.c", "f15_dispatch.c", "f15_pilot.c", "f15_background.c",
               "f15_instruction_reader.c", "f15_delivery.c"]
    render = ["f15_turn.cpp", "f15_turn_render.cpp"]
    subprocess.run(["cc", "-std=c99", *flags, "-c", *sources], cwd=work, check=True)
    subprocess.run(["c++", "-std=c++98", "-fno-exceptions", "-fno-rtti", *flags,
                    "-c", *render], cwd=work, check=True)
    objects = [Path(name).stem + ".o" for name in sources + render]
    subprocess.run(["cc", *objects, "-lm", "-o", "native"], cwd=work, check=True)
    state = work / "state"
    state.mkdir(mode=0o700)
    (state / "trial").mkdir(mode=0o700)  # unrelated selector state
    (state / "trial" / "sentinel").write_bytes(b"untouched")

    def run(phase, success=True):
        trial = subprocess.run([work / "native", phase], cwd=state, timeout=75, capture_output=True)
        if success:
            if (trial.returncode or trial.stdout != f"PILOT_{phase.upper()}_PASS\n".encode("ascii")
                    or trial.stderr):
                raise SystemExit(f"Native pilot {phase} failed.")
        elif trial.returncode != 1 or trial.stdout:
            raise SystemExit(f"Native pilot accepted unexpected state during {phase}.")

    def ledger():
        return {p.relative_to(state): p.read_bytes() for p in state.rglob("*") if p.is_file()}

    run("replay", False)
    if (state / "pilot").exists():
        raise SystemExit("Replay created a new ledger.")
    run("consume")
    before = ledger()
    if len(before) != 13 or before.get(Path("trial/sentinel")) != b"untouched":
        raise SystemExit("Unexpected pilot fixture inventory.")
    run("consume", False)
    run("replay")
    run("replay")
    if before != ledger():
        raise SystemExit("A spent pilot record changed.")
    # Corrupt only disposable native state and require a refusal without repair.
    path = state / "pilot/spent-1-2"
    data = path.read_bytes()
    path.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
    damaged = ledger()
    run("replay", False)
    if ledger() != damaged:
        raise SystemExit("Replay changed an invalid ledger.")
    print("Native pilot passed. 12 trials, 8 interruptions, two independent replays.")


def arm(work, products, output):
    image = work / "arm"
    library = image / GUIDANCE
    library.parent.mkdir(parents=True)
    library.write_bytes(products[GUIDANCE])
    library.chmod(0o444)
    flags = ["cc", str(work / "client.c"), "-std=c99", "-DF15_ARM_RESTART"]
    RUN["build"]("zig", work, image, library, {CALLER: flags})
    if PAIR["local"](library) != products[GUIDANCE]:
        raise SystemExit("Guidance library changed during linking.")
    binary = PAIR["local"](image / CALLER)
    CLIENT["check"](binary, "dispatch", qnx=False)
    if output is not None:
        output.mkdir(mode=0o700)
        target = output / CALLER
        with target.open("xb") as stream:
            stream.write(binary)
        target.chmod(0o555)
        if PAIR["local"](target) != binary:
            raise SystemExit("Pilot test fixture readback failed.")
        print(f"{sha256(binary).hexdigest()}  {CALLER}")
    print(f"{sha256(products[GUIDANCE]).hexdigest()}  {GUIDANCE}")
    print("Arm Linux pilot caller linked. No Arm execution.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kit", type=Path, nargs="?", help="Matching reviewed Arm kit directory")
    parser.add_argument("digest", nargs="?", help="Independently trusted ZIP SHA-256")
    parser.add_argument("--arm-out", type=Path, help="New directory for the Linux caller only")
    args = parser.parse_args()
    if (args.kit is None) != (args.digest is None) or (args.arm_out is not None and not args.kit):
        parser.error("Provide the kit and digest together. Both are required with --arm-out.")
    env = {k: os.environ[k] for k in ("PATH", "HOME", "TMPDIR") if k in os.environ}
    with tempfile.TemporaryDirectory(prefix="f15-pilot-") as tmp, patch.dict(os.environ, env, clear=True):
        work = Path(tmp).resolve()
        try:
            products = snapshot(work, args.kit, args.digest)
        except (OSError, ValueError):
            raise SystemExit("The trusted restart sources or pinned kit could not be verified.") from None
        native(work)
        if products:
            arm(work, products, args.arm_out)


if __name__ == "__main__":
    main()
