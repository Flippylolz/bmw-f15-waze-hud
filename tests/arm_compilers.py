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


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp))
