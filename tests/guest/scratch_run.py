"""Test the legacy POSIX scratch callers. Only native fixtures are executed here."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
KIT = runpy.run_path(str(ROOT / "tools/background_kit.py"))
PAIR = KIT["PAIR"]
CLIENT = runpy.run_path(str(ROOT / "tools/arm_clients.py"))
PROFILE = CLIENT["PROFILE"]
TARGET = runpy.run_path(str(ROOT / "tests/portable_run.py"))["TARGET"]
GUIDANCE, RESTORE = PAIR["PRODUCTS"]
ROLES = {"pilot": ("pilot_restart.c", GUIDANCE), "select": ("selector_restart.c", GUIDANCE),
         "restore": ("selector_restart.c", RESTORE)}
QNX = runpy.run_path(str(ROOT / "tests/loader_cycle.py"))
WARN = ("-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic-errors")
# Also reject large-file aliases that could otherwise mask an unexpected dependency.
UNSUPPORTED = {b"openat", b"mkdirat", b"renameat", b"fstatat", b"faccessat", b"fdopendir",
               b"unlinkat", b"linkat", b"readlinkat", b"symlinkat", b"fxstatat", *CLIENT["LOADER_API"]}


def unsupported(name):
    name = name.lstrip(b"_").removesuffix(b"_chk").removesuffix(b"_2").removesuffix(b"64")
    return name in UNSUPPORTED


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def snapshot(work, kit, digest):
    source = KIT["inputs"](ROOT)
    products = {}
    pin = sha256(b"local native scratch fixture").digest()
    if kit is not None:
        try:
            checked, products = PAIR["verified_snapshot"](Path(os.path.abspath(kit)), digest)
        except (ValueError, OSError):
            raise SystemExit("Cannot verify the Arm kit for the scratch test.") from None
        require(source == checked, "The sealed Arm sources are different from this checkout.")
        pin = sha256(products[GUIDANCE]).digest()
        for path, body in products.items():
            (work / Path(path).name).write_bytes(body)
    for name in [*PAIR["INPUTS"]["src"], "provider_layout.h"]:
        (work / name).write_bytes(source[("tests/" if name == "provider_layout.h" else "src/") + name])
    # The four test sources belong to the separately reviewed checkout. Do not
    # search the extraction for any header, tool, linker input or test program.
    for name in ("scratch.c", "scratch.h"):
        (work / name).write_bytes(PAIR["read_entry"](ROOT, "tests/guest/" + name))
    for name in ("pilot_restart.c", "selector_restart.c"):
        prefix = "#define F15_CANDIDATE_BYTES " + ",".join(map(str, pin)) + "\n"
        (work / name).write_bytes(prefix.encode("ascii") + PAIR["read_entry"](ROOT, "tests/" + name))
    return products


def flags_for(role):
    return ["-DF15_PORTABLE_LAB"] + (["-DF15_STAGE"] if role == "select" else [])


def native(work):
    flags = ["-O1", "-Wall", "-Wextra", "-Werror", "-pedantic-errors", "-ffp-contract=off"]
    c = ["f15_update", "f15_dispatch", "f15_pilot", "f15_background", "f15_instruction_reader", "f15_delivery",
         "scratch"]
    cpp = ["f15_turn", "f15_turn_render"]
    subprocess.run(["cc", "-std=c99", *flags, "-c", *(s + ".c" for s in c)], cwd=work, check=True)
    subprocess.run(["c++", "-std=c++98", "-fno-exceptions", "-fno-rtti", *flags, "-c",
                    *(s + ".cpp" for s in cpp)], cwd=work, check=True)
    for role, (src, _) in ROLES.items():
        objects = c + cpp if role == "pilot" else ["f15_update", "scratch"]
        subprocess.run(["cc", *WARN, "-O1", *flags_for(role), src, *(s + ".o" for s in objects),
                        "-lm", "-o", role + "-restart"], cwd=work, check=True)
    state = work / "state"
    state.mkdir(mode=0o700)
    # Check that inherited process settings cannot disable child reaping or timeouts.
    launch = """import signal, os, sys
for s in (signal.SIGCHLD, signal.SIGALRM):
    signal.signal(s, signal.SIG_IGN)
signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGCHLD, signal.SIGALRM})
os.execv(sys.argv[1], sys.argv[1:])
"""

    def run(role, phase, refuse=False):
        command = [sys.executable, "-I", "-B", "-c", launch, work / (role + "-restart"), phase]
        result = subprocess.run(command, cwd=state, timeout=85, capture_output=True, text=True)
        if refuse:
            require(result.returncode == 1 and not result.stdout, "Unexpected acceptance of damaged scratch state")
            return
        label = ("scratch_" + ("pilot_" if role == "pilot" else "restart_") + phase + "_pass").upper()
        require(result.returncode == 0 and result.stdout == label + "\n" and not result.stderr,
                "Missing scratch evidence for " + phase)
        print("Native", label, flush=True)

    def contents():
        return {p.relative_to(state): p.read_bytes() for p in state.rglob("*") if p.is_file()}

    run("select", "prepare", refuse=True)
    require(not list(state.iterdir()), "Selector accepted an empty scratch volume.")
    (state / "trial").mkdir(mode=0o700)
    run("pilot", "consume", refuse=True)
    (state / "trial").rmdir()
    run("pilot", "consume")
    run("pilot", "replay")
    receipt = state / "pilot/spent-2-2"
    original = receipt.read_bytes()
    receipt.unlink()
    run("select", "prepare", refuse=True)
    require(not (state / "trial").exists(), "Selection started with missing receipts.")
    receipt.write_bytes(original)
    receipt.chmod(0o600)
    run("select", "prepare")
    run("restore", "interrupt")
    run("restore", "recover")
    before = contents()
    receipt.write_bytes(original[:-1] + bytes([original[-1] ^ 1]))
    damaged = contents()
    run("restore", "verify", refuse=True)
    require(contents() == damaged, "Verification repaired a damaged receipt.")
    receipt.write_bytes(original)
    run("restore", "verify")
    run("pilot", "replay")
    require(contents() == before and len(before) == 12 + 12 + 6 + 32, "Unexpected scratch record changes.")


def check_binary(data, role, qnx):
    # The existing checks bind the runtime loader, dependencies, F15 API and
    # jump slots. Also inspect every undefined symbol for newer filesystem APIs.
    selection = (CLIENT["GUIDANCE"], {b"f15_update_same", b"f15_update_select_confirmed"})
    with patch.dict(CLIENT["CLIENTS"], {"select": selection}):
        profile = {"pilot": "dispatch", "select": "select", "restore": "portable_restore", "storage": "storage"}[role]
        CLIENT["check"](data, profile, qnx=qnx)
    start, = struct.unpack_from("<I", data, 32)
    count, = struct.unpack_from("<H", data, 48)
    lib = CLIENT["LIBRARY"]
    rows = [lib["Section"](*s) for s in struct.iter_unpack("<10I", data[start:start + 40 * count])]
    table = CLIENT["only"](rows, 11)
    strings = rows[table.link]
    names = data[strings.start:strings.start + strings.size]
    imports = {lib["string"](names, s[0])
               for s in struct.iter_unpack("<IIIBBH", data[table.start:table.start + table.size]) if not s[-1]}
    require(not any(map(unsupported, imports)), "Unexpected import in a scratch caller.")


def commands(role, qnx, version=None):
    driver = QNX["qcc_driver"](version) if qnx else ("zig", "cc", *TARGET, "-g0", "-fPIE")
    warning = ["-Wc," + arg for arg in WARN] if qnx else list(WARN)
    platform = ["-D_QNX_SOURCE", "-D_FILE_OFFSET_BITS=64", "-DF15_REQUIRE_QNX"] if qnx else []
    compile_args = [*driver, *warning, "-O1", *platform, "-DF15_REQUIRE_D16"]
    if role == "storage":
        require(qnx, "Use the native or Arm Linux supervisor for Linux storage tests.")
        return [[*compile_args, "-c", "storage.c", "-o", "probe.o"],
                [*driver, "probe.o", "-o", "storage-test"]]
    src, path = ROLES[role]
    compile_args += flags_for(role)
    library = Path(path).name
    link = ["-Wl," + library] if qnx else ["-dynamic", "-pie", "-s", "-Wl,--no-undefined,-z,now", library]
    return [[*compile_args, "-c", src, "-o", role + ".o"],
            [*compile_args, "-c", "scratch.c", "-o", "storage.o"],
            [*driver, role + ".o", "storage.o", *link, "-o", role + "-restart"]]


def link(work, products, qnx, version=None, probe=False):
    if qnx:
        env = QNX["qcc_env"]()
    else:
        env = {k: os.environ[k] for k in ("HOME", "PATH", "TMPDIR") if k in os.environ}
        env.update(ZIG_GLOBAL_CACHE_DIR=str(work / "global"), ZIG_LOCAL_CACHE_DIR=str(work / "local"))
        require(subprocess.check_output(["zig", "version"], env=env).strip() == b"0.15.2", "Use Zig 0.15.2.")
    result = {}
    for role in (("storage",) if probe else ROLES):
        steps = commands(role, qnx, version)
        for index, command in enumerate(steps):
            subprocess.run(command, check=True, env=env, cwd=work, timeout=180)
            data = PAIR["read_entry"](work, command[-1])
            if index < len(steps) - 1:
                PROFILE["check"](data, relocatable=True, d16=True)
            else:
                check_binary(data, role, qnx)
                result[command[-1]] = data
        if not probe:
            path = ROLES[role][1]
            require(PAIR["read_entry"](work, Path(path).name) == products[path], "Library changed during linking.")
    return result


def provider(work, products, output, version=None, probe=False):
    require(output.is_absolute() and output.name not in ("", ".", "..") and not output.is_symlink()
            and not output.exists() and output.parent.resolve(strict=True) == output.parent,
            "Use a new absolute directory under a trusted existing folder.")
    results = link(work, products, True, version, probe)
    if probe:
        require(PAIR["read_entry"](work, "storage.c") == PAIR["read_entry"](ROOT, "tests/guest/storage.c"),
                "Storage probe source changed during linking.")
    output.mkdir(mode=0o700)
    for name, body in results.items():
        with (output / name).open("xb") as stream:
            stream.write(body)
        (output / name).chmod(0o400)
        require(PAIR["read_entry"](output, name) == body, "Scratch caller readback differs.")
        print(sha256(body).hexdigest(), name)
    print("Requested QNX compiler", QNX["qcc_driver"](version)[1], "(SDK default)" if version is None else "(pinned)")
    print("QNX link checks only. No target execution, transfer or vehicle authorization.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kit", type=Path, nargs="?")
    parser.add_argument("digest", nargs="?")
    parser.add_argument("--qcc-version", help="Exact GCC version for the provider's QNX SDK, e.g. 4.4.2")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--qnx-plan", action="store_true", help="Print the proposed commands only")
    selection.add_argument("--qnx-link", type=Path, help="Link evidence in a new host directory, no execution")
    selection.add_argument("--qnx-probe-plan", action="store_true", help="Print only the standalone storage probe plan")
    selection.add_argument("--qnx-probe-link", type=Path, help="Link only the standalone storage probe, no execution")
    args = parser.parse_args()
    probe = args.qnx_probe_plan or args.qnx_probe_link is not None
    plan = args.qnx_plan or args.qnx_probe_plan
    output = args.qnx_link or args.qnx_probe_link
    require(args.qcc_version is None or plan or output, "--qcc-version requires a QNX plan or link check.")
    if args.qcc_version is not None:
        QNX["qcc_driver"](args.qcc_version)
    if probe:
        require(args.kit is None and args.digest is None, "The standalone probe takes no kit or digest.")
    else:
        paired = (args.kit is None) == (args.digest is None)
        require(paired and (args.kit is not None or not (plan or output)),
                "Supply both the Arm kit and its independent ZIP digest for cross builds.")
    with tempfile.TemporaryDirectory(prefix="f15-scratch-") as directory:
        work = Path(directory).resolve()
        if probe:
            products = {}
            (work / "storage.c").write_bytes(PAIR["read_entry"](ROOT, "tests/guest/storage.c"))
        else:
            products = snapshot(work, args.kit, args.digest)
        if plan:
            print("Plan only. Private scratch clients for the provider's matching SDK.")
            for role in (("storage",) if probe else ROLES):
                for command in commands(role, True, args.qcc_version):
                    print(" ".join(command))
        elif output:
            if not probe:
                require(args.kit.resolve() not in output.resolve().parents, "Keep link evidence outside the kit.")
            provider(work, products, output, args.qcc_version, probe)
        else:
            native(work)
            if args.kit:
                link(work, products, False)
                print("Arm Linux scratch binaries verified. No guest execution.")


if __name__ == "__main__":
    main()
