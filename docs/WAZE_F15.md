# Waze banner recognition on the F15 bench

**The offline banner reader checks ordinary turns and U-turns in either direction.** The Mac reads a [continuous sequence](BANNER_STREAM.md) or an offline pair of Waze pictures. After two matching observations it draws a 286 × 150 preview. The [cockpit](cockpit.html) includes a generated example under **Waze HUD → Waze banner recognition**. It works offline in English and Russian. The browser shows the result of the native test. It does no banner recognition itself.

The [separate owner interface](#check-a-maneuver-without-a-visible-banner) also accepts explicit left and right U-turns in generated tests. A supported source of independent Waze reports remains unverified.

The center display and secondary display are separate inputs. This path expects a visible Waze guidance banner in a **1440 × 540** center picture. The existing [secondary provider](PROVIDER.md) accepts a confirmed secondary navigation stream. Never resize one to stand in for the other. Neither path captures a screen, negotiates with a phone, starts iDrive or sends data to the car.

## Try it on a Mac

From the source checkout, run the following to make a local PNG without a transfer, car or external service.

```sh
make -j 4 build/f15-card
build/f15-card --self-test
build/f15-card --demo > build/waze-turn.png
```

The example shows a **right turn in 100 m**. The self-test makes two synthetic observations, requires a blank after the first, checks the symbol and number after the second and verifies withdrawal on handback. The [format 4 through 6 installer](BENCH_INSTALL.md) repeats that check before approving a candidate. Use the installer’s supervised command for an installed replay.

## How a card is confirmed

1. A local owner supplies a nonzero session identifier, the time Waze guidance was observed, the original capture time, and independent confirmation of guidance, visibility and permission to present. The image alone proves none of these. Stop on lost permission or factory navigation.
2. The [pinned ftojke reader](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_banner.hpp) reads the visible full-screen or dashboard banner. The [local filter](../src/f15_read_banner.hpp) requires an ordinary turn or U-turn with a known side, a distance glyph score of at least 0.80, a consistent number and unit, and independent evidence of the turn shape. Simultaneous conflicting cards are rejected. The score measures glyph similarity. It is not a probability.
3. Two consecutive captures must agree on layout, turn, number and units. A change immediately withdraws the old card. The next matching sample can confirm the new one. Blank or uncertain readings clear the display. This deliberately trades availability for fewer false instructions.
4. The [F15 drawing code](../src/f15_v6f1.hpp) uses [sukhk527’s beta.7 shapes](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/src/hudshapes.h). It places the symbol inside the V6F1 box from (40, 20) to (140, 120), exclusive at the far edges. Our [distance lettering](../src/f15_card_distance.hpp) occupies the right side. The canvas is a local approximation. Physical cluster and windshield placement are unverified.
5. The picture expires 1,200 ms after its oldest required observation. Repeating the route time never extends it. Ending a session, losing access or yielding to BMW clears the image. This banner reader publishes no lane selection, road name, speed, arrival, straight, slight turn or roundabout guidance. Additional upstream glyphs are tested separately.

### U-turns on a native-size picture

The upstream classifier proposes a side. The [independent silhouette check](../src/f15_read_banner.hpp) must find the same downward point, two separate stems, clear center and closed bend across the entire icon band. The 1440 × 540 profile accepts a height of 50–74 pixels and rejects clipped edges. A roundabout exit that points back is a separate, unsupported symbol.

On four [generated cases](../tests/read_banner.cpp) with a small U-turn, the upstream reader named the opposite side. All four stay blank. A displaced Dashboard crop can also veto a correct answer when two positions disagree. The [Mac SDK test](../tests/waze_flow.cpp) compares the resulting card with a separately supplied semantic U-turn. Both use the same renderer. No native-size CarPlay picture from this X5 was available. The [Standard simulator](WINDOW_REVIEW.md) uses a separate registration check at its own scale.

## Use the local SDK

The [C99 header](../src/f15_card.h) also works from C++98. Link the Mac kit’s `libf15_carplay.a` with the C++ runtime. A [small caller](../tests/card_caller.c) demonstrates the installed interface. Use one heap or static `f15_card` per serial owner.

- Check Waze’s distance setting outside the picture. Call `f15_card_open_units` with storage, a new session and `F15_CARD_METRIC` (m and km) or `F15_CARD_IMPERIAL` (mi, yd and ft). Withhold if unknown. Close on changes. Use one monotonic clock in milliseconds. Each new route observation must follow the preceding capture and be no later than its own picture. Do not refresh a timestamp on receipt.
- A conflicting unit erases the visible card and pending match. Two fresh frames must agree again. If the “i” disappears completely from “mi”, the result can be indistinguishable from metres. The wrong setting can still produce a wrong distance. The legacy `f15_card_open` and `--pair` are unfiltered diagnostics for generated input only.
- Call `f15_card_push` with the original B, G, R, unused bytes in row order. The stride can be 5,760 through 65,536 bytes including padding. Pass exactly stride × 540 bytes. The SDK borrows them only for the duration of this call. The upstream parser may inspect street and lane pixels in memory. The wrapper retains no source picture, lane detail or street text.
- Apply `display.clear` first. Only `F15_READ_BITMAP` supplies new pixels. Copy the borrowed surface before another call. Check `display.expires_ms` **again after processing** and before display. Schedule `f15_card_tick` by `wake_ms` even during a stall. Erase independently on expiry. Forward each result to the same [My Vehicle status adapter](../src/f15_vehicle_guidance.hpp) used by the secondary provider. No outbound stream bytes are generated.
- Call `f15_card_stop` on route end, BMW priority, competing guidance, EOF, I/O failure or revocation. A terminal event retires the session. Discard its pending input. Start fresh for a new route. Do not combine sources on one active presentation.

The library does not establish that the caller or evidence is trustworthy. Use only a reviewed local source with authorization to process the pictures. Hold any original captures and backup data outside the repository. Never attach them to a public issue.

## Check a maneuver without a visible banner

The [same header](../src/f15_card.h) provides a separate `f15_maneuver_session` for a CarPlay session owner that can supply independent turn data. [Apple describes sending maneuvers to a vehicle](https://developer.apple.com/videos/play/wwdc2025/216/?time=988). The project has no verified source of these events from Waze. The [C99 and C++98 example](../tests/card_caller.c) uses invented reports. This interface has no connection to Window Review, an iPhone or a display service.

Use the SDK’s `f15_maneuver_direction` values to describe the actual owner report. Choose `F15_MANEUVER_LEFT` or `F15_MANEUVER_RIGHT` for ordinary turns. For a U-turn, `F15_MANEUVER_UTURN_LEFT` places the downward arrowhead on the left and `F15_MANEUVER_UTURN_RIGHT` places it on the right. Require an explicit side. The SDK cannot infer it from traffic rules. Never substitute visual-reader codes, raw vehicle values, roundabout exits or map geometry.

1. Call `f15_maneuver_open` before collecting evidence. Supply a nonzero monotonic time, a new connection ID and a fresh route generation. Keep one serial owner. Retire the previous session and all queued work before switching sources.
2. Call `f15_maneuver_push` only with an original owner report. Require verified Waze guidance, permission and an available display. In one monotonic millisecond clock, require `route_ms ≤ observed_ms ≤ priority_ms ≤ now_ms`. All three observations must advance between reports. A repeat with a new receipt time cannot count.
3. Use a positive, nondecreasing maneuver index. Two fresh reports must agree on the step, turn kind, side and exact whole-metre distance from 1 to 1,500. A changed value withdraws the old card immediately. Pass zero for an unsupported direction or unavailable distance to clear the card. Do not round an estimate or borrow an observation from the visible reader.
4. On every priority or route change and by `wake_ms`, call `f15_maneuver_tick` with the current independent status. Preserve the actual measurement times. The timer never confirms a report or renews a cue. Both the candidate and the published card expire 1,200 ms after the latest accepted report’s route observation. A missing or stale status terminates the session.
5. Apply `display.clear` first to **your own local preview**. Only `F15_READ_BITMAP` supplies new pixels. Recheck the deadline and ownership immediately before use. An independent timer must blank the display if the caller stalls. BMW guidance returns `F15_READ_FACTORY`. A warning or competing owner returns `F15_READ_YIELD`. Never clear another owner’s content.
6. On cancellation, disconnect, reroute or loss of authority call `f15_maneuver_stop` immediately. Discard buffered work on every terminal result. Start a new generation for a new route and a new connection ID after disconnect. Wait for two fresh reports again.

The [generated tests](../tests/waze_flow.cpp) exercise 120 m U-turns, conflicting turns, changed steps and warning takeover. The [receiving status adapter](../tests/vehicle_guidance.cpp) rejects a delayed card at its original deadline. The [display lab](../tests/lab.cpp) checks all 6,000 direction and distance combinations against an independent scan of the pinned glyphs and a reference encoder. An owner that supplies one observation per turn or a continuously changing distance can leave the display blank. Confirm the real update rate and route identity before considering this path.

### Check final ownership before display

Use the [paired owner](../src/f15_delivery.c) for the Mac SDK handoff. The [installed example](../tests/banner_session.cpp) checks a queued U-turn followed by silence, then the same U-turn interrupted by a warning. A display service capable of enforcing these guarantees on a real vehicle remains unverified.

1. Reserve one fixed-address `f15_owner` on the heap or in static storage. Use only its paired operations. Open it with `f15_owner_open` before collecting observations. Supply a new connection, route generation and destination identity. Use one serialized owner and monotonic clock.
2. Call `f15_owner_push` with an original maneuver sample and an independent display observation. The observer must know the active step, route generation, destination, display priority and authority. The priority timestamp must equal the decision time. An unconfirmed step withdraws both displayed and pending work. A confirmed turn enters one pending slot. Its ticket carries no authority to display.
3. Before presentation, obtain a route observation newer than the offer and current priority at the decision timestamp. Pass those to `f15_owner_take` with the original single-use ticket. A late or replaced ticket, a different destination, cancellation or occupied display retires the handoff. Always apply `display.clear` first, including when a newer bitmap arrives just as its predecessor expires. Only `F15_READ_BITMAP` supplies pixels. Consume them immediately before the exclusive deadline and before any further operation on the owner.
4. Call `f15_owner_tick` on every ownership or route change and by `wake_ms` even during silence. Status updates cannot prolong a queued or visible turn. A new step clears prior confirmation. On a known end, cancellation, reroute, failure or disconnect, call `f15_owner_stop` immediately. Every terminal result retires both ends. Restart with fresh identities and two new agreeing reports.
5. Budget time to clear the consumer’s own copy. Pass the original take result, current time and a positive scheduling allowance to `f15_display_retire_at`. A zero result means withhold or erase immediately. Check again after copying and immediately before presenting. Schedule withdrawal at the returned absolute time, independently of new data. Continue servicing the original SDK wake time as well. A later stop, warning or loss of rights still requires immediate withdrawal.

The [process test](../tests/owner_watchdog.cpp) compares clearing at expiry with scheduling an earlier withdrawal. The 50 ms reserve in the example is an experiment on a Mac. Establish a budget for the actual display path before deployment. No timer in this library can supervise a hung application. A physical implementation needs a watchdog outside the consumer and independent proof of takeover, expiry and recovery on matching hardware.

The separate `f15_display_*` and `f15_maneuver_*` operations remain available for isolated component tests. Forward every stop or terminal result to both endpoints immediately. Stopping a producer alone leaves a separate consumer unaware of the stop. Use fresh identities on restart. A standalone ticket binds the destination, original route observation, connection and route generation. Keep it opaque and discard it after one use. The paired API handles both endpoints in one operation. See [the C caller](../tests/card_caller.c) for a complete generated sequence and [the handoff tests](../tests/display_handoff.hpp) for interrupted transfers.

## Replay two recorded samples

Use a verified format 6 kit with `checked_units` true in `build.json`. Confirm metric units for this example. For imperial Waze units choose `--card-imperial` instead. These modes supervise `--pair-metric` and `--pair-imperial` respectively. The [installer guide](BENCH_INSTALL.md) defines the private parent and reviewed active manifest digest. An input should already have been produced by a trusted local owner with the required evidence. Never fabricate missing observations for a real route.

```sh
umask 077
python3 -I -B bench_check.py --run "$parent" "$active" --card-metric < two-samples.f15w > local-turn.png
```

Use a new private destination. Check the exit status before opening the file. A successful empty result means **show nothing**. An error also invalidates any partial output. Never reuse an earlier PNG as a current instruction. The input is a fixed 48-byte big-endian header followed by two tightly packed 3,110,400-byte BGRX frames, then EOF. Total size is 6,220,848 bytes.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | 4 bytes | ASCII `F15W` |
| 4 | uint8 | Version 1 |
| 5 | uint8 | Exactly 7, with bits 0, 1 and 2 confirming active Waze, visible guidance and permission for both samples |
| 6 | uint16 | Reserved zero |
| 8 | uint64 | Nonzero session |
| 16, 24 | uint64 each | First route observation and capture times in ms |
| 32, 40 | uint64 each | Second route observation and capture times in ms |

The offline tool uses the recorded capture time as the replay clock. It does not measure live latency. The [fixture generator and CLI tests](../tests/waze_cli.py) show the binary layout using generated pictures only. The supervisor allows 30 seconds for a pair.

The supervised secondary receiver, banner stream and card replay share one startup count. A clean non-match leaves it unchanged. A confirmed output followed by a clean close clears earlier failures in any mode. A truncated pair counts as a failure even if no incident file is saved. Three failed or unfinished starts block further supervised runs. See [installer recovery](BENCH_INSTALL.md#supervised-starts-and-recovery) before retrying.

## Simulated display check

The [F15 test harness](../tests/lab.cpp) passes all four left and right examples through the simulated HUD. The largest encoded picture measured 9,184 bytes against a 24,576-byte limit. The bytes matched the independent HUD Plus reference and the decoder recovered every pixel. The test withdrew both simulated surfaces on deadline expiry and BMW handback. No physical display was addressed.

## Check Dashboard positions and damaged labels

The reader checks the full-screen card and all four [Dashboard positions in RC7](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_banner.hpp#L1863-L1889). A misplaced reading can clip a card before the correct position comes up. At least one position must pass the score, arrow and distance checks together. Every readable position must agree, including layout, direction, arrival, exit number, unit, digits and distance. Multiple positions in a single picture still count as **one observation**.

An earlier reader could turn a damaged **100 m** into **10 m** when the last zero was partly covered. The new check counts separate visible characters in the distance line and rejects unusually large gaps. It inspects the full Dashboard arrow area for an extra stem or part of another arrow during transitions. This can leave a legible turn blank, for example when letters touch.

### Check a change of layout

A second layout can lose its symbol during a transition while its distance remains visible. After a successful native read, the reader checks only the opposite layout's defined distance strips. A full-size numeral row, correct baseline and unit, permitted contrast and plausible character shapes can veto the whole picture. A score of 0.70 can **withdraw** a conflicting reading. Publishing still needs at least 0.80 and the complete symbol and label tests. An unrelated large distance-like control can suppress a legitimate turn.

A fully erased leading digit can be indistinguishable from a genuine shorter distance. A damaged second layout can leave the first one readable. For any provider implementation, independently withdraw visibility during uncertain transitions, incomplete presentation or partial coverage. Reconfirm after the layout has settled. Never renew a display lease from a carried cue.

### Check the individual characters

Two identical readings can both be wrong. On synthetic Dashboard cards the earlier reader sometimes read **30 m** as **80 m**, or **1 mi** with a clipped last letter as **1 m**. The desktop reader now rejects incomplete unit fragments and digits that touch the top or bottom of the strip. Each numeral must have the expected number of enclosed spaces, with a central loop for zero. Repeated digits must have matching strokes in both directions. Edges can move one column horizontally when text falls between pixels. These checks also apply to high scores. They can suppress some correct distances, particularly on fonts with different digit shapes.

For an independent check on macOS, the [local font test](../tests/banner_holdout.cpp) draws light Dashboard labels from three installed typefaces. It uses no vehicle data. On the development Mac, the earlier reader gave 42 exact readings, 56 wrong and 146 blanks on these 244 cases. With the new checks it gave 42 exact, zero wrong and 202 blanks. Font versions and rasterization may affect the counts.

```sh
mkdir -p build
clang++ -O2 -Wall -Wextra -Werror -ffp-contract=off -std=c++14 \
  -Itests -Isrc -Ivendor/ftojke/src -framework CoreGraphics -framework CoreText \
  -framework CoreFoundation tests/banner_holdout.cpp -o build/banner_holdout
build/banner_holdout
```

### Results

Run `make check-banner-positions` for the [extended synthetic experiment](../tests/banner_positions.cpp). The normal CI tests include [focused examples](../tests/read_banner.cpp) and [two-picture CLI checks](../tests/waze_cli.py). The extended run on an Apple silicon Mac gave the following results.

| Generated cases | Outcome |
| --- | --- |
| 1,458 pairs with position changes, soft edges, light and dark cards or noise | 1,081 exact 100 m bitmaps and 377 blanks. The first-match reader showed 647 of the same pairs. |
| 16 unmodified Dashboard cards | All exact. |
| 192 clean Dashboard labels across four positions | All 144 examples of 1 m, 10 m and 100 m were exact. All 48 examples of 1,000 m stayed blank. |
| 896 four-digit labels made from the same 1 and 0 shapes | All exact across seven other values, four spacings and two ink levels. |
| 4,480 stripes across 1,000 m labels | 96 exact and 4,384 blank. |
| 2,592 examples with a stripe splitting a zero | All withheld. |
| 1,080 overlapping or transitioning arrows | All withheld. |
| 11,648 stripe placements across arrow and text regions | 2,408 exact and 9,240 blank. Some stripes cross empty space. |

Across 22,362 cases, 4,641 were exact, 17,721 were blank and none were wrong. Before the character checks, 4,973 were exact, 17,389 were blank and none were wrong on this same set. These are variations of a small number of synthetic shapes. Counts do not predict real-world recognition. They do not establish support for other languages, unit glyphs or screen sizes. A blank is preferable to a guessed turn.

## Limits of the evidence

The [offline transfer check](PREFLIGHT.md) compares saved settings and menu structure. Those files cannot identify the live Waze image dimensions, display ownership, latency or physical cluster variant. In particular, 900 × 540, 800 × 480, 750 × 480 and 711 × 480 are candidate geometries only. The reader rejects all four directly.

To reproduce the separate synthetic comparison, run the following from the source checkout.

```sh
make build/banner_geometry
build/banner_geometry --experiment
```

The [experiment](../tests/banner_geometry.cpp) varies side, layout, interpolation, transform and candidate size. On a Mac, restoring the 128 transformed pictures to native size gave 42 correct results, 36 wrong and 50 blanks with the parser and score filter alone. With the additional checks there were 15 correct, zero wrong and 113 blanks. These are synthetic regressions on a small set of shapes. They cannot establish accuracy on real roads. Automatic resizing remains disabled.

The [P6 inspector](BANNER_EVIDENCE.md) can check single file dimensions privately. Next evidence should come from a permitted native-size source with known layout, monotonic timing, independent route state and safe handback. Validate on a separate bench before any vehicle work. A private development transfer does not prove that the head unit can be recovered. The Mac guard has no authority over iDrive boot.

See [source pins and licenses](../SOURCES.md) for noncommercial terms, required notices and separate artwork and typeface credits.
