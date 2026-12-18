# C interface for a CarPlay bench session

[Pipe receiver](RECEIVER.md) · [Mac decoder](MAC_DECODER.md) · [Bench installation](BENCH_INSTALL.md)

**Offline tests pass. Live integration remains in beta.** A C99 or C++98 application can deliver a secondary navigation stream to the same C++14 player as the desktop receiver. The application supplies a trusted source, route identity, display client and timer. The library has no phone connection, vehicle transport or BMW menu registration. The packaged receiver uses a simulated display. Its output cannot establish the capabilities of a particular car.

## Build and link

From the repository root, build the static library and two independent callers from `tests/carplay_host.c`.

```sh
make carplay-lib build/carplay_host build/carplay_host98
build/carplay_host
build/carplay_host98
```

Include `f15_carplay_host.h`. In a source checkout, use `-Isrc -Ivendor/clusterhud/include` and link `build/libf15_carplay.a` with the C++ driver. For a verified Mac bench package, set `BENCH` to the directory containing the headers and archive. From a separate working directory, a caller named `caller.c` can link the Mac decoder as follows.

```sh
cc -std=c99 -pedantic-errors -I"$BENCH" -c caller.c -o caller.o
c++ caller.o "$BENCH/libf15_carplay.a" -framework VideoToolbox -framework CoreVideo \
  -framework CoreMedia -framework CoreFoundation -o caller
```

