# Feature guide

The aim is a **turn card on the windshield**. The secondary display path explained below selects pixels from an existing arrow, distance and street. The separate [visible banner path](BANNER_STREAM.md) reads an ordinary turn and its distance, then draws a new F15 symbol. Both use a simulated display. Neither includes a route engine, GPS feed or Waze API client. The supplied roads and distances are illustrations.

[Cockpit](COCKPIT.md) · [Preview](preview.html) · [Verification](VERIFICATION.md) · [Source history](../SOURCES.md) · [Change log](../CHANGELOG.md)

## 1. Explore the five steps

Open [the interactive cockpit](COCKPIT.md) for private PNG processing and the [mode](CONTROLS.md) and [fault](FAULTS.md) workflows. For a side-by-side pixel comparison, open `docs/preview.html` locally. All examples work offline with JavaScript enabled. Choose a step with the buttons, use Left and Right to move through them or press Home and End to jump. The display stops at either end. Screen readers get the current manoeuvre and the selected button state. The two images stack on narrow screens.

The left image is a **synthetic secondary display**, separate from the centre console. The right image comes from the same raw output as the renderer test. Black represents unlit pixels. The browser may enlarge the image to fit the window. Optical brightness, placement relative to the speedometer, flicker and legibility through the windshield are outside this model.

| Step | Input | Result | Encoded bytes | Simulated surface |
| --- | --- | --- | ---: | ---: |
| `approach` | Day, right in 450 m | Łazienkowska | 8,440 | 21 |
| `near` | Day, right in 250 m | The distance changes | 8,456 | 22 |
| `turn` | Night, right in 50 m | The dark map disappears | 7,952 | 21 |
| `next` | Night, left in 180 m | Żurawia replaces the previous street | 6,912 | 22 |
| `empty` | Day, no banner | Both image surfaces clear | 0 | None |

The byte counts measure the compressed image alone, excluding the ten-byte display envelope. The empty step is a withdrawal. The preview reads the ordered results of the simulated route, independently verifies all ten PNGs against raw pixels, and embeds them along with their measured sizes. It never needs a live phone.

## 2. Convert one decoded frame

Build just the local converter with `make card`. It reads a single tightly packed frame from standard input. Its first argument selects the input format and its second selects the output. It refuses to read or emit binary data through a terminal.

```sh
# One 286 × 150 black-background PNG
build/card bgra png < fixtures/near.bgra > build/near.png

# Raw 286 × 150 BGRA output with transparency
build/card bgra pixels < fixtures/turn.bgra > build/turn.bgra

# The unmasked 288 × 150 source as a PNG
build/card bgra source < fixtures/next.bgra > build/before.png
```

| Input argument | Exactly one frame | Layout |
| --- | ---: | --- |
| `bgra` | 172,800 bytes | 288 × 150, 8-bit B, G, R, A bytes, rows from the top |
| `i420` | 64,800 bytes | 288 × 150 full-range BT.601 Y, then 144 × 75 U and 144 × 75 V, 8 bits per sample |

Use `build/card i420 png` or `build/card i420 pixels` with the same redirection for an existing, decoded planar frame. The converter handles one decoded frame. [The replay tool](REPLAY.md) accepts a series of decoded pictures. [The CarPlay adapter](CARPLAY.md) accepts Annex B input when a decoder is supplied. Raw output is exactly 171,600 bytes. PNG output uses RGB on black. The `source` option accepts only BGRA and deliberately includes the entire input map. Keep any personal imagery private.

| Exit | Meaning |
| ---: | --- |
| 0 | One image was written. A missing or ambiguous banner yields a blank image. Card mode reports `card N bytes` or `empty 0 bytes` on standard error. |
| 1 | PNG generation or output failed. |
| 2 | Invalid arguments, terminal I/O or incorrect input length. |
| 4 | The compressed card failed the size check. No card is returned. |

The converter carries no picture state between invocations. Unexpected failures can leave a [local recovery report](RECOVERY.md). It only measures the encoded length. It exports pixels or a PNG, never a transport message. Shell redirection can create an empty file when a command fails, so check the exit code.

## 3. Select the simulated display

[`negotiate`](../src/f15_adapter.hpp) inspects the public clusterhud capability and bitmap structures from the test backend. It requires the caller to choose the F15 profile explicitly. The harness supplies the structure size and simulated ownership fields normally supplied by a service.

- The family must be exactly `bmw-f15-6wa`. The display must be the installed, permitted and available windshield HUD, with a profile-sourced 286 × 150 box. The ordinary `bmw-6wa`, `rr-nbt`, a guessed family or a successful size response alone cannot opt in.
- The map area must support bitmaps, share space with guidance and advertise two transparent, replacing slots at (0, 0). The simulator expects ABGR8888, no forced colour reduction, transmission type 2 and a 24,576-byte picture and segment cap.
- Selection yields if the factory display or another app owns either area, or if the HUD reports an active overlay. The simulator makes no attempt to displace an existing owner.
- `WazeNormal` and `WazeFull` both plan a 288 × 150 phone image and 286 × 150 output at (0, 0). `Disabled` withdraws an active card when the area is free. Unsupported requests decline presentation. The mode is supplied by the caller. It cannot identify which app is on a phone.

