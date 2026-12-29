"""Compile generated probes. Invalid configurations must fail at the intended guard."""
from itertools import product
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PROFILE = runpy.run_path(str(ROOT / "tools/arm_profile.py"))


def exercise(directory):
    languages = (("clang", "c", "c99"), ("clang++", "c++", "c++98"))
    configs = product(languages, ("armv7-a", "armv6"), ("soft", "softfp", "hard"), (False, True))
    passed, rejected = 0, 0
    for (compiler, language, standard), arch, abi, short in configs:
        dest = directory / "probe.o"
        cmd = [compiler, "--target=armv7-none-eabi", "-march=" + arch, "-mfloat-abi=" + abi,
               "-mfpu=vfpv3-d16", "-fshort-enums" if short else "-fno-short-enums",
               "-ffreestanding", "-nostdlib", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
               "-std=" + standard, "-Isrc", "-x", language, "-c", "tests/dispatch_arm.c", "-o", str(dest)]
        result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if arch == "armv7-a" and abi != "hard" and not short:
            assert not result.returncode, result.stderr
            PROFILE["check"](dest.read_bytes(), relocatable=True)
            dest.unlink()
            passed += 1
        else:
            assert result.returncode and not dest.exists(), cmd
            expected = ("requires an Armv7-A" if arch != "armv7-a" else
                        "base procedure" if abi == "hard" else "f15_maneuver_direction_size")
            assert expected in result.stderr, result.stderr
            rejected += 1
    assert (passed, rejected) == (4, 20)
    print("Arm compilers passed. Four C99 and C++98 base PCS probes matched. Twenty other settings refused.")

    # Only the already-included public types are packed. The old size and
    # member-offset checks still pass in this case, in both languages.
    for compiler, language, standard in languages:
        for packing in (8, 4):
            text = (f"#pragma pack(push, {packing})\n"
                    '#include "f15_update.h"\n#pragma pack(pop)\n'
                    '#include "provider_layout.h"\n#include "provider_layout.h"\n')
            args = [compiler, "--target=armv7-none-eabi", "-march=armv7-a", "-mfloat-abi=softfp",
                    "-mfpu=vfpv3-d16", "-fno-short-enums", "-ffreestanding", "-pedantic-errors",
                    "-Wall", "-Wextra", "-Werror", "-std=" + standard, "-Isrc", "-Itests",
                    "-x", language, "-fsyntax-only", "-"]
            probe = subprocess.run(args, input=text, cwd=ROOT, capture_output=True, text=True)
            if packing == 8:
                assert not probe.returncode, probe.stderr
            else:
                assert probe.returncode and "f15_update_marker_alignment" in probe.stderr, probe.stderr
    print("Provider headers passed. C99 and C++98 detected a four-byte packed update marker.")

    for compiler, language, standard in languages:
        for unit, unaligned in (("vfpv3-d16", False), ("vfpv3-d16", True),
                                ("vfpv3", False), ("vfpv4-d16", False), ("neon", False)):
            dest = directory / "features.o"
            args = [compiler, "--target=armv7-none-eabi", "-march=armv7-a", "-mfloat-abi=softfp",
                    "-mfpu=" + unit, "-munaligned-access" if unaligned else "-mno-unaligned-access",
                    "-fno-short-enums", "-ffreestanding", "-std=" + standard, "-Isrc", "-x", language,
                    "-c", "tests/dispatch_arm.c", "-o", str(dest)]
            subprocess.run(args, cwd=ROOT, check=True)
            data = dest.read_bytes()
            dest.unlink()
            PROFILE["check"](data, relocatable=True)
            try:
                PROFILE["check"](data, relocatable=True, d16=True)
            except PROFILE["Unconfirmed"]:
                assert unit != "vfpv3-d16" or unaligned, args
            else:
                assert unit == "vfpv3-d16" and not unaligned, args
    print("Arm instruction profiles passed. Two D16 probes matched. Eight wider profiles refused.")

    # An object can lack Tag_DIV_use despite a compiler emitting Thumb SDIV.
    # Check the language front ends too, independently of object metadata.
    for compiler, language, standard in languages:
        for mode, option in (("-mthumb", "thumb"), ("-marm", "arm")):
            for units in ("none", option, "arm,thumb"):
                args = [compiler, "--target=armv7-none-eabi", "-march=armv7-a", mode,
                        "-mhwdiv=" + units, "-mfloat-abi=softfp", "-mfpu=vfpv3-d16",
                        "-mno-unaligned-access", "-fno-short-enums", "-ffreestanding",
                        "-std=" + standard, "-Isrc", "-x", language, "-DF15_REQUIRE_D16",
                        "-fsyntax-only", "tests/dispatch_arm.c"]
                probe = subprocess.run(args, cwd=ROOT, capture_output=True, text=True)
                if units == "none":
                    assert not probe.returncode, probe.stderr
                else:
                    assert probe.returncode and "optional hardware divide disabled" in probe.stderr, args
    print("Divide feature guards passed. Four baseline probes matched. Eight settings refused.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp))
