# Real-time Mac receiver

[Install a reviewed bench build](BENCH_INSTALL.md) · [Provider session](PROVIDER.md) · [C pipe interfaces](PIPE_SDK.md) · [Direct callbacks](CARPLAY_HOST.md) · [Decoder](MAC_DECODER.md)

**What it can do.** A local application that already has an authorized secondary stream can pass real-time compressed or decoded pictures into a running Mac process. The receiver requests a layout, checks an independent observation, decodes the video, extracts the Waze turn and returns display events or actual 286 × 150 pixels. The desktop display is simulated. The program opens no connection to an iPhone, a BMW or a network service.

**What is still missing.** A supported source must supply current route identity, the active secondary layout and the original capture times. A matching display size, a screenshot, a dark strip or a working CarPlay center screen cannot supply this evidence. ENET cannot supply it either. There is no vehicle display binding in this executable. Use the C interface when a host application owns the source and display callbacks directly.

## Try it on macOS

For regular use from an installed format 4 through 6 kit, follow the [supervised launch instructions](BENCH_INSTALL.md#supervised-starts-and-recovery). The launch command wraps the same announcement and private pipes. Only an observed publication followed by clean handback clears earlier failures. Running the native binary directly skips that protection. For a continuous sequence of center-screen images, see the [banner stream in formats 5 and 6](BANNER_STREAM.md). For two recorded center-screen banners, see the independent [Waze replay](WAZE_F15.md).

Use a developer Mac with Command Line Tools and Python 3.9 or newer. From a reviewed checkout, run these commands without a phone or vehicle.

```sh
make -j 4 receiver-test
build/f15-receiver --version
```

The test generates original pictures and H.264 video. It runs both an actual producer and a reader over local pipes. It checks exact turn pixels, blank maps, a stalled writer, a consumer that stops reading, cancellation and a simulated BMW takeover. For the complete source example see [receiver_checks.py](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/tests/receiver_checks.py). Use [file replay](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/REPLAY.md) for a pre-existing, untimed I420 file.

## Process contract, version 1

Use one child process per route. Provide dedicated, private local stdin and stdout pipes. The program checks for pipe endpoints and uses nonblocking reads and writes. This check cannot authenticate a sender or distinguish a named FIFO from an anonymous pipe. Only connect a trusted owner and reader. **Never send credentials, vehicle identifiers or destination text.** Use an ephemeral numeric session value. Use a separate private working directory for the optional failure record.

- `f15-receiver --stream` emits short status lines without image bytes.
- `f15-receiver --pixels` adds a deadline and the private BGRA image after every `bitmap` line. Only use this with an authorized consumer. Do not pipe this into a public log.
- `f15-receiver --paired --announce` requires two agreeing secondary pictures. It always opens with `listening paired 1\n`. Verify this complete line before using the same Open, plan, observation and picture records as the other secondary modes. Refuse any other greeting.
- `f15-receiver --version` prints the protocol, build identifier and Mac bench designation. It reads no input.

For the single-picture diagnostics `--stream` and `--pixels`, append `--announce` to receive `listening 1\n` on stdout after the receiver initializes its local pipes and buffers. Consume this one line first. Then observe the current route and send Open with its true timestamp. A slow process launch should never make a stale sample look new. The announcement carries no phone, layout or display confirmation. Without the option the first response remains the plan.

Each record begins with 28 bytes in network byte order. The Python format is `>4sBBHQQI`. Do not send a native structure with alignment padding.

| Field | Bytes | Meaning |
| --- | ---: | --- |
| Magic and version | 4 | ASCII `F15` followed by byte 1 |
| Type and flag | 1 + 1 | See record table |
| Stream | 2 | Secondary stream 111 |
| Session | 8 | Nonzero and fixed for the lifetime of the child |
| Time | 8 | Nonzero local monotonic milliseconds of the actual observation or capture |
| Payload length | 4 | Bytes after this header |

Use `time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1_000_000` on the same Mac. Other clocks, including the default Python monotonic clock on some versions of macOS, can have a different origin. A remote timestamp needs an independently established clock mapping. Never stamp a queued sample on receipt. Missing, future or stale evidence stops the stream.

| Type | Flag | Body | Expected event |
| --- | --- | --- | --- |
| 1 · Open a current Waze route | 1 normal I420, 2 full I420, 3 normal H.264, 4 full H.264 | Empty | `plan normal` or `plan full` |
| 2 · Independently observed active Waze route and display | 1 normal or 2 full | 16 bytes below | `ready` on first confirmation. Refreshes are silent. |
| 3 · Picture | 1 secondary | Packed I420 or one complete Annex B access unit | A turn emits `bitmap`. A withdrawal emits `clear`. Duplicates and empty-to-empty transitions can be silent. |
| 4 · Route no longer active | 0 | Empty | `end` |
| 5 · BMW guidance taking priority | 0 | Empty | `factory` |
| 6 · A competing guidance display taking priority | 0 | Empty | `yield` |

Send Open within three seconds. Wait for the plan before measuring the active screen. A request is never proof of negotiation. The observation body uses `>4B4H2h` for feed, view, dark appearance, destination, input width and height, output width and height, X and Y. The current profile accepts secondary feed (1), top-aligned guidance (1), dark (1), HUD destination (1), 288 × 150 source, 286 × 150 output at (0, 0). The [underlying plan and checks](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/CARPLAY.md) apply on each clock tick. Never copy those requested values into an observation.

Wait for `ready` and use a later capture millisecond for the first picture. Give each new picture a strictly increasing capture time. Refresh the actual observation well inside 1,200 ms, even between maneuvers. Stop immediately on cancellation, a different navigation app, stale evidence, warnings needing priority or source loss. Browsing BMW Vehicle status or a map alone is not a request for navigation. When BMW guidance starts, let the BMW display take priority. A subsequent Waze route requires a fresh process, session ID and confirmation.

- **I420** uses exactly 64,800 bytes of packed full-range BT.601 Y, U and V in order, without padding.
- **H.264** reuses the [upstream length and access unit](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/pipplayer.h#L4-L10). The final four header bytes are that big-endian length. Never prepend it twice. The maximum is 1 MiB. Start with SPS, PPS and an IDR. See the [Mac decoder restrictions](MAC_DECODER.md). A `keyframe` line asks the owner to supply fresh decoder state. A malformed picture ends this process.
- A zero-length type 3 record is an end marker. The sender must explicitly end the stream before closing the input. Abrupt EOF or an incomplete message is a failure.

## Paired secondary pictures

Use this Mac test protocol when a trusted source can deliver two separate samples. A current kit advertises `paired_secondary: true` in its verified format 6 build record. Older kits may lack this capability. Never fall back to a single-picture mode after an unsuccessful negotiation.

1. Complete Open and obtain `ready`. The first accepted nonblank picture returns `clear` and seeds the comparison.
2. Sample both the route and actual screen again **after the previous capture** and no later than the new capture. Send the observation, then a newly captured picture. Reusing an observation cannot confirm a picture. Never relabel a cached image with a new timestamp.
3. Before the first sample expires, every byte of the new 286 × 150 BGRA output must equal the preceding candidate. On success, use the new picture's own deadline. A changed picture, including a change in distance, withdraws the old output and starts a new pair. A blank, a missing decoded picture or inadequate observation evidence breaks the pair. A duplicate capture cannot count or renew the deadline.
4. Retire on a terminal reply or error. The owner must also withdraw immediately on loss of rights, cancellation or BMW priority, even with bytes queued. Observations alone cannot preserve a picture. Expiry clears the candidate as well as a visible picture.

Agreement only proves that two resulting crops matched. A stable wrong source could repeat the wrong pixels. Animation or decoder variation can cause a blank. There is no inference of Waze identity or maneuver semantics here. This pipe is independent of the simulator's visible-card reader and the [semantic owner](WAZE_F15.md#check-a-maneuver-without-a-visible-banner).

## Who owns the display

The Mac receiver links the [F15 test profile](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/vendor/clusterhud/src/profile/bmw_f15_6wa.c) with the [clusterhud arbitration function](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/vendor/clusterhud/src/svc/arbiter.c). This function runs locally without a service or transport. A claim alone cannot win the map. A fresh, accepted bitmap must also win the display decision before it reaches the output pipe.

The sender reports a BMW takeover with type 5 and a competing guidance display with type 6. The bench models the second case as a nearby maneuver drawing on the area shared with the map. Both retire the current session. A browser menu selection or the presence of a map on the center screen alone does not establish a change of ownership. A physical implementation needs a trusted provider of actual events.

## Timing, output and failures

Events are ASCII with a single LF. With `--paired` or `--pixels`, consume eight big-endian bytes of **absolute expiry time** after `bitmap\n`, then exactly 171,600 BGRA bytes. Each row is 1,144 bytes. A reader must discard output at or past the deadline and use its own timer to remove previously visible content. The deadline is 1,200 ms after the earlier of the last verified observation and the capture. A refresh never prolongs already emitted pixels.

The receiver checks the clock during partial reads, with a 20 ms nominal poll interval. A stalled observation terminates the session even if pictures continue. A stalled picture clears the old turn while fresh observations continue. Output has a bounded wait of up to 120 ms per record, shortened for expiring images. On Stop, factory navigation or yield, the host releases the preview before it acknowledges the event. The secondary receiver starts the 120 ms reply budget after synchronous teardown and caps it at the original event’s 1,200 ms expiry. This never renews an image. Decoder calls are synchronous. Processing and OS scheduling can add latency. A local pipe cannot prioritize a takeover queued behind earlier bytes. The owner must revoke presentation immediately on route or display loss, independent of this stream. No physical display timing is established here.

On `clear`, `end`, `factory`, `yield`, EOF, a short payload or any error, **remove the preview immediately**. A terminal event has no separate clear. Never retry a stale picture. Exit 0 means an explicit end, takeover or version check. Exit 1 means a failed session. Exit 2 means invalid arguments. On a session failure, the receiver attempts one [redacted local incident](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/RECOVERY.md) in `.f15-recovery/last-incident.json` in the working directory. It never writes pictures, session identifiers or route data to this log.
