# Check a private turn sequence

[The route checker](../tools/route_check.py) compares the output of the [offline replay](REPLAY.md) with turn visibility labels you supply independently. It can detect a banner left on screen after a turn should have disappeared. It cannot tell whether an arrow points the right way, the distance is right, a street name is readable or the vehicle can display the card.

## Run locally

Use a trusted checkout on macOS or Linux with Python 3.9 or later. Run the following in the project root with two local files that you are authorised to use. Keep the files outside the checkout and out of shared folders. File names supplied on the command line can appear in shell history.

```sh
make build/replay
python3 -I -B tools/route_check.py 10 /private/path/clip.i420 /private/path/labels.txt
```

| Argument | Contract |
| --- | --- |
| Frame rate | An integer from 1 to 120 without leading zeros. Supply the actual constant rate of the decoded sequence. |
| Clip | 1–600 consecutive 288 × 150 secondary-display frames. Each is 64,800 bytes of full-range BT.601 I420, with 43,200 bytes of Y followed by 10,800 bytes each of U and V. Start with a complete frame. No headers, padding or timestamps. |
| Labels | One ASCII digit per frame in order. Use `1` when a turn card should appear and `0` when it should be blank. End **every** line with LF, including the last. No comments, additional spaces, CR or header. |

For a useful test, inspect the original sequence before looking at the output. Include at least one visible card, a transition to no card, several more blank frames and a new turn. Check day and night samples separately. A sequence with no expected withdrawal cannot test that transition. The size check alone cannot establish that the input really is I420 or that its labels are correct. Start a fresh session for each clip. Counts cannot track a turn across a split between two files.

## Try a synthetic sequence

This example uses only the bundled pictures. The six labels describe a blank, two visible turns, two blanks and a new turn. The last visible card must also clear at the end of replay.

```sh
python3 -I -B - <<'PY'
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as work:
    clip = Path(work) / "clip.i420"
    truth = Path(work) / "labels.txt"
    with clip.open("wb") as target:
        for name in ("empty", "near", "turn", "empty", "empty", "next"):
            pixels = Path("fixtures", name + ".bgra").read_bytes()
            target.write(pixels[1::4] + bytes([128]) * 21600)
    truth.write_bytes(b"0\n1\n1\n0\n0\n1\n")
    raise SystemExit(subprocess.call([sys.executable, "-I", "-B", "tools/route_check.py",
                                      "10", str(clip), str(truth)]))
PY
```

Expected counts are six frames, three expected and shown cards, one correct withdrawal and one terminal clear. All error counts are zero.

## Read the result

A completed comparison prints a single JSON object with aggregate counts. No frame, file path, label sequence, street name or raw replay output is printed. The input files are opened read-only. The child receives the open clip, uses a disposable working directory and has a 30-second limit. Any local replay incident file in that directory is discarded. Both inputs must be regular files. The checker refuses a final symbolic link, an incorrect byte count, a detected mid-run edit or an inconsistent reply from the replay binary.

| Counts | Meaning |
| --- | --- |
| `frames`, `expected`, `shown` | Labelled frames, frames labelled visible and frames with any nonzero output, respectively. |
| `missed`, `unexpected` | Blank when a card was expected, or visible when a blank was expected. |
| `stale` | A subset of unexpected frames. The last correctly visible card stays byte-identical across consecutive blank labels. A blank output or different image ends the run. A changed but still incorrect arrow may evade this test. |
| `expected_withdrawals`, `actual_withdrawals`, `correct_withdrawals` | Count transitions from card to blank in labels, in rendered frames and in both at exactly the same boundary. A missed card followed by a blank earns no withdrawal. |
| `terminal_clear` | One when the last rendered frame was visible and replay emitted a separate black end frame, otherwise zero. This end frame is checked separately and excluded from all labelled counts. |
| `rejected` | Frames refused by the player, including a card beyond the packet budget. Each is also a blank output. |

Exit **0** means the visibility labels matched with no rejected frames. Exit **1** means at least one missed, unexpected or rejected frame. Exit **2** means the check could not produce a trustworthy comparison. It prints a generic diagnostic on standard error and no JSON. For regression tests, run `python3 -I -B tests/route_check.py` after building replay.
