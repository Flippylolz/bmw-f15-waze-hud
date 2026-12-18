# Check a private turn sequence

[The route checker](../tools/route_check.py) compares the output of the [offline replay](REPLAY.md) with independent turn visibility labels. It can detect a banner left on screen after a turn should have disappeared. Add a reviewed HUD reference to check for a changed arrow shape or missing street name while the card remains visible. The tool compares lit pixels. It cannot interpret a manoeuvre, read text, judge legibility or verify the physical HUD.

## Run locally

To prepare labels, open the [standalone cockpit](COCKPIT.md#review-a-clip), select **Open file**, tick **Label frames before revealing the HUD** and choose your decoded file. Check each source picture, then use **See results** and **Save labels**. The export contains your expected visibility bits. Preserve the frame rate separately. The browser does not infer a rate from a raw file.

Use a trusted checkout on macOS or Linux with Python 3.9 or later. Run the following in the project root with local files that you are authorised to use. Keep the files outside the checkout and out of shared folders. File names supplied on the command line can appear in shell history.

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

## Check the shape of the arrow and text

The original three arguments still run the visibility check. To check the shape of each displayed card, append **one** reference option and its file path. For example, with a transparent background, run

```sh
python3 -I -B tools/route_check.py 10 /private/path/clip.i420 /private/path/labels.txt \
  --reference-bgra /private/path/reviewed.bgra
```

Provide one independently reviewed **286 × 150** HUD picture per input frame, in exactly the same order. A reference file contains 171,600 bytes per frame, up to 102,960,000 bytes for 600 frames. Use raw top-down B, G, R, A bytes without headers, row padding or a final extra blackout. Include a blank picture for every `0` label. Every `1` label requires at least one lit pixel. A contradictory label invalidates the run.

| Option | Unlit pixel (B, G, R, A) | Lit pixel |
| --- | --- | --- |
| `--reference-bgra` | `0, 0, 0, 0` | Alpha 255 and at least one colour channel of 28 or more |
| `--reference-opaque` | `0, 0, 0, 255` | Same as above. The whole image must be opaque. |

These are lossless masks. Partial alpha, hidden colour under zero alpha and nonblack pixels below the [banner threshold](../vendor/carplay/bar_crop.hpp) are invalid. Use the same decoded clip, crop, timing and registration when preparing the reference. Review it against the original route before testing a change. Using the output of the very build under test as the reference would hide its mistakes.

**Every lit coordinate must match.** A one-pixel difference fails, even when the totals are identical. A mirrored arrow can therefore fail with an unchanged pixel count. Colours and intensities above the threshold can differ without changing the result. A lossy re-encode, scale change or timing shift may move even a correctly rendered edge. Investigate these differences before drawing conclusions about guidance accuracy. Only the aggregate results leave the checker.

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

A completed comparison prints a single JSON object with aggregate counts. No frame, file path, label sequence, street name or raw replay output is printed. The input files are opened read-only. The child receives the open clip, uses a disposable working directory and has a 30-second limit. Any local replay incident file in that directory is discarded. All inputs must be regular files. The checker refuses a final symbolic link, an incorrect byte count, a detected mid-run edit or an inconsistent reply from the replay binary.

| Counts | Meaning |
| --- | --- |
| `frames`, `expected`, `shown` | Labelled frames, frames labelled visible and frames with any nonzero output, respectively. |
| `missed`, `unexpected` | Blank when a card was expected, or visible when a blank was expected. |
| `stale` | A subset of unexpected frames. The last correctly visible card stays byte-identical across consecutive blank labels. A blank output or different image ends the run. A changed but still incorrect arrow may evade this test. |
| `expected_withdrawals`, `actual_withdrawals`, `correct_withdrawals` | Count transitions from card to blank in labels, in rendered frames and in both at exactly the same boundary. A missed card followed by a blank earns no withdrawal. |
| `terminal_clear` | One when the last rendered frame was visible and replay emitted a separate black end frame, otherwise zero. This end frame is checked separately and excluded from all labelled counts. |
| `rejected` | Frames refused by the player, including a card beyond the packet budget. Each is also a blank output. |
| `different_frames`, `different_visible` | Reference mode only. Frames with at least one lit-coordinate difference, and the subset where both images still contain a card. Visibility failures can also count in `different_frames`. |
| `shared_pixels`, `missing_pixels`, `extra_pixels` | Reference mode only. Sum the lit pixels in both pictures, only in the reference and only in replay, respectively, over all labelled frames. Common black background earns no credit. |

Exit **0** means visibility and any supplied masks matched with no rejected frames. Exit **1** means at least one missed, unexpected, rejected or geometrically different frame. Exit **2** means the check could not produce a trustworthy comparison. It prints a generic diagnostic on standard error and no JSON. For [regression tests](../tests/route_check.py), run `python3 -I -B tests/route_check.py` after building replay. These exercise both alpha formats, mirrored arrows, removed glyphs, corrupted references and single-pixel differences.
