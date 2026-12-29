"""Inside the unprivileged lab container only. Boot one isolated Arm Linux VM per phase."""
from base64 import b64decode
from hashlib import sha256
import json
import os
from pathlib import Path
import selectors
import stat
import struct
import subprocess
import sys
import time

GUEST = Path("/opt/guest")
ARMEL = Path("/opt/armel")
DISK = Path("trial.img")
RAM = Path("initrd")
STEPS = {
    "storage": ("publish", "inspect"),
    "bench": ("stage", "first", "second", "third", "blocked", "rollback", "audit"),
    "power": ("copy", "draft", "switch", "resolve", "reverse", "inspect"),
    "pilot": ("consume", "replay"),
    "restart": ("prepare", "interrupt", "recover", "verify"),
}
SCRATCH_STEPS = {key: STEPS[key] for key in ("pilot", "restart")}
GUIDANCE = "lib/libf15_guidance.so.1"
RESCUE = "lib/libf15_restore.so.1"
PYTHON = "usr/bin/python3.11"
BENCH = ("tools/bench_install.py", "tests/bench_restart.py", "tests/guest/power.py")
SPACE_INPUTS = ("tools/bench_install.py", "tests/bench_restart.py", "tests/guest/pressure.py")
SPACE_ERRORS = ("SPACE_FULL_CLOSE", "SPACE_FULL_INSTALL", "SPACE_FULL_START", "SPACE_FULL_ROLLBACK")
SPACE_STEPS = {"space": ("exhaust", "rollback", "verify")}
SPACE_FINISH = "SPACE_LAB_PASS enospc=4 ext4=clean reference=unchanged prior=restored os=Linux qnx=untested vehicle_install=blocked"
BARRIERS = {"copy", "draft", "switch", "reverse"}
EVIDENCE = {
    "POWER_COPY_BARRIER": ("CANARY_READBACK_PASS",),
    "POWER_DRAFT_BARRIER": ("CANARY_UNSYNCED_LOST", "CANARY_UNSYNCED_RETAINED"),
    "POWER_RESOLVE_PASS": ("OBSERVED_BEFORE", "OBSERVED_INTERRUPTED_BEFORE", "OBSERVED_REQUESTED"),
}
FINISH = "GUEST_LAB_PASS ext4=clean reference=unchanged receipts=12 os=Linux qnx=untested vehicle_install=blocked"
SCRATCH_FINISH = "SCRATCH_LAB_PASS ext4=clean reference=unchanged receipts=12 os=Linux qnx=untested vehicle_install=blocked"


CACHE_FINISH = "CACHE_LAB_PASS control_saved=4096 control_lost=4096 ext4=clean reference=unchanged receipts=12 os=Linux qnx=untested vehicle_install=blocked"
CACHE_MARKERS = {"STORAGE_PUBLISH_PASS": "LAB_CACHE_VISIBLE", "STORAGE_INSPECT_PASS": "LAB_CACHE_LOST"}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def profile(scratch, pressure, cache_loss=False):
    require(type(scratch) is bool and type(pressure) is bool and not (scratch and pressure), "invalid profile")
    require(type(cache_loss) is bool and not (cache_loss and (scratch or pressure)), "invalid cache profile")
    if cache_loss:
        return STEPS, CACHE_FINISH
    if pressure:
        return SPACE_STEPS, SPACE_FINISH
    return (SCRATCH_STEPS, SCRATCH_FINISH) if scratch else (STEPS, FINISH)


def command(*args):
    return subprocess.check_output(args, timeout=60, stderr=subprocess.STDOUT).decode("ascii")


def cpio(files):
    """Fixed names and independent regular files only, Linux newc format."""
    data = bytearray()

    def aligned(block):
        data.extend(block)
        data.extend(b"\0" * (-len(data) % 4))

    names = {"dev", "state"}
    for key in files:
        names.update(str(p) for p in Path(key).parents if str(p) != ".")
    directories = {name: (stat.S_IFDIR | 0o755, b"") for name in sorted(names)}
    entries = {**directories, **files, "TRAILER!!!": (0, b"")}
    for ino, (name, (mode, body)) in enumerate(entries.items(), 1):
        label = name.encode("ascii") + b"\0"
        header = (ino, mode, 0, 0, 1, 0, len(body), 0, 0, 0, 0, len(label), 0)
        aligned(b"070701" + "".join(f"{n:08x}" for n in header).encode("ascii") + label)
        aligned(body)
    data.extend(b"\0" * (-len(data) % 512))
    return data


