"""Offline route evaluation with real replay pixels and damaged-response tests."""
from contextlib import redirect_stderr, redirect_stdout
from io import BytesIO, StringIO
from itertools import product
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import MagicMock, patch

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "route_check.py"
CHECK = runpy.run_path(str(SCRIPT))
BLACK = bytes(286 * 150 * 4)
PRIVATE = "do-not-export-this-name"


def invoke(args, expected):
    out, err = StringIO(), StringIO()
    with redirect_stdout(out), redirect_stderr(err), patch.object(sys, "argv", [str(SCRIPT), *args]):
        try:
            runpy.run_path(str(SCRIPT), run_name="__main__")
        except SystemExit as result:
            assert result.code == expected, (result.code, expected)
        else:
            raise AssertionError("CLI did not exit")
    output, errors = out.getvalue(), err.getvalue()
    assert PRIVATE not in output + errors
    if expected == 2:
        assert not output and errors in (
            "Usage: route_check.py FPS CLIP.i420 LABELS.txt\n",
            "Check the two input files, frame rate and local replay build.\n")
        return None
    assert not errors
    data = json.loads(output)
    assert all(type(count) is int and count >= 0 for count in data.values())
    return data


def fixture(name):
    source = (ROOT / "fixtures" / (name + ".bgra")).read_bytes()
    return source[1::4] + bytes([128]) * 21600


def test_patterns():
    """All 1,296 four-frame patterns of labels and blank/A/B outputs."""
    images = (BLACK, b"A" + BLACK[1:], b"B" + BLACK[1:])
    for wanted in product((0, 1), repeat=4):
        labels = bytes(ord("0") + i for i in wanted)
        expected = {i for i in (1, 2, 3) if wanted[i-1] > wanted[i]}
        for sequence in product((0, 1, 2), repeat=4):
            output = b"".join(images[i] for i in sequence) + (BLACK if sequence[-1] else b"")
            counts = CHECK["measure"](labels, BytesIO(output))
            seen = [int(i != 0) for i in sequence]
            actual = {i for i in (1, 2, 3) if seen[i-1] > seen[i]}
            # Independently count the unchanged prefix of each expected blank interval.
            stale = 0
            for start in expected:
                for i in range(start, 4):
                    if wanted[i] or not seen[i] or sequence[i] != sequence[start-1]:
                        break
                    stale += 1
            assert counts == dict(frames=4, expected=sum(wanted), shown=sum(seen), stale=stale,
                                  missed=sum(max(0, a-b) for a, b in zip(wanted, seen)),
                                  unexpected=sum(max(0, b-a) for a, b in zip(wanted, seen)),
                                  expected_withdrawals=len(expected), actual_withdrawals=len(actual),
                                  correct_withdrawals=len(expected & actual), terminal_clear=seen[-1])


