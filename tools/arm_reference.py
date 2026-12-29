"""Compare selected Arm build attributes on the already authenticated backup archives."""
from pathlib import Path
import runpy
import struct
import sys

TOOLS = Path(__file__).resolve().parent
PREFLIGHT = runpy.run_path(str(TOOLS / "bench_preflight.py"))
LIBRARY = runpy.run_path(str(TOOLS / "arm_library.py"))
PROFILE = LIBRARY["PROFILE"]
require = PROFILE["require"]


def loader_shape(data):
    """Check page alignment and a declared, file-backed SysV hash table."""
    offset, size, count = struct.unpack_from("<I10xHH", data, 28)
    # check() has already bounded the program headers and the interpreter.
    headers = [LIBRARY["Segment"](*row) for row in
               struct.iter_unpack("<8I", data[offset:offset + size * count])]
    loads = [p for p in headers if p.kind == 1]
    require(loads and all(p.align == 4096 and (p.addr - p.start) % 4096 == 0 and
                          p.start + p.size <= len(data) for p in loads))
    dynamic, = [p for p in headers if p.kind == 2]
    require(0 < dynamic.size <= 32768 and dynamic.start + dynamic.size <= len(data))
    tags = list(struct.iter_unpack("<II", data[dynamic.start:dynamic.start + dynamic.size]))
    address, = [value for key, value in tags[:tags.index((0, 0))] if key == 4]
    segment, = [p for p in loads if p.addr <= address and address + 8 <= p.addr + p.size]
    buckets, entries = struct.unpack_from("<II", data, segment.start + address - segment.addr)
    require(buckets and entries and address + 8 + 4*(buckets + entries) <= segment.addr + segment.size)


def validate_pair(folder):
    for spec in (LIBRARY["GUIDANCE"], LIBRARY["RESTORE"]):
        data = PROFILE["local"](folder / spec.soname.decode("ascii"))
        LIBRARY["check"](data, restore=spec is LIBRARY["RESTORE"])
        loader_shape(data)


def main(args):
    count = loaders = qnx = 0

    def inspect(data):
        nonlocal count, loaders, qnx
        declared, matched = PROFILE["check"](data, relocatable=False)
        if pair:
            loader_shape(data)
        loaders += declared
        qnx += matched
        count += 1

    try:
        pair = args[6:7] == ["--pair"]
        require(len(args) == (8 if pair else 6) and args[2] == "--originals")
        if pair:
            validate_pair(Path(args[7]))
            args = args[:6]
        body, root, scope, records, files, _, match = PREFLIGHT["preflight"](args)
        PROFILE["require"](match)
        PREFLIGHT["survey"](body, root, scope, records, files, [*args, "--survey"], inspect_elf=inspect)
        require(count)
        if pair:
            require(loaders and loaders == qnx)
    except (Exception, KeyboardInterrupt):
        print("ARM_REFERENCE_UNCONFIRMED recovery=unverified vehicle_install=blocked")
        return 2
    if pair:
        print("ARM_PAIR_MATCH load_alignment=4096 sysv_hash=present vehicle_install=blocked")
    print("ARM_REFERENCE_MATCH files=%d armv7_a le32 eabi5 base_pcs enum32 wchar32 "
          "interpreters=%d ldqnx2=%d os=unverified recovery=unverified vehicle_install=blocked"
          % (count, loaders, qnx))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
