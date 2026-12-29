# F15 background guidance source kit

Build and exercise an offline reader and turn renderer with generated examples. A host must supply an independent, authorized Waze source and a separate display monitor. The kit cannot discover that source, pair a phone, access a vehicle or prove that Waze keeps sending instructions behind another app.

For a separate pair of passive shared libraries see [the Arm bench kit](ARM.md). The optional `make arm-kit` target builds a clean copy of these sources. A checked kit can also link three test programs against the exact shared libraries with a provider's QNX toolchain. Use the verified full archive digest for `check-arm-kit` and `qnx-shared-check` as described in the Arm guide. Vehicle loading remains unverified.

## Create and verify the ZIP

In the full repository, run `make background-kit`. It audits the pinned files and writes `build/f15-background-<digest>.zip`, where the filename uses the first 16 hexadecimal digits of the printed SHA-256. It compiles nothing. `make check-background-kit` tests reproducibility, changed and unexpected files, the three static libraries and all seven clients. It also checks the optional shared-library kit and therefore requires its Clang and Zig prerequisites.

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

On Linux, `sha256sum -c SHA256SUMS` works too. Two clients exercise explicit turns from C99 and C++98 using the C linker. Four further C99 clients exercise the subscription, instruction reader, display handoff and independent update selector. The seventh client checks the C++98 callback interface through all three libraries. The commands return zero when every assertion passes. Use `make background-lib update-lib` to build the libraries alone. Use a fresh directory when changing toolchains.

### Compare every turn pixel

After building **on a compatible host**, run `make check-pixels` with Python 3.9 or later. Each client streams 6,000 synthetic 286 × 150 BGRA images to a local verifier. The sequence covers left, right, U-turn left and U-turn right, each from 1 to 1,500 metres. The expected length is 1,029,600,000 bytes per client. The reference digest in `tests/turn_pixels.py` comes from the full renderer. An incomplete stream, an extra byte, a changed pixel or an unsuccessful exit fails the check. No image files are created. Never run this target on cross-built clients on the build host.

## Keep the extension off through an update

The independent `libf15_update.a` library implements selection and withdrawal for **an already staged, verified optional package**. It has no application, filesystem or BMW dependencies. A supported host must provide durable storage and recovery, verify the operator’s request and the two packages, and isolate the optional feature from normal startup. If the provider cannot do this, leave the feature off.

Use `src/f15_update.h` and the small client in `tests/update.c`. The provider pins the prior selector revision, prior package, candidate package and SHA-256 of the reviewed change list. A zero prior package represents an empty slot. A new selection needs a fresh review identity. A rollback uses a separate authorization for the **original plan and review digest**. The selector never loads an application.

1. `f15_update_select_confirmed` checks the suspended baseline. The provider must independently authenticate the entire plan, including all of the before-state, before every change. It must compare the complete expected marker and commit the new marker atomically. Retain the prior package. The new marker is initially `CHECKING`.
2. `f15_update_reviewable` checks the marker phase, suspension and remaining revision capacity. It grants no permissions. The selector rechecks readiness after the first and final switches. A failed dependency check requests a guarded return to the exact previous selection. A confirmed, ready package returns `F15_UPDATE_HELD` and a separate `f15_update_confirmation`. Guidance stays **off**. A separate supervised trial is still required.
3. Stop on `F15_UPDATE_UNKNOWN`. Do not retry or continue on restart. Have the independent host read back the durable marker. A lost acknowledgement can mean a successful change. A `STABLE` marker can exist before final readback. Keep the fallback and leave trials blocked until the provider resolves the change. Never overwrite another revision, including a newer change with the same package.
4. `f15_update_restore` requires a separate authorized request and an exact pending or completed marker. It can select the previous package even if the candidate is unavailable. `F15_UPDATE_BACK` means the previous selection and its readiness were verified at that moment. `F15_UPDATE_BLOCKED` means this call requested no change. Inspect any unresolved state separately.

### Bind a supervised trial to a verified selection

- The supervisor invalidates any previous confirmation **before** an attempt. Supply a separate output buffer. Only a fully acknowledged, qualified and observed selection fills that buffer. Blocked, failed and restored transactions leave it empty. The older `f15_update_select` call also leaves the extension off and provides no trial evidence.
- Keep the confirmation in a trusted, independent supervisor. Never construct one from the slot marker or treat serialized C data as authority. Discard it on interruption, rollback or any change in scope. This example does not resume a trial across restarts.
- Before a separate manual trial, use `f15_update_matches` to compare the confirmation with the independently approved plan, a fresh complete marker and the requested package. Recheck under the same exclusive control as trial consumption and on independent readback. Recheck service health and factory priority. Equality alone grants no permission.
- `tests/provider_abi.cpp` demonstrates two identical saved markers. The case with a lost final acknowledgement cannot spend the trial. A fully confirmed selection still needs a separate manual approval. The test also rejects a one-byte difference and a confirmation presented after restoration.

