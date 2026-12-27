"""Rebuild from the portable subset alone and check the archive boundary."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile


SOURCES = ("f15_turn.cpp", "f15_turn_render.cpp", "f15_delivery.c",
           "f15_card_private.h", "f15_turn.hpp", "f15_card_distance.hpp", "f15_turn_rows.hpp")
HEADERS = ("f15_card.h", "f15_provider.h", "f15_receiver_reader.h", "f15_receiver_writer.h")
MEMBERS = ["f15_turn.o", "f15_delivery.o", "f15_turn_render.o"]
# The two C++ objects only need memory operations, comparison and square
# root outside the archive. Hosts may enable libc hardening by default.
EXTERNAL = {"memset", "memcpy", "memmove", "bzero", "strcmp", "sqrt", "sqrtf",
            "__memcpy_chk", "__memset_chk", "__stack_chk_fail", "__stack_chk_guard",
            "_GLOBAL_OFFSET_TABLE_"}


def inspect(archive):
    members = subprocess.check_output(["ar", "-t", archive], text=True).splitlines()
    if [m for m in members if not m.startswith("__.SYMDEF")] != MEMBERS:
        raise SystemExit(f"Unexpected turn archive members {members}")
    defined, undefined = set(), set()
    for line in subprocess.check_output(["nm", "-g", archive], text=True).splitlines():
        fields = line.split()
        if len(fields) < 2 or line.endswith(":"):
            continue
        name = fields[-1]
        if sys.platform == "darwin" and name.startswith("_"):
            name = name[1:]
        (undefined if fields[-2] == "U" else defined).add(name)
    unexpected = undefined - defined - EXTERNAL
    if unexpected or "f15_owner_take" not in defined:
        raise SystemExit(f"Missing owner or unexpected external references {sorted(unexpected)}")
    if any(name.startswith(("f15_provider_", "f15_banner_", "f15_cp_", "f15_card_open",
                             "f15_card_push", "f15_mac_")) for name in defined):
        raise SystemExit("Full SDK linked into the standalone turn archive")


def test():
    # Keep the second build free of instrumentation runtimes, which add
    # their own file I/O. The original build runs the instrumented clients.
    env = {k: v for k, v in os.environ.items()
           if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL", "MAKEOVERRIDES", "LLVM_PROFILE_FILE")}
    with tempfile.TemporaryDirectory(prefix="portable-turns-") as tmp:
        stage = Path(tmp)
        (stage / "src").mkdir()
        for source in SOURCES + HEADERS:
            shutil.copyfile(Path("src") / source, stage / "src" / source)
        shutil.copyfile("Makefile", stage / "Makefile")
        make = ["make", "D=build", "SAN=0", "COV=0", "RELEASE=0"]
        subprocess.run([*make, "turn-lib"], env=env, cwd=stage, check=True)
        inspect(stage / "build" / "libf15_turns.a")
        (stage / "tests").mkdir()
        shutil.copyfile("tests/card_caller.c", stage / "tests" / "card_caller.c")
        subprocess.run([*make, "check-turn-clients"], env=env, cwd=stage, check=True)
    print("Standalone turn archive passed source and link isolation checks.")


if __name__ == "__main__":
    test()
