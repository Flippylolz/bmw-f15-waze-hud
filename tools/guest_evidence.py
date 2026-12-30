"""Classify verified transfer evidence in memory. Never unpack or start a guest."""
from collections import Counter
from hashlib import sha256
from pathlib import Path, PurePosixPath
import runpy
import sys

TOOLS = Path(__file__).resolve().parent
PREFLIGHT = runpy.run_path(str(TOOLS / "bench_preflight.py"))
ARM = runpy.run_path(str(TOOLS / "arm_profile.py"))
IMAGES = (".ifs", ".img", ".raw", ".iso", ".qcow", ".qcow2", ".vmdk", ".vdi", ".vhd", ".vhdx", ".ova")
RUNTIME = {"ldqnx.so.2": "loader_elf", "libc.so.3": "libc_elf"}
# QNX 6.5 startup_header.signature, in native byte order (see docs/GUEST_EVIDENCE.md).
STARTUP_MARKERS = {"header_le_files": (0x00FF7EEB).to_bytes(4, "little"),
                   "header_be_files": (0x00FF7EEB).to_bytes(4, "big")}
FIELDS = ("files", "file_bytes", "elf_files", "arm_elf", "loader_requests", "image_names", "package_names",
          "startup_elf", "kernel_elf", "loader_elf", "libc_elf", "unconfirmed_names", *STARTUP_MARKERS)
LIMITS = "guest_boot=unverified recovery=unverified vehicle_install=blocked"


def component(name):
    if name == "startup" or name.startswith("startup-"):
        return "startup_elf"
    if name == "procnto" or name.startswith("procnto-"):
        return "kernel_elf"
    return RUNTIME.get(name)


def header_hints(stream):
    """Report each byte order at most once per file. A hit alone cannot validate a header."""
    found = set()
    tail = b""
    while block := stream.read(256 * 1024):
        window = tail + block
        for field, marker in STARTUP_MARKERS.items():
            if marker in window:
                found.add(field)
        tail = window[-3:]  # a four-byte marker can cross a read boundary
    return found


def census(args):
    require = PREFLIGHT["require"]
    require(len(args) == 6 and args[2] == "--originals")
    body, root, scope, records, files, _, match = PREFLIGHT["preflight"](args)
    require(match)
    counts = Counter(files=len(files), file_bytes=sum(size for size, _ in files.values()))
    compatible = set()

    def inspect(data):
        # The survey calls this once per distinct ELF path. Rejoin to its
        # verified inventory by payload identity without retaining the bytes.
        counts["elf_files"] += 1
        try:
            requested, matched = ARM["check"](data, relocatable=False)
        except ARM["Unconfirmed"]:
            return
        counts["arm_elf"] += 1
        counts["loader_requests"] += matched
        if requested == matched:  # no interpreter, or the expected QNX interpreter
            compatible.add((len(data), sha256(data).hexdigest()))

    PREFLIGHT["survey"](body, root, scope, records, files, [*args, "--survey"], inspect_elf=inspect)
    # Reuse the verified in-memory transfer. All original observations have
    # already matched. Iterate distinct stored paths, never the outer ZIP bytes.
    with PREFLIGHT["bounded_zip"](body) as transfer:
        for path in files:
            with transfer.open(root + "/files" + path) as member:
                counts.update(header_hints(member))

    # Only regular file paths participate. A directory, alias or absence
    # cannot supply a payload. An image-like name warrants manual review only.
    for path, identity in files.items():
        name = PurePosixPath(path).name
        lower = name.lower()
        if lower == "ifs" or lower.startswith("ifs-") or lower.endswith(IMAGES):
            counts["image_names"] += 1
        if lower.startswith(("swfl_", "swfl-", "btld_", "btld-")) or lower.endswith((".swfl", ".btld")):
            counts["package_names"] += 1
        role = component(name)
        if role:
            counts[role if identity in compatible else "unconfirmed_names"] += 1
    return counts


def main(args):
    try:
        counts = census(args)
    except (Exception, KeyboardInterrupt):
        # Parsing errors can contain private paths, identifiers or member data.
        print("UNVERIFIED", LIMITS)
        return 2
    review = any(counts[key] for key in ("image_names", "package_names", "startup_elf", "kernel_elf", *STARTUP_MARKERS))
    print("CANDIDATE_REVIEW_REQUIRED" if review else "NO_GUEST_EVIDENCE",
          " ".join(f"{key}={counts[key]}" for key in FIELDS), LIMITS)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
