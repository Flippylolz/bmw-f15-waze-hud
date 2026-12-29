"""Synthetic Arm metadata, never a program. No native ELF loader is involved."""
from contextlib import redirect_stdout, redirect_stderr
from hashlib import sha256
import io
import os
from pathlib import Path
import runpy
import struct
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/arm_profile.py"
REFERENCE = ROOT / "tools/arm_reference.py"
CODE = runpy.run_path(str(TOOL))
FIXTURE = runpy.run_path(str(ROOT / "tests/bench_preflight.py"))
PROFILE = b"\x06\x0a\x07A\x12\x04\x1a\x02"
TAGS = b"\x432.09\0\x05example\0" + PROFILE + b"\x22\x01"


def elf(kind=3, flags=0x05000002, tags=TAGS, first=False):
    put = lambda n: struct.pack("<I", n)
    attributes = b"A" + put(15 + len(tags)) + b"aeabi\0\x01" + put(5 + len(tags)) + tags
    header = struct.pack("<7s9xHHI8xIIH4xHHH", b"\x7fELF\1\1\1", kind, 40, 1,
                         52 + len(attributes) if first else 52, flags, 52, 40, 2, 0)
    sections = bytes(40) + struct.pack("<4xI8xII16x", 0x70000003, 52 if first else 132, len(attributes))
    return header + (attributes + sections if first else sections + attributes)


def linked(name, count=1, kind=3):
    raw = bytearray(elf(kind=2))
    start = len(raw)
    struct.pack_into("<I", raw, 28, start)
    struct.pack_into("<HH", raw, 42, 32, count)
    entry = struct.pack("<8I", kind, start + 32 * count, 0, 0, len(name), 0, 0, 0)
    return bytes(raw) + entry * count + name


def exercise(args, code, text, tool=TOOL):
    output = io.StringIO()
    with patch.object(sys, "argv", [str(tool), *map(str, args)]), redirect_stdout(output), redirect_stderr(output):
        try:
            runpy.run_path(str(tool), run_name="__main__")
        except SystemExit as error:
            assert error.code == code, (error.code, output.getvalue())
        else:
            raise AssertionError
    s = output.getvalue()
    assert "private" not in s and "example" not in s and "vehicle_install=blocked" in s
    assert text in s, s


def exercise_reference(args, code, text):
    tool = runpy.run_path(str(REFERENCE))
    original = tool["PREFLIGHT"]["dashboard"].__globals__
    output = io.StringIO()
    with patch.dict(original, REFERENCE=FIXTURE["SYNTHETIC"]), redirect_stdout(output), redirect_stderr(output):
        assert tool["main"](list(map(str, args))) == code
    result = output.getvalue()
    assert "private" not in result and "example" not in result and "vehicle_install=blocked" in result
    assert text in result


def compare_pair(folder):
    library = runpy.run_path(str(ROOT / "tests/arm_library.py"))
    full, recovery = folder / "libf15_guidance.so.1", folder / "libf15_restore.so.1"
    full.write_bytes(library["image"]())
    backup = library["image"](names=library["RESTORE"], library=b"libf15_restore.so.1")
    recovery.write_bytes(backup)
    # A metadata fixture only. Replace the stack descriptor with a program
    # interpreter request in the synthetic reference, never in either product.
    sample = bytearray(full.read_bytes())
    request = b"/usr/lib/ldqnx.so.2\0"
    sample[1400:1400 + len(request)] = request
    struct.pack_into("<8I", sample, 52 + 6*32, 3, 1400, 0, 0, len(request), 0, 0, 1)

    def inputs(payload):
        data = FIXTURE["fixture"](replace={"/saved/reference": bytes(payload)})
        parts = [folder / f"private-{i}" for i in range(3)]
        for path, body in zip(parts, FIXTURE["originals"](data)):
            path.write_bytes(body)
        transfer = FIXTURE["pack"](data)
        path = folder / "private-transfer"
        path.write_bytes(transfer)
        return [path, sha256(transfer).hexdigest(), "--originals", *parts, "--pair", folder]

    args = inputs(sample)
    exercise_reference(args, 0, "load_alignment=4096 sysv_hash=present")
    exercise_reference(args[:-1], 2, "UNCONFIRMED")
    exercise_reference([*args[:-2], "--unknown", folder], 2, "UNCONFIRMED")
    recovery.write_bytes(full.read_bytes())
    exercise_reference(args, 2, "UNCONFIRMED")
    recovery.write_bytes(backup)
    exercise_reference(inputs(full.read_bytes()), 2, "UNCONFIRMED")  # no documented interpreter
    for where in (1401, 52 + 32 + 28, 480, sample.index(struct.pack("<II", 4, 480))):
        bad = sample.copy()
        bad[where] ^= 1
        exercise_reference(inputs(bad), 2, "UNCONFIRMED")


