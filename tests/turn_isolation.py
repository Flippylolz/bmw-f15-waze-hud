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
BACKGROUND_MEMBERS = ["f15_background.o", "f15_instruction_reader.o", "f15_pilot.o", "f15_dispatch.o"]
OWNER_CALLS = {"f15_owner_" + op for op in ("open", "push", "tick", "take", "stop")}
# The two C++ objects only need memory operations, comparison and square
# root outside the archive. Hosts may enable libc hardening by default.
EXTERNAL = {"memset", "memcpy", "memmove", "bzero", "strcmp", "sqrt", "sqrtf",
            "__memcpy_chk", "__memset_chk", "__stack_chk_fail", "__stack_chk_guard",
            "_GLOBAL_OFFSET_TABLE_"}
if sys.platform == "darwin":
    # Intel Apple Clang can lower a zero fill to Mach-O ___bzero. inspect()
    # strips exactly one leading underscore from Darwin symbols.
    EXTERNAL.add("__bzero")


def inspect(archive, background=False, update=False):
    members = subprocess.check_output(["ar", "-t", archive], text=True).splitlines()
    expected = BACKGROUND_MEMBERS if background else MEMBERS
    if update:
        expected = ["f15_update.o"]
    if [m for m in members if not m.startswith("__.SYMDEF")] != expected:
        raise SystemExit(f"Unexpected archive members {members}")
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
    if update:
        api = {"f15_update_same", "f15_update_select", "f15_update_restore",
               "f15_update_select_confirmed", "f15_update_matches"}
        if defined != api or unexpected - {"memcmp", "bcmp"}:
            raise SystemExit(f"Unexpected selector interface {sorted(defined)} {sorted(unexpected)}")
    elif background:
        expected = {"f15_instruction_read", "f15_pilot_open", "f15_background_recheck"}
        expected.update(name.replace("owner", "background") for name in OWNER_CALLS)
        expected.update("f15_dispatch_" + op for op in ("open", "push", "tick", "present", "stop"))
        if defined != expected or unexpected != OWNER_CALLS:
            raise SystemExit(f"Unexpected background API or dependencies {sorted(defined)} {sorted(unexpected)}")
    elif unexpected or not OWNER_CALLS <= defined:
        raise SystemExit(f"Missing owner or unexpected external references {sorted(unexpected)}")
    if any(name.startswith(("f15_provider_", "f15_banner_", "f15_cp_", "f15_card_open",
                             "f15_card_push", "f15_mac_")) for name in defined):
        raise SystemExit("Full SDK linked into the standalone turn archive")


def build_environment():
    # Keep independent builds free of instrumentation runtimes, which add
    # their own file I/O. The original build runs the instrumented clients.
    return {k: v for k, v in os.environ.items()
            if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL", "MAKEOVERRIDES", "LLVM_PROFILE_FILE")}


def test():
    env = build_environment()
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
