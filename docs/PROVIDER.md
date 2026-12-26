# A CarPlay source and a local receiver

**Mac bench only.** An application that already owns a secondary navigation feed can use `f15_provider.h` to send pictures and process replies while the next record is still being written. The library handles partial progress, deadlines and withdrawal. The application supplies the observations, clock, private pipes and display. No code here pairs a phone, starts Waze, registers a BMW app or opens a physical display.

[Install the Mac package](BENCH_INSTALL.md) · [Wire format](RECEIVER.md) · [Individual reader and writer](PIPE_SDK.md) · [In-process callbacks](CARPLAY_HOST.md)

A center-screen Waze banner has a [separate SDK](WAZE_F15.md) with a [continuous Mac receiver](BANNER_STREAM.md). Both paths use the same presentation result and My Vehicle status callback. An owner must supply exactly one active source and clear it before changing sources.

## Try it without a car

Run the [installed self-test](BENCH_INSTALL.md) from a verified format 3 through 6 package. It compiles the bundled `receiver_check.c` against the installed library. The base test drives two I420 routes and one H.264 route through the actual Mac receiver. It checks fragmented writes, both deadline bounds, a blank followed by another blank, a silent observation refresh, cancellation and two kinds of takeover. All route and screen observations in that client are synthetic. Never supply them as live evidence. In this kit the same client also runs a [two-picture test](RECEIVER.md#paired-secondary-pictures). A blank splits two I420 pairs. The client checks that each pair first clears the output and only its second picture produces the expected bytes.

The cancellation test starts with [native Mac NV12 pictures](MAC_DECODER.md#native-mac-pictures). It checks all 64,800 bytes of each conversion to I420, releases the source buffer and sends the copy through the provider. The competing-display test exercises direct I420 input.

Add [`--stream`](BENCH_INSTALL.md#test-a-longer-route) to keep two further routes running for about 30 seconds each. The first converts 300 NV12 buffers to I420 and the second uses 300 compressed pictures. In each session, 100 groups of three captures produce 200 verified images and 100 clear events. The third picture in each group predates a new observation. Its deadline must still derive from its own capture.

The short test deliberately splits records into small writes and reads. For sustained playback, the caller drains up to 64 KiB per read and sends up to 16 KiB per write. A complete image still requires multiple reads. Both tests retain the receiver’s 120 ms output limit and 1,200 ms freshness limit. See [playback diagnostics](BENCH_INSTALL.md#if-playback-stops) for the labels on failure.

In a source checkout, `make build/provider build/vehicle_guidance` builds deterministic C99 and C++98 tests. Run `build/provider` and `build/vehicle_guidance` to check the session logic and read-only My Vehicle label separately from the receiver process.

## Inputs the provider must supply

| Evidence | Source and lifetime |
| --- | --- |
| Route | A current, independently observed Waze route belonging to this session on secondary stream 111. Recheck authorization on every event. |
| Screen | Actual screen readback after the plan. The test profile accepts top-aligned dark guidance, HUD destination, 288 × 150 input and 286 × 150 output at (0, 0). The [backup check](PREFLIGHT.md) only identifies candidate **center** layouts. |
| Pictures | Packed full-range BT.601 I420 (64,800 bytes) or one complete H.264 Annex B unit (4 bytes to 1 MiB). Use the original capture time in the same monotonic clock domain. |
| Display | An independent ability to blank the local preview immediately when the route ends, priority changes, the feed stalls or the process exits. No physical display is included. |

The provider must know which app is guiding. A map image or a list of supported resolutions cannot establish that. Missing evidence ends presentation. Keep images, routes, identifiers and connection details private.

## Run one serial event loop

Link the installed `libf15_carplay.a` and include `f15_provider.h`. The API works with C99 and C++98. Reserve one `f15_provider` at a fixed address in static or heap storage, about 1.33 MiB. Never copy a live instance. Process events on a single owner thread. Recheck the monotonic millisecond clock on each call.

1. Give each route a new session ID and fresh private pipes to one `f15-receiver --paired --announce` process. Consume exactly `listening paired 1\n` before passing any response data to the session. Set both owner endpoints nonblocking. The older single-picture diagnostic uses `--pixels --announce` with `listening 1\n`. Keep the modes distinct.
2. Call `f15_provider_open` with a current route, the requested mode and format. Drain its Open record while reading replies. Wait for the matching `F15_READ_PLAN_NORMAL` or `F15_READ_PLAN_FULL`.
3. Reobserve **both** the active route and screen, then call `f15_provider_observe`. Both observation times must be at least the time of the plan reply. Wait for `F15_READ_READY`. Refresh the two observations independently of picture delivery, well inside 1,200 ms. Each clock must stay monotonic. A queued refresh cannot keep a stalled pipe alive. For paired mode, both observations must advance past the previous capture before each new picture.
4. Only when the output queue is empty, submit the next picture with `f15_provider_frame`. Its capture time must follow Ready and every earlier capture strictly. The function copies one record. The original buffer may then be reused. A second submission before the previous write drains ends the session. Apply backpressure at the source. Never interleave records or drop a dependent H.264 picture and assume its successor can decode.
5. Process replies independently of writes. The first picture of each pair produces a clear. Only a second identical output can publish. Fresh observations can be silent. Single-picture diagnostics may also omit consecutive blanks. A keyframe event requests fresh decoder state from the real owner. The [decoder guide](MAC_DECODER.md) lists the supported H.264 stream.
6. On cancellation, BMW navigation or competing guidance, immediately blank the preview and call `f15_provider_finish` with a fresh event and `F15_READ_END`, `F15_READ_FACTORY` or `F15_READ_YIELD`. It sets `clear` immediately. A pending write makes the stream unusable for a clean stop. Otherwise drain the terminal record and look for the matching reply. Outstanding picture replies are consumed without displaying them.
7. For EOF, I/O failure or lost authority, call `f15_provider_abort` with `F15_READ_EOF`, `F15_READ_IO_ERROR` or `F15_READ_REVOKED`. Retire both pipes and reap the child on every terminal result. Start over on a new session.

## Handle every result, including write progress

| Field | What to do |
| --- | --- |
| `display.clear` | Withdraw the previous image first, including when a replacement is ready in the same call. |
| `display.event` | Use `f15_read_terminal` to detect retirement. Only `F15_READ_BITMAP` publishes new BGRA pixels. Check the original `display.expires_ms` again immediately before display. |
| `display.consumed` | Advance by this many bytes after `f15_provider_read`. Pass any unread suffix in a new call with a fresh time. Discard it on termination. |
| `output` and `length` | The remaining span for one nonblocking write. Tick first with `f15_provider_read(state, now, NULL, 0)`. On a positive write call `f15_provider_sent` with the actual byte count. On temporary unavailability retry after checking replies and the clock. |
| `wake_ms` | Absolute deadline for the next timer tick. Zero means closed. Continue processing external events immediately. At the deadline tick even without data. Keep an independent display timeout in case the owner stops running. |

Both returned spans expire on the next provider call. Copy anything needed for immediate display before advancing the loop. Never renew a bitmap just because another observation arrived. An expired or revoked session discards the queued bytes and clears the local state. The [My Vehicle adapter](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/MY_VEHICLE.md) consumes status only. A Waze label is never evidence that a physical windshield displayed a turn.
