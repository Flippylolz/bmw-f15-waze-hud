"""Interrupt selection and recovery in separate child processes, in a private sandbox."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PAIR = runpy.run_path(str(ROOT / "tools/arm_pair.py"))
RUN = runpy.run_path(str(ROOT / "tests/portable_run.py"))
TEST = Path(__file__).with_suffix(".c").resolve()
LINUX = """FROM scratch AS first
COPY lib/ld-linux.so.3 lib/libc.so.6 lib/libf15_guidance.so.1 /lib/
COPY select /
USER 65534:65534
WORKDIR /work
RUN --network=none ["/select"]
FROM scratch
COPY lib/ld-linux.so.3 lib/libc.so.6 lib/libf15_restore.so.1 /lib/
COPY recover /
USER 65534:65534
WORKDIR /work
COPY --from=first --chown=65534:65534 /work/trial/ /work/trial/
RUN --network=none ["/recover"]
"""


def native(work, pin):
    for name in ("select", "recover"):
        args = ["cc", "-std=c99", "-O1", "-Wextra", "-Wall", "-Werror", "-pedantic-errors",
                "-I", ROOT / "src", pin]
        if name == "select":
            args.append("-DF15_STAGE")
        subprocess.run(args + [TEST, ROOT / "src/f15_update.c", "-o", work / name], cwd=work, check=True)
        subprocess.run([work / name], cwd=work, check=True, timeout=180)


def arm(work, pin, products, sysroot):
    image = work / "scratch"
    (image / "lib").mkdir(parents=True)
    for name, body in products.items():
        library = image / name
        library.write_bytes(body)
        library.chmod(0o444)
    for caller, lib in zip(("select", "recover"), PAIR["PRODUCTS"]):
        flags = ["cc", TEST.name, "-std=c99", "-include", str(ROOT / "tests/provider_layout.h"), pin]
        if caller == "select":
            flags.append("-DF15_STAGE")
        RUN["build"]("zig", work, image, image / lib, {caller: flags})
    if sysroot is None:
        print("Selector exit test programs linked for Arm Linux. No Arm execution.")
        return
    RUN["runtime"](sysroot, image)
    RUN["run"](image, LINUX)
    print("Selector exit tests passed under Arm Linux emulation. QNX recovery is unverified.")


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("kit", type=Path, help="Local verified extraction of the matching Arm kit")
    parser.add_argument("digest", help="Full trusted SHA-256 of the Arm kit ZIP")
    parser.add_argument("--armel", type=Path, help="Also run both products with a trusted Arm Linux sysroot")
    args = parser.parse_args()
    # Execute test code from this reviewed checkout only. Use the same
    # verified library bytes for the candidate identity and the Arm test.
    try:
        products = PAIR["verify"](args.kit, args.digest)
        for name in ("src/f15_update.h", "src/f15_update.c"):
            if PAIR["read_entry"](args.kit.absolute(), name) != (ROOT / name).read_bytes():
                raise ValueError
    except (OSError, ValueError):
        raise SystemExit("Arm kit or update sources do not match.")
    digest = sha256(products[PAIR["PRODUCTS"][0]]).hexdigest()
    pin = '-DF15_CANDIDATE_SHA256="' + digest + '"'
    with tempfile.TemporaryDirectory(prefix="f15-exit-check-") as tmp:
        work = Path(tmp).resolve()
        native(work, pin)
        arm(work, pin, products, args.armel)


if __name__ == "__main__":
    main()
