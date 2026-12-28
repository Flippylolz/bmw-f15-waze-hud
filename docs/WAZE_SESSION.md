# How Waze reaches the preview

**Follow-up · 28 December 2026** · The [separate Instruction Card](INSTRUCTION_CARD.md) cleared and restarted while Spotify remained open. The separate Navigation panel still showed no active Waze route. The selected-window Mac reviewer and the portable source kit were outside this visual check.

**Stationary iPhone test · 27 December 2026**

Full-screen Waze and a split Dashboard widget both showed a readable turn. While Spotify covered them, the Mac showed an aging reminder with no distance. In a separate daylight test, **Stop in Waze** cleared the reminder on the first recognized idle map. It stayed gone through the next app switches. The Mac app has no vehicle output.

## Which API does what?

| Step | What crosses the boundary |
| --- | --- |
| Waze on iPhone → Apple CarPlay Simulator | Waze draws the map and its turn card. A Dashboard widget can show an explicit arrow and distance. Sometimes that tile shows Search instead. |
| Selected simulator window → Mac | The Mac uses [ScreenCaptureKit](https://developer.apple.com/documentation/screencapturekit) after the user picks a window. The [sampler](../src/f15_window_sample.mm) checks the source time, size and layout. The application stores no recording. |
| Visible card → local preview | The [reader](../src/f15_standard.cpp) checks the shape, side, digits and units. Two fresh agreeing observations produce a white cue. When the card disappears, the reader drops its distance on the next new picture. An old card still visible during a transition can be mistaken for a current one. A live cue expires after 1.2 seconds without renewal, or sooner on conflicting evidence. The amber reminder is local history only. |
| Proposed vehicle integration | A separate [receiver](RECEIVER.md) can take reports from a supported provider. It needs the active route, original timestamps, priority, cancellation and fresh maneuvers or eligible pictures. The [display consumer](WAZE_F15.md#check-final-ownership-before-display) checks expiry and ownership again. Both have bench tests. The provider and BMW output are still missing. |

The browser cockpit uses examples. The Apple Standard reviewer runs on a Mac. Neither connects to a Waze directions service. The goal for the car is for a supported component on the existing system to handle the last row without a Mac.

## What Apple has opened up

- [CarPlay navigation apps](https://developer.apple.com/carplay/) can supply an [instrument cluster scene](https://developer.apple.com/documentation/carplay/cptemplateapplicationinstrumentclusterscene) for a map on suitable displays. [Waze confirms cluster support in compatible vehicles](https://support.google.com/waze/answer/9123774?hl=en).
- An app can separately [send structured maneuvers](https://developer.apple.com/videos/play/wwdc2025/216/?time=988). A compatible vehicle can draw an arrow on the windshield while another app occupies the center display. A cluster map alone does not demonstrate this path.
- [Route sharing](https://developer.apple.com/videos/play/wwdc2026/212/?time=822) lets a participating app share its own route with a supported car on iOS 26.4 or later with driver approval. These APIs do not document access from one app to another app’s Waze session. [Google Navigation Connect](https://developers.google.com/maps/documentation/navigation/connect/overview) explicitly excludes CarPlay.

## What changed behind Spotify

We checked the simulator’s **Navigation** panel separately on Standard Instrument Cluster and Standard Navigation. Each app had its own stationary route. With Spotify in front, Apple Maps supplied a changing next-distance field on both presets. Google Maps updated trip estimates but left the next distance empty. Waze supplied no usable independent turn on either preset. On one switch Waze showed a right in 40 m before Spotify and a left U-turn in 120 m on return. The samples cannot tell us when it changed.

The Mac reader saw only the selected simulator window. It had no access to the panel data. See the [background guidance comparison](BACKGROUND.md) for what an independent source would need to supply.

## Measured phone session

The [tested revision](https://github.com/Flippylolz/bmw-f15-waze-hud/commit/c2f39254326b4117f0c8fa8df4145b324cf11ffc) predates the new idle check. The phone was stationary with automatic appearance, a dark map and metric units. Apple’s Standard Navigation preset used an 800 × 480 display inside a 1520 × 1416 window. Only the main simulator window was shared. An earlier attempt ended at stream inactivity before its first picture. A new selection ran for 30 seconds.

| Elapsed time in seconds | Result | Observations |
| --- | --- | ---: |
| 0.067 | Awaiting confirmation | 1 |
| 0.234–4.941 | Full screen, left U-turn in 120 m | 29 |
| 5.108–15.168 | Spotify switch and first returning sample, reminder without distance | 61 |
| 15.340–18.858 | Full screen, left U-turn in 120 m | 22 |
| 19.025–19.359 | One reminder, one blank, one awaiting confirmation | 3 |
| 19.526–26.393 | Split Dashboard, left U-turn in 120 m | 42 |
| 26.561–27.564 | Six reminders and one awaiting confirmation | 7 |
| 27.732–29.907 | Full screen, right in 30 m followed by another right | 14 |

**179 advancing samples** comprised 65 full-screen cues, 42 Dashboard cues, 68 reminders and 4 blanks including confirmation waits. The longest gap between pictures was 179 ms. The longest capture-to-review delay was 16 ms. There were no recorded expiry events, late frames or unit conflicts. These timings describe the Mac reader only. Repeated matches are not an accuracy score. No independent reference was available for every sample or for a change behind Spotify.

The separate **Navigation** panel showed **No active navigation** with Waze visibly guiding on the Standard Instrument Cluster and Standard Navigation presets. On Standard Navigation that included the U-turn, the app switch and the later ordinary turn. This one session supplied no usable independent maneuver there. A different app, version or receiver could behave differently.

The [regression test](../tests/standard.cpp) recreates the sequence from grouped results using generated observations and interpolated timestamps. It checks when the live cue, reminder and blank appear. It cannot retest image recognition from the phone because no images were kept.

## What Stop clears

The new [Standard idle check](WINDOW_REVIEW.md#switching-apps-and-stopping-waze) can only remove a cue. A fresh match for the idle controls clears the live drawing, reminder, follow-up, map shape and pending confirmation. The reader can then recognize a new route after a new matching pair. The test log stays available until cleared. Another app covering Waze provides no proof of cancellation.

Generated tests exercise light and dark full-screen controls, two Dashboard positions, incomplete controls, Search during active guidance, late or repeated observations and a restart after clearing.

**First live Stop test.** On a separate 30-second test of the initial idle check, the reviewer confirmed a left U-turn in 120 m in the dark. Stop in Waze removed the live distance. A reminder persisted on the full map. The idle Dashboard cleared it at 13.483 seconds into the test. It stayed gone through the return to Waze. Of 179 observations, 38 had a live card, 41 were reminders and 100 were blank, including 57 idle matches. The timeline includes transitions. It does not record the exact time of the tap.

The full-screen detector was sampling a second roof line inside Home and missing two edges of Search. We adjusted both controls against the idle view and added tests for a double roof, filled controls and missing strokes. A provider with an explicit end event is still needed for cancellation while Waze is hidden.

**Follow-up on the connected phone.** The next request did not deliver a stream to the reviewer, which showed zero pictures. We checked the corrected rule separately in memory on the main simulator window. It matched three repeated views of the idle full map and four of the settled idle Dashboard. On the Dashboard, three observations with a suggested destination showed Search but the marker was higher. The rule withheld the idle decision in all three. These are control checks on static views. They do not measure detection accuracy, time to clear or a complete Stop sequence.

Moving controller focus to Home or Search changed that icon to cyan. We measured the separate pale ring around it. The revised check requires the selected shape, its ring and the other ordinary icon. Generated tests cover focus, missing or tinted rings and two selected icons. After the static checks we also tightened the Dashboard rule to require a connected blue position marker. Scattered blue pixels had passed the earlier count.

A request that never delivers a window now times out after two minutes. A brief stream suspension clears the preview immediately and gives the same Standard window at most eight seconds to resume. Tests cover a pause during unit selection, late and future pictures, repeated notices and the original 30-second limit.

**Daylight Stop retest on the connected phone.** The packaged reviewer ran for 30 seconds with Standard Navigation and metric units. Waze showed a light map with appearance set to automatic. The first idle match cleared the preview while Waze was still full screen. All **139 samples from that match onward** stayed free of arrows, distances and reminders through Spotify, the return to Waze, the app grid and the idle Dashboard.

| Seconds from review start | Result | Samples |
| --- | --- | ---: |
| 0.103 | Checking the first card | 1 |
| 0.271–5.298 | Full screen, left U-turn in 120 m | 31 |
| 5.464–5.632 | Reminders without distance during the toolbar change | 2 |
| 5.798–6.467 | Same full-screen turn | 5 |
| 6.634 | Last reminder without distance | 1 |
| 6.801–29.936 | 67 idle matches and 72 other blanks | 139 |

The reviewer grouped 179 samples into 16 rows. There were 36 matches of the same turn, 3 reminders and 140 blanks including the initial check. The longest gap between pictures was 183 ms. The longest capture-to-review delay was 14 ms. There were no expiries, late pictures or unit conflicts. **The Stop tap was untimed.** The 167 ms between the last reminder and the first idle match measures the spacing of two samples. Tap-to-clear latency remains unknown.

The [Stop regression](../tests/standard.cpp) uses generated turn cards, empty pictures and the sampler’s idle flag. It preserves the group endpoints, counts and maximum delays. Intermediate times and the placement of the longest gap are synthetic. It checks every preview and the 16 result rows in light and dark. Only the light run had a corresponding phone test on this build. No phone images were retained. [Separate sampler tests](../tests/window_sample.mm) exercise the idle controls with generated pixels.

**Still open.** Repeat Stop in the dark with this build, from a guiding Dashboard and with controller focus on each control. A suggested destination or another layout can delay a clear. A fully hidden cancellation still needs an independent route-end event.

**Receiver check with generated data.** The [independent reporting interface](OWNER_TRACE.md) accepted two fresh reports of a change from a left U-turn in 120 m to a right in 30 m while hidden. An explicit cancellation closed the session. A new session stayed blank on its first report and displayed a turn only after the second. This tests the consumer when an independent source is supplied. The phone run above supplied no such feed.

## What the backup establishes

The saved files and reference comparisons agree with an NBT Evo Build 66 installation. The eight observed My Vehicle rows put Vehicle status fifth. The matching CarPlay configuration copies list several possible display sizes, including 800 × 480 and 900 × 540. A native navigation setting and a list of supported sizes do not identify the active session, its actual frames or a supported extension host. The subset contains no positive identification of the proposed launcher. It cannot prove the whole unit is stock or recoverable.

**No firmware flash is justified by these results.** A supported add-on might avoid one. No installable NBT Evo package has been established. The next steps are to obtain the provider’s supported interface for the exact build, confirm the cluster and display, and verify independent recovery. Prove startup protection, priority, cancellation and rollback on a matching bench before any vehicle install. See [target readiness](TARGET_READINESS.md), [backups](BACKUPS.md) and [recent upstream observations](UPSTREAMS.md).

## Repeat after a phone or Waze update

1. While stationary, choose Standard Navigation, resume a disposable route after any reconnect and confirm the visible card. Check the separate Navigation panel before starting the Mac reader. Repeat with a known working navigation app as a control, one route at a time.
2. Follow the [window guide](WINDOW_REVIEW.md#test-standard-with-automatic-day-and-night). Compare a visible card, the split Dashboard, another app and the return to Waze. Repeat with Stop in Waze. A Search tile during an active route must not be enough to declare cancellation.
3. For background success, require a **changed** maneuver or distance from the independent source while the main card is hidden. Confirm that Stop withdraws it and that reconnecting cannot restore old data. Use the [owner trace test](OWNER_TRACE.md) when a provider can supply independent observations.
4. Save relative times, counts and maneuver labels only. Keep locations, names, pictures and private records out of public reports.
