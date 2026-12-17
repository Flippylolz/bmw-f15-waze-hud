"""Compare a private decoded secondary stream with independent presence labels."""
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile
from threading import Timer

REPLAY = Path(__file__).resolve().parents[1] / "build" / "replay"
INPUT_BYTES = 288 * 150 * 3 // 2
BLACK = bytes(286 * 150 * 4)
LIMIT = 600
SUMMARY = rb"frames=([0-9]+) cards=([0-9]+) blank=([0-9]+) rejected=([0-9]+) clears=([0-9]+) output=([0-9]+)\n"


def local_file(path, flags):
    # Reject a final symlink and avoid blocking on a FIFO before fstat.
    return os.open(path, flags | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_NOCTTY)


def identity(file):
    info = os.fstat(file.fileno())
    if not stat.S_ISREG(info.st_mode):
        raise ValueError
    return info.st_size, info.st_mtime_ns, info.st_ctime_ns


def measure(labels, stream):
    """Read one output frame at a time. Never retain or export a route history."""
    counts = dict(frames=len(labels), expected=labels.count(b"1"), shown=0, missed=0, unexpected=0,
                  stale=0, expected_withdrawals=0, correct_withdrawals=0, actual_withdrawals=0)
    previous_want = previous_shown = False
    last_card = None
    for label in labels:
        want = label == ord("1")
        pixels = stream.read(len(BLACK))
        if len(pixels) != len(BLACK):
            raise ValueError
        shown = pixels != BLACK
        counts["shown"] += shown
        counts["missed"] += want and not shown
        counts["unexpected"] += not want and shown
        # A run of absent labels can expose a retained old card. A different
        # picture or a real blackout ends this run, even if the old card returns.
        if want:
            last_card = pixels if shown else None
        elif pixels == last_card:
            counts["stale"] += 1
        else:
            last_card = None
        withdrew = previous_shown and not shown
        counts["actual_withdrawals"] += withdrew
        if previous_want and not want:
            counts["expected_withdrawals"] += 1
            counts["correct_withdrawals"] += withdrew
        previous_want, previous_shown = want, shown

    # A visible final card requires a single black frame beyond the labelled
    # inputs. Treat an absent, nonblack or additional tail as a broken replay.
    if stream.read(len(BLACK) + 1) != (BLACK if previous_shown else b""):
        raise ValueError
    counts["terminal_clear"] = int(previous_shown)
    return counts


def compare(rate, source, truth):
    if not re.fullmatch(r"[1-9][0-9]{0,2}", rate) or int(rate) > 120:
        raise ValueError
    first = identity(source), identity(truth)
    labels = truth.read(2 * LIMIT + 1)
    if len(labels) > 2 * LIMIT or not re.fullmatch(rb"(?:[01]\n)+", labels):
        raise ValueError
    labels = labels[::2]
    if first[0][0] != len(labels) * INPUT_BYTES:
        raise ValueError
    if REPLAY.parent.is_symlink() or not stat.S_ISREG(REPLAY.lstat().st_mode):
        raise ValueError

    # Only the fixed build product runs. It receives the already open stream,
    # no paths, no inherited environment and a private, disposable working dir.
    with tempfile.TemporaryDirectory() as work, subprocess.Popen(
            [str(REPLAY), "i420", str(int(rate))], cwd=work, env={"PATH": os.defpath}, stdin=source,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE) as child:
        # A wait() timeout alone would not protect a blocked read on the pipe.
        deadline = Timer(30, child.kill)
        deadline.start()
        try:
            stats = measure(labels, child.stdout)
            summary = re.fullmatch(SUMMARY, child.stderr.read(257))
            code = child.wait()
        finally:
            deadline.cancel()
            deadline.join()
    if not summary or first != (identity(source), identity(truth)):
        raise ValueError
    frames, shown, blank, rejected, clears, output = map(int, summary.groups())
    expected = (len(labels), stats["shown"], len(labels) - stats["shown"],
                stats["actual_withdrawals"] + stats["terminal_clear"], len(labels) + stats["terminal_clear"])
    if (frames, shown, blank, clears, output) != expected or rejected > blank or code != (4 if rejected else 0):
        raise ValueError
    stats["rejected"] = rejected
    return stats


def main(args):
    if len(args) != 3:
        print("Usage: route_check.py FPS CLIP.i420 LABELS.txt", file=sys.stderr)
        return 2
    try:
        with open(args[1], "rb", opener=local_file) as source, open(args[2], "rb", opener=local_file) as truth:
            report = compare(args[0], source, truth)
    except (OSError, ValueError, subprocess.SubprocessError):
        print("Check the two input files, frame rate and local replay build.", file=sys.stderr)
        return 2
    print(json.dumps(report, sort_keys=True))
    return int(bool(report["missed"] or report["unexpected"] or report["rejected"]))


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
