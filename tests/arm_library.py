"""Synthetic metadata for the freestanding build. The text area contains only zeros."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import runpy
import struct
import sys
import tempfile
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools/arm_library.py"
LIBRARY = runpy.run_path(str(TOOL))
EXPORTS = ("f15_dispatch_open", "f15_dispatch_push", "f15_dispatch_tick", "f15_dispatch_present",
           "f15_dispatch_stop", "f15_update_same", "f15_update_select_confirmed",
           "f15_update_matches", "f15_update_restore")
RESTORE = ("f15_update_same", "f15_update_restore")


def image(extra_tags=b"", *, names=EXPORTS, library=b"libf15_guidance.so.1"):
    data = bytearray(1536 + 10 * 40)
    struct.pack_into("<16sHH5I6H", data, 0, b"\x7fELF\1\1\1", 3, 40, 1, 0, 52, 1536,
                     0x05000200, 52, 32, 8, 40, 10, 9)

    def put(start, blob):
        data[start:start + len(blob)] = blob
        return len(blob)

    def segment(i, kind, start, base, size, flags, align=4096):
        struct.pack_into("<8I", data, 52 + i * 32, kind, start, base + start,
                         base + start, size, size, flags, align)

    segment(0, 6, 52, 0, 256, 4, 4)
    segment(1, 1, 0, 0, 800, 4)
    segment(2, 1, 800, 4096, 36, 5)
    segment(3, 1, 836, 8192, 64, 6)
    segment(4, 2, 836, 8192, 64, 6, 4)
    segment(5, 0x6474e552, 836, 8192, 64, 4, 1)
    segment(6, 0x6474e551, 0, 0, 0, 6, 0)
    segment(7, 0x70000001, 784, 0, 16, 4, 4)

    strings = b"\0"
    count = 1 + len(names)
    for i, name in enumerate(names):
        struct.pack_into("<IIIBBH", data, 336 + 16 * i, len(strings), 4896 + 4*i, 4, 0x12, 0, 5)
        strings += name.encode("ascii") + b"\0"
    soname = len(strings)
    strings += library + b"\0"
    # One bucket maps every name to the same chain.
    struct.pack_into("<%dI" % (3 + count), data, 480, 1, count, 1, 0, *range(2, count), 0)
    struct.pack_into("<16I", data, 836, 14, soname, 30, 2, 6, 320, 11, 16, 5, 540, 10,
                     len(strings), 4, 480, 0, 0)
    tags = bytes([6, 10, 7, 65, 15, 1, 16, 1, 17, 2, 18, 4, 26, 2]) + extra_tags
    attributes = struct.pack("<cI7sI", b"A", len(tags) + 15, b"aeabi\0\1", len(tags) + 5) + tags
    labels = b"\0.dynsym\0.hash\0.dynstr\0.ARM.exidx\0.text\0.dynamic\0.comment\0.ARM.attributes\0.shstrtab\0"

    def section(i, name, kind, flags, addr, start, size, link=0, stride=0):
        struct.pack_into("<10I", data, 1536 + i * 40, labels.index(name), kind, flags, addr,
                         start, size, link, int(i == 1), 1, stride)

    section(1, b".dynsym", 11, 2, 320, 320, 16 * count, 3, 16)
    section(2, b".hash", 5, 2, 480, 480, 4 * (3 + count), 1, 4)
    section(3, b".dynstr", 3, 2, 540, 540, put(540, strings))
    section(4, b".ARM.exidx", 0x70000001, 130, 784, 784, 16, 5)
    section(5, b".text", 1, 6, 4896, 800, 36)
    section(6, b".dynamic", 6, 3, 9028, 836, 64, 3, 8)
    section(7, b".comment", 1, 48, 0, 900, 1)
    section(8, b".ARM.attributes", 0x70000003, 0, 0, 920, put(920, attributes))
    section(9, b".shstrtab", 3, 0, 0, 1024, put(1024, labels))
    return bytes(data)


def cli(args, status):
    output = StringIO()
    with patch.object(sys, "argv", [str(TOOL), *map(str, args)]), redirect_stdout(output):
        try:
            runpy.run_path(str(TOOL), run_name="__main__")
        except SystemExit as error:
            assert error.code == status, (status, error.code)
        else:
            raise AssertionError
    message = output.getvalue()
    assert "private" not in message and "vehicle_install=blocked" in message
    assert ("UNCONFIRMED" if status else "MATCH") in message
    if not status:
        assert ("exports=2" if "--restore" in args else "exports=9") in message


def tests():
    check = LIBRARY["check"]
    valid = image()
    check(valid)
    check(image(bytes([10, 0, 27, 0, 44, 1])))
    library = b"libf15_restore.so.1"
    restore = image(names=RESTORE, library=library)
    check(restore, restore=True)

    def changed(offset, value, fmt="<I"):
        payload = bytearray(valid)
        struct.pack_into(fmt, payload, offset, value)
        return bytes(payload)

    for case in (
        restore, image(names=RESTORE), image(library=library),
        valid[:51], valid[:-1], changed(16, 2, "<H"), changed(24, 1), changed(36, 0x05000400),
        changed(44, 0, "<H"), changed(50, 10, "<H"), changed(52, 3), changed(52, 7),
        changed(52 + 32*2 + 24, 7), changed(52 + 32*6 + 24, 7),  # W+X, executable stack
        changed(52 + 32*2 + 28, 1), changed(52 + 32*4 + 8, 9032),
        changed(52 + 32 + 20, 5000), changed(52 + 32*2 + 16, 1),
        image(bytes([10, 4])), image(bytes([27, 1])), image(bytes([44, 2])), changed(941, 0, "B"),
        changed(320, 1), changed(336, 400), changed(352, 1), changed(340, 4892), changed(344, 0),
        changed(348, 0x22, "B"), changed(349, 2, "B"), changed(350, 0, "<H"),  # weak, hidden, imported
        changed(484, 11), changed(488, 2), changed(496, 1), changed(496, 10),
        valid.replace(b"_open", b"_oops"), valid.replace(b".so.1", b".so.2"),
        changed(840, 1), changed(848, 6), changed(856, 321), changed(896, 1),
        # DT_NEEDED, RELA, INIT, FINI, REL, TEXTREL, INIT_ARRAY, RUNPATH, RELR.
        *(changed(844, tag) for tag in (1, 7, 12, 13, 17, 22, 25, 29, 36)),
        changed(1536, 1), changed(1536 + 40 + 20, 176), changed(1536 + 40 + 24, 2),
        changed(1536 + 40*3 + 12, 541), changed(1536 + 40*5 + 8, 7),
        changed(1536 + 40*6 + 20, 56), changed(1536 + 40*7 + 4, 14),
        changed(1536 + 40*7 + 8, 0x400), changed(1536 + 40*7 + 8, 4),
        changed(1536 + 40*9 + 20, 5000), changed(1536 + 40*9 + 20, 1000),
        valid.replace(b".text", b".none"), valid.replace(b".comment", b".init\0\0\0"),
    ):
        try:
            check(case)
        except LIBRARY["PROFILE"]["Unconfirmed"]:
            continue
        raise AssertionError("Unexpected Arm library match")

    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "private-image"
        path.write_bytes(valid)
        cli([path], 0)
        cli([], 2)
        cli([path, path], 2)
        cli(["--restore"], 2)
        cli(["--restore", path], 2)
        path.write_bytes(restore)
        cli(["--restore", path], 0)
        cli([path], 2)
        for swapped in (image(library=library), image(names=RESTORE),
                        image(names=EXPORTS[:2], library=library)):
            path.write_bytes(swapped)
            cli(["--restore", path], 2)
        path.write_bytes(changed(844, 1))
        cli([path], 2)
    print("Arm shared library metadata passed. Synthetic tables only. No library loaded.")


if __name__ == "__main__":
    tests()
