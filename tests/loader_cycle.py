"""Check the two Arm bench modules on Linux or link an offline QNX provider test."""
from argparse import ArgumentParser
from hashlib import sha256
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PAIR = runpy.run_path(str(ROOT / "tools/arm_pair.py"))
CLIENT = runpy.run_path(str(ROOT / "tools/arm_clients.py"))
PROFILE = CLIENT["PROFILE"]
RUN = runpy.run_path(str(ROOT / "tests/portable_run.py"))
LINUX = """FROM scratch AS absent
COPY lib/ld-linux.so.3 lib/libc.so.6 /lib/
COPY lifecycle /
USER 65534:65534
RUN --network=none ["/lifecycle","empty"]
FROM absent
COPY lib/libf15_restore.so.1 lib/libf15_guidance.so.1 /lib/
USER 65534:65534
RUN --network=none ["/lifecycle"]
"""


COMPILE = ("-Wc,-std=c99", "-Wc,-Wall", "-Wc,-Wextra", "-Wc,-Werror",
           "-Wc,-pedantic-errors", "-O1", "-D_QNX_SOURCE", "-DF15_REQUIRE_QNX",
           "-DF15_REQUIRE_D16", "-c", "client.c", "-o", "client.o")
LINK = ("client.o", "-o", "lifecycle")


def qcc_driver(version=None):
    """Keep the Armv7 target fixed for both compilation and linking."""
    if version is None:
        return "qcc", "-Vgcc_ntoarmv7le"
    if not isinstance(version, str) or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise SystemExit("Use three numeric components for --qcc-version, such as 4.4.2.")
    return "qcc", f"-V{version},gcc_ntoarmv7le"


def qcc_env():
    """Use only the provider's SDK configuration and basic host environment."""
    keep = ("PATH", "HOME", "TMPDIR", "QNX_HOST", "QNX_TARGET", "QNX_CONFIGURATION", "QCC_CONF_PATH")
    env = {k: os.environ[k] for k in keep if k in os.environ}
    if not env.get("QNX_HOST") or not env.get("QNX_TARGET"):
        raise SystemExit("Configure the provider's QNX SDK on the build host first.")
    if "QCC_CONF_PATH" in env:
        # A bad override must never silently select the SDK's default directory.
        config = Path(env["QCC_CONF_PATH"])
        try:
            valid = config.is_absolute() and config.is_dir()
        except OSError:
            valid = False
        if not valid:
            raise SystemExit("Configure QCC_CONF_PATH with an existing absolute QNX SDK directory.")
    return env


def snapshot(work, files, digest):
    # Compile a private snapshot. Even quoted includes come from the verified
    # source set, never from a sibling of the caller or an extracted directory.
    for name in ("tests/dispatch.c", "tests/instruction_drawing.h", "tests/provider_layout.h"):
        (work / Path(name).name).write_bytes(files[name])
    for name, data in files.items():
        if name.startswith("src/") and name.endswith(".h"):
            (work / Path(name).name).write_bytes(data)
    pin = "#define CANDIDATE " + ",".join(str(k) for k in digest) + "\n"
    (work / "client.c").write_bytes(pin.encode("ascii") + files["tests/loader_cycle.c"])


def provider(work, output, version=None):
    # Compile on the provider's development host. There is deliberately no
    # transfer or invocation of the resulting executable.
    if (output.name in ("", ".", "..") or output.exists() or output.is_symlink() or
            output.parent.resolve(strict=True) != output.parent):
        raise SystemExit("Use a new absolute output filename in a trusted directory.")
    driver = qcc_driver(version)
    env = qcc_env()
    subprocess.run((*driver, *COMPILE), check=True, cwd=work, env=env)
    PROFILE["check"](PROFILE["local"](work / "client.o"), relocatable=True, d16=True)
    subprocess.run((*driver, *LINK), check=True, cwd=work, env=env)
    data = PROFILE["local"](work / "lifecycle")
    CLIENT["check"](data, "lifecycle", qnx=True)
    with output.open("xb") as stream:
        stream.write(data)
    if PROFILE["local"](output) != data:
        raise SystemExit("Unexpected client readback.")
    print("QNX driver", *driver, "(SDK default)" if version is None else "(pinned)")
    print("Provider caller linked. No target execution. SHA-256", sha256(data).hexdigest())