def drivers(kernel):
    release = kernel.name[len("vmlinuz-"):]
    modules = []
    for name in ("virtio_mmio", "virtio_blk", "ext4"):
        for spec in command("modprobe", "-d", GUEST, "-S", release, "--show-depends", name).splitlines():
            parts = spec.split()
            require(len(parts) == 2, "unsupported module dependency for " + name)
            action, source = parts
            if action == "builtin":
                continue
            path = Path(source)
            require(action == "insmod" and GUEST in path.resolve().parents and path.suffix == ".ko",
                    "expected an uncompressed module for " + name)
            # armv8 crypto instructions are optional and absent on the emulated A15.
            if path.name != "crc32-arm-ce.ko" and path not in modules:
                modules.append(path)
    require(0 < len(modules) < 32, "unexpected driver count")
    return {f"drivers/{i}": path.read_bytes() for i, path in enumerate(modules)}


def runtime(names):
    result = {}
    for name in names:
        candidates = [ARMEL / base / "arm-linux-gnueabi" / name for base in ("lib", "usr/lib")]
        path, = [file for file in candidates if file.is_file() and ARMEL in file.resolve().parents]
        result["lib/" + name] = path.read_bytes()
    return result


def python_runtime():
    result = runtime(("libgcc_s.so.1", "libm.so.6", "libexpat.so.1", "libz.so.1", "libffi.so.8", "libcrypto.so.3",
                      "libssl.so.3", "libbz2.so.1.0", "liblzma.so.5"))
    result[PYTHON] = (ARMEL / PYTHON).read_bytes()
    for path in sorted((ARMEL / "usr/lib/python3.11").rglob("*")):
        if path.suffix in (".py", ".so") and path.is_file() and ARMEL in path.resolve().parents:
            result[str(path.relative_to(ARMEL))] = path.read_bytes()
    return result


def ramdisk(common, supplied, role):
    files = common.copy()
    if role == "storage":
        files["storage-test"] = supplied["storage-test"]
    elif role in ("bench", "space"):
        files.update(python_runtime())
        files.update({name: supplied[name] for name in (SPACE_INPUTS if role == "space" else BENCH)})
    else:
        library = RESCUE if role == "restore" else GUIDANCE
        program = role + "-restart"
        files.update({program: supplied[program], library: supplied[library]})
    require((RESCUE in files) == (role == "restore") and (GUIDANCE in files) == (role in ("pilot", "select")),
            "mixed roles")
    return cpio({name: (stat.S_IFREG | 0o555, body) for name, body in files.items()})