This interface assumes a provider capable of isolating an optional package. It does not repair firmware, activation, shared services or factory startup. The generated marker tests never change a real selection.

## Dispatch turns to a supervised display owner

Start with `tests/dispatch.c` and `src/f15_dispatch.h`. Link with `build/libf15_background.a build/libf15_turns.a -lm`. Keep one zeroed `f15_dispatch` at a fixed address on the heap or in static storage. Serialize all callbacks. Follow the [supervised trial contract](PILOT.md).

| Host event | Required handling |
| --- | --- |
| New manual trial | Call `f15_dispatch_open` with the one-use approval and display callbacks. On zero, keep the extension off and verify withdrawal independently. Even a failed or duplicate start can leave an outstanding cancellation. |
| New original instruction | Call `f15_dispatch_push`. The callback `observe` must return a fresh, independent owner reading, including protection for speed and signs. Confirm the camera and steering-wheel media selector are idle. Spotify playing on the centre screen is independent of the BMW media selector. |
| Monitor change, queue or timer | Call `f15_dispatch_tick` immediately on changes and by the absolute `wake_ms`. After queueing, the route observation must advance past the queue time. Never adjust timestamps to make a late event pass. A regressing source or monitor can end the trial. |
| Hidden copy | `stage` must copy the borrowed BGRA pixels synchronously. Preserve the exact step, direction, metres, ticket and exclusive expiry. `F15_READ_READY` means a copy is waiting off screen. |
| Copy ready | After `stage` returns, call `f15_dispatch_present` with the issued ticket. The owner must atomically recheck display rights, expiry and priority during the swap. Only `F15_READ_BITMAP` confirms acceptance. Drop stale completions. Never replay a cue on reconnect. |
| Stop, reroute or lost feed | Call `f15_dispatch_stop` at once. The service must retire only matching hidden and visible tickets, including after an uncertain submission. A previously expired ticket may already be gone. An unconfirmed retirement requires independent intervention. |

The service must enforce cancellation and original expiry even if this caller crashes. Local state cannot clear a disconnected display. A host that needs to reset a whole surface or cannot protect all BMW content cannot use this interface. The associated turn fields have exactly the same lifetime and restrictions as the picture.

## Check a provider toolchain

A specialist with a licensed, appropriately configured QNX Neutrino toolchain can compile objects alone or check the full link from the extracted kit. Supply the actual provider compiler and archiver commands, including their target selection. The defaults assume GCC-style flags. For QNX 6.5 `qcc`, see [driver selection](ARM.md#route-options-through-qcc).

```sh
make qnx-object-check D=objects CC="$PROVIDER_CC" CXX="$PROVIDER_CXX" AR="$PROVIDER_AR"
make qnx-link-check D=linked CC="$PROVIDER_CC" CXX="$PROVIDER_CXX" AR="$PROVIDER_AR"
```

Use Python 3.9 or later for the metadata checks. Choose fresh directory names for each run. Both targets compile small probes with the actual drivers before creating their output directory. `qnx-object-check` inspects all 17 relocatable objects without needing the target link libraries. `qnx-link-check` repeats this and links all seven clients. Neither target executes cross-built code.

Include `tests/provider_layout.h` after the actual platform and application headers in the provider’s C99 and C++98 adapter tests with `F15_REQUIRE_QNX` defined. This checks size, alignment and selected offsets in the presence of the provider’s packing rules. Allocate the 343,808-byte dispatch object at an eight-byte boundary. Keep it at the same address for the whole trial.

Both compilers must identify [QNX Neutrino](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_prog/devel.html). The optional `DEPFLAGS=` suppresses generation of dependency files for drivers that lack `-MMD -MP`. Set `FORCE_CXX=-xc++` for a driver requiring a joined language argument. Use `FP_FLAGS` only for a provider-reviewed strict floating point configuration. Keep warnings and layout checks enabled. Set `C99_FLAGS` for a different compiler-only C mode. The `QNX_DRIVER=qcc` profile handles phase-specific forwarding and omits GCC dependency files. The C++98 callback client links all three libraries with the C linker. The build checks each object and linked test for Armv7-A, little-endian 32-bit EABI5, base floating-point parameter passing and 32-bit enums and `wchar_t`. The additional `--d16` filter accepts either no declared floating-point instruction set or VFPv3-D16. It rejects declarations for optional divide, unaligned access or SIMD. Missing or unsupported build attributes, including stripped attributes, leave this profile unconfirmed. `interpreters` counts linked files naming a runtime interpreter. `ldqnx2` counts requests for the [documented QNX loader](https://www.qnx.com/developers/docs/6.6.0.update/com.qnx.doc.neutrino.building/topic/config_Shared_libraries.html). Compare the results with your reference and verify exact CPU features, runtime support, dependencies and authorization separately. No QNX toolchain, signatures or vehicle loader are supplied. The project verified the layout using freestanding Clang and verified refusal of a host compiler. A successful QNX build and hardware acceptance remain outstanding.

## Lower-level subscription tests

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
