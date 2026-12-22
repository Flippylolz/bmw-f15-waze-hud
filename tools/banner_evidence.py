"""Check one private, offline P6 reference. No recognition or timed replay."""
import os
import re
import stat
import sys

HEADER_LIMIT = 128
BLOCK = 65536
# Only these image sizes are candidates. Never allocate from header fields.
# The two rectangles are the RC7 recorder's regions, including on a miss.
FORMATS = (
    (1440, 540, "full", rb"P6\s+1440\s+540\s+255(?:\r\n|[ \t\n])"),
    (560, 280, "upper-left", rb"P6\n# crop 110 0 1440 540\n560 280\n255\n"),
    (564, 280, "upper-right", rb"P6\n# crop 876 0 1440 540\n564 280\n255\n"),
)
LIMITS = "timing=unverified pair=withheld guidance=withheld"


def stamp(info):
    # A read can update the access time. Ignore it when checking for changes.
    return (info.st_dev, info.st_ino, info.st_mode, info.st_nlink, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


def inspect(stream):
    fd = stream.fileno()
    before = os.fstat(fd)
    if not stat.S_ISREG(before.st_mode) or before.st_nlink != 1:
        raise ValueError
    if getattr(before, "st_flags", 0) & getattr(stat, "SF_DATALESS", 0x40000000):
        raise ValueError
    for width, height, region, pattern in FORMATS:
        remaining = width * height * 3
        header_size = before.st_size - remaining
        if not 0 < header_size <= HEADER_LIMIT:
            continue
        # Match the entire header without skipping whitespace or '#' bytes
        # that could belong to the first RGB pixel.
        header = stream.read(header_size) or b""
        if len(header) != header_size or not re.fullmatch(pattern, header):
            raise ValueError
        while remaining:
            count = min(remaining, BLOCK)
            if len(stream.read(count) or b"") != count:
                raise ValueError
            remaining -= count
        if stream.read(1) != b"" or stamp(os.fstat(fd)) != stamp(before):
            raise ValueError
        return f"region={region} size={width}x{height}"
    raise ValueError


def main():
    try:
        if len(sys.argv) != 1:
            raise ValueError
        summary = inspect(sys.stdin.buffer)
    except (AttributeError, OSError, ValueError, MemoryError, KeyboardInterrupt):
        print("INVALID", LIMITS)
        return 2
    print("SINGLE_IMAGE_ONLY", summary, LIMITS)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
