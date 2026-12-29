"""Check our stripped, freestanding LLD products as data. Never load a library."""
from collections import namedtuple
from pathlib import Path
import runpy
import struct
import sys

PROFILE = runpy.run_path(str(Path(__file__).with_name("arm_profile.py")))
require = PROFILE["require"]
Product = namedtuple("Product", "soname exports")
GUIDANCE = Product(b"libf15_guidance.so.1", {
    b"f15_dispatch_open", b"f15_dispatch_push", b"f15_dispatch_tick",
    b"f15_dispatch_present", b"f15_dispatch_stop", b"f15_update_same",
    b"f15_update_select_confirmed", b"f15_update_matches", b"f15_update_restore",
})
RESTORE = Product(b"libf15_restore.so.1", {b"f15_update_same", b"f15_update_restore"})
Segment = namedtuple("Segment", "kind start addr physical size memory flags align")
Section = namedtuple("Section", "name kind flags addr start size link info align stride")


def string(table, offset):
    end = table.find(b"\0", offset)
    require(end >= offset)
    return table[offset:end]


def exports(symbols, strings, hashes, text, index, expected):
    count = 1 + len(expected)
    require(len(symbols) == 16 * count and symbols[:16] == bytes(16))
    # Check that every definition is reachable through the linked SysV hash table.
    buckets, chains = struct.unpack_from("<II", hashes)
    require(0 < buckets <= 256 and chains == count and len(hashes) == 8 + 4 * (buckets + count))
    table = struct.unpack_from("<%dI" % (buckets + count), hashes, 8)
    found = set()
    for i, (offset, address, length, info, other, section) in enumerate(
            struct.iter_unpack("<IIIBBH", symbols[16:]), 1):
        require((info, other, section) == (0x12, 0, index))  # GLOBAL FUNC DEFAULT in .text
        require(length > 0 and text.addr <= address and address + length <= text.addr + text.size)
        name = string(strings, offset)
        require(name in expected and name not in found)
        found.add(name)
        value = 0
        for byte in name:
            value = (value << 4) + byte
            value = (value ^ ((value & 0xf0000000) >> 24)) & 0x0fffffff
        entry = table[value % buckets]
        seen = set()
        while entry:
            require(entry < count and entry not in seen)
            seen.add(entry)
            entry = table[buckets + entry]
        require(i in seen)


def check(data, *, restore=False):
    """Require the caller's chosen product even if the input has been renamed."""
    require(isinstance(restore, bool))
    product = RESTORE if restore else GUIDANCE
    require(PROFILE["check"](data, relocatable=False, d16=True) == (0, 0))
    kind, entry, ph, sh, flags, np, ns, names = struct.unpack_from("<H6xIIII4xH2xHH", data, 16)
    require((kind, entry, flags) == (3, 0, 0x05000200))  # ET_DYN, EABI5, soft float
    require(np == 8 and 0 < names < ns <= 16)
    segments = [Segment(*row) for row in struct.iter_unpack("<8I", data[ph:ph + np * 32])]
    # Exact LLD layout. Three separate LOAD regions (R, RX, RW), no TLS or
    # interpreter, GNU RELRO, non-executable stack and the Arm unwind index.
    require([(p.kind, p.flags) for p in segments] == [
        (6, 4), (1, 4), (1, 5), (1, 6), (2, 6), (0x6474e552, 4),
        (0x6474e551, 6), (0x70000001, 4)])
    ro, rx, rw, dynamic = segments[1:5]
    for p in (ro, rx, rw):
        require(0 < p.size <= p.memory and p.start + p.size <= len(data))
        require(p.align == 4096 and (p.addr - p.start) % p.align == 0)
    require(ro.addr == ro.start == 0 and ro.memory <= rx.addr and rx.addr + rx.memory <= rw.addr)

    def body(section):
        require(section.start + section.size <= len(data))
        return data[section.start:section.start + section.size]

    sections = [Section(*row) for row in struct.iter_unpack("<10I", data[sh:sh + ns * 40])]
    require(not any(sections[0]) and sections[names].size <= 4096)  # Reserve SHN_UNDEF.
    labels = body(sections[names])
    by_name = {string(labels, s.name): i for i, s in enumerate(sections)}
    allowed = {b"": 0, b".dynsym": 11, b".hash": 5, b".dynstr": 3, b".ARM.exidx": 0x70000001,
               b".rodata": 1, b".text": 1, b".dynamic": 6, b".relro_padding": 8, b".comment": 1,
               b".ARM.attributes": 0x70000003, b".shstrtab": 3}
    require(len(by_name) == ns and by_name.get(b"") == 0 and by_name.get(b".shstrtab") == names)
    require({b".text", b".dynsym", b".dynstr", b".hash", b".dynamic"} <= by_name.keys())
    for name, i in by_name.items():
        section = sections[i]
        require(allowed.get(name) == section.kind and not section.flags & 0x400)  # SHF_TLS
        require(not section.flags & 4 or name == b".text")
    tags = PROFILE["attributes"](body(sections[by_name[b".ARM.attributes"]]), d16=True)
    require(tags.get(10, 0) == tags.get(27, 0) == 0)  # No declared FP ISA or hard FP use
    require((tags.get(15), tags.get(16), tags.get(17)) == (1, 1, 2))  # PIC data and GOT

    def mapped(name, load, flags, stride):
        section = sections[by_name[name]]
        require((section.flags, section.stride) == (flags, stride))
        require(load.start <= section.start and section.start + section.size <= load.start + load.size)
        require(section.addr - section.start == load.addr - load.start)
        return section

    sym = mapped(b".dynsym", ro, 2, 16)
    strings = mapped(b".dynstr", ro, 2, 0)
    hashes = mapped(b".hash", ro, 2, 4)
    text = mapped(b".text", rx, 6, 0)
    dyn = mapped(b".dynamic", rw, 3, 8)
    require(sym.link == dyn.link == by_name[b".dynstr"] and hashes.link == by_name[b".dynsym"])
    require((dynamic.start, dynamic.addr, dynamic.size, dynamic.memory) == (dyn.start, dyn.addr, 64, 64))
    require(dyn.size == 64 and strings.size <= 4096)
    # Exact tag set rules out dependencies, relocations, constructors and run paths.
    records = list(struct.iter_unpack("<II", body(dyn)))
    values = dict(records)
    soname = values.pop(14, None)
    require(soname is not None and records[-1] == (0, 0) and values == {
        0: 0, 4: hashes.addr, 5: strings.addr, 6: sym.addr, 10: strings.size, 11: 16,
        30: 2})  # DF_SYMBOLIC
    require(string(body(strings), soname) == product.soname)
    exports(body(sym), body(strings), body(hashes), text, by_name[b".text"], product.exports)


def main(args):
    try:
        restore = args[:1] == ["--restore"]
        if restore:
            args = args[1:]
        require(len(args) == 1)
        check(PROFILE["local"](args[0]), restore=restore)
    except (Exception, KeyboardInterrupt):
        print("ARM_LIBRARY_UNCONFIRMED vehicle_install=blocked")
        return 2
    product = RESTORE if restore else GUIDANCE
    print("ARM_LIBRARY_MATCH armv7_a le32 eabi5 pic exports=%d imports=0 needed=0 "
          "relocations=0 os=unverified vehicle_install=blocked" % len(product.exports))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
