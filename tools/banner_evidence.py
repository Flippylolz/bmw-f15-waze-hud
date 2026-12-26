"""Check one private P6 reference or F15W pair. No recognition or replay."""
import os
import re
import stat
import struct
import sys

HEADER_LIMIT = 128
BLOCK = 65536
PAIR = struct.Struct(">4sBBHQQQQQ")
FRAME = 1440 * 540 * 4
MAX_AGE = 1200
PAIR_LIMITS = "evidence=unverified handover=unverified guidance=withheld"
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


def regular(stream):
    before = os.fstat(stream.fileno())
    if not stat.S_ISREG(before.st_mode) or before.st_nlink != 1:
        raise ValueError
    if getattr(before, "st_flags", 0) & getattr(stat, "SF_DATALESS", 0x40000000):
        raise ValueError
    return before


def exact(stream, count):
    block = stream.read(count)
    if block is None or len(block) != count:
        raise ValueError
    return block


def verify_end(stream, before):
    if stream.read(1) != b"" or stamp(os.fstat(stream.fileno())) != stamp(before):
        raise ValueError


def inspect(stream):
    before = regular(stream)
    for width, height, region, pattern in FORMATS:
        remaining = width * height * 3
        header_size = before.st_size - remaining
        if not 0 < header_size <= HEADER_LIMIT:
            continue
        # Match the entire header without skipping whitespace or '#' bytes
        # that could belong to the first RGB pixel.
        if not re.fullmatch(pattern, exact(stream, header_size)):
            raise ValueError
        while remaining:
            count = min(remaining, BLOCK)
            exact(stream, count)
            remaining -= count
        verify_end(stream, before)
        return f"region={region} size={width}x{height}"
    raise ValueError


def age(route, capture):
    # Mirror f15_card_push when each picture's capture is the replay clock.
    if not route or not capture:
        return "missing"
    if route > capture:
        return "future-route"
    if route > (1 << 64) - 1 - MAX_AGE:
        return "overflow"
    return "fresh" if capture - route < MAX_AGE else "expired"


def order(first, second):
    if second < first:
        return "regressed"
    return "repeated" if second == first else "advanced"


def compare_pixels(stream):
    # Compare bounded, pixel-aligned blocks. Ignore the unused X in BGRX.
    # Read both images to their ends even after finding a difference.
    same = True
    for offset in range(0, FRAME, BLOCK):
        count = min(BLOCK, FRAME - offset)
        stream.seek(PAIR.size + offset)
        first = exact(stream, count)
        stream.seek(PAIR.size + FRAME + offset)
        second = exact(stream, count)
        for channel in range(3):
            if first[channel::4] != second[channel::4]:
                same = False
    return "identical" if same else "different"


def inspect_pair(stream):
    before = regular(stream)
    if stream.tell() != 0:
        raise ValueError
    if before.st_size != PAIR.size + 2 * FRAME:
        return 2, f"INVALID reason=pair-size {LIMITS}"
    magic, version, flags, reserved, session, r1, c1, r2, c2 = PAIR.unpack(exact(stream, PAIR.size))
    if magic != b"F15W" or version != 1 or flags > 7 or reserved or not session:
        return 2, f"INVALID reason=pair-header {LIMITS}"

    missing = [name for bit, name in ((1, "waze"), (2, "visibility"), (4, "permission"))
               if not flags & bit]
    declarations = "missing-" + "+".join(missing) if missing else "declared"
    first, second = age(r1, c1), age(r2, c2)
    route, capture = order(r1, r2), order(c1, c2)
    window = "blocked"
    # The checked-unit reader requires independent evidence for each
    # picture. A route update during the preceding capture is too early.
    if first == second == "fresh" and r2 > c1:
        # A fresh second picture can arrive after the first deadline.
        window = "open" if c2 - r1 < MAX_AGE else "expired"
    summary = (f"flags={declarations} first={first} second={second} "
               f"route={route} capture={capture} window={window}")
    if missing or window != "open":
        stream.seek(before.st_size)
        verify_end(stream, before)
        return 1, f"PAIR_BLOCKED {summary} pixels=skipped {PAIR_LIMITS}"
    pixels = compare_pixels(stream)
    verify_end(stream, before)
    return 0, f"PAIR_TIMING_ONLY {summary} pixels={pixels} {PAIR_LIMITS}"


def main():
    try:
        if sys.argv[1:] == ["--pair"]:
            code, summary = inspect_pair(sys.stdin.buffer)
        elif len(sys.argv) == 1:
            code, summary = 0, f"SINGLE_IMAGE_ONLY {inspect(sys.stdin.buffer)} {LIMITS}"
        else:
            raise ValueError
    except (AttributeError, OSError, ValueError, MemoryError, KeyboardInterrupt):
        code, summary = 2, f"INVALID {LIMITS}"
    print(summary)
    return code


if __name__ == "__main__":
    raise SystemExit(main())
