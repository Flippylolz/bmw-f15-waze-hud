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


def tests():
    check = CODE["check"]
    check(elf(), relocatable=False)
    check(elf(kind=2, flags=0x05000200, tags=PROFILE + b"\x1c\0", first=True), relocatable=False)
    check(elf(kind=1, flags=0x05000000), relocatable=True)
    valid = elf()
    for data in (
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
        image.write_bytes(valid)
        obj.write_bytes(elf(1))
        alias.symlink_to(image)
        exercise(["--images", image, image], 0, "MATCH files=2")
        exercise(["--objects", obj], 0, "MATCH files=1")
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
        for payload in (None, valid, elf(flags=0x05000400)):
            data = FIXTURE["fixture"](replace={"/saved/reference": payload} if payload else None)
            inputs = [folder / f"private-{i}" for i in range(3)]
            for path, body in zip(inputs, FIXTURE["originals"](data)):
                path.write_bytes(body)
            transfer = FIXTURE["pack"](data)
            image.write_bytes(transfer)
            args = [image, sha256(transfer).hexdigest(), "--originals", *inputs]
            if payload == valid:
                exercise_reference(args, 0, "MATCH files=1")
                inputs[2].write_bytes(b"invalid")
            exercise_reference(args, 2, "UNCONFIRMED")
    print("Arm build profile passed. Generated object, image, archive, convention and corruption checks.")


if __name__ == "__main__":
    tests()