Use the matching headers, architecture and runtime. Keep default struct alignment. In a source checkout, `make check-arm` checks caller layouts for the 32-bit ARM EABI. The separate [ARM compatibility tests](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/VERIFICATION.md#arm-compatibility) link the portable host for ARMv7 Linux. They cannot establish compatibility with an NBT Evo. The library and its dependencies are for host testing only. See the included source notices and noncommercial terms.

## Open a session

1. Give each route a new nonzero 64-bit session ID. Keep one `f15_cp_host` at a fixed address in static or heap storage. Initialize it with `F15_CP_INIT` before first use. Its private storage is 416 KiB. Never pack, move, serialize or copy an open host.
2. Start with `f15_cp_config_init()`. Set `session`, `mode` (either `F15_CP_WAZE_NORMAL` or `F15_CP_WAZE_FULL`) and `selected=1` for an explicitly selected F15 bench profile. Supply all eight `hud` callbacks and the provider’s `begin`, `end` and `readback` functions. A keyframe callback and a rescue sink are optional.
3. Choose exactly one decoder mode before opening. Leave `decoder` empty to supply I420 pictures. For compressed input, provide all three decoder functions. On macOS, include `f15_mac_decoder.h` and set `config.decoder=f15_mac_decoder()` to use the included decoder.
4. Call `f15_cp_open(&host, &config)`. A result of 1 means the configuration passed validation. No callback has run yet. The host copies the table. Keep its functions and context objects valid until `f15_cp_close` returns.

Use one serial event loop per host. Callbacks run synchronously. Bound their execution time and never hold on to the host’s argument pointers. The reentry guard refuses calls from callbacks on the same host, including close. Concurrent access from multiple threads requires external synchronization.

## Confirm the actual stream

Pass `F15_CP_WAZE_ACTIVE` only with current evidence of an active Waze route belonging to this session. Start with a null picture. Keep ticking while waiting for frames, even if the source stops sending data. The following C function accepts fresh route evidence from the owner on every tick.

```c
#include "f15_carplay_host.h"

uint32_t on_timer(f15_cp_host *host, uint64_t now_ms, int active_waze_route) {
    return f15_cp_step(host, now_ms,
        active_waze_route == 1 ? F15_CP_WAZE_ACTIVE : F15_CP_INACTIVE, 0);
}
```

- The dedicated display client uses the public signatures from `clusterhud.h`. Return actual capabilities, ownership and events for this client. The player checks the F15 family, free HUD and guidance areas, bitmap support, geometry and generation before allowing a card. It yields to factory navigation or a competing owner.
- `begin` receives the requested stream and layout. Return exactly 1 for an accepted request. While waiting for the first observation, `readback` may return `F15_CP_PENDING`. Return `F15_CP_MISSING` when confirmation is unavailable. Initial setup times out at 3,000 ms.
- Return `F15_CP_CONFIRMED` only with an independent observation. The session, mode and stream must match. Require `F15_CP_STREAM` (111), `F15_CP_SECONDARY`, `F15_CP_TOP_ALIGNED`, `dark=1`, `CHS_DISPLAY_HUD`, a 288 × 150 input and a 286 × 150 output at (0, 0). Never copy the requested plan into a receipt or infer the active app from pixels.
- Use one monotonic millisecond clock for the host, observations and frame captures. Preserve the observed and captured times through queues. Repeating an old observation with a new timestamp conceals a stalled source. A report that becomes pending, changes identity or reaches 1,200 ms of age after confirmation ends the session.
- Wait for `F15_CP_READY`. Only pictures captured strictly after that tick are eligible. Let a regular timer advance the player independently of decoder callbacks. A 20 ms interval matches the display retry delay. A turn expires 1,200 ms from capture. The application must also retire its own preview on timeout or loss of the host.

## Deliver frames

Use the active session, stream 111 and secondary feed on every input. Both entry points accept a null sample for a timer tick. Foreign or duplicate samples can advance expiry without retrying pending content.

| Source | Call | Borrowed data |
| --- | --- | --- |
| Decoded picture | `f15_cp_step` with `f15_cp_frame` | 8-bit full-range BT.601 I420. Y is 288 × 150. U and V are each 144 × 75. Supply positive Y and chroma strides and the readable byte counts from each pointer. Row padding is allowed. Keep the planes readable through the call. |
| Compressed access unit | `f15_cp_unit` with `f15_cp_packet` | One complete H.264 Annex B unit, including its start code and excluding any external length prefix. Maximum size is 1 MiB. Keep the bytes readable through the call. |

A decoder’s `open` receives the provider context. Its non-null result is the handle for `decode` and `close`. For both input modes, status 1 means picture, 0 means more data needed, and −1 reports a decode error. A decoder returning 1 must expose actual plane capacities and keep the picture readable until the next decode or close. The player copies eligible rows and retains no decoder pointers between calls. A display callback must consume or copy borrowed pixels synchronously.

## Handle the result

| Result | Owner action |
| --- | --- |
| `F15_CP_NEGOTIATING`, `F15_CP_WAITING`, `F15_CP_BUSY` | Continue ticking. A busy client has a pending card. Avoid resubmitting its old input. |
| `F15_CP_READY` | Begin delivering new samples. |
| `F15_CP_SENT`, `F15_CP_CLEARED` | The display callback accepted a submission or the player withdrew its previous card. Physical visibility remains unverified. |
| `F15_CP_REJECTED` | Check `f15_cp_active`. A damaged picture can be recoverable. If inactive, retire the session. Inspect the incident before closing. |
| `F15_CP_YIELDED`, `F15_CP_ENDED` | Stop delivering data and close. A later route needs a new session. Never clear a competing owner’s display. |
| `F15_CP_IGNORED` | The handle is unavailable, already ended or in a callback. |

On cancellation, route uncertainty or source loss, send a null tick with `F15_CP_INACTIVE`. Read `f15_cp_incident(&host, &event, &saved)` before closing. It returns 1 for an available numeric record. Both outputs are required. The optional rescue sink must copy synchronously and return 1 only after saving. No frame, destination text, session ID or exception message enters the incident.

Always call `f15_cp_close` once after a successful open. Closing an active session attempts each outstanding cleanup once and wipes the host storage. A return of 1 confirms local destruction. Use the inactive tick first to observe any shutdown error. A provider whose `begin` throws must tolerate cancellation by session ID. Provider exceptions in an exception-enabled build terminate the session. Native memory faults, blocked callbacks and process termination require independent supervision.
