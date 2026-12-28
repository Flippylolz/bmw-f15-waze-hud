# Waze behind Spotify on a 1280 × 200 display

**Hidden Stop and restart worked on the simulator.** We saw the card clear and return with a different following turn. We have yet to see the first maneuver or its distance change within one uninterrupted hidden trip. Nothing was installed on the car.

## What appeared on 28 December 2026

The phone was connected to Apple's CarPlay Simulator on a Mac. The main screen was 800 × 480. One instrument display was configured at 1280 × 200. Appearance stayed automatic. This run showed the dark map. The test used two disposable routes. It did not require a moving vehicle, a shared recording or a change to route sharing.

| Action | Main CarPlay window | Separate Instruction Card |
| --- | --- | --- |
| First route | Full-screen Waze | Right in 40 m, then right |
| Switch to Spotify | Spotify for about one minute | Both instructions remained visible across repeated checks |
| Stop from the phone | Spotify remained open | Both instructions disappeared. The card stayed empty on repeat checks |
| Start another route from the phone | Spotify remained open | Right in 40 m, then **left** |
| End the second test after reopening the simulator | Stop in Waze, then Dashboard | The main Dashboard returned to Search. This last check was a visible cancellation |

The secondary display was still set to **Instruction Card** during the empty interval. The change to the following turn after a blank distinguishes the second route from a frozen first picture. It cannot certify a countdown. A temporary Waze notification over Spotify was excluded as a source. The first attempted check after Stop was inconclusive. The next valid check was blank. Manual checks cannot establish exact latency or exclude short flashes.

The separate **Navigation** panel said **No active navigation** even when Waze was visibly guiding. Earlier comparisons used that panel and saw no cluster content. The cluster's **Content** menu was initially set to **None** in this run. Selecting a display size alone did not request the instruction picture. [Apple describes independent content choices for secondary displays](https://developer.apple.com/videos/play/wwdc2019/252/?time=174). [Waze describes cluster support on compatible vehicles](https://support.google.com/waze/answer/9123774?hl=en).

## How to repeat it while parked

1. In CarPlay Simulator select the saved **F15 Waze Card 1280x200** configuration or an equivalent 800 × 480 main display with a single 1280 × 200 secondary display. Use the original dimensions, regardless of the window's on-screen size.
2. In **Instrument Cluster 1**, open the content selector. It can look like a crossed circle. Select **Instruction Card**. Recheck after reconnecting. The bent arrow on the main toolbar opens a different panel.
3. Leave automatic appearance and the phone's sharing settings alone. Start a disposable route. Compare the first turn and distance with the main map. Keep a second turn separate. Never infer a maneuver from the map's shape.
4. Switch to Spotify. While it stays in front, check a change to the **current** maneuver or distance against an independent reference. A static parked result can be normal. Record it as unverified. Do not drive to force an update.
5. If the phone allows it, end guidance there and look for withdrawal while Spotify remains in front. Recheck before another route starts. When testing a restart, require fresh agreement and never reuse a previous route's picture. End the last test and restore the original preset.
6. Record each output separately in the [parked worksheet](parked.html). On a BMW display also compare speed, signs and the steering-wheel media list using the same audio source. Check the [factory display requirements](TARGET_READINESS.md#factory-media-and-long-idle). Do not save maps, locations, phone details or third-party content. If switching foreground apps, note when the change first appeared.

## What the software can use

The [portable receiver](BACKGROUND.md) accepts authorized current reports. It can also check an original dark luma plane against independent direction and distance data. This run was a visual check by an operator. No original 1280 × 200 planes, measured capture times or CarPlay data events were supplied to the reader. A shared, scaled screenshot would not qualify. The selected-window Mac reviewer reads the main display only.

A new synthetic layout places a centered icon beside the first line of text on black. The [reader](../src/f15_instruction_reader.c) identifies the layout before decoding. It does not try another text origin if a digit fails. [Tests](../tests/background.c) cover a blank between routes, a changed second turn with the same first cue, an old ticket after restart and bright marks on two labels. Only the current instruction is eligible. A wrong or absent independent report withdraws it.

### When the card is hard to read

An obstruction across a U-turn once made the arch look like the opposite ordinary turn. The reader now checks both wings of the arrowhead against the visible tip and the full height of the shaft. A short U-turn needs its own inward curve. The new distance checks also distinguish an inset 3 from some damaged 8s. The supported metre mark here is Latin `m`. The language of BMW's menus tells us nothing about the phone's unit mark.

The [damage and compression checks](VERIFICATION.md#damaged-instruction-cards) show why a black card with a legible arrow can still go blank. Repeated pictures alone cannot authorize a turn. In the background tests, disagreement clears only our guidance, including an already visible cue. BMW keeps its own speed and sign areas.

## What still blocks the X5

The intended extension would keep BMW's six tiles, factory navigation, car status, controls, speed and road signs. The My Vehicle location is a browser prototype. An extension can still affect startup and display ownership. The [upstream comparison](UPSTREAMS.md) explains the different approaches. There is no verified iDrive installer here and no basis for a firmware flash.

The [vehicle requirements](TARGET_READINESS.md#protect-bmw-speed-and-road-signs) include an authorized source on the fitted NBT Evo, an independently verified display monitor, a compatible package, timed physical handoff and recovery on matching hardware, and [independent backups](BACKUPS.md). The simulator cannot establish any of these.
