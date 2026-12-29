"""Verify the dynamic links of the Arm bench callers. Never load a target image."""
from pathlib import Path
import runpy
import struct
import sys

LIBRARY = runpy.run_path(str(Path(__file__).with_name("arm_library.py")))
PROFILE = LIBRARY["PROFILE"]
require = PROFILE["require"]
GUIDANCE = LIBRARY["GUIDANCE"]
RESTORE = LIBRARY["RESTORE"]
CLIENTS = {
    "provider_abi": (GUIDANCE, GUIDANCE.exports),
    "dispatch": (GUIDANCE, {name for name in GUIDANCE.exports if name.startswith(b"f15_dispatch_")}),
    "portable_restore": (RESTORE, RESTORE.exports),
}
LOADER_API = {b"dlopen", b"dlclose", b"dlsym", b"dlerror", b"dladdr"}
# Standalone callers are checked individually, outside the three-client CLI.
LIBC_CLIENTS = {"lifecycle": LOADER_API, "storage": {b"fsync", b"rename"}}
# The C linker supplies the interpreter and libc. Unknown search, filter,
# audit and dependency tags must not silently expand this bench profile.
TAGS = {
    2, 3, 4, 5, 6, 10, 11, 12, 13, 17, 18, 19, 20, 21, 23, 24, 25, 26, 27, 28, 30, 32, 33,
    0x6ffffef5, 0x6ffffff0, 0x6ffffffa, 0x6ffffffb, 0x6ffffffe, 0x6fffffff,
}


def only(rows, kind):
    found = [row for row in rows if row.kind == kind]
    require(len(found) == 1)
    return found[0]


