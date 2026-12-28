# Portable turn library

`libf15_turns.a` accepts explicit maneuver reports from a caller and returns a borrowed 286 × 150 BGRA surface for local tests. It can operate without a picture of the center screen. Whether Waze supplies usable reports behind another app remains unverified. This library has no phone connection, vehicle service, installer, display driver or independent timer. [Vehicle installation remains blocked](TARGET_READINESS.md).

For a host receiving explicit reports, optionally checked against independent instruction pictures, use the [background subscription](BACKGROUND.md#portable-subscription) and [source kit](BACKGROUND_KIT.md). The turn-only archive below remains available to hosts that do not need a picture reader.

## Build and link

Run these commands from the repository root with GNU Make, a C99 compiler, a C++98 compiler and an archiver. The Makefile uses a POSIX shell and common Unix file utilities. The compilers must support the C99 fixed-width integer headers in both languages and the warning, dependency and floating-point flags in the [Makefile](../Makefile).

```sh
make turn-lib
make check-turn-clients
```

The archive is `build/libf15_turns.a`. Both [example clients](../tests/card_caller.c) use only the public headers and synthetic observations. For example, link the C99 client directly with the C driver.

```sh
cc -std=c99 -pedantic-errors -Isrc -DF15_EXPLICIT_ONLY \
  tests/card_caller.c build/libf15_turns.a -lm -o build/turn-example
build/turn-example
```

Use a fresh build directory per toolchain, such as `make D=build-alt CC=clang CXX=clang++ AR=ar turn-lib`. The clients use the same C ABI. Include [f15_card.h](../src/f15_card.h) with `f15_provider.h`, `f15_receiver_reader.h` and `f15_receiver_writer.h` alongside it. Use the paired `f15_owner_*` operations and `f15_display_retire_at`. Other declarations in these shared headers include APIs for the full Mac SDK. The portable archive omits the banner reader, secondary picture provider and decoder. Choose one archive per program. The full SDK and portable library define the same owner symbols with different renderers.

The three object files come from the [common owner](../src/f15_turn.cpp), [delivery gate](../src/f15_delivery.c) and [portable renderer](../src/f15_turn_render.cpp). The build uses C99 and C++98 with pedantic errors, no C++ exceptions or RTTI, and floating-point contraction disabled for the distance strokes. The standalone build needs no vendor include path, Apple frameworks, generated build header or executable built for a separate host. The checked-in [row data](../src/f15_turn_rows.hpp) covers the right turn and right U-turn. Reflecting the runs inside the existing 100 × 100 drawing area gives the two left variants.

## Caller responsibilities

1. Keep one `f15_owner` at a fixed address in static or heap storage. Its two surfaces alone occupy 343,200 bytes. Serialize calls and use a single monotonic millisecond clock. Open with fresh session, route generation and destination identities before collecting evidence.
2. Submit original samples with a positive step, explicit direction and whole metres from 1 through 1,500. Only ordinary turns and U-turns with an explicit side qualify. Each of the two agreeing samples needs fresh route, observation and priority times. Never turn a repeated callback, old label, map shape or timer tick into a new sample.
3. Supply independent display status on every push. A nonzero ticket identifies one queued bitmap. Take it only with a new route check after queuing and a current priority decision. Apply any clear first to your own previous drawing. Only a successful `f15_owner_take` with `F15_READ_BITMAP` supplies pixels. Consume them before the next operation and before the exclusive expiry.
4. Call `f15_owner_tick` on monitor changes and by `wake_ms`, even during a producer stall. Stop immediately on cancellation, rerouting, loss of authority or disconnection. Fresh evidence must still yield to BMW, warnings and competing display owners. The 1,200 ms limit starts at the accepted route observation. Queuing and delivery cannot renew it. An independent display service must enforce priority and erase expired drawings even if the caller hangs. The SDK cannot establish these guarantees.

See [the paired owner contract](WAZE_F15.md#check-final-ownership-before-display) and [owner trace test](OWNER_TRACE.md) for the observation requirements.

## Verify the boundary

- `make check-turn-core` runs both clients, compares all 6,000 complete images with the full host renderer and challenges the queue with the independent ownership model. It also regenerates the artwork with a C++14 host tool and compares it byte for byte. The [isolation test](../tests/turn_isolation.py) rebuilds the clients in a temporary tree containing only the three implementations, required headers, Makefile and example. It checks the archive members and external symbols.
- `make check-arm-turn-link` uses Zig 0.15.2 and the same archive recipe to link both clients statically for ARMv7 hard-float Linux with musl. This check does not execute them. [Optional ARM execution](VERIFICATION.md#arm-compatibility) requires a suitable local runner.
- The full host library checks the private drawing indices against the pinned [direction and unit definitions](../vendor/ftojke/src/kombi_defs.hpp) at compile time. The [artwork generator](../tests/turn_atlas.cpp) rejects changes to symmetry, colour or bounds. Keep the [source notices](../SOURCES.md), including the Mapbox permission notice, [F15 terms](../vendor/f15/NOTICE) and [reader attribution](../vendor/ftojke/NOTICE), with the corresponding material.

A compatible Linux link provides no evidence of a QNX ABI match, a supported NBT Evo host or physical output. All tests use generated input. Neither Mac package includes this archive.
