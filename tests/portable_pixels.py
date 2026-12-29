"""Pack the reviewed host raster stream for bytewise checks inside the ARM test."""
import hashlib
from pathlib import Path
import runpy
import struct
import subprocess
import sys


REVIEW = runpy.run_path(str(Path(__file__).with_name("turn_pixels.py")))
WIDTH, HEIGHT = 286, 150
HALF = WIDTH // 2
DIRECTIONS, DISTANCES = 4, 1500
MAX_COLUMNS = 8192
ALPHA = bytes([0] + [255] * 255)


def _encode(stream):
    # The generator sees only public client output. It does not import the
    # candidate's font, span codec or symbol rows. Validate every redundancy
    # before discarding it, including transparent padding and the alpha plane.
    digest = hashlib.sha256()
    columns = {}
    halves = [None] * (DIRECTIONS + DISTANCES)
    frame_size = WIDTH * HEIGHT * 4
    for direction in range(DIRECTIONS):
        for distance in range(DISTANCES):
            frame = stream.read(frame_size)
            if len(frame) != frame_size:
                raise ValueError("Short host pixel stream.")
            digest.update(frame)
            grey = frame[0::4]
            if (grey != frame[1::4] or grey != frame[2::4]
                    or grey.translate(ALPHA) != frame[3::4]):
                raise ValueError("Unexpected host colour or alpha.")
            for page, start in ((direction, 0), (DIRECTIONS + distance, HALF)):
                ids = [columns.setdefault(grey[x::WIDTH], len(columns))
                       for x in range(start, start + HALF)]
                if len(columns) > MAX_COLUMNS:
                    raise ValueError("Too many distinct host columns.")
                packed = struct.pack(f"<{HALF}H", *ids)
                if halves[page] is None:
                    halves[page] = packed
                elif halves[page] != packed:
                    raise ValueError("Host symbol and label halves are not independent.")
    if (frame_size * DIRECTIONS * DISTANCES != REVIEW["SIZE"] or stream.read(1)
            or digest.hexdigest() != REVIEW["DIGEST"]):
        raise ValueError("Host raster differs from tests/turn_pixels.py.")
    # Insertion order gives each column its original zero-based identifier.
    return struct.pack("<H", len(columns)) + b"".join(columns) + b"".join(halves)


def generate(program, destination):
    """Run the native C99 client and publish only a complete verified fixture."""
    with subprocess.Popen([str(program), "--emit-bgra"], stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE) as runner:
        with runner.stdout as stream:
            fixture = _encode(stream)
        if runner.wait():
            raise ValueError("Host turn client failed.")
    with destination.open("xb") as output:
        output.write(fixture)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Expected the native turn client and a new fixture path.")
    generate(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]))