def tests():
    check = CODE["check"]
    check(elf(), relocatable=False)
    check(elf(kind=2, flags=0x05000200, tags=PROFILE + b"\x1c\0", first=True), relocatable=False)
    check(elf(kind=1, flags=0x05000000), relocatable=True)
    valid = elf()
    qnx = linked(b"/usr/lib/ldqnx.so.2\0")
    assert check(qnx, relocatable=False) == (1, 1)
    assert check(linked(b"/other\0"), relocatable=False) == (1, 0)
    assert check(linked(b"other\0", kind=1), relocatable=False) == (0, 0)
    for data in (
        linked(b"bad"), linked(b"/bad\0path\0"), linked(b"/two\0", count=2),
        qnx[:-1], qnx[:-23], qnx[:42] + b"\x01" + qnx[43:],
        *[valid[:n] for n in range(len(valid))],
        elf(kind=1), elf(flags=0x05000400), elf(flags=0x04000002),
        *[valid[:i] + bytes([valid[i] ^ 1]) + valid[i+1:]
          for i in (0, 4, 5, 6, 18, 20, 32, 40, 46, 48, 96, 108, 112, 132, 133, 137, 143, 144)],
        *[elf(tags=t) for t in (b"", PROFILE[:-2], PROFILE + b"\x1c\1", PROFILE + b"\x1c\2",
           PROFILE + b"\x1c\3", PROFILE + b"\x40\0", PROFILE + b"\x06\x0a", PROFILE + b"\x07",
           PROFILE + b"\x09\xff\x01", PROFILE + b"\x04broken", PROFILE + b"\x05" + bytes(4100),
           PROFILE[:-1] + b"\1", PROFILE.replace(b"A", b"M"), PROFILE.replace(b"\x04", b"\x02"),
           PROFILE.replace(b"\x0a", b"\x06"), b"\x20\0" + PROFILE)],
        valid[:56] + valid[96:100] + valid[60:], # two attribute sections
        valid[:108] + struct.pack("<I", 80) + valid[112:], # overlapping table
    ):
        try:
            check(data, relocatable=False)
        except CODE["Unconfirmed"]:
            continue
        raise AssertionError(("unexpected profile match", len(data)))

    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp).resolve()
        image, obj, alias = (folder / ("private-" + name) for name in ("img", "obj", "link"))
        image.write_bytes(qnx)
        obj.write_bytes(elf(1))
        alias.symlink_to(image)
        exercise(["--images", image, image], 0, "interpreters=2 ldqnx2=2")
        exercise(["--objects", obj], 0, "MATCH files=1")
        exercise(["--d16", "--images", image], 2, "item=1")  # Declares unaligned accesses.
        image.write_bytes(elf(2, tags=PROFILE))
        exercise(["--d16", "--images", image], 0, "profile=d16")
        exercise(["--d16"], 2, "item=0")
        obj.write_bytes(elf(1, tags=PROFILE + b"\x0a\x04\x2c\x01"))
        exercise(["--d16", "--objects", obj], 0, "profile=d16")
        # A correct argument convention does not bound the requested ISA.
        for key, value in [(10, 3), (10, 5), (10, 6), (44, 2),
                           *((tag, 1) for tag in (11, 12, 29, 34, 36, 42, 68))]:
            obj.write_bytes(elf(1, tags=PROFILE + bytes((key, value))))
            exercise(["--objects", obj], 0, "profile=base")
            exercise(["--d16", "--objects", obj], 2, "item=1")
        for index, args in ((0, []), (0, ["--raw", obj]), (1, ["--images", alias]),
                            (1, ["--objects", image]), (1, ["--objects", folder / "missing"]),
                            (2, ["--images", image, obj])):
            exercise(args, 2, f"item={index}")
        with patch.object(os, "lstat", side_effect=[image.stat(), obj.stat()]):
            try:
                CODE["local"](image)
            except CODE["Unconfirmed"]:
                pass
            else:
                raise AssertionError

        exercise([], 2, "UNCONFIRMED", REFERENCE)
        compare_pair(folder)
        for payload in (None, qnx, elf(flags=0x05000400)):
            data = FIXTURE["fixture"](replace={"/saved/reference": payload} if payload else None)
            inputs = [folder / f"private-{i}" for i in range(3)]
            for path, body in zip(inputs, FIXTURE["originals"](data)):
                path.write_bytes(body)
            transfer = FIXTURE["pack"](data)
            image.write_bytes(transfer)
            args = [image, sha256(transfer).hexdigest(), "--originals", *inputs]
            if payload == qnx:
                exercise_reference(args, 0, "interpreters=1 ldqnx2=1")
                inputs[2].write_bytes(b"invalid")
            exercise_reference(args, 2, "UNCONFIRMED")
    print("Arm build profile passed. Generated object, image, archive, convention and corruption checks.")


if __name__ == "__main__":
    tests()