def test():
    near, turn, empty = (fixture(name) for name in ("near", "turn", "empty"))
    with tempfile.TemporaryDirectory() as work:
        clip, truth = Path(work) / (PRIVATE + ".i420"), Path(work) / (PRIVATE + ".txt")
        args = ["10", str(clip), str(truth)]

        def sample(data, labels, status=0):
            clip.write_bytes(data)
            truth.write_bytes(labels)
            files = [clip.stat().st_mtime_ns, truth.stat().st_mtime_ns]
            result = invoke(args, status)
            assert clip.read_bytes() == data and truth.read_bytes() == labels
            assert files == [clip.stat().st_mtime_ns, truth.stat().st_mtime_ns]
            assert set(Path(work).iterdir()) == {clip, truth}
            return result

        assert sample(empty + near + turn + empty + near, b"0\n1\n1\n0\n1\n") == {
            "frames": 5, "expected": 3, "shown": 3, "missed": 0, "unexpected": 0,
            "stale": 0, "expected_withdrawals": 1, "correct_withdrawals": 1,
            "actual_withdrawals": 1, "terminal_clear": 1, "rejected": 0}
        # Wrong labels model two retained frames, a changed false positive, a
        # blackout, another false positive and a missed turn. The first arrow
        # must not be called stale once a different picture intervenes.
        mismatch = sample(near * 3 + turn + near + empty + near + empty,
                          b"1\n0\n0\n0\n0\n0\n0\n1\n", 1)
        assert mismatch == {
            "frames": 8, "expected": 2, "shown": 6, "missed": 1, "unexpected": 5,
            "stale": 2, "expected_withdrawals": 1, "correct_withdrawals": 0,
            "actual_withdrawals": 2, "terminal_clear": 0, "rejected": 0}
        assert sample(empty + empty, b"1\n0\n", 1)["correct_withdrawals"] == 0
        assert sample(near * 2, b"0\n0\n", 1)["stale"] == 0
        assert sample(empty, b"0\n")["shown"] == 0

        hard = bytearray(near)
        hard[:88 * 288] = bytes(88 * 288)
        for y in range(1, 88):
            hard[y * 288 + 60:y * 288 + 222] = bytes(range(60, 222))
        assert sample(hard, b"0\n", 1)["rejected"] == 1
        assert sample(hard + turn, b"1\n1\n", 1)["missed"] == 1

        invoke([], 2)
        for bad in ("0", "121", "01", "30.0", "1 " + PRIVATE):
            invoke([bad, *args[1:]], 2)
        for labels in (b"", b"0", b"2\n", b"1\r\n", b"0\n\n", b"1\n" * 601, PRIVATE.encode()):
            sample(empty, labels, 2)
        for data in (b"", near[:-1], near + b"x", turn * 2):
            sample(data, b"1\n", 2)
        sample(empty, b"0\n")
        fifo, link = Path(work) / "fifo", Path(work) / "link"
        os.mkfifo(fifo)
        link.symlink_to(clip)
        for bad in (fifo, link, Path(work) / PRIVATE, Path(work)):
            invoke(["10", str(bad), str(truth)], 2)
            invoke(["10", str(clip), str(bad)], 2)
        # An alternative build path is never selected by a command argument.
        linked_build = Path(work) / "build"
        linked_build.symlink_to(work, target_is_directory=True)
        for executable in (link, linked_build / "replay"):
            with patch.dict(CHECK["compare"].__globals__, REPLAY=executable), \
                    patch.object(subprocess, "Popen", side_effect=AssertionError):
                with clip.open("rb") as source, truth.open("rb") as labels:
                    try:
                        CHECK["compare"]("10", source, labels)
                    except ValueError:
                        pass
                    else:
                        raise AssertionError("A linked replay binary was accepted")

        summary = b"frames=1 cards=0 blank=1 rejected=0 clears=0 output=1\n"
        for pixels, message, code in (
                (BLACK[:-1], summary, 0), (BLACK * 2, summary, 0), (bytes([1]) + BLACK[1:], summary, 0),
                (BLACK, PRIVATE.encode(), 1), (BLACK, summary.replace(b"cards=0", b"cards=1"), 0),
                (BLACK, summary.replace(b"rejected=0", b"rejected=2"), 4), (BLACK, summary, 4)):
            child = MagicMock()
            child.__enter__.return_value = child
            child.stdout, child.stderr = BytesIO(pixels), BytesIO(message)
            child.wait.return_value = code
            with patch.object(subprocess, "Popen", return_value=child) as call:
                invoke(args, 2)
                command, opts = call.call_args
                assert command == ([str(ROOT / "build" / "replay"), "i420", "10"],)
                assert opts["env"] == {"PATH": os.defpath} and not Path(opts["cwd"]).exists()

        # A local edit while replay is running invalidates the comparison.
        child = MagicMock()
        child.__enter__.return_value = child
        child.stdout, child.stderr = BytesIO(BLACK), BytesIO(summary)
        child.wait.side_effect = lambda **kwargs: truth.write_bytes(b"0\n1\n")
        with patch.object(subprocess, "Popen", return_value=child):
            invoke(args, 2)
        truth.write_bytes(b"0\n")
        # A terminated process is rejected even when it printed plausible counts.
        child.stdout, child.stderr = BytesIO(BLACK), BytesIO(summary)
        child.wait.side_effect = None
        child.wait.return_value = -9
        with patch.object(subprocess, "Popen", return_value=child), patch("threading.Timer") as timer:
            timer.return_value.start.side_effect = child.kill
            invoke(args, 2)
            timer.assert_called_once_with(30, child.kill)
            child.kill.assert_called_once_with()
            timer.return_value.join.assert_called_once_with()
    print("Route check passed for 1,296 patterns, real pixels, damaged inputs, deadlines and privacy.")


if __name__ == "__main__":
    test_patterns()
    test()