The adapter produces local `chs_bitmap` structures. A test shim passes them synchronously to the host backend. The pixel pointer is borrowed until the next call on that adapter. The [session layer](CARPLAY.md) negotiates the secondary display with a provider and handles ownership through a caller-supplied clusterhud client. The macOS test uses VideoToolbox to produce and decode synthetic video.

## 4. Extract a card

[`Session::frame`](../src/f15_player.hpp) operates on a validated frame and a simulated monotonic clock. For the in-memory BGRA interface it also accepts unaligned data and rows with padding, up to 65,536 bytes per row. It checks the last readable row before copying. The I420 interface requires the precise packed layout above.

1. **Crop before masking.** Keep zero-based source columns 1 through 286 and all 150 rows. The packed route copies pixels without interpolation. The planar route uses [the software player’s colour conversion and cover mapping](../vendor/carplay/secondary.hpp), preserving the original chroma coordinates.
2. **Find a distinct top banner.** The [upstream bar mask](../vendor/carplay/bar_crop.hpp) treats a pixel as black when all three colour channels are below 28. A row in the top quarter must be at least 60% black. The bar continues while rows are at least 40% black. It must span at least 19 rows. The local guard rejects a bar that reaches the 90-row search limit or resumes with a 60% black row before that limit. A bright tear across the middle could otherwise look like the bottom of the banner.
3. **Remove surrounding map pixels.** The mask removes rows outside the bar, coloured outer margins beyond each row’s dark boundaries, and the dark background itself. Alpha below 128 becomes transparent. Other retained pixels are made opaque.
4. **Check for both parts of the guidance.** In the upper two thirds of the band, eight consecutive rows must each contain at least four bright pixels in columns 0–70 and four in columns 95–285. These are the expected symbol and distance regions on the cropped test layout. A gap separates them so one small patch cannot qualify as both. At least one colour channel must reach 64 for a pixel to count. Four or more bright pixels in columns 0–56 on the final row suggest the icon was cut off. The session withdraws a suspect card and can accept the next intact one.
5. **Preserve the original text.** The brightness check only decides whether to accept the card. Letters, accents, numbers, arrows and faint edges keep their original colours. The processor never reconstructs a missing instruction.

The [damage tests](../tests/lab.cpp) cover a single bright line through an arrow, a wider split, an abrupt cut, a street without guidance, isolated dots and broken strokes. They exercise both BGRA and I420. These checks measure the placement of contrasting pixels. They cannot read a distance, identify an app or verify the direction of a turn. A different layout, low contrast or a dark map may hide a valid instruction. An unrelated overlay in both regions can still pass. Use [independent reference masks](ROUTE_CHECK.md) to check the actual output geometry.

## 5. Manage the card over time

[`Adapter::step`](../src/f15_adapter.hpp) accepts a selection, an optional frame and a time in milliseconds. Use a null frame to advance time. The caller must supply timer ticks, ownership changes and cancellation events. Processing one frame cannot prove a route is active.

| Decision | Expected caller behaviour |
| --- | --- |
| `Present` | Consume the provided ARGB8888 image synchronously on the simulated HUD map area. The profile handles surface choice. |
| `Hold` | Leave the display alone. This includes duplicate or older frames while a valid card is still fresh, and no card to clear. |
| `Clear` | Withdraw the previous card once. Triggered by cancellation, expiry, an invalid or missing frame, an ambiguous banner or explicit rejection by the caller. |
| `Yield` | Forget local pixels and make no display call, including no clear. Used when configuration or ownership no longer permits presentation. |

A frame dated in the future or at least 1,200 ms old is stale. Freshness uses capture time. Repeated and out-of-order frames cannot refresh the timer. A timer tick at the deadline withdraws the card. A cancellation or loss of ownership advances the timestamp boundary so older queued frames cannot bring the card back. The separate simulated backend also requires a reply within 1,200 ms of staging. These are local engineering choices. The vehicle timing is unmeasured.

### Decoded video and player callbacks

[`PlayerStream`](../src/f15_stream.hpp) accepts a borrowed upstream `H264Pic` at the software decoder boundary, before the upstream bar mask would run. Use one heap-allocated instance per session and call it serially. The caller must identify the secondary feed, provide a unique nonzero session identifier, the capture time and the bytes available from each plane pointer. The receiver neither discovers a phone nor opens a stream. The following rules apply.

