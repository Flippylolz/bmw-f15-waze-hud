# Continuous Waze banner input on a Mac

**Desktop beta.** A local application that already has permission to process full-size center-screen images can send a sequence to the Mac receiver. The receiver checks the turn and distance and returns a small F15 preview. It has no screen capture, phone session, vehicle transport or boot function. Use the included synthetic test without ENET.

## What supplies the images

[ftojke's RC7 reader](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_daemon.cpp#L1-L15) samples pictures already shown on the center display through QNX's display service. Its [two layouts](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_banner.hpp#L1863-L1889) put the Waze card near the upper left in full screen or upper right in CarPlay Dashboard. Recognition depends on visibility. A [repeated result](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_daemon.cpp#L717-L772) can describe an older observation.

Our Mac code uses the [reviewed reader and F15 artwork](../SOURCES.md) for ordinary turns and U-turns with an explicit side. It requires explicit evidence from its caller on every picture. It cannot infer route ownership from a visible arrow, elapsed time or the absence of another navigation feed.

| Available input | What to use |
| --- | --- |
| Continuous full 1440 × 540 BGRX pictures with original observations | The stream below with the [format 6 sender](BANNER_PROVIDER.md) |
| Two independently recorded complete observations | The [offline pair replay](WAZE_F15.md#replay-two-recorded-samples) |
| One reference picture or a saved RC7 crop | The [P6 inspector](BANNER_EVIDENCE.md) for structure only |
| Confirmed 288 × 150 secondary navigation pictures | The [secondary provider](PROVIDER.md) |
| Settings and UI files | The [transfer check](PREFLIGHT.md) to compare saved candidates and menu records |

Never enlarge a crop, synthesize a second timestamp or switch sources within a session. An image file or a settings match cannot supply a new observation.

## Run the synthetic test

After [verifying the kit](BENCH_INSTALL.md), run the short test with the private parent and the active format 6 manifest digest. The test compiles a local C++ client and uses only generated inputs.

```sh
python3 -I -B bench_check.py "$parent" "$active"
```

The [test client](../tests/banner_session.cpp) sends 11 original pictures through two private pipes. It checks all five returned 286 × 150 bitmaps, six clear replies, local and receiver expiry and the final handback to BMW. A trial or upgrade runs the same test. A source checkout can also run `make -j 4 receiver-test` to exercise damaged records, stalled input and output, all four handbacks and the secondary protocol.

The receiver starts its three-second input timer before the client can read the greeting. The test now completes the live exchange first. It runs its 40 local recognition checks and simulated ownership checks after the BMW handback acknowledgement, before reporting success. This keeps local preparation time out of the input deadline. A real stall after the greeting still stops the receiver. The installed test reports only a fixed failure category and the stage from a changed incident record.

## Check timing at the two upstream rates

After building the Mac receiver, run `python3 -I -B tests/banner_cadence.py` from the checkout. The [cadence test](../tests/banner_cadence.py) uses the [RC7 default rate](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_daemon.cpp#L584-L605) and its [idle rule](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_daemon.cpp#L762-L772). It starts empty at 333 ms intervals. After 15 consecutive misses without a held result, it uses 1,000 ms intervals until a new turn appears. Then it resumes 333 ms sampling.

The script expects seven matching bitmaps and 24 clear replies from 31 generated inputs. It also pauses for 1,300 ms before switching layouts. The previous turn must expire independently of the clear for the next picture. It verifies a second expiry at the end and then revokes permission. Timings include local sending, recognition, receipt and comparison. They exclude hardware capture, wireless transmission and physical display. Our receiver uses its own expiry rules at both rates.

## Integrate a local application

Use the [stream header](../src/f15_card_stream.h), [result reader](../src/f15_receiver_reader.h) and installed library. The caller creates dedicated input and output pipes for exactly one child and one route. Its argument vector is shown below. This is a process interface. Typing it into a terminal without both pipes will fail.

```text
python3 -I -B bench_check.py --run PARENT ACTIVE_MANIFEST_SHA256 --banner-metric
```

Use a verified format 6 kit whose `build.json` declares `checked_units` true. Confirm Waze units separately. The metric example accepts m and km. Use `--banner-imperial` for mi, yd and ft. The receiver clears a contrary reading, even if the same pixels repeat. If the setting is unknown or changes, close the stream. A fully obscured “i” can turn miles into apparently valid metres. A mistaken setting can still admit this error.

1. Require the exact line `listening metric 1\n` or `listening imperial 1\n` for the chosen mode. Initialize the reply reader with `f15_read_banner_open`. Start with an empty display. No secondary display negotiation occurs.
2. Assign one nonzero session identifier. Use one local `CLOCK_MONOTONIC` millisecond epoch for observations, capture, transport and display. Obtain the original time of the route observation and the time of its picture. Both must be positive. Each new route observation must be later than the previous capture and no later than its own picture. Never renew a timestamp on receipt.
3. For each new picture, confirm active Waze guidance, visibility and permission independently. Use `f15_card_picture` and send the returned prefix followed by exactly 3,110,400 bytes of tightly packed B, G, R, X. Recheck `f15_rx_fresh` against `oldest_ms` before every write, including a partial payload. Only one picture should be in flight. Keep draining replies during writes.
4. Pass replies to `f15_read_next`. Keep any unconsumed suffix for the next call with a new clock reading. Clear first when requested. Only `F15_READ_BITMAP` publishes. Enforce the exclusive deadline independently, including while idle or stalled. Never refresh a picture on a repeated status.
5. On cancellation, BMW priority, competing guidance or revoked permission, erase locally **immediately**. For a clean record boundary send `f15_card_finish` and drain the terminal reply. If midway through a payload, close and discard both pipes. On EOF or an error call `f15_read_stop`, discard queued data and retire the display. A new source needs a new session and pipes.

### My Vehicle status

The read-only [menu adapter](../src/f15_vehicle_guidance.hpp) accepts `f15_read_result` directly. Create a fresh adapter for each pipe. On the shared monotonic clock, pass every result from `f15_read_next` and `f15_read_stop` to `status.accept`, including partial reads and idle ticks. Keep late callbacks on the retired adapter. The status shows whether current guidance is available. It cannot grant presentation permission or register a factory menu.

The [iDriveDeck test](../tests/deck_provider.cpp) used the same 11 synthetic frames to verify five activations and five withdrawals. A second expiry notification left the label off. Factory priority ended the session.

## Wire format

Only the older diagnostic `--banner` mode accepts `listening banner 1\n`, allows the same route time and leaves units unfiltered. Keep it confined to generated fixtures. All three modes use the same picture format.

Each input record begins with 40 bytes. All multi-byte fields are unsigned and big-endian. The receiver rejects a repeated capture or regressing route time before it reads the picture body. It also rejects the [pair format](WAZE_F15.md) and [secondary frames](RECEIVER.md).

| Offset | Bytes | Picture record |
| ---: | ---: | --- |
| 0 | 4 | ASCII `F15B` |
| 4 | 1 | Version 1 |
| 5 | 1 | Type 1 |
| 6 | 1 | Exactly 7. Bits 0, 1 and 2 mean Waze guiding, visible and permitted |
| 7 | 1 | Zero |
| 8 | 8 | Session |
| 16 | 8 | Route observation time |
| 24 | 8 | Capture time, between the observation and now |
| 32 | 2 | Width 1440 |
| 34 | 2 | Height 540 |
| 36 | 4 | Row stride 5760 |

Terminal types are 2 end, 3 factory, 4 yield and 5 revoked. Use the same version and session, zero bytes 6–7 and 16–39 and send no payload. Their replies are `end\n`, `factory\n`, `yield\n` and `revoked\n`, respectively.

| Reply | Meaning |
| --- | --- |
| `clear\n` | Picture processed. No confirmed turn. Clear any old result. A new direction, layout, unit or distance needs a second matching picture. |
| `bitmap\n` | Picture processed. Read an 8-byte big-endian exclusive deadline and 171,600 BGRA bytes. Never show a partial or expired image. |
| `expired\n` | Asynchronous expiry of a candidate or visible turn. Clear immediately. This does **not** acknowledge an in-flight picture. |

The oldest required observation for each picture expires at route time plus **1,200 ms**. A first observation must still be fresh when the confirming picture is processed. A missing or ambiguous turn clears the candidate. A full record must arrive within three seconds of startup or processing the previous picture, and its body must remain fresh throughout. The output budget is 120 ms and cannot extend the bitmap deadline. Close on malformed input, a stalled peer, a lost session or an unexpected reply. No automatic reconnect occurs.

A [supervised start](BENCH_INSTALL.md#supervised-starts-and-recovery) with at least one complete bitmap and a clean terminal reply clears the Mac failure count. A clean close with no publication is neutral. A failed or interrupted launch can leave a pending attempt. The [upstream iDrive startup model](STARTUP_MODEL.md) is a separate simulation. Neither the test nor the Mac supervisor can establish vehicle recovery.
