# Waze behind Spotify

**A live arrow needs an independent source.** The window reviewer can read a turn on the main map or on an explicit Dashboard card. A full-screen music app can cover both. The new [portable receiver](../src/f15_background.h) can process continuing updates without using the center screen. It has passed generated tests. Obtaining those updates from the installed CarPlay receiver and showing them on a BMW remain open.

## What the phone sent

In the [stationary phone comparison](WAZE_SESSION.md#what-changed-behind-spotify) on 27 December 2026, each app had its own route. The operator checked the simulator's **Navigation** panel while Spotify was in front. The panel was separate from the window shared with the reviewer.

| App | Standard Instrument Cluster | Standard Navigation | Evidence of a changing current instruction |
| --- | --- | --- | --- |
| Apple Maps | 10 → 15 → 10 m. Update count 27 → 70. | Underlying distance 6 → 5 → 6 m. The rounded cue stayed at 5 m. | Yes, for the current instruction to reach the route. The phone was stationary. |
| Google Maps | Update count 27 → 69. ETA advanced 40 seconds. | Update count 47 → 108. ETA advanced 59 seconds. | Trip information changed. The maneuver and distance fields were empty. |
| Waze | Right in 40 m before Spotify. Left U-turn in 120 m on return. Five idle panel readings and one inconclusive. | Seven idle panel readings. The left U-turn in 120 m was visible before and after the switch. | Unconfirmed. The change could have happened on return. The panel also showed idle while Waze was visibly guiding. |

The separate cluster window showed no content in these checks, including during the Apple Maps control. Returning to Waze proves only what was visible on return. A repeated picture, a moving map, speed-based countdown, ETA or planned step list cannot establish the latest maneuver. The Mac-only **Last seen** reminder drops the distance. It cannot authorize the portable receiver.

## Candidate sources

1. **Current maneuver from the active receiver.** [Apple's navigation guide](https://developer.apple.com/download/files/CarPlay-Developer-Guide.pdf#page=57) and [WWDC25](https://developer.apple.com/videos/play/wwdc2025/216/?time=988) describe a navigation app providing its own maneuvers. Waze would have to provide them and the receiver would need a supported way to share the result. [Opt-in route sharing](https://developer.apple.com/videos/play/wwdc2026/212/?time=822) has a different purpose. A geographic route alone does not identify a current turn.
2. **Dedicated instruction picture.** [Apple's vehicle presentation](https://developer.apple.com/videos/play/wwdc2019/252/?time=174) describes choices for secondary content. [CarPlay Advanced RC.1](https://github.com/st1ng/nbtevo-carplay-advanced/blob/3351152ff998bb1462a4e81aaaca3c0340f02262/docs/DETAILS.md#L121-L133) describes a separate phone-drawn instruction card. [An original NBT project](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/docs/CLUSTER-GUIDANCE.md#L35-L56) describes 1280 × 200 cards behind other apps, including Waze. Its [support list excludes NBT Evo](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/README.md#L80-L91). Dimensions alone cannot prove the screen role, source, age or contents. A cached picture can persist after a route change.
3. **Approved audio partnership.** [Waze Help](https://support.google.com/waze/answer/7245173?hl=en) describes instructions and distance for linked audio apps with consent. [Audio Kit](https://developers.google.com/waze/intro-audio) requires partner access. The public documentation does not establish CarPlay operation, HUD redistribution rights or cancellation timing for this project. Playing Spotify does not give a third app access to that link.

[Waze supports some instrument clusters](https://support.google.com/waze/answer/9123774?hl=en). [Apple distinguishes a cluster map from vehicle-rendered HUD guidance](https://developer.apple.com/videos/play/wwdc2023/10150/?time=979). Neither proves a working F15 windshield source. The project found no public iPhone API for subscribing to someone else's active Waze session.

## How to qualify another source

1. Keep the vehicle parked and use the same phone, app versions, preset and settings for one comparison. Use disposable routes, one app at a time. Leave appearance on automatic. The [Apple test guide](https://developer.apple.com/download/files/CarPlay-Developer-Guide.pdf#page=64) covers the separate **Navigation** panel. Inspect its updates, maneuvers and current distance, using **Show More** if available. Check the cluster window separately.
2. Confirm Apple Maps updates first, then repeat with Waze. Keep the main CarPlay app on the map, then Dashboard, then Spotify. Log relative times, foreground state, current turn, unit and distance only. Leave destination and route sharing settings alone. A prior test used the two standard presets above. A proposed 800 × 480 primary plus a 1280 × 200 secondary is a separate experiment. It cannot force Waze to draw a card.
3. To count a hidden update, verify an original change **during** the covered period against an independent reference. If a static route gives no change, record the test as inconclusive. End the route while still covered if the phone permits. Record whether the reading clears before the map returns. Repeat after reconnect, watching for a stale cue. Do not retain location, screen, account or device data.
4. Use the [owner trace check](OWNER_TRACE.md) for providers that can export authorized, redacted semantic observations. Validate cancellation, step changes, clock stalls, competing display owners and physical withdrawal separately. The trace format is for qualification. It cannot ingest simulator panels or certify hardware.

## Portable subscription

For an initial supervised trial use the [one-use guard](PILOT.md). The host must verify the image and consume a fresh scoped approval before opening. It must still be able to withdraw the trial independently. The public low-level open call is for a trusted provider and isolated tests. It cannot police a separate launcher.

Run `make check-background` for the two input paths or [build the source kit](BACKGROUND_KIT.md) to test them outside the repository. The [C99 example](../tests/background.c) models both an ordinary right turn and a new U-turn with a decreasing distance while the center screen is absent. It also supplies 62 trip-only updates with planned directions and verifies that none can draw.

- Use a single authorized binding for **either** explicit reports **or** a dedicated dark view. Report the actual app, source role, dimensions, unit family, active step, route generation, session, destination and ownership at each callback. Do not reuse identities after a route or source change. Supply a separate route and priority observation even when pictures stop arriving.
- Each original report has a strictly increasing revision and monotonic observation times. Two agreeing reports are required. Visual agreement must span at least 300 ms of original observations. It cannot be manufactured with timer ticks. A changed value withdraws the old picture as the new one is checked. An active step with no usable instruction clears pending and visible cues. Stop immediately for cancellation, uncertainty, source loss or reroute.
- Only a fresh `take` with the single-use ticket, a renewed route observation and current display priority may expose the borrowed 286 × 150 drawing. Apply any clear first. An expired previous cue may need clearing while a newer one is queued. Always enforce the original deadline, at most 1,200 ms from the applicable route observation. A separate display service must retire the drawing even if the producer hangs. BMW guidance, warnings and competing display owners take precedence.
- The [instruction reader](../src/f15_instruction_reader.h) consumes a complete 1280 × 200 original 8-bit luma plane with declared stride. It checks just the top instruction area. It accepts explicit ordinary turns and U-turns in either direction and 1–1,500 whole metres. Other symbols, unsupported units, ambiguous marks, wrong layouts, pale cards and missing text can produce blanks. Main-screen day and night tests do not establish another screen's compatibility.

## Limits of the visual results

The repository's 6,000 clean generated cases cover four directions at every supported distance. In an independent development check on 9,600 other synthetic layouts, 4,948 matched both fields and 4,652 returned blank. No wrong readings occurred on that panel. A partially covered 8 could previously resemble a 3. The final rule rejects some real-looking 3s too. Missing complete digits or a perfectly drawn old instruction can still defeat a pixel-only check. No real card from this separate source has been validated.

These libraries are separate from Window Review and the Mac bench installer. The receiver needs a supported host, independent current guidance and permission signals, and [matching hardware and recovery tests](TARGET_READINESS.md) before any vehicle trial.
