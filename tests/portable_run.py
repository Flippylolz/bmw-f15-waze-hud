"""Exercise the local freestanding library with generated ARM Linux callers.

Link with Zig, then run with a separately trusted ARM Linux glibc runtime.
Zig's link stubs cannot serve as interpreters. This does not emulate QNX.
"""
import argparse
import hashlib
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
TARGET = ["-target", "arm-linux-gnueabi.2.34", "-mcpu=generic+v7a+strict_align-d32"]
CLIENTS = {
    "portable_host": ("cc", "portable_host.c", "-std=c99"),
    "provider_abi": ("c++", "provider_abi.cpp", "-std=c++98", "-fno-exceptions", "-fno-rtti"),
    "update": ("cc", "portable_host.c", "-std=c99", "-DF15_PORTABLE_UPDATE_ONLY"),
}
RESTORE = {"portable_restore": ("cc", "portable_restore.c", "-std=c99")}
read = runpy.run_path(str(ROOT / "tools/arm_profile.py"))["local"]


def runtime(sysroot, image):
    # These are unmodified glibc runtime files, never Zig import stubs. The
    # caller supplies their provenance. Check ABI and an executable entry.
    for name in ("ld-linux.so.3", "libc.so.6"):
        data = read(sysroot / "lib" / name)
        if len(data) < 52 or data[:7] != b"\x7fELF\x01\x01\x01":
            raise SystemExit(f"Expected a 32-bit little-endian ELF {name}.")
        kind, arch, _, entry, offset, _, flags, _, size, count = struct.unpack_from("<HH5I3H", data, 16)
        if ((kind, arch, flags, size) != (3, 40, 0x05000200, 32) or not entry
                or offset + size * count > len(data)):
            raise SystemExit(f"Expected an ARM EABI5 base-PCS runtime for {name}.")
        segments = struct.iter_unpack("<8I", data[offset:offset + size * count])
        if not any(t == 1 and mode & 1 and pos + n <= len(data) and start <= entry < start + n
                   for t, pos, start, _, n, _, mode, _ in segments):
            raise SystemExit(f"Expected an executable entry in {name}.")
        target = image / "lib" / name
        target.write_bytes(data)
        target.chmod(0o555)
        print(f"ARM Linux runtime  {name}  SHA-256 {hashlib.sha256(data).hexdigest()}", flush=True)


def build(zig, work, image, library, clients):
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(work / "global"), ZIG_LOCAL_CACHE_DIR=str(work / "local"))
    version = subprocess.check_output([zig, "version"], env=env, text=True).strip()
    if version != "0.15.2":
        raise SystemExit("Portable ARM tests require Zig 0.15.2.")
    for name, (driver, source, *language) in clients.items():
        obj = work / (name + ".o")
        flags = [*TARGET, "-O1", "-fPIE", "-g0"]
        subprocess.run([zig, driver, *flags, *language, "-DF15_REQUIRE_D16",
                        "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                        "-I", ROOT / "src", "-c", ROOT / "tests" / source,
                        "-o", obj], check=True, env=env)
        subprocess.run([sys.executable, "-I", "-B", ROOT / "tools/arm_profile.py",
                        "--d16", "--objects", obj], check=True)
        # Link only the requested library and the caller. The C driver
        # avoids a C++ runtime dependency for the C++98 caller.
        exe = image / name
        subprocess.run([zig, "cc", *flags, "-dynamic", "-pie", "-s",
                        "-Wl,--no-undefined,-z,now", obj, library,
                        "-o", exe], check=True, env=env)
        exe.chmod(0o555)


def recipe(guidance, recovery, pixels):
    # The second root contains one 672-byte fixture from the first process.
    # It gets neither the guidance binary nor any of its dependencies.
    result = ""
    if guidance:
        result = """FROM scratch AS stage
COPY lib/ld-linux.so.3 lib/libc.so.6 lib/libf15_guidance.so.1 /lib/
COPY portable_host provider_abi update produce /
USER 65534:65534
WORKDIR /work
"""
        if pixels:
            result += "COPY portable_pixels.bin portable_pixels /\n"
        result += "".join(f'RUN ["/{name}"]\n' for name in guidance)
    result += """FROM scratch AS restored
COPY lib/ld-linux.so.3 lib/libc.so.6 lib/libf15_restore.so.1 /lib/
COPY portable_restore /
USER 65534:65534
"""
    if guidance:
        result += """COPY consume /
WORKDIR /work
COPY --from=stage --chown=65534:65534 /work/handoff.bin /work/handoff.bin
"""
    result += "".join(f'RUN ["/{name}"]\n' for name in recovery)
    if guidance:
        # A fresh process sees only the restored records. No first-stage
        # handoff, guidance binary or cached decision is available.
        result += """FROM scratch
COPY lib/ld-linux.so.3 lib/libc.so.6 lib/libf15_restore.so.1 /lib/
COPY consume /
USER 65534:65534
WORKDIR /work
COPY --from=restored --chown=65534:65534 /work/restored.bin /work/restored.bin
RUN ["/consume","--retry"]
"""
    return result


def run(image, instructions):
    # Explicit local context and scratch build only. No host mounts or network.
    context = subprocess.check_output(["docker", "context", "show"], text=True).strip()
    if context not in ("default", "desktop-linux"):
        raise SystemExit("Select a local Docker context.")
    endpoint = subprocess.check_output(["docker", "context", "inspect", context,
                                        "--format", "{{ .Endpoints.docker.Host }}"], text=True).strip()
    if not endpoint.startswith("unix:///") or not Path(endpoint[7:]).is_socket():
        raise SystemExit("A running local Docker Unix socket is required.")
    subprocess.run(["docker", "--context", context, "buildx", "build", "--builder", context,
                    "--no-cache", "--network=none", "--progress=plain", "--platform=linux/arm/v7",
                    "--output=type=cacheonly", "-f", "-", image], input=instructions,
                   text=True, check=True, timeout=600)


