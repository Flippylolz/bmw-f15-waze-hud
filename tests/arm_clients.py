"""Metadata-only fixtures. No instructions, target files, loader calls or SDK required."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import runpy
import struct
import sys
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools/arm_clients.py"
CODE = runpy.run_path(str(TOOL))
DISPATCH = ("dispatch_open", "dispatch_push", "dispatch_tick", "dispatch_present", "dispatch_stop")
RESTORE = ("update_restore", "update_same")
PROVIDER = DISPATCH + RESTORE + ("update_matches", "update_select_confirmed")
ROLES = ("provider_abi", "dispatch", "portable_restore")


def fixture(functions, qnx, extra=(), *, library=None, lifecycle=False, storage=False):
    data = bytearray(1280)
    base = 4096
    attributes = bytes([6, 10, 7, 65, 18, 4, 26, 2, 10, 4, 34, 0])
    attrs = struct.pack("<cI7sI", b"A", len(attributes) + 15, b"aeabi\0\1", len(attributes) + 5)
    loader = b"/usr/lib/ldqnx.so.2\0" if qnx else b"/lib/ld-linux.so.3\0"
    if storage and library is None:
        library = b""
    if library is None:
        library = b"libf15_restore.so.1" if functions == RESTORE else b"libf15_guidance.so.1"
    libc = b"libc.so.3" if qnx else b"libc.so.6"
    names = b"\0" + library + b"\0" + libc + b"\0"
    symbols = [b"f15_" + name.encode("ascii") for name in functions] + [b"abort"]
    if lifecycle:
        symbols.extend([b"dlopen", b"dlclose", b"dlsym", b"dlerror", b"dladdr"])
    if storage:
        symbols.extend([b"fsync", b"rename"])
    for i, name in enumerate(symbols, 1):
        struct.pack_into("<IIIBBH", data, 704 + i*16, len(names), 0, 0, 0x12, 0, 0)
        struct.pack_into("<H", data, 896 + i*2, 1)
        struct.pack_into("<II", data, 928 + (i-1)*8, base + 1184 + 4*i, (i << 8) | 22)
        names += name + b"\0"

    def put(start, blob):
        data[start:start + len(blob)] = blob
        return len(blob)

    records = [(1, 1), (1, len(library) + 2), (5, base + 448), (10, len(names)),
               (6, base + 704), (11, 16), (2, 8 * len(symbols)), (23, base + 928), (20, 17)]
    if lifecycle or storage:
        records = records[1:]
    if not qnx:
        records.append((0x6ffffff0, base + 896))
        struct.pack_into("<II", data, 1152, 1, len(symbols)+1)
        records.append((4, base + 1152))
    records.extend([*extra, (0, 0)])
    for i, record in enumerate(records):
        struct.pack_into("<II", data, 1024 + i*8, *record)

    struct.pack_into("<16sHH5I6H", data, 0, b"\x7fELF\1\1\1", 3, 40, 1, base + 1008,
                     52, 216, 0x05000200, 52, 32, 5, 40, 4, 0)

    def segment(i, kind, start, size, flags):
        struct.pack_into("<8I", data, 52 + 32*i, kind, start, base + start,
                         base + start, size, size, flags, 4)

    segment(0, 3, 420, put(420, loader), 4)
    segment(1, 1, 0, 1008, 4)
    segment(2, 1, 1008, 16, 5)
    segment(3, 1, 1024, 256, 6)
    segment(4, 2, 1024, len(records)*8, 6)
    struct.pack_into("<10I", data, 256, 0, 0x70000003, 0, 0, 376, put(376, attrs + attributes), 0, 0, 1, 0)
    struct.pack_into("<10I", data, 296, 0, 11, 2, base + 704, 704, 16*(1 + len(symbols)), 3, 1, 4, 16)
    struct.pack_into("<10I", data, 336, 0, 3, 2, base + 448, 448, put(448, names), 0, 0, 1, 0)
    return bytes(data)


def cli(flag, samples, status, marker, *options):
    images = dict(zip(("private-a", "private-b", "private-c"), samples))
    output = StringIO()
    with patch.dict(CODE["PROFILE"], local=images.__getitem__), redirect_stdout(output):
        assert CODE["main"]([flag, *options, *images]) == status
    result = output.getvalue()
    assert "private" not in result and "vehicle_install=blocked" in result and marker in result


def tests():
    check = CODE["check"]
    linux, qnx = ([fixture(functions, mode) for functions in (PROVIDER, DISPATCH, RESTORE)]
                  for mode in (False, True))
    cli("--linux", linux, 0, "linux link_only isa=unverified")
    cli("--qnx", qnx, 0, "qnx d16 declarations_only")
    cli("--qnx", linux, 2, "item=1")
    cli("--linux", qnx, 2, "item=1")
    cli("--linux", linux[:1] + linux[2:] + linux[1:2], 2, "item=2")
    cli("--qnx", qnx[:2] + [qnx[0]], 2, "item=3")
    cli("--other", qnx, 2, "item=0")
    with patch.object(sys, "argv", [str(TOOL)]), redirect_stdout(StringIO()):
        try:
            runpy.run_path(str(TOOL), run_name="__main__")
        except SystemExit as result:
            assert result.code == 2
        else:
            raise AssertionError

    for mode, samples in ((False, linux), (True, qnx)):
        for role, sample in zip(ROLES, samples):
            check(sample, role, qnx=mode)
        dynamic = fixture((), mode, lifecycle=True)
        check(dynamic, "lifecycle", qnx=mode)
        for bad in (samples[0], fixture(RESTORE, mode, lifecycle=True),
                    fixture((), mode, [(1, 1)], lifecycle=True),
                    fixture((), mode, [(29, 1)], lifecycle=True),
                    dynamic.replace(b"dlclose", b"dlother"),
                    dynamic.replace(b"libc.so.", b"libz.so.")):
            try:
                check(bad, "lifecycle", qnx=mode)
            except CODE["PROFILE"]["Unconfirmed"]:
                continue
            raise AssertionError("Unexpected loader dependencies or missing entry point")
        flag = "--qnx" if mode else "--linux"
        restore = samples[2]
        assert CODE["check_restore"](restore, qnx=mode) is None
        cli(flag, [restore], 0, "restore_only imports=2", "--restore-only")
        cli(flag, [restore], 2, "item=0")
        cli(flag, [], 2, "item=0", "--restore-only")
        cli(flag, samples[:2], 2, "item=0", "--restore-only")
        cli(flag, [], 2, "item=0", "--restore-only", "--restore-only")
        for case in (
            samples[0], samples[1], fixture(RESTORE, not mode),
            fixture(RESTORE, mode, library=b"libf15_guidance.so.1"),
            fixture(RESTORE, mode, [(1, 1)]), fixture(RESTORE, mode, [(29, 1)]),
            fixture(RESTORE[:1], mode, library=b"libf15_restore.so.1"),
            fixture(RESTORE + ("dispatch_open",), mode, library=b"libf15_restore.so.1"),
        ):
            cli(flag, [case], 2, "item=1", "--restore-only")
        valid = samples[0]

        def changed(offset, value, fmt="<I", image=valid):
            copy = bytearray(image)
            struct.pack_into(fmt, copy, offset, value)
            return bytes(copy)

        probe = fixture((), mode, storage=True)
        check(probe, "storage", qnx=mode)
        if not mode:
            # The Linux C library can provide a versioned fsync.
            check(changed(900, 2, "<H", probe), "storage", qnx=False)
        for bad in (
            *samples, dynamic, fixture((), not mode, storage=True),
            fixture(RESTORE, mode, storage=True), fixture((), mode, lifecycle=True, storage=True),
            fixture((), mode, [(1, 1)], library=b"libf15_guidance.so.1", storage=True),
            fixture((), mode, [(29, 1)], storage=True),
            probe.replace(b"libc.so.", b"libz.so."), probe.replace(b"abort", b"dlsym"),
            probe.replace(b"fsync", b"other"), probe.replace(b"rename", b"unlink"),
            changed(748, 0x22, "B", probe),  # Weak fsync
            changed(940, (2 << 8) | 21, image=probe),  # Not an ARM jump slot
            changed(944, 4096 + 1184 + 8, image=probe),  # Two functions share a slot
            changed(1068, 16, image=probe),  # rename is named but has no relocation
        ):
            try:
                check(bad, "storage", qnx=mode)
            except CODE["PROFILE"]["Unconfirmed"]:
                continue
            raise AssertionError("Unexpected storage linkage")
        cli(flag, [probe, *samples[1:]], 2, "item=1")

        for case in (
            valid[:51], valid[:500], changed(18, 62, "<H"), changed(36, 0x05000400),
            changed(24, 0), changed(52, 4), changed(420, 42, "B"), changed(52 + 3*32 + 24, 4),
            changed(52 + 4*32, 1), changed(52 + 4*32 + 8, 5124), changed(296 + 24, 1),
            changed(52 + 4*32 + 20, 120), changed(1024 + (9 if mode else 11)*8, 12),
            changed(1028, 5000), changed(1036, 1), changed(1044, 4160), changed(1068, 8),
            valid.replace(b"libc.so.", b"libz.so."), valid.replace(b"guidance", b"rescue00"),
            valid.replace(b"f15_dispatch_open", b"f15_dispatch_push"),
            valid.replace(b"f15_update_same", b"f15_update_else"),
            changed(732, 0x22, "B"), changed(733, 2, "B"), changed(734, 1, "<H"),
            changed(928, 4096), changed(936, 4096 + 1188), changed(932, 0x115),
            changed(932, 0x216), changed(1076, 64), changed(1092, 7),
            # Extra DT_NEEDED, RPATH, RUNPATH, filter, duplicate string table and early terminator.
            *(fixture(PROVIDER, mode, [(tag, 1)]) for tag in (1, 15, 29, 0x7fffffff, 5)),
            fixture(PROVIDER, mode, [(0, 0), (12, 42)]),
            changed(403, 1, "B") if mode else changed(898, 2, "<H"),
            changed(49, 1, "B") if mode else changed(1156, 1),
        ):
            try:
                check(case, "provider_abi", qnx=mode)
            except CODE["PROFILE"]["Unconfirmed"]:
                continue
            raise AssertionError("Unexpected caller match")
    print("Arm caller linkage passed. Generated metadata only. No target code loaded.")


if __name__ == "__main__":
    tests()
