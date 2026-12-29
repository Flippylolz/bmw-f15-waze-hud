"""Read the build attributes of local Arm objects and linked test programs. Never load code."""
import os
import stat
import struct
import sys


class Unconfirmed(ValueError):
    """The selected build profile could not be established."""


def require(condition):
    if not condition:
        raise Unconfirmed


def attributes(raw, *, d16):
    # A deliberately small subset of Arm addenda32. Require exactly one aeabi
    # vendor subsection, one file scope and canonical single-byte integer tags.
    # Reject overrides, Tag_nodefaults and unknown encodings instead of guessing.
    require(16 <= len(raw) <= 4096)
    require(raw[0] == 65 and raw[5:12] == b"aeabi\0\x01")
    require(struct.unpack_from("<I", raw, 1)[0] == len(raw) - 1)
    require(struct.unpack_from("<I", raw, 12)[0] == len(raw) - 11)
    tags = {}
    pos = 16
    while pos < len(raw):
        key = raw[pos]
        pos += 1
        require(key not in tags and pos < len(raw))
        if key in (4, 5, 67):  # Producer strings. Skip them without retaining or reporting them.
            end = raw.find(b"\0", pos)
            require(end >= pos)
            pos = end + 1
            tags[key] = None
        else:
            require(6 <= key <= 31 or key in (34, 36, 38, 42, 44, 68))
            require(raw[pos] < 128)
            tags[key] = raw[pos]
            pos += 1
    require(tags.get(6) == 10 and tags.get(7) == ord("A"))  # Armv7, application profile
    require(tags.get(18) == 4 and tags.get(26) == 2)         # 32-bit wchar_t and enum containers
    require(tags.get(28, 0) == 0)                          # Base AAPCS, independent of FP hardware
    if d16:
        # A separate, deliberately narrow build target. Base PCS alone also
        # permits VFPv4, D32, and optional integer divide instructions.
        require(tags.get(10, 0) in (0, 4))  # No declared FP ISA or VFPv3-D16
        require(tags.get(44, 0) in (0, 1))  # No optional hardware divide
        # WMMX, SIMD, WMMX arguments, unaligned access, half-precision
        # instructions, MP extensions and virtualization extensions.
        require(all(tags.get(key, 0) == 0 for key in (11, 12, 29, 34, 36, 42, 68)))
    return tags


def interpreter(data):
    """Report only whether a program requests the documented ldqnx.so.2 name."""
    offset, size, count = struct.unpack_from("<I10xHH", data, 28)
    if not count:
        return 0, 0
    require(size == 32 and 52 <= offset and count <= 1024 and offset + size * count <= len(data))
    requests = []
    for kind, start, _, _, length, _, _, _ in struct.iter_unpack(
            "<8I", data[offset:offset + size * count]):
        if kind == 3:  # PT_INTERP
            require(1 < length <= 4096 and 52 <= start and start + length <= len(data))
            raw = bytes(data[start:start + length])
            require(raw[-1] == 0 and b"\0" not in raw[:-1])
            requests.append(raw == b"/usr/lib/ldqnx.so.2\0")
    require(len(requests) <= 1)
    return len(requests), sum(requests)


def check(data, *, relocatable, d16=False):
    """Match selected attributes only. A match does not establish OS or CPU compatibility."""
    require(len(data) >= 52 and data[:7] == b"\x7fELF\x01\x01\x01")
    kind, machine, version, offset, flags, header, size, count = struct.unpack_from(
        "<HHI8xIIH4xHH", data, 16)
    require(kind in ((1,) if relocatable else (2, 3)))
    require(machine == 40 and version == 1 and header == 52)
    # e_flags alone cannot distinguish the argument convention of relocatable objects.
    require(flags >> 24 == 5 and not flags & 0x400)  # Reject EF_ARM_ABI_FLOAT_HARD.
    require(size == 40 and 0 < count <= 4096 and offset >= header)
    table_end = offset + size * count
    require(table_end <= len(data))
    areas = []
    for _, section, _, _, start, length, _, _, _, _ in struct.iter_unpack(
            "<10I", data[offset:table_end]):
        if section == 0x70000003:  # SHT_ARM_ATTRIBUTES
            areas.append((start, start + length))
    require(len(areas) == 1)
    start, end = areas[0]
    require(header <= start < end <= len(data) and end - start <= 4096)
    require(end <= offset or table_end <= start)
    attributes(bytes(data[start:end]), d16=d16)
    return (0, 0) if relocatable else interpreter(data)


def stamp(info):
    return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns


def local(name):
    before = os.lstat(name)
    require(stat.S_ISREG(before.st_mode) and 0 < before.st_size <= 64 * 1024 * 1024)
    with os.fdopen(os.open(name, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW | os.O_NOCTTY), "rb") as f:
        info = os.fstat(f.fileno())
        require(stamp(info) == stamp(before))
        data = f.read(info.st_size + 1)
        require(len(data) == info.st_size and stamp(info) == stamp(os.fstat(f.fileno())))
    require(stamp(info) == stamp(os.lstat(name)))
    return data


def main(args):
    index = loaders = qnx = 0
    try:
        d16 = args[:1] == ["--d16"]
        if d16:
            args = args[1:]
        require(len(args) >= 2 and args[0] in ("--objects", "--images"))
        for index, name in enumerate(args[1:], 1):
            declared, matched = check(local(name), relocatable=args[0] == "--objects", d16=d16)
            loaders += declared
            qnx += matched
    except (Exception, KeyboardInterrupt):
        print("ARM_PROFILE_UNCONFIRMED item=%d vehicle_install=blocked" % index)
        return 2
    print("ARM_PROFILE_MATCH files=%d armv7_a le32 eabi5 base_pcs enum32 wchar32 "
          "interpreters=%d ldqnx2=%d profile=%s os=unverified vehicle_install=blocked"
          % (index, loaders, qnx, "d16" if d16 else "base"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
