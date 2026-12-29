"""Reopen the same disposable selector across four processes, retaining every draft.

With a matching extracted kit and trusted ZIP digest, also link separate Arm
Linux callers. --arm-out exports those fixtures only. No Arm code runs here.
"""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
PAIR = runpy.run_path(str(ROOT / "tools/arm_pair.py"))
RUN = runpy.run_path(str(ROOT / "tests/portable_run.py"))
CLIENT = runpy.run_path(str(ROOT / "tools/arm_clients.py"))
ROLES = ("select", "restore")


def snapshot(work, kit, digest):
    files, products = {}, {}
    identity = sha256(b"synthetic native restart fixture").digest()
    if kit:
        files, products = PAIR["verified_snapshot"](Path(os.path.abspath(kit)), digest)
        identity = sha256(products[PAIR["PRODUCTS"][0]]).digest()
    for path in ("src/f15_update.c", "src/f15_update.h"):
        data = PAIR["read_entry"](ROOT, path)
        if kit and files[path] != data:
            raise SystemExit("Selector source does not match the reviewed kit.")
        (work / Path(path).name).write_bytes(data)
    if kit:
        for path, data in files.items():
            if path == "tests/provider_layout.h" or (path.startswith("src/") and path.endswith(".h")):
                (work / Path(path).name).write_bytes(data)
    # The supplemental caller belongs to the reviewed checkout. Do not
    # execute scripts supplied by the extraction or include adjacent files.
    pin = "#define F15_CANDIDATE_BYTES " + ",".join(map(str, identity)) + "\n"
    pin += '#line 1 "selector_restart.c"\n'
    source = PAIR["read_entry"](ROOT, "tests/selector_restart.c")
    (work / "client.c").write_bytes(pin.encode("ascii") + source)
    return products


def native(work):
    state = work / "state"
    state.mkdir(mode=0o700)
    gc = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    for role in ROLES:
        flags = ["-DF15_STAGE"] if role == "select" else []
        subprocess.run(["cc", "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                        "-ffunction-sections", gc, *flags, "client.c", "f15_update.c", "-o", role],
                       check=True, cwd=work)
    for phase in ("prepare", "interrupt", "recover", "verify"):
        binary = work / ("select" if phase == "prepare" else "restore")
        result = subprocess.run([binary, phase], cwd=state, check=True, timeout=120,
                                text=True, stdout=subprocess.PIPE)
        if result.stdout != f"RESTART_{phase.upper()}_PASS\n":
            raise SystemExit("Missing native restart evidence.")
        print("Native", result.stdout.strip(), flush=True)


def arm(work, products, output):
    # Each role gets one library. The caller must supply its own trusted
    # armel runtime outside these trees and an initially empty scratch cwd.
    for role, name in zip(ROLES, PAIR["PRODUCTS"]):
        image = work / (role + "-root")
        library = image / name
        library.parent.mkdir(parents=True)
        library.write_bytes(products[name])
        library.chmod(0o444)
        exe = role + "-restart"
        # Keep assertion diagnostics useful without embedding a random
        # scratch path (or host username) in each exported Linux caller.
        flags = ["cc", str(work / "client.c"), "-std=c99", "-DF15_ARM_RESTART",
                 f"-ffile-prefix-map={work}=."]
        if role == "select":
            flags.append("-DF15_STAGE")
        RUN["build"]("zig", work, image, library, {exe: flags})
        if PAIR["local"](library) != products[name]:
            raise SystemExit("Library changed during linking.")
        caller = PAIR["local"](image / exe)
        if role == "restore":
            CLIENT["check_restore"](caller, qnx=False)
        else:
            # Additional caller profile local to this rehearsal. Keep all
            # the standard dependency, jump slot and symbol checks intact.
            imports = {b"f15_update_same", b"f15_update_select_confirmed"}
            with patch.dict(CLIENT["CLIENTS"], {exe: (CLIENT["GUIDANCE"], imports)}):
                CLIENT["check"](caller, exe, qnx=False)
    if output is not None:
        output.mkdir(mode=0o700)
        for role, name in zip(ROLES, PAIR["PRODUCTS"]):
            root = output / role
            (root / "lib").mkdir(parents=True)
            for path, mode in ((name, 0o444), (role + "-restart", 0o555)):
                data = PAIR["local"](work / (role + "-root") / path)
                target = root / path
                with target.open("xb") as stream:
                    stream.write(data)
                target.chmod(mode)
                if PAIR["local"](target) != data:
                    raise SystemExit("Restart test fixture readback failed.")
                print(f"{sha256(data).hexdigest()}  {role}/{path}")
    print("Arm Linux restart callers linked independently. No Arm execution.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kit", type=Path, nargs="?", help="Matching reviewed Arm kit directory")
    parser.add_argument("digest", nargs="?", help="Independently trusted ZIP SHA-256")
    parser.add_argument("--arm-out", type=Path, help="New directory for the two Linux test roots")
    args = parser.parse_args()
    if (args.kit is None) != (args.digest is None) or (args.arm_out is not None and not args.kit):
        parser.error("Provide the kit and digest together. Both are required with --arm-out.")
    env = {k: os.environ[k] for k in ("PATH", "HOME", "TMPDIR") if k in os.environ}
    with tempfile.TemporaryDirectory(prefix="f15-restart-") as tmp, patch.dict(os.environ, env, clear=True):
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
