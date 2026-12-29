"""Compare selected Arm build attributes on the already authenticated backup archives."""
from pathlib import Path
import runpy
import sys

TOOLS = Path(__file__).resolve().parent
PREFLIGHT = runpy.run_path(str(TOOLS / "bench_preflight.py"))
PROFILE = runpy.run_path(str(TOOLS / "arm_profile.py"))


def main(args):
    count = loaders = qnx = 0

    def inspect(data):
        nonlocal count, loaders, qnx
        declared, matched = PROFILE["check"](data, relocatable=False)
        loaders += declared
        qnx += matched
        count += 1

    try:
        PROFILE["require"](len(args) == 6 and args[2] == "--originals")
        body, root, scope, records, files, _, match = PREFLIGHT["preflight"](args)
        PROFILE["require"](match)
        PREFLIGHT["survey"](body, root, scope, records, files, [*args, "--survey"], inspect_elf=inspect)
        PROFILE["require"](count)
    except (Exception, KeyboardInterrupt):
        print("ARM_REFERENCE_UNCONFIRMED recovery=unverified vehicle_install=blocked")
        return 2
    print("ARM_REFERENCE_MATCH files=%d armv7_a le32 eabi5 base_pcs enum32 wchar32 "
          "interpreters=%d ldqnx2=%d os=unverified recovery=unverified vehicle_install=blocked"
          % (count, loaders, qnx))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
