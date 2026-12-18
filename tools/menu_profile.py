"""Compare existing dashboard framework measurements with one public ID6 reference."""
import re
import sys

# Public N18032I row pinned in docs/MENU_PROFILE.md. Both values belong together.
REFERENCE = (
    b"93f4c7ab7e59c0adf7923b9b491de06165ba9d97bbe7412292e7ddc418ca2123",
    b"64ba154c68c772f9ca779fc18507f5b34715be58ded4a198b8a62b90d16c3ee0",
)
REPORT = re.compile(rb"AppFramework=([0-9a-fA-F]{64})\r?\nCoreFramework=([0-9a-fA-F]{64})(?:\r?\n)?")
LIMIT = len(b"AppFramework=\r\nCoreFramework=\r\n") + 128


def main():
    try:
        if len(sys.argv) != 1 or sys.stdin.isatty():
            raise ValueError
        # A short read from a nonblocking pipe need not mean end of input.
        stream = sys.stdin.buffer
        pair = REPORT.fullmatch(stream.read(LIMIT + 1) or b"")
        if not pair or stream.read(1) != b"":
            raise ValueError
    except (AttributeError, OSError, ValueError, KeyboardInterrupt):
        print("UNVERIFIED expected a two-line AppFramework and CoreFramework report on stdin")
        return 2
    differs = (pair[1].lower(), pair[2].lower()) != REFERENCE
    print("DIFFER" if differs else "MATCH", "N18032I dashboard reference only. Vehicle support remains unverified.")
    return int(differs)


if __name__ == "__main__":
    raise SystemExit(main())
