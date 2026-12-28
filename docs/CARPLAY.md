# Waze secondary display session

[Live Mac input](RECEIVER.md) · [C99 and C++98 API](CARPLAY_HOST.md) · [VideoToolbox](MAC_DECODER.md) · [Remaining vehicle work](INTEGRATION.md)

**Beta · host integration.** [CarPlay](../src/f15_carplay.hpp) connects an application’s secondary-display provider, optional software decoder and clusterhud client. The host tests pass real compressed H.264 bytes through these interfaces using synthetic navigation images. A working phone session, app identification, QNX integration and physical display transport remain unverified. Read the [backup checklist](BACKUPS.md) before considering vehicle work.

For [paired secondary testing](RECEIVER.md#paired-secondary-pictures), use the dedicated Mac pipe mode. The direct host callbacks and the single-picture diagnostic modes operate per picture. Their output alone cannot prove two independent observations.

## What the caller provides

| Component | Contract |
| --- | --- |
| Route owner | One new, nonzero session identifier per connection or route. Call the session on one thread with a monotonic millisecond clock. Give affirmative evidence of Waze guidance on every call. End the session if this becomes unknown. |
| `SecondaryProvider` | `begin` receives the requested session, view and HUD layout. Return true only if the request was accepted. The required `readback` callback reports what the provider actually negotiated. `end` closes that request. An optional `keyframe` callback asks the source for a fresh decoder reference. Keep the centre screen independent. |
| `HudClient` | A dedicated set of [clusterhud C functions](../vendor/clusterhud/include/clusterhud.h) for open, close, poll, caps, bitmap probe, claim, release and bitmap submission. All arguments have the public header’s types. Only the windshield MAP area is requested, at normal priority with no extended claim. |
| Decoded input | `Decoded` from the [shared frame consumer](../src/f15_carplay_frames.hpp) carries the session, secondary feed, capture time, decoder status, an [H264Pic](../vendor/carplay/src/h264sw.h) and Y/U/V capacities. Capacity is the readable byte count from each pointer. Use full-range I420 with positive, possibly padded strides. |
| Compressed input | Alternatively, supply an `AnnexBDecoder` with the open, close and decode signatures of the upstream software decoder, plus a function reporting readable plane capacities. Each `AccessUnit` supplies one complete Annex B unit, its session and stream number, the capture time and the accessible bytes. The external receiver removes its framing prefix first, as in [the upstream reader](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L564-L591). |

The provider must ensure the callbacks and their context, including any decoder table, remain valid until destruction. A callback runs synchronously and cannot call back into the session. Deliver new pictures only after `Ready`, on a later clock tick. The player copies the active input rows before returning. The client must consume the submitted bitmap within the call. A busy client can try again with the newest stored picture.

## Confirming the active screen

`begin` accepts a request. Before using any input, the session calls `readback(context, now)` for a `SecondaryReceipt`. This callback is the fifth member of `SecondaryProvider`, after `keyframe`. Older bindings that omit it fail before opening a client. The callback must use the current provider state. Copying the requested plan into a receipt would hide a negotiation failure.

| Receipt field | Accepted observation |
| --- | --- |
| `status` | `SecondaryStatus::Confirmed`. Only initial setup can wait on `Pending`. A default-constructed `SecondaryReceipt{}` reports `Missing`. |
| `session`, `stream`, `feed` | Current session ID, stream 111 and `Feed::Secondary`. |
| `mode`, `view`, `dark` | Exactly the requested `WazeNormal` or `WazeFull`, with `SecondaryView::TopAlignedGuidance` in dark appearance. A standalone map or an instruction card uses a different view. |
| `layout`, `destination` | 288 × 150 input, 286 × 150 output at (0, 0), `CHS_DISPLAY_HUD`. Both Waze modes use these dimensions. |
| `observed_ms` | Time of the actual observation on the caller’s monotonic clock. It must fall between the start of this request and now, never move backwards and be less than 1,200 ms old. Keep the original timestamp when returning a cached observation. |

Every active timer tick, input and pending bitmap retry checks the receipt again. No input is decoded or submitted on the call that first confirms the screen. A missing, mismatched or stale receipt ends the session with `Rejected` and an `F15_STAGE_SOURCE` / `F15_REASON_UNVERIFIED` incident. Queued work is discarded. A new route needs its own session ID and fresh observation.

The upstream beta’s [normal default](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/cpm.cpp#L2412-L2416) is 248 × 116. Its [full-screen width calculation](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/cpm.cpp#L2472-L2487) can round 286 down to 284. The [Wraith experiment](https://github.com/st1ng/clusterhud-service/issues/4#issuecomment-7803169005) showed why input and output sizes need separate checks. The host rejects those alternatives and shifted images.

The bundled receipts are synthetic. The macOS test reads the encoded width and height from each local video sample and the output rectangle from the simulated HUD. The test harness supplies the screen and routing metadata. A host receipt cannot establish what an iPhone negotiated, whether Waze is guiding or what the windshield showed. Record those observations separately in a private copy of the [draft worksheet](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/dfe300710eeb1aa6ce66be5ac25f76637e65272f/docs/OBSERVATIONS.md).

## Example for a host application

The caller supplies the two bindings below. The repository links a scripted client in [the session tests](../tests/carplay.cpp) and a simulated display in [the macOS codec test](../tests/video_mac.cpp). No service library, upstream receiver or phone-discovery mechanism is linked.

```cpp
#include "f15_carplay.hpp"
#include <memory>

std::unique_ptr<f15::CarPlay> make_route(
    uint64_t id, const f15::HudClient& hud, const f15::SecondaryProvider& phone,
    const f15::AnnexBDecoder* decoder = nullptr, f15_rescue rescue = {}) {
  return std::unique_ptr<f15::CarPlay>(new f15::CarPlay(
      id, f15::Request::WazeNormal, true, hud, phone, decoder, rescue));
}
```

Use heap or static storage for the large frame buffers. The host event loop can call `route->step(now, waze_active)` for setup and regular timer ticks. A 20 ms tick is a practical test interval. The timer must continue during decoder stalls and whenever the source stops delivering bytes. On a decoded session call `route->step(now, waze_active, &picture)` before reusing the plane storage. On a compressed session call `route->unit(now, waze_active, access_unit)` instead. Use a strictly increasing capture timestamp for each new picture or complete unit. Keep the original timestamp while waiting for the client. A decoder can consume a unit without producing a picture. The session ignores a repeat of that unit. A false route flag ends either path.

| Result | Meaning and next action |
| --- | --- |
| `Negotiating` | Wait for capabilities, the bitmap probe or the initial screen confirmation. Continue ticking. Initial setup and reacquisition each have a three-second deadline. |
| `Ready` | The provider confirmed the active plan. Start supplying fresh pictures on a later tick. |
| `Waiting` | No new image to send. Unrelated or duplicate inputs do not refresh a turn. |
| `Busy` | A claim or submission is pending. The newest image replaces the pending one. A retry waits 20 ms or for the HUD bitmap-free event. |
| `Sent` | The client accepted the bitmap. The service can still refuse it asynchronously. No physical visibility is implied. |
| `Cleared` | The old or queued card was withdrawn. The next valid turn may claim the area again. |
| `Rejected` | The input or provider failed. A decoder error can recover. If the provider has received `end`, or setup failed, replace the session only after fixing the cause. |
| `Yielded` / `Ended` / `Ignored` | A takeover or capability change, cancellation or clock rollback, or a call on an already closed session. Start a new session with a distinct ID for a later route. |

## Guardrails and timing

The [desktop display](../src/f15_bench_hud.hpp) uses the upstream [ownership policy](../vendor/clusterhud/src/svc/arbiter.c) and the project’s F15 profile. The [C interoperability test](../tests/arbiter_compat.c) supplies competing claims, factory takeover during a claim or submission and a new connection after handback. In one test, a bitmap call returns success just as BMW wins the display. The policy withholds that image and the host yields on the following poll. A queued image alone cannot establish visibility. All input events are synthetic. The test links neither the service daemon nor its physical transport.

- Both Waze sizes use the same validated F15 geometry. The generic CarPlay player [accepts widths divisible by four](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L435-L446). Request 288 columns and crop to the middle 286 after decoding. The view URL follows the [upstream Waze mode](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/cpm.cpp#L2216-L2226). A matching size or a dark bar cannot identify the app.
- A session requires the explicitly selected F15 profile and available bitmap surface. Every turn checks events, capabilities and geometry again. The first claim waits for a valid card, since the [arbiter](../vendor/clusterhud/src/svc/arbiter.c) needs fresh content. Only a session-specific ownership event and the matching app name explain self-ownership. A name match alone is insufficient.
- The session checks queued events at the start of each tick, after screen readback and after decoding. A takeover during setup prevents `Ready`. Even if the decoder produces no picture, the session yields on the same tick. Keyframe requests require a connected client and another event check. Each check makes at most 32 nonblocking polls.
- The client yields when an overlay is visible on the HUD. If the service advertises `CHS_FEAT_OVERLAY`, the ordinary bitmap claim requests `CHS_CLAIM_NO_OVERLAY`. Older services still receive zero flags. An overlay event cannot prove ownership of the base image. A change in overlay support ends the session.
- The session also checks immediately before claiming, submitting or releasing a card. If the HUD changes hands during rendering, the session discards pending pixels and closes its dedicated client after the frame callback returns. It sends no further bitmap or release. A takeover can still occur after the final poll. The display service must enforce priority atomically when it accepts each operation.
- A missing banner or timeout [releases the claim and stored image](https://github.com/st1ng/clusterhud-service/blob/8612291355d261c68046d39f2ff68f2c89c2790c/src/svc/sessions.c#L185-L194). After known ownership, the next turn uses a new client to avoid a [cached owner](https://github.com/st1ng/clusterhud-service/blob/8612291355d261c68046d39f2ff68f2c89c2790c/src/client/clusterhud_client.c#L597-L606). Factory takeover, preemption, changed capabilities or service restart cause `Yielded`. A refusal, polling error or queue that fails to drain in 32 polls causes `Rejected` and a display incident.
- A stale card expires at 1,200 ms from capture. A fresh, accepted turn can replace it on that tick. A blocked or duplicate update cannot prolong it. The two callback paths share all stride, age, crop, mask and compressed-size checks. See [the rendering guide](FEATURES.md).
- Compressed units are limited to 1 MiB and require a three- or four-byte Annex B start code and a following byte. The decoder owns syntax validation. On damage or two seconds without a picture, the optional callback requests a keyframe at most once per two seconds. Three unanswered requests end recovery on the next deadline. No vehicle or phone action is automatic outside the supplied callbacks.
- A fresh picture that removes a turn also proves the decoder is still delivering pictures. A gap between turns can last longer than the recovery deadline. The [between-turns test](../tests/carplay.cpp) replays twenty seconds of blank maps, a new turn and a real stall. It checks that blank frames keep the stream alive while the HUD stays free and that a duplicate cannot postpone recovery.

### Delayed video

The picture's **capture time** decides the order of valid turns and blanks. A blank captured at 60 ms may reach the player at 100 ms. A later turn captured at 100 ms and delivered at 140 ms is still eligible. A repeated picture from 60 ms or earlier cannot bring the old arrow back.

The **host clock** controls faults and timeouts. If a stale card expires at 1,220 ms, the player discards anything captured up to and including that tick, even a blocked replacement. A renderer rejection uses the same rule. A duplicate, an unrelated feed or a decoder waiting for more data can age a pending card without retrying it. Use a regular timer tick to retry while the card is fresh.

After releasing its own card, the player can take time to reopen its display client. If a timer sees pending capabilities, the next eligible turn can still appear when capabilities return. If the player dropped pictures while waiting, all pictures captured up to that event remain blocked. An intervening factory takeover or changed display generation ends the route.

The [provider tests](../tests/carplay.cpp) run these sequences on both the decoded and compressed paths. The [VideoToolbox test](../tests/video_mac.cpp) models a one-second delivery delay on all ten blanks and verifies that the decoder receives every access unit. The timestamps and delay are synthetic. Actual F15 latency remains unknown.

## Handling provider failures

The optional final argument is a [diagnostic sink](../src/f15_rescue.h). Its `save` function receives a context pointer and a borrowed `const f15_incident*`. Copy the record synchronously, return 1 only when saved and keep the context valid through destruction. The adapter opens no files and sends no telemetry.

- `last_incident()` retains the most recent record in memory. A zero version means no incident. Each record contains only the ABI version, CarPlay area, stage, reason and the last accepted monotonic clock tick in milliseconds. There is no session identifier, navigation text, exception message, frame data or provider payload.
- `incident_saved()` reports whether the sink confirmed persistence of that record. A missing, rejecting or throwing sink leaves this false. It never triggers a retry. The in-memory record is lost when the object is destroyed.
- A setup timeout, exhausted keyframe recovery, invalid clock, failed client operation, invalid input or decoder error produces a diagnostic. Expected negotiation, a busy display, a normal cancellation, factory takeover and a blank banner do not. An explicit decoder error may recover on fresh input. An unexpected provider exception ends the route with `Rejected`. Further calls return `Ignored`.
- On a fatal error the session discards queued pixels and closes its dedicated client. It never resubmits an uncertain operation or sends a blanket clear. It attempts each resource cleanup once. If `begin` throws after partially registering a request, `end` must tolerate cancellation by session ID. An explicit refusal from `begin` requires no cancellation. A throwing open function must reclaim any resource for which it returned no handle.
- Cleanup continues if any close throws, including during destruction. The sink receives shutdown errors first and the primary failure last. This preserves the cause even if the sink keeps only one record. A failure during an otherwise normal shutdown returns `Rejected`.
- These boundaries catch C++ exceptions only in exception-enabled builds. With exceptions disabled, providers must signal failures through return values. Native memory faults, process termination and calls that never return remain outside this mechanism.

## Verification

Run [the test targets](VERIFICATION.md) from the project root. `make verify` exercises pending setup, stream isolation, stale messages, ownership, factory handback, malformed access units, bounded recovery, busy-client replacement, timeouts and reconnects. The [handoff tests](../tests/carplay.cpp) inject events during provider callbacks and check the same tick during setup, idle periods, decoding, a busy retry and a withdrawal at expiry. They also check the polling limit and the client’s own claim acknowledgement. The suite rejects stale or missing receipts, changes in screen identity, 248 × 116 and 284 × 150 inputs and negative offsets. It also checks exceptions at each provider callback, simultaneous shutdown and logger failures, one-time cleanup, re-entry and suppression of duplicate submissions. `make video` on macOS encodes 50 synthetic frames and sends the Annex B units through the session. The test reconstructs each original video payload byte for byte before passing it to [VideoToolbox](https://developer.apple.com/documentation/videotoolbox). It checks the simulated HUD submission, pixel equality with the original player callbacks, 40 accepted cards, ten blank frames and one withdrawal.

[Waze documents cluster navigation for supported vehicles](https://support.google.com/waze/answer/9123774?hl=en). These tests cannot establish support on an F15. The remaining [vehicle verification criteria](VEHICLE_FEATURES.md) include real route changes, cancellation, ownership, display contrast and normal warning behaviour.
