"""Compare synthetic turn output with the reviewed full renderer without storing pictures."""
import hashlib
from pathlib import Path
import subprocess
import sys

# Left, right, U-turn left, U-turn right. Distances 1 to 1,500 metres in
# each direction. All pixels including transparent padding are significant.
SIZE = 4 * 1500 * 286 * 150 * 4
DIGEST = "4e5048039eb4b85ed21d665ea7de2b97d400d4ababf5bfd4f8db1da791a13f83"


def matches(stream):
    digest = hashlib.sha256()
    remaining = SIZE
    while remaining:
        block = stream.read(min(remaining, 1024 * 1024))
        if not block:
            return False
        digest.update(block)
        remaining -= len(block)
    return not stream.read(1) and digest.hexdigest() == DIGEST


def verify(program):
    # Only for locally built test clients on the host. Cross builds do
    # not run any program. Reject partial output even on a clean exit.
    with subprocess.Popen([str(program), "--emit-bgra"], stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE) as runner:
        with runner.stdout as stream:
            valid = matches(stream)
        if runner.wait() or not valid:
            raise SystemExit("Synthetic turn raster mismatch")
    print(f"{program.name} passed all 6,000 BGRA images. {SIZE} bytes, SHA-256 {DIGEST}")


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or sys.argv[2:] not in ([], ["--full"], ["--metric"]):
        raise SystemExit("Expected the local test build directory and optional --full or --metric")
    folder = Path(sys.argv[1]).resolve(strict=True)
    if sys.argv[2:] == ["--metric"]:
        verify(folder / "metric_turn")
    else:
        if len(sys.argv) == 3:
            verify(folder / "turn_match")
        for client in ("turn_client", "turn_client98"):
            verify(folder / client)
