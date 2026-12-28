# F15 background guidance source kit

Build and exercise an offline reader and turn renderer with generated examples. A host must supply an independent, authorized Waze source and a separate display monitor. The kit cannot discover that source, pair a phone, access a vehicle or prove that Waze keeps sending instructions behind another app.

## Create and verify the ZIP

In the full repository, run `make background-kit`. It audits the pinned files and writes `build/f15-background-<digest>.zip`, where the filename uses the first 16 hexadecimal digits of the printed SHA-256. It compiles nothing. `make check-background-kit` tests reproducibility, changed and unexpected files, both libraries and all four clients.

Before extracting a received ZIP, use the matching trusted checkout to compare its entire contents, including member names and permissions. Replace the filename below with the actual path.

```sh
python3 -I -B tools/background_kit.py --check build/f15-background-DIGEST.zip
```

Alternatively, compare the full ZIP hash with an independently obtained trusted digest. An internal checksum list alone cannot authenticate a package. Extract into a fresh directory.

## Build from the extracted folder

From `f15-background/`, use GNU Make, C99 and C++98 compilers with GCC or Clang style flags, an archiver and the standard math library. The source ZIP includes the Makefile. No other SDK, vendor headers or Python runtime are needed to compile.

```sh
shasum -a 256 -c SHA256SUMS
make check-turn-clients check-background
```

On Linux, `sha256sum -c SHA256SUMS` works too. Two clients exercise explicit turns from C99 and C++98 using the C linker. Two C99 clients exercise the subscription and the instruction reader. The commands return zero when every assertion passes. Use `make background-lib` to build just the libraries. Use a fresh directory when changing toolchains.

## Integrate a host test

Start with `tests/background.c`, `src/f15_pilot.h` and `src/f15_background.h`. Link your C client with `build/libf15_background.a build/libf15_turns.a -lm` in that order. The shared type headers also declare full SDK operations that these libraries omit.

1. Follow the [supervised trial contract](PILOT.md) and call `f15_pilot_open` only on a fresh manual request. The test uses an in-memory supervisor. A real host must supply authentication, durable single-use authorization and independent supervision. Keep one subscription at a fixed address and serialize calls on one monotonic clock. Bind fresh session, route, destination, source and verified layout identities. A matching layout must be independently established before authorization. Prefer explicit whole-metre reports. The separate 1280 × 200 dark instruction view consumes an 8-bit luma plane. For this path, supply the current direction and whole metres independently in the same report. A pixel-only host can call `f15_instruction_read` for offline measurements. A missing digit or unit can leave a perfect match for another label.
2. Rebuild all clients against the new public structures. Refresh `watch.target` and `watch.bmw` on every push, tick, take and recheck. Only a verified F15 6WA windshield with the authorized nonzero layout epoch and 286 × 150 nominal box at (0, 0) qualifies. The input picture dimensions are separate. Use a new epoch on wake, restart or renegotiation. Unknown or changed displays withdraw the cue. A hard-coded profile in a generated test cannot confirm hardware.

   For `watch.bmw`, an independent monitor must report the same destination and layout, with `observed_ms` equal to this call's `now_ms`. BMW must own and display speed. Signs must be visible or explicitly reserved when BMW has none to show. Use nonempty, pairwise disjoint, half-open rectangles for guidance, speed and signs in one surveyed windshield coordinate system. Include the effects of drawing, scaling, margins and clearing. Pin all three areas throughout the layout. A missing or copied observation cannot establish this. Withdraw only this application's guidance. Never erase the whole display or recreate the speed or sign from a phone.

3. Push distinct, original observations. Ordinary turns and U-turns need an explicit side and 1 to 1,500 metres. Preserve revision and timing. Two agreeing originals are required. Visual agreement must span at least 300 ms of original sample time. A timer or repeated callback cannot confirm a cue. Send `F15_BG_NO_CUE` when the route and step are known but the instruction is unavailable.
4. Keep the pending ticket from that callback and discard it after a new push, step change, stop or its own expiry. An older image can expire while a newer one stays queued. Taking an obsolete ticket ends the trial. Recheck the route and current display priority after queuing. Only `f15_background_take` returning `F15_READ_BITMAP` supplies a borrowed 286 × 150 BGRA surface. Apply any clear first. Consume the pixels before the next operation and before expiry.
5. After taking a picture, keep its original ticket and `display.expires_ms` with that submission. Before a delayed presentation or on a display change, call `f15_background_recheck` with that ticket, the current time and a new watch. Continue only if it returns the same nonzero expiry. Otherwise cancel the submission and withdraw only its own picture. A stale completion must never clear its successor. A recheck cannot deliver another bitmap or extend a deadline.
6. Tick on monitor changes and by `wake_ms`, even if the source falls silent. Enforce the original exclusive deadline, at most 1,200 ms from the applicable route observation. Queuing and handoff cannot extend it. Stop immediately on cancellation, rerouting, loss of authority or disconnection. An independent host must enforce expiry and give BMW and warnings priority even if the caller hangs.

Keep the accompanying `SOURCES.md`, license files, notices and drawing attribution with the material.

## Sources and terms

The host code and synthetic examples come from [the F15 Waze HUD project](https://github.com/Flippylolz/bmw-f15-waze-hud). This subset contains no vendor implementation, captured views, fonts, compiled libraries or installer. The following references identify the drawing and compatibility inputs. There is no single license grant covering all original work.

- `src/f15_turn_rows.hpp` contains generated drawing runs from [F15-X5-CarPlay-Plus v1.1.0-beta.7](https://github.com/sukhk527/F15-X5-CarPlay-Plus/tree/62ffe77f1c44b0669f6fb11582586ff6560a8575). The original project regenerates these runs with `tests/turn_atlas.cpp`. Retain the Mapbox ISC copyright and permission text in that header, `vendor/f15/NOTICE` and `vendor/f15/LICENSE`.
- `src/f15_turn.hpp` uses private indices checked against the [direction and unit definitions in v0.9.2-rc7](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/kombi_defs.hpp). Retain `vendor/ftojke/NOTICE` and `vendor/ftojke/LICENSE`.

The included PolyForm Noncommercial 1.0.0 terms and notices describe larger upstream projects. Keep all required notices with the corresponding material.

Required Notice: Copyright 2026 nbtevo-carplay-advanced contributors

Required Notice: Copyright (c) 2026 ftojke - BMW-iDrive6-CarPlay-HUD (https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD)

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