- Only the selected secondary feed can supply a picture. A centre-screen or old-session callback advances host time without reading its pixels, trusting its capture time or retrying a queued card. At 1,200 ms it retires stale guidance, including an unaccepted card. Factory takeover takes precedence over expiry. Send regular clock ticks even if no pictures arrive. A stopped session cannot resume.
- A duplicate picture cannot flush a pending card. A timer can retry it while fresh. After a renderer rejection or timeout, only pictures captured after that event can appear. After a valid blank, the next turn can already be in the decoder queue. The player's `expired()` flag distinguishes expiry from a normal withdrawal on the most recent call.
- Status 1 means a 288 × 150 I420 frame, 0 means the decoder needs more data, and an error rejects the frame. The adapter checks Y, U and V dimensions, strides and accessible lengths before copying active rows. The caller can reuse the decoder storage immediately.
- The host bridge calls `HvIo.idle` during processing and submits a 286 × 150 BGRA card at (0, 0) using `picture`. A return value of 1 accepts the card, 0 keeps only the newest pending card, and anything else rejects it. A busy renderer cannot extend the previous card’s 1,200 ms lifetime.
- A missing banner, expiry, error or cancellation withdraws a previously submitted card through `end`. A backwards clock terminates the session. Loss of display ownership ends processing without issuing an overlay or clear. The simulated arbiter then owns the handoff.

Run [`make video`](VERIFICATION.md) on macOS to feed the same path with H.264 frames. This test exercises the real codec with invented inputs. Identifying the active navigation app, obtaining the phone’s live secondary feed and confirming windshield output remain open.

## 6. Fit the F15 image to the backend

The [opt-in profile](../vendor/clusterhud/src/profile/bmw_f15_6wa.c) disables cluster output. It describes the F15-specific guidance geometry separately from the bitmap area. The guidance metadata records frame 1, arrow buffers 4 and 5, a 136 × 110 box starting at (35, 20), street, distance and unit slots 12, 16 and 13, and bar 19. This path does not generate native vector Waze instructions. The bitmap route uses frame 3 and surfaces 21 and 22. Side widgets and lane overlays are left out.

The [independent encoder](../vendor/clusterhud/src/render/f15_6wa.c) takes an aligned, tightly packed 286 × 150 array of ARGB words and emits fixed-width ABGR run-length data with no width or height prefix. Runs can cross rows. A packet contains up to 127 repeated or literal pixels. One through eight zero bytes terminate the image on an eight-byte boundary. The profile accepts one complete compressed image of up to 24,576 bytes. It rejects partial rows, offsets, client-selected slots, colour reduction, zoom and oversized images. It does not fragment, quantise or silently crop an oversized result.

The [host patch](../patches/clusterhud-v0.5.21-host.patch) stages a whole card on the hidden surface. The first accepted card selects surface 21 and switches the frame. Later cards alternate 22 and 21. A matching simulated bitmap reply must arrive before the swap. At that moment the backend checks the selected family, display, geometry, expected hidden surface, factory priority and pending clears again. If the factory takes over or the selected layout is lost, the backend drops its F15 state without clearing the new owner’s image. Refused, expired, malformed or unanswered image submissions cannot promote the pending card. There is no automatic replay of a stale F15 image on a type change. Withdrawal removes both images and switches back to the guidance frame if a card was visible. The test only checks bitmap replies and simulated ordering. It cannot establish physical visibility or the actual vehicle’s response format.

### When a simulated display changes hands

The F15 test tags picture calls separately from withdrawal calls. A withdrawal cancels any queued promotion first. Immediately before each send, the fake display checks the selected profile, both endpoints, surface ownership and BMW activity again. Each setup and switch needs a reply that echoes the complete request. Even if both addresses return, a lost connection cancels the previous release. Closing the backend cancels an outstanding promotion before flushing the queue. A local send status, a batch or a reply for a different picture cannot authorize it.

The simulated F15 path stages only the two picture slots and their frame switch. It leaves the factory bar and other guidance controls alone. The [handoff tests](../tests/lab.cpp) check both the normal and a remapped bar, including during removal. If a bar, label or drawing buffer shares a frame or slot, the simulator refuses to use that layout. On a late conflict it gives up ownership and sends no further changes, even for cleanup. A separate display owner must restore factory content in this case. A delayed response must pass `f15_background_recheck` with the original submission ticket and a new observation of BMW speed and signs before the caller can let the picture appear.

The first of the visible and pending picture deadlines wins. Staging a replacement cannot extend a visible picture past 1,200 ms from its submission. A clear has a separate 1,200 ms ceiling and no second pass. Once the fake link can no longer distinguish a delayed answer from a new answer, the caller must open a new endpoint. These are simulation deadlines. They do not measure vehicle latency or replace independent monitoring of speed, road signs and warnings.

## 7. Make changes reproducible

The [cockpit](COCKPIT.md) runs the native turn mask, packet size check, [control choices](CONTROLS.md) and [engine report workflow](FAULTS.md) compiled into a standalone WebAssembly module. The [host adapter](IDRIVE.md) routes iDrive events to the same controllers via the [dispatcher](../src/f15_suite.hpp). See the [C interface](NATIVE_HOST.md) for integration with an authorised host.

The source [audit](../tools/audit.py), [fixture generator](../tools/fixtures.c), [test runner](../tests/run.py), [PNG checks](../tests/card_checks.py) and [preview generator](../tools/preview.py) are documented in [Verification](VERIFICATION.md). When adding a feature, update this guide, the test matrix and the change log. Label any new evidence as synthetic, bench or vehicle data and keep identifying material out of public commits.
