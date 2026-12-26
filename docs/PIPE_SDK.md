# Connecting a local provider and a display on macOS

[Full provider session](PROVIDER.md) · [Mac installation](BENCH_INSTALL.md) · [Receiver protocol](RECEIVER.md) · [Direct callbacks](CARPLAY_HOST.md)

Use the C99 interfaces below when the application that owns navigation and the one displaying the picture use the receiver process. A C++98 caller can use the same headers and archive. These routines perform no I/O, clock access, phone discovery or vehicle communication. The owner supplies those capabilities separately. Only accept private pipes from trusted processes.

## Test an installed build

After [authenticating and verifying](BENCH_INSTALL.md) the complete Mac build, run the following command from its extracted `f15-bench` directory. Use the same private parent and trusted manifest digest as the installation. Leave the car disconnected.

```sh
python3 -I -B bench_check.py "$parent" "$first"
```

The check requires macOS Command Line Tools. It verifies the installed files, compiles the included C99 test against the installed library in a temporary directory, runs the three base synthetic routes and the supported additional modes and verifies the installation again. Success prints `Mac bench passed`. The test removes its temporary files on normal exit. It never receives a live phone stream.

| Input | Evidence |
| --- | --- |
| CoreVideo NV12 to normal I420 | The client checks every byte of the [converted picture](MAC_DECODER.md#native-mac-pictures), releases the original buffer and sends the packed copy. Two returned images match the reference BGRA checksum. Cancellation clears the last image. |
| Direct normal I420 | The other client path uses packed bytes directly. Both I420 routes check a blank that clears the display and a second blank that produces no reply. A competing display ends this route. |
| One full H.264 route | The Mac decoder processes a synthetic turn, a blank picture and a fresh IDR. Both turns have the expected alpha mask and bright pixels. BMW guidance then takes priority. |
| Both formats | The first deadline follows the earlier observation and the second follows the earlier capture. An observation refresh needs no reply. The final events and clear instructions leave no visible image. |
| [Paired secondary](RECEIVER.md#paired-secondary-pictures) | The current kit also checks five I420 pictures. The client verifies two initial withdrawals, two visible results with exact bytes and deadlines, a blank and handback to a competing owner. |

The two short H.264 samples inside the test client came from the [synthetic macOS encoder](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/tests/mac_decoder.cpp) with `--emit`. Only the parameter sets, IDR and P-picture are retained. The test checks the image mask to accommodate decoder rounding. Keep real route information out of this test.

## Send the source

Include `f15_receiver_writer.h` and link `libf15_carplay.a`. The library writes each [version 1](RECEIVER.md) record prefix to a caller-owned `f15_rx_prefix`. All times are original monotonic milliseconds on the same Mac. Each sample identifies the actual session and stream. Keep input objects separate from the output.

1. Use `--paired --announce` for two-picture checks. Consume exactly `listening paired 1\n` (or `listening 1\n` in announced single-picture mode) before passing any response bytes to the reader. Supply current independent evidence of an active Waze route in `f15_rx_route`. Call `f15_rx_open` with that evidence, the requested mode and format. The process must return the expected plan.
2. Observe the route again and obtain an independent, fresh `f15_rx_screen` readback after the plan. Set `confirmed` only for an observed screen. Supply both samples to `f15_rx_observe`. Their earlier timestamp goes on the wire. The writer preserves representable dimensions, offsets and display attributes. The receiver checks the exact profile. Wait for `ready` before using pictures.
3. For each new picture, retain the original capture time and supply current route evidence. Send the prefix from `f15_rx_i420` followed by 64,800 bytes of packed full-range I420, or the prefix from `f15_rx_annexb` followed by one complete H.264 access unit of 4 to 1,048,576 bytes. The decoder validates the bitstream. For paired mode, refresh the route and screen after every preceding capture and before submitting its successor. Both samples must be newer than that preceding capture.
4. Refresh both observations independently of pictures. On route end, factory takeover or competing navigation, revoke presentation immediately. Between records use `f15_rx_end`, `f15_rx_factory` or `f15_rx_yield` with the actual observed event.

On success the return value is 1. Send exactly `prefix.size` bytes of `prefix.data`. This is 28 bytes, or 44 for an observation. A failure clears the prefix. Before each nonblocking write check `f15_rx_fresh(now_ms, prefix.oldest_ms)` and the current authorization to display. Advance by the number written. Keep the same prefix and payload until finished and keep reading replies. Never interleave records. When freshness or authorization is lost mid-record, retire the preview and abandon the pipe.

## Consume private pixels

Include `f15_receiver_reader.h`. Use the secondary reader with `--paired` or `--pixels` after checking the matching greeting. Keep one `f15_read_state` in fixed application storage per pipe. Its two surfaces need about 336 KiB.

1. Call `f15_read_open(&reader, open_flag)` once per new pipe with the sender’s Open flag (1–4). Require a return value of 1 and serialize calls on the owner thread.
2. Pass each chunk to `f15_read_next(&reader, now_ms, bytes, size)`. Handle the result before the next call. Advance by `result.consumed` bytes and repeat on any suffix with a fresh clock. Stop on any `f15_read_terminal(result.event)`, blank the display and discard unread bytes.
3. **Honor `result.clear` first**, even on a tick with a new image. Only `F15_READ_BITMAP` publishes new pixels. Copy the complete 286 × 150 BGRA surface before the next call. An unfinished replacement keeps the previous image until its own deadline. A late picture is drained and discarded. A zero, regressing or implausibly distant deadline ends the session.
4. Schedule a separate display timer. Call `f15_read_next(&reader, now_ms, NULL, 0)` even during a stall. Blank the display by the exclusive `expires_ms` deadline and check that deadline again immediately before presenting. The library clears its own buffers. A window or physical display needs an independent owner capable of withdrawing its last picture.
5. On EOF, I/O failure or loss of presentation rights, call `f15_read_stop` immediately with `F15_READ_EOF`, `F15_READ_IO_ERROR` or `F15_READ_REVOKED`. Retire the display without waiting for the pipe to report the event. A new route needs its own session ID and fresh pipe.

See the [reader tests](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/tests/receiver_reader.c), [writer tests](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/tests/receiver_writer.c) and [synthetic test client](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/tests/receiver_check.c). The test client uses the [nonblocking session](PROVIDER.md) for reads and writes. It generates artificial observations and uses fixed test deadlines. A live owner must supply actual evidence and independently revoke presentation.