def footprint(count, size):
    """Use wholly generated bytes with a requested aggregate footprint."""
    require(1 <= count <= 1024 and count <= size <= 96 * 1024 * 1024, "footprint outside test bounds")
    folder = Path("seed/reference")
    folder.mkdir(parents=True)
    total, plus = divmod(size, count)
    for i in range(count):
        length = total + (i < plus)
        part = sha256(f"synthetic-{i}".encode()).digest()
        (folder / f"part-{i:04d}").write_bytes((part * ((length + 31) // 32))[:length])
    with DISK.open("xb") as target:
        target.truncate(192 * 1024 * 1024)
    command("mkfs.ext4", "-q", "-F", "-m", "0", "-d", "seed", DISK)
    with DISK.open("r+b") as target:
        target.write(b"F15-DISPOSABLE-ARM-LAB-v1\0")


def dirty():
    with DISK.open("rb") as disk:
        disk.seek(1024)
        head = disk.read(1024)
    require(head[56:58] == b"\x53\xef" and struct.unpack_from("<I", head, 92)[0] & 4, "not journalled ext4")
    return bool(struct.unpack_from("<I", head, 96)[0] & 4)


def serial(process, expected, final, replay, disk=None):
    """Match complete serial lines in order. Never infer success from a timeout."""
    end = time.monotonic() + 90
    failures = SPACE_ERRORS if expected == "SPACE_EXHAUST_PASS" else ()
    pending = ["LAB_MOUNTED", *failures, expected]
    if disk is not None and expected in CACHE_MARKERS:
        pending.append(CACHE_MARKERS[expected])
    if not expected.endswith("_BARRIER"):
        pending.append("LAB_UNMOUNTED" if final else "LAB_CUT_READY")
    observed = None
    recovered = False
    buffer = b""
    with selectors.DefaultSelector() as reader:
        reader.register(process.stdout, selectors.EVENT_READ)
        if disk is not None:
            reader.register(disk.endpoint, selectors.EVENT_READ, disk)
        while pending:
            left = end - time.monotonic()
            events = reader.select(left) if left > 0 else ()
            require(events, "serial deadline exceeded")
            serial_ready = False
            for key, _ in events:
                if key.data is None:
                    serial_ready = True
                else:
                    key.data.poll(reader)
            if not serial_ready:
                continue
            block = os.read(process.stdout.fileno(), 16384)
            require(block, "early QEMU exit")
            buffer += block
            require(len(buffer) <= 65536, "oversize serial line")
            while b"\n" in buffer:
                raw, buffer = buffer.split(b"\n", 1)
                line = raw.rstrip(b"\r").decode("ascii", "replace")
                if "EXT4-fs (vda): recovery complete" in line:
                    require(not recovered and pending and pending[0] == "LAB_MOUNTED", "late or duplicate replay")
                    recovered = True
                if line.startswith(("OBSERVED_", "CANARY_")):
                    require(pending and pending[0] == expected and not observed and
                            line in EVIDENCE.get(expected, ()), "unexpected outcome")
                    observed = line
                if line.startswith(("LAB_", "STORAGE_", "BENCH_", "POWER_", "RESTART_", "PILOT_", "SCRATCH_", "SPACE_")):
                    require(pending and line == pending.pop(0), "unexpected serial marker: " + line[:112])
                elif "Kernel panic" in line or "Assertion" in line:
                    raise RuntimeError("guest failure: " + line[:112])
        require(recovered == replay, "journal replay did not match previous unclean exit")
        require(bool(observed) == (expected in EVIDENCE), "missing phase evidence")
        if observed:
            print(observed, flush=True)
        for failure in failures:
            print(failure, flush=True)


def boot(kernel, suite, phase, replay, scratch=False, backend=None):
    final = phase == "verify"
    suffix = "BARRIER" if phase in BARRIERS else "PASS"
    prefix = "SCRATCH_" if scratch else ""
    expected = prefix + f"{suite}_{phase}_{suffix}".upper()
    action = (suite + "-" if suite in ("storage", "power", "space") else "") + phase
    drive = "nbd:unix:/scratch/block.sock" if backend is not None else DISK
    argv = ["qemu-system-arm", "-no-user-config", "-nodefaults", "-no-reboot", "-display", "none",
            "-monitor", "none", "-serial", "stdio", "-nic", "none", "-machine", "virt,gic-version=2,highmem=off",
            "-accel", "tcg", "-smp", "1", "-cpu", "cortex-a15", "-m", "256M",
            "-kernel", kernel, "-initrd", RAM, "-append", "console=ttyAMA0 rdinit=/init loglevel=7 -- " + action,
            "-drive", f"file={drive},if=none,id=test,format=raw,cache=writeback",
            "-device", "virtio-blk-device,drive=test"]
    require(dirty() == replay, "unexpected ext4 journal state before boot")
    disk = backend() if backend is not None else None
    try:
        if disk is not None:
            disk.start()
        with subprocess.Popen(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT) as vm:
            try:
                serial(vm, expected, final, replay, disk)
                if disk is not None:
                    disk.fence()
            finally:
                vm.kill()
                result = vm.wait(timeout=10)
            require(result == -9, "guest did not remain stopped at the expected barrier")
        if disk is not None:
            pending, changed = disk.audit(not replay, final)
            if expected in CACHE_MARKERS:
                print(CACHE_MARKERS[expected], flush=True)
            print(f"CACHE_{expected} pending={pending} changed={changed}", flush=True)
    finally:
        if disk is not None:
            disk.close()
    require(dirty() != final, "unexpected ext4 journal state after boot")
    print(expected, "journal=" + ("replayed" if replay else "fresh"),
          "end=" + ("clean" if final else "cut"), flush=True)


def pilot_audit(folder, pin):
    """Check all twelve little-endian records after clean unmount, without loading either library."""
    entries = list(folder.iterdir())
    require(len(entries) == 12 and all(item.is_file() and not item.is_symlink() for item in entries),
            "pilot inventory changed")
    for source in (1, 2):
        for cut in range(1, 7):
            identity = (1 << 32) + 10 * source + cut
            fields = [identity + offset for offset in range(0, 600, 100)]
            expected = struct.pack("<8Q", *fields, source, identity + 600) + pin
            size = 48 if cut == 1 else 96
            entry = folder / f"spent-{source}-{cut}"
            require(entry in entries and entry.stat().st_size == size and entry.read_bytes() == expected[:size],
                    "pilot receipt changed")


def space_audit(root):
    """Check a static bench-restart dump against a known tree independent of guest output."""

    # Sorted ASCII paths including the root, NUL, then D or F + raw SHA-256.
    # After a reviewed fixture change, recheck the bounds and regenerate with
    # python3 -I -B tests/guest/space_audit_check.py --fingerprint
    expected = "554205287672756c7e44dbf0bf0d1ba802dc55e0d8029e0eade8fe1caf7d092e"
    rows = []

    def collect(path):
        relative = path.relative_to(root.parent)
        if len(rows) >= 99 or len(relative.parts) > 4:
            raise RuntimeError("Unexpected installer tree size")
        key = relative.as_posix().encode("ascii") + b"\0"
        info = path.lstat()
        if stat.S_ISDIR(info.st_mode):
            rows.append(key + b"D")
            for child in path.iterdir():
                collect(child)
        elif stat.S_ISREG(info.st_mode) and info.st_nlink == 1 and 0 < info.st_size <= 5120:
            rows.append(key + b"F" + sha256(path.read_bytes()).digest())
        else:
            raise RuntimeError("Unexpected installer entry")

    if not isinstance(root, Path) or root.name != "bench-restart":
        raise RuntimeError("Unexpected installer root")
    try:
        collect(root)
    except (OSError, ValueError) as error:
        raise RuntimeError("Unreadable installer tree") from error
    if sha256(b"".join(sorted(rows))).hexdigest() != expected:
        raise RuntimeError("Installer tree changed")


def audit(pin):
    command("e2fsck", "-fn", DISK)
    Path("readback").mkdir()
    command("debugfs", "-R", "rdump /reference readback", DISK)
    if pin is None:
        command("debugfs", "-R", "rdump /run/bench-restart readback", DISK)
        space_audit(Path("readback/bench-restart"))
    else:
        command("debugfs", "-R", "rdump /run/pilot readback", DISK)
        pilot_audit(Path("readback/pilot"), pin)

    def contents(root):
        return {p.name: sha256(p.read_bytes()).digest() for p in (Path(root) / "reference").iterdir()}

    require(contents("seed") == contents("readback"), "reference changed")


def main(backend=None):
    require(Path.cwd() == Path("/scratch") and os.getuid() == os.geteuid() == 65534 and
            os.getgid() == 65534 and not list(Path.cwd().iterdir()), "private lab scratch space required")
    request = json.load(sys.stdin)
    supplied = {key: b64decode(value, validate=True) for key, value in request["files"].items()}
    kernel, = (GUEST / "boot").glob("vmlinuz-*")
    common = {"init": supplied["init"], "f15-lab": b"", **drivers(kernel),
              **runtime(("ld-linux.so.3", "libc.so.6"))}
    print(command("qemu-system-arm", "--version").splitlines()[0], kernel.name, flush=True)
    footprint(*request["footprint"])
    scratch, pressure = request["scratch"], request["pressure"]
    cache_loss = request.get("cache_loss", False)
    steps, finish = profile(scratch, pressure, cache_loss)
    require(cache_loss == (backend is not None), "cache profile mismatch")
    if pressure:
        require(set(supplied) == {"init", *SPACE_INPUTS}, "unexpected space test inputs")
    previous = None
    for suite, phases in steps.items():
        for phase in phases:
            role = ("select" if phase == "prepare" else "restore") if suite == "restart" else suite
            if role == "power":
                role = "bench"
            if role != previous:
                RAM.write_bytes(ramdisk(common, supplied, role))
            began = time.monotonic()
            print(f"Booting {suite}/{phase}", file=sys.stderr, flush=True)
            boot(kernel, suite, phase, previous is not None, scratch, backend)
            print(f"Verified {suite}/{phase} in {time.monotonic() - began:.1f}s", file=sys.stderr, flush=True)
            previous = role
    audit(None if pressure else sha256(supplied[GUIDANCE]).digest())
    print(finish, flush=True)
