# Replay a decoded secondary display

[`build/replay`](../tools/replay.cpp) turns a sequence of decoded pictures into a local HUD preview. Each run uses one [player session](../src/f15_stream.hpp). The same session receives every picture, submits an eligible banner, checks its compressed size and withdraws a visible card when the banner disappears. A local callback copies the resulting pixels to standard output. No vehicle, phone, network or file name is required.

## Try the bundled route

For an interactive example, use the [offline clip viewer](COCKPIT.md#review-a-clip). It can compare a single frame at any index. Use the command below to check how a continuous stream withdraws an earlier card.

Run this from the repository root. The example uses the green channel as a grey test image and neutral chroma. It repeats each of five synthetic frames ten times, so playback at 10 fps lasts five seconds. The command keeps output in the ignored build directory.

```sh
make build/replay
python3 -I -B - <<'PY' | build/replay i420 10 > build/route.bgra
from pathlib import Path
import sys
for name in ("approach", "near", "turn", "next", "empty"):
    pixels = Path("fixtures", name + ".bgra").read_bytes()
    frame = pixels[1::4] + bytes([128]) * 21600
    sys.stdout.buffer.write(frame * 10)
PY
```

The expected summary on standard error is `frames=50 cards=40 blank=10 rejected=0 clears=1 output=50`. The output is 8,580,000 bytes. A raw-video viewer needs the dimensions, pixel format and rate in the table below. Black areas are fully transparent, with all four channel bytes zero.

## Use your own local input

```sh
build/replay i420 30 < build/private.i420 > build/private.bgra
```

| Argument or stream | Required format |
| --- | --- |
| `i420` | Decoded secondary-display images in top-down, tightly packed 8-bit planes. No file header, length prefixes, timestamps or row padding. |
| `FPS` | Integer 1–120. Determines simulated presentation timestamps. The tool reads and flushes frames as data becomes available. The viewer controls wall-clock playback. |
| Standard input | 288 × 150 full-range BT.601 I420. Each frame has 43,200 bytes of Y followed by 10,800 bytes of U and 10,800 bytes of V. |
| Standard output | 286 × 150 BGRA, one 171,600-byte frame per complete input. A visible final card gets one extra black frame to prevent a stuck arrow. Both terminal input and terminal output are refused. |
| Standard error | Counts of complete inputs, accepted cards, blank frames, rejected cards, withdrawals and successfully emitted frames. No images or route text. |

Use an already-decoded stream or configure a local decoder to emit the specified format at a constant frame rate. A compressed recording, NV12 stream or centre-display video is unsuitable. Raw byte count alone cannot identify an app, correct dimensions, colour range, a valid route or a timestamp discontinuity. A stalled producer leaves the reader waiting for data. This replay is unsuitable for live navigation. Keep personal samples and rendered street names private.

## Interpreting a result

| Exit | Result |
| ---: | --- |
| 0 | All inputs were processed. A missing or ambiguous banner is a normal blank frame. |
| 1 | Input read, output write, flush or an unexpected exception interrupted playback. Discard incomplete output. |
| 2 | Invalid arguments, a terminal, empty input or a truncated final frame. A partial input is never rendered. |
| 4 | At least one picture failed the player's acceptance checks, such as a card larger than the simulated packet budget. It is counted as both blank and rejected. Replay continues after a size refusal. An encoder failure stops the replay. |

Unexpected I/O, encoder and C++ failures trigger a [local recovery report](RECOVERY.md). The summary on standard error says whether the log was saved. Ordinary usage errors, wrong frame lengths and oversized cards leave no new report.

A read failure or truncation can follow valid output. Replay still releases any active card and attempts one final blackout while the output remains usable. A failed write is never retried. Always check the exit status before accepting an output file.

[`make verify`](VERIFICATION.md) runs [pixel comparisons](../tests/replay_checks.py) against the single-frame converter, including blank transitions, oversized-card recovery and several frame rates. The pipe test splits an input picture across writes, checks that the output arrives before the next picture and tests a closed viewer. The macOS [fault tests](../tests/replay_faults.cpp) also cover terminal refusal and I/O cleanup. For an individual image in PNG format, see the [one-frame converter](FEATURES.md#2-convert-one-decoded-frame).