def check(data, role, *, qnx):
    standalone = role in LIBC_CLIENTS
    require(isinstance(qnx, bool) and (standalone or role in CLIENTS))
    product, expected = (None, LIBC_CLIENTS[role]) if standalone else CLIENTS[role]
    if qnx:
        require(PROFILE["check"](data, relocatable=False, d16=True) == (1, 1))
        loader, libc = b"/usr/lib/ldqnx.so.2\0", b"libc.so.3"
    else:
        # Zig's Linux startup object contributes partial Arm attributes to
        # the linked program. Verify the link only. Check caller objects separately.
        require(len(data) >= 52 and data[:7] == b"\x7fELF\1\1\1")
        require(PROFILE["interpreter"](data) == (1, 0))
        loader, libc = b"/lib/ld-linux.so.3\0", b"libc.so.6"
    kind, machine, version, entry, ph, sh, flags, eh, ps, np, ss, ns = struct.unpack_from(
        "<HH5I5H", data, 16)
    require(kind in (2, 3) and machine == 40 and version == 1 and eh == 52 and entry)
    require(ps == 32 and (qnx or flags == 0x05000200))  # Linux EABI5, base floating-point PCS
    require(ss == 40 and 0 < ns <= 512 and sh >= 52 and sh + ns * ss <= len(data))
    segments = [LIBRARY["Segment"](*s) for s in struct.iter_unpack("<8I", data[ph:ph + np * ps])]
    sections = [LIBRARY["Section"](*s) for s in struct.iter_unpack("<10I", data[sh:sh + ns * ss])]
    interp = only(segments, 3)
    require(data[interp.start:interp.start + interp.size] == loader)
    loads = [p for p in segments if p.kind == 1]

    def position(addr, size, mode=4):
        require(0 < size <= 65536 and addr + size <= 2**32)
        positions = [p.start + addr - p.addr for p in loads if p.flags & mode == mode
                     and p.addr <= addr and addr + size <= p.addr + p.size and p.size <= p.memory]
        require(len(positions) == 1 and positions[0] + size <= len(data))
        return positions[0]

    position(entry & ~1, 2, 5)
    dynamic = only(segments, 2)
    require(dynamic.start == position(dynamic.addr, dynamic.size) and dynamic.size % 8 == 0)
    require(dynamic.size == dynamic.memory)
    records = list(struct.iter_unpack("<II", data[dynamic.start:dynamic.start + dynamic.size]))
    require((0, 0) in records)
    null = records.index((0, 0))
    require(all(row == (0, 0) for row in records[null:]))
    needed = [value for tag, value in records[:null] if tag == 1]
    tags = {tag: value for tag, value in records[:null] if tag != 1}
    require(len(needed) == (1 if standalone else 2) and len(tags) + len(needed) == null)
    require({2, 5, 6, 10, 11, 20, 23} <= tags.keys() <= TAGS)

    # Cross-check the section sizes and offsets against the loadable tables.
    symbols = only(sections, 11)
    require(0 < symbols.link < ns and symbols.stride == tags.get(11) == 16)
    strings = sections[symbols.link]
    require(strings.kind == 3 and strings.size == tags.get(10))
    require(symbols.addr == tags.get(6) and symbols.start == position(symbols.addr, symbols.size))
    require(strings.addr == tags.get(5) and strings.start == position(strings.addr, strings.size))
    names = data[strings.start:strings.start + strings.size]
    require(names[0] == names[-1] == 0)
    dependencies = {libc} if standalone else {product.soname, libc}
    require({LIBRARY["string"](names, i) for i in needed} == dependencies)

    table = data[symbols.start:symbols.start + symbols.size]
    require(table[:16] == bytes(16) and len(table) % 16 == 0)
    count = len(table) // 16
    if 4 in tags:  # SysV DT_HASH records the number of dynamic symbols independently.
        require(struct.unpack_from("<II", data, position(tags[4], 8))[1] == count)
    versions = tags.get(0x6ffffff0)  # DT_VERSYM
    if versions is not None:
        versions = struct.unpack_from("<%dH" % count, data, position(versions, 2 * count))
    imports = {}
    # A storage probe must call the filesystem directly and never the loader.
    watched = expected | LOADER_API if standalone else ()
    for i, (offset, _, _, info, other, section) in enumerate(struct.iter_unpack("<IIIBBH", table)):
        name = LIBRARY["string"](names, offset)
        if name.startswith(b"f15_") or name in watched:
            require(name not in imports and (info, other, section) == (0x12, 0, 0))  # GLOBAL FUNC UND
            require(standalone or versions is None or versions[i] == 1)  # Unversioned F15 API
            imports[name] = i
    require(imports.keys() == expected)

    # A name alone is insufficient. Every required function needs a distinct
    # ARM jump slot in the loader's actual DT_JMPREL table.
    require(tags.get(20) == 17 and tags.get(2, 0) % 8 == 0)  # DT_PLTREL == DT_REL
    size = tags[2]
    start = position(tags[23], size)
    slots, targets = set(), set()
    for target, info in struct.iter_unpack("<II", data[start:start + size]):
        index = info >> 8
        require(info & 255 == 22 and 0 < index < count and index not in slots)
        require(target % 4 == 0 and target not in targets)
        position(target, 4, 6)
        slots.add(index)
        targets.add(target)
    require(slots.issuperset(imports.values()))


def check_restore(data, *, qnx):
    """Verify one recovery caller without requiring the candidate or its callers."""
    check(data, "portable_restore", qnx=qnx)


def main(args):
    index = 0
    try:
        require(args and args[0] in ("--linux", "--qnx"))
        qnx = args[0] == "--qnx"
        if args[1:2] == ["--restore-only"]:
            require(len(args) == 3 and not args[2].startswith("--"))
            index = 1
            check_restore(PROFILE["local"](args[2]), qnx=qnx)
            scope = "restore_only imports=2"
        else:
            require(len(args) == 4 and not any(arg.startswith("--") for arg in args[1:]))
            for index, (role, path) in enumerate(zip(CLIENTS, args[1:]), 1):
                check(PROFILE["local"](path), role, qnx=qnx)
            scope = "imports=9,5,2"
    except (Exception, KeyboardInterrupt):
        print("ARM_CLIENTS_UNCONFIRMED item=%d vehicle_install=blocked" % index)
        return 2
    result = "qnx d16 declarations_only" if qnx else "linux link_only isa=unverified"
    print("ARM_CLIENTS_MATCH %s %s os=unverified vehicle_install=blocked" % (result, scope))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