def copy_product(directory, image, *, restore=False):
    name = "libf15_restore.so.1" if restore else "libf15_guidance.so.1"
    source = directory / name
    data = read(source)
    target = image / "lib" / name
    target.write_bytes(data)
    target.chmod(0o444)
    mode = ["--restore"] if restore else []
    subprocess.run([sys.executable, "-I", "-B", ROOT / "tools/arm_library.py", *mode, target], check=True)
    return target, data


def verify_kit(args):
    """The trusted ZIP supplies callers. Check both products or an independent rescue pin."""
    if args.restore_only:
        rescue = read(args.directory / "libf15_restore.so.1")
        if hashlib.sha256(rescue).hexdigest() != args.restore_sha256:
            raise SystemExit("Recovery library differs from the independent SHA-256.")
        return {"lib/libf15_restore.so.1": rescue}
    if args.kit_sha256 is not None:
        return runpy.run_path(str(ROOT / "tools/arm_pair.py"))["verify"](ROOT, args.kit_sha256)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="Local trusted build directory containing both libraries")
    parser.add_argument("--zig", default="zig")
    parser.add_argument("--sysroot", type=Path,
                        help="Trusted Linux armel glibc 2.34+ root with lib/ld-linux.so.3 and lib/libc.so.6")
    parser.add_argument("--pixels", type=Path, help="Generated, digest-checked host pixel oracle")
    parser.add_argument("--restore-only", action="store_true", help="Require only the separate recovery file")
    parser.add_argument("--build-only", action="store_true", help="Link callers without Docker or execution")
    parser.add_argument("--kit-sha256", help="Trusted digest of the original Arm bench ZIP")
    parser.add_argument("--restore-sha256", help="Independent rescue digest for --restore-only")
    args = parser.parse_args()
    if args.restore_only != (args.restore_sha256 is not None) or (args.restore_only and args.kit_sha256 is not None):
        parser.error("Use --restore-only and --restore-sha256 together, without --kit-sha256.")
    if not args.restore_only and (args.directory.resolve() == ROOT / "lib") != (args.kit_sha256 is not None):
        parser.error("Test the extracted lib/ directory with --kit-sha256.")
    if not args.build_only and args.sysroot is None:
        parser.error("--sysroot is required for execution")
    if args.restore_only and args.pixels:
        parser.error("The recovery process cannot render cards.")
    trusted = verify_kit(args)
    guidance, recovery = {}, dict(RESTORE)
    with tempfile.TemporaryDirectory(prefix="f15-arm-linux-") as directory:
        work = Path(directory)
        image = work / "image"
        (image / "lib").mkdir(parents=True)
        if args.sysroot is not None:
            runtime(args.sysroot, image)
        rescue, backup = copy_product(args.directory, image, restore=True)
        products = {rescue: backup}
        if not args.restore_only:
            candidate, data = copy_product(args.directory, image)
            products[candidate] = data
            identity = f'-DF15_CANDIDATE_SHA256="{hashlib.sha256(data).hexdigest()}"'
            common = ("cc", "portable_handoff.c", "-std=c99", identity)
            guidance.update(CLIENTS)
            guidance["produce"] = (*common, "-DF15_STAGE")
            recovery["consume"] = common
            if args.pixels or args.build_only:
                guidance["portable_pixels"] = ("cc", "portable_pixels.c", "-std=c99")
            if args.pixels:
                (image / "portable_pixels.bin").write_bytes(read(args.pixels))
        for product, original in products.items():
            if trusted is not None and original != trusted["lib/" + product.name]:
                raise SystemExit("Copied library differs from the verified input.")
        if guidance:
            build(args.zig, work, image, candidate, guidance)
        build(args.zig, work, image, rescue, recovery)
        clients = [image / "provider_abi", image / "portable_host"] if guidance else ["--restore-only"]
        subprocess.run([sys.executable, "-I", "-B", ROOT / "tools/arm_clients.py", "--linux",
                        *clients, image / "portable_restore"], check=True)
        for product, original in products.items():
            if read(product) != original:
                raise SystemExit("Library changed during linking.")
        if not args.build_only:
            run(image, recipe(guidance, recovery, args.pixels))
        for product, original in products.items():
            if read(product) != original or read(args.directory / product.name) != original:
                raise SystemExit("Library changed during the test.")
            print(f"{product.name}  SHA-256 {hashlib.sha256(original).hexdigest()}")
        if trusted is not None and verify_kit(args) != trusted:
            raise SystemExit("The trusted kit changed during testing.")
        outcome = "linked only, no execution" if args.build_only else "passed"
        print(f"ARM Linux {', '.join([*guidance, *recovery])} ({outcome})")


if __name__ == "__main__":
    try:
        main()
    except ValueError as error:
        raise SystemExit("Expected a stable, regular local library file.") from error
    except subprocess.TimeoutExpired as error:
        raise SystemExit("ARM Linux test timed out.") from error
    except subprocess.CalledProcessError as error:
        raise SystemExit(f"ARM Linux test step exited with status {error.returncode}.") from error
    except OSError as error:
        raise SystemExit(error.strerror) from error