def build(work, exe):
    env = {k: os.environ[k] for k in ("PATH", "HOME", "TMPDIR", "ZIG_GLOBAL_CACHE_DIR") if k in os.environ}
    env["ZIG_LOCAL_CACHE_DIR"] = str(work / "cache")
    if subprocess.check_output(["zig", "version"], cwd=work, env=env, text=True).strip() != "0.15.2":
        raise SystemExit("Load checks require Zig 0.15.2.")
    flags = ["zig", "cc", *RUN["TARGET"], "-O1", "-fPIE", "-g0"]
    subprocess.run([*flags, "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                    "-DF15_REQUIRE_D16", "-c", "client.c", "-o", "client.o"],
                   check=True, cwd=work, env=env)
    subprocess.run([sys.executable, "-I", "-B", ROOT / "tools/arm_profile.py",
                    "--d16", "--objects", "client.o"], cwd=work, env=env, check=True)
    subprocess.run([*flags, "-dynamic", "-pie", "-s", "-Wl,--no-undefined,-z,now",
                    "client.o", "-ldl", "-o", exe], cwd=work, env=env, check=True)
    CLIENT["check"](PROFILE["local"](exe), "lifecycle", qnx=False)
    exe.chmod(0o555)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("kit", type=Path, help="Local extraction of the matching Arm bench kit")
    parser.add_argument("digest", help="Independently trusted SHA-256 of the Arm kit ZIP")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--qnx-plan", action="store_true", help="Print qcc commands without building")
    mode.add_argument("--qnx-link", type=Path, help="Link on a licensed host to a new absolute filename")
    mode.add_argument("--armel", type=Path, help="Also execute with a trusted Arm Linux sysroot")
    parser.add_argument("--qcc-version", help="Select an exact QNX GCC version such as 4.4.2")
    args = parser.parse_args()
    if args.qcc_version is not None and not (args.qnx_plan or args.qnx_link):
        parser.error("--qcc-version requires --qnx-plan or --qnx-link")
    # Checked-out tools run only from the trusted harness. Bind the caller
    # and every compiled input to the independently pinned full kit ZIP.
    try:
        files, products = PAIR["verified_snapshot"](args.kit, args.digest)
        for folder, names in PAIR["INPUTS"].items():
            for leaf in names:
                name = f"{folder}/{leaf}"
                if PAIR["read_entry"](ROOT, name) != files[name]:
                    raise SystemExit("Verified Arm kit sources differ from this checkout.")
    except (OSError, ValueError):
        raise SystemExit("Arm kit does not match the trusted digest.") from None
    pin = sha256(products[PAIR["PRODUCTS"][0]]).digest()
    with tempfile.TemporaryDirectory(prefix="f15 load ") as tmp:
        work = Path(tmp).resolve()
        snapshot(work, files, pin)
        if args.qnx_plan:
            driver = qcc_driver(args.qcc_version)
            print("Inside a private test snapshot, with no target execution:")
            print(*driver, *COMPILE)
            print(*driver, *LINK)
            return
        if args.qnx_link is not None:
            provider(work, args.qnx_link, args.qcc_version)
            return
        image = work / "image"
        (image / "lib").mkdir(parents=True)
        build(work, image / "lifecycle")
        if args.armel is None:
            print("Arm Linux lifecycle caller linked without F15 libraries. No Arm execution.")
            return
        RUN["runtime"](args.armel, image)
        for name, blob in products.items():
            dest = image / name
            dest.write_bytes(blob)
            dest.chmod(0o444)
        RUN["run"](image, LINUX)
        if any((image / name).read_bytes() != blob for name, blob in products.items()):
            raise SystemExit("The Arm bench inputs changed during testing.")
    print("Arm Linux loading and independent recovery passed. QNX execution is unverified.")


if __name__ == "__main__":
    main()
