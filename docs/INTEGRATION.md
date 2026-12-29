# From the Mac receiver to an F15

**The Mac bench works without a car. Vehicle installation remains blocked.** [The desktop build](BENCH_INSTALL.md) cannot be run on an NBT Evo. Nothing here changes the BMW main menu, factory navigation, DME calibration or fault memory.

## What the tests can establish

| Boundary | Evidence on a Mac | Still needed for a real car |
| --- | --- | --- |
| Navigation source | [The receiver](RECEIVER.md) accepts fragmented input, demands a separate active Waze observation and rejects stale or inconsistent reports. Its [paired mode](RECEIVER.md#paired-secondary-pictures) requires identical output from two advancing secondary captures with renewed route and display observations. | A supported session owner that can supply this evidence and the secondary stream together. |
| Explicit turns while Waze is hidden | The [semantic SDK](WAZE_F15.md#check-a-maneuver-without-a-visible-banner) accepts independent, advancing observations. The [consumer](WAZE_F15.md#check-final-ownership-before-display) checks the original deadline, step, destination and ownership again after queueing. | A supported provider supplying these reports and a display service able to enforce expiry even if the application stops. |
| Standard Mac reviewer | The [30-second phone check](WAZE_SESSION.md) confirmed visible full-screen and split turns in the dark. Spotify covered the map for about ten seconds. The reminder aged without a distance. [Generated controls](WINDOW_REVIEW.md#switching-apps-and-stopping-waze) test withdrawal after Stop. | Repeat across layouts, cancellations and lighting changes. Independently validate a fresh maneuver while hidden. The simulator cannot authorize a route or vehicle output. |
| [Independent Waze updates](BACKGROUND.md) | The portable subscription accepts fresh reports while another app occupies the center screen. A separate dark instruction picture also requires matching independent turn and distance data. | Verify that the installed receiver exposes a changing source, its active step, Stop events and an independent monitor. The simulator Navigation panel did not confirm a Waze maneuver. |
| Visible Waze banner | [The local receiver](BANNER_STREAM.md) accepts original center pictures, checks ordinary turns and U-turns in either direction and clears on expiry. | A permitted source of native-size pictures with independent guidance, visibility, timing and priority events. [Single reference crops](BANNER_EVIDENCE.md) cannot confirm a pair. |
| Startup | A supervised Mac launch records failures. The [startup simulator](STARTUP_MODEL.md) compares beta.7 with v1.1.0, including 6WA in the later release. | Identify the installed launcher. Prove failed-start containment and independent restoration on a matching bench. |
| Decoder | [VideoToolbox](MAC_DECODER.md) decodes generated H.264. The C interface can also consume full-range I420 with independent plane sizes. | Actual provider dimensions, layout, timing, codec profile, range and color matrix. A target decoder built for a supported runtime. |
| Display | The [host](CARPLAY_HOST.md) sends a 286 × 150 turn to a simulated F15 surface. The actual upstream [ownership policy](RECEIVER.md#who-owns-the-display) selects the winner from synthetic claims. A timer withdraws expired images. | Verified cluster family and display generation, physical arbitration with atomic priority and evidence of legible output without flicker or warning interference. |
| BMW controls | The [cockpit](COCKPIT.md#main-menu) simulates all six tiles and the proposed My Vehicle entries. Browsing status and maps keeps Waze active. Starting BMW guidance ends the demo route. | A supported entry point on the host. Verify the six existing tiles, Vehicle status, BMW maps, MENU, Back, warning priority and unmodified behavior after a restart. |
| Deployment | A versioned Mac package can be installed, checked, switched and removed locally. C99, C++98 and ownership tests also [run on 32-bit ARM Linux](VERIFICATION.md#arm-compatibility). | Supported vehicle runtime, matching binary and loader, exact component inventory, recovery method and a successful matching hardware bench test. |

The [My Vehicle study](MY_VEHICLE.md) covers the N18032I reference, menu evidence, read-only host and remaining checks. A working menu entry establishes neither the presence of a live Waze feed nor the ability to send to a physical display.

## Check the source before touching the car

Start with the [Mac window review](WINDOW_REVIEW.md). It can check whether a visible Waze card produces the expected candidate without connecting to a vehicle. Confirm the full-screen and Dashboard layouts independently. A correct visual match cannot establish who owns guidance. Do not copy a window, guessed priority or locally invented observation into a route session.

For a center screen, the [banner provider](BANNER_PROVIDER.md) handles original padded pictures, partial writes and immediate withdrawal. It requires a distinct authorized caller that knows which app owns navigation, what the screen shows, when the route was observed and when BMW needs the display back. No car connection can supply those facts from a saved software image.

The [provider session](PROVIDER.md) coordinates the [C pipe interfaces](PIPE_SDK.md) for a caller with an independent route observation, screen readback and authorized frame callback. The installed Mac test connects a C99 or C++98 caller to a real receiver process. It sends generated pictures and checks cancellation and handback. An independent display timer must still withdraw an expired picture if the caller stops running.

The [backup check](PREFLIGHT.md) compares saved settings and menu evidence locally. Its center-screen options help size the preview. Only an active session can report the negotiated secondary screen. A successful backup check never supplies a route observation or enables a vehicle install.

### Does guidance last through the turn?

An [F15 6WA report](https://github.com/st1ng/nbtevo-carplay-advanced/issues/92) describes intermittent arrows and guidance disappearing near 0.2 miles (about 320 metres). It does not identify a confirmed Waze bitmap feed. A [separate F32 report](https://github.com/st1ng/nbtevo-carplay-advanced/issues/93) describes Apple Maps on the windshield only. Neither establishes that the same symptoms or capabilities apply to this project.

The [live pipe test](../tests/receiver_checks.py) keeps one synthetic route active for more than two expiration windows. It checks every returned image at 450, 250 and 50 metres, then at 180 metres for the next turn. Repeated content needs genuinely new captures. Fresh screen observations without fresh images must still clear stale guidance.

On a supported bench, log the center display, instrument cluster and windshield separately. Compare the first visible arrow, visibility near 320 metres, the last cue before the turn, the next turn and cancellation. Record only distances, timing and outcomes. If a cue disappears, distinguish a missing source observation, a missing frame, a blank crop and an authorized display takeover before changing anything.

Use the [offline guidance worksheet](handover.html) to review existing bench notes. Try **Every other turn**, **Source gap** or **Stale Waze cue**. Each example replaces the current observations and keeps its synthetic label through edits. Choose **Clear all** for a blank sheet. An unconfirmed input makes all three outputs unverified for that checkpoint. The worksheet records no addresses, accepts no files and sends nothing. Copy the fixed-choice summary before closing the page if needed.

#### What the original NBT tests tell us

[Metsavend's PR #73](https://github.com/valinet/nbt-aacp/pull/73) describes F11 tests using Android Auto. Its [closing comment](https://github.com/valinet/nbt-aacp/pull/73#issuecomment-7904411290) points to smaller changes on `test/next`. That project [targets original NBT and excludes NBT Evo](https://github.com/valinet/nbt-aacp/blob/5901f8ab0b8003be440c535c5c7e2a608d59cdee/README.md#L88). The worksheet uses those reports to select observations. It includes no upstream code or vehicle interface.

| Checkpoint | Reason to look | Interpretation |
| --- | --- | --- |
| Left, left, right, right | Some [6WA layouts on original NBT](https://github.com/valinet/nbt-aacp/blob/5901f8ab0b8003be440c535c5c7e2a608d59cdee/docs/CLUSTER-GUIDANCE.md#L18-L23) missed every other arrow. [F15 testing in #10](https://github.com/valinet/nbt-aacp/pull/10) used Apple Maps over CarPlay. | Look for alternating matches and blanks across four consecutive, confirmed turns. A direction-specific loss gives a different pattern. Four rows cannot establish the cause. |
| 320 m, 301 m, 300 m, 50 m | The F15 report above mentions 0.2 miles. Separately, [#129](https://github.com/valinet/nbt-aacp/pull/129) introduced a [conditional lane view at 300 m](https://github.com/valinet/nbt-aacp/blob/5901f8ab0b8003be440c535c5c7e2a608d59cdee/src/android_auto/knob/nbt_cluster.cpp#L2435-L2439). | Review one approach. A predictable switch with independent lane data can be valid. This project has no live lane source. Leave a checkpoint unknown if the distance was never observed. |
| BMW takes over, then navigation ends | The source should change and old Waze output must disappear. | Confirm BMW guidance independently before scoring takeover. After cancellation the expected result is clear. A stale cue takes precedence over an alternating pattern. |

The [separate CarPlay reader in that branch](https://github.com/valinet/nbt-aacp/blob/5901f8ab0b8003be440c535c5c7e2a608d59cdee/docs/CLUSTER-GUIDANCE.md#L35-L47) requests a **1280 × 200** turn card and waits for 300 ms of stability. This is a timing interval, unrelated to the 300 m lane threshold. The [local secondary session](CARPLAY.md) expects 288 × 150 input for a 286 × 150 output. The [visible banner reader](WAZE_F15.md) expects 1440 × 540. A different shape needs independent evidence and validation. Resizing cannot establish the source, layout or ownership.

[Waze](https://support.google.com/waze/answer/9123774?hl=en) supports instrument cluster navigation on compatible vehicles. [Apple distinguishes additional video from guidance metadata](https://developer.apple.com/videos/play/wwdc2023/10150/?time=979). A center-screen map, a cluster map and a windshield guidance cue are separate results.

Apple’s [navigation metadata API](https://developer.apple.com/videos/play/wwdc2025/216/?time=988) and [route sharing](https://developer.apple.com/videos/play/wwdc2026/212/?time=822) let a navigation app supply its own information to supported vehicles. Neither documents a subscription to Waze from a different iPhone app. Vehicle-side CarPlay integration is part of [Apple’s MFi program](https://mfi.apple.com/en/how-it-works.html).

Google ended support for the [Waze Transport SDK](https://developers.google.com/waze/intro-transport) on November 1, 2026. Its proposed replacement, [Navigation Connect](https://developers.google.com/maps/documentation/navigation/connect/overview), excludes CarPlay. The next useful evidence is a supported interface from the owner of the actual CarPlay session.

The [reference reader](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/pipplayer.h#L4-L10) frames compressed pictures with a length. It supplies no trusted app identity, original capture time or independent screen receipt in those bytes. The SDK needs that evidence from the owner. Stop if the available integration can only repeat the requested settings. A raw camera image, a center-screen recording or a firmware dump cannot fill in the missing state.

### Optional phone check without ENET

The [27 December comparison](BACKGROUND.md#what-the-phone-sent) provides the baseline for the next run. Check whether a changed current instruction arrives while Spotify remains in front. Mark the result inconclusive if a change first appears after returning to Waze.

A developer with a compatible Mac and an iPhone can use [Apple’s CarPlay Simulator](https://developer.apple.com/documentation/carplay/testing-your-app-in-carplay-simulator) where available. Apple also describes the [Device Hub simulator and navigation diagnostics](https://developer.apple.com/videos/play/wwdc2026/212/?time=919). This optional observation is separate from the receiver. It does not expose a documented feed to this project.

1. Connect the phone to the Mac away from the car. Use a disposable route. Start with **Standard**. Start Apple Maps guidance, then check **Navigation** in the main toolbar. Look only for a current maneuver, changes in the distance or turn, and withdrawal after cancellation. End that route before repeating the same test with Waze, on the same phone and preset. Keep automatic appearance. The [Apple CarPlay guide, section on upcoming maneuvers](https://developer.apple.com/download/files/CarPlay-Developer-Guide.pdf#page=64) describes this panel.
2. While guidance is active switch from the split Dashboard to the full map, back to Dashboard and then to the app grid. A maneuver on the main screen does not prove that the separate panel updates when the app is hidden. An unchanged value at rest proves neither freshness nor a fault. Record a change only when independently observable. Do not test by driving.
3. **Standard Instrument Cluster** separately checks app-drawn cluster content. **Standard Navigation** is a third, optional route-sharing preset. An available route, a visible map and live maneuver data are different results. A preset change can reconnect the phone, so start a fresh test on each preset. Keep the toolbar panel and secondary display out of the [window picker](WINDOW_REVIEW.md). Do not export route data.
4. Keep only the versions, dimensions and yes/no/unknown outcomes privately. If the control is blank too, the comparison is inconclusive. If only the control works, Waze metadata remains unverified for that setup. Even a changing Waze result requires an approved vehicle-side provider and matching bench proof. [Waze documents compatible cluster displays](https://support.google.com/waze/answer/9123774?hl=en) without establishing this F15's compatibility.

## When ENET would help

**Leave the cable disconnected for builds, package tests and backup-copy comparisons.** Use [the backup guide](BACKUPS.md) and [copy checker](BACKUP_CHECK.md) before considering any modification. [BimmerCode](https://bimmercode.app/manual/) saves control-unit coding. A coding export cannot establish recovery of a previously modified head unit. Verify the scope of any installer backup, the original components and a recovery path if the unit will not start.

Review existing records first. If important facts are missing, the next useful vehicle session is a separately agreed, parked, **read-only inventory** using a supported method. The objective is to confirm the installed head unit and integration level, actual cluster family (6WA, 6WB or other), HUD configuration and current CarPlay provider or previous modifications. A navigation version screen identifies a software label. It cannot establish all of these facts.

A working cable proves neither display ownership nor live Waze availability. Even [opening a clusterhud client](https://github.com/st1ng/clusterhud-service/blob/8612291355d261c68046d39f2ff68f2c89c2790c/docs/INTEGRATION.md#L295-L303) can launch its service. Keep it out of read-only checks. Do not start a component, change coding or stage a package to determine what is installed.

## What blocks a vehicle installer

Use the [modified F15 recovery guide](VEHICLE_RECOVERY.md) to identify existing software, review each proposed change and agree on a return to the previous state. The [provider kit](BACKGROUND_KIT.md) includes an independent release selector. It assumes verified staged packages, durable storage and a provider with its own way to recover when the main system is unavailable.

The [Mac trial](BENCH_INSTALL.md#try-a-build-before-selecting-it) can identify a bad package before an upgrade. It cannot observe an iDrive restart. Before any vehicle work, a matching hardware bench needs to demonstrate safe startup, withdrawal on loss of the receiver and recovery even if the BMW menu never becomes available.

### Upstream installer notes reviewed on 22 December 2026

| Published change | Relevance to this build |
| --- | --- |
| [CarPlay Advanced beta.19](https://github.com/st1ng/nbtevo-carplay-advanced/releases/tag/v2.0.0-beta.19) and [rc.1](https://github.com/st1ng/nbtevo-carplay-advanced/releases/tag/v2.0.0-rc.1) | The release candidate warns that earlier turn-by-turn-only installations lacked restart-loop protection. This project retains selected beta source files. It distributes neither vehicle installer. The notice cannot identify what a particular car runs. |
| [iDriveDeck installer 0.8.1](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.8.1) | The maintainer withdrew 0.8.0 and omitted HUD-Deck from 0.8.1. Extended Evo guidance and cluster maps still await vehicle validation. Our pinned test menu only exercises desktop callbacks. |
| [clusterhud-service 0.5.21](https://github.com/st1ng/clusterhud-service/releases/tag/v0.5.21) | Changes for other displays do not verify Waze on an F15 windshield. See the [version and notice check](UPSTREAMS.md#display-service-review). |

### Matching the actual target

The [reviewed iDriveDeck build](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/BUILD.md#L15-L40) uses a QNX development environment and an older target compiler. A C++98 client can call our C interface on a Mac. That does not establish a matching C++ runtime, loader or display provider on BMW hardware. The [reviewed iDriveDeck installer](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/tools/desktop-installer/carplay.go#L16) also pins a different CarPlay release from [this project’s beta](../SOURCES.md). Determine which component already owns CarPlay before considering a change.

On matching bench hardware, independently validate cold startup, normal BMW menu access, a real Waze route, warning priority, cancelled guidance, factory takeover, loss of feed, reconnection, power cycling and full rollback. The [F15 criteria](VEHICLE_FEATURES.md) require evidence on the actual target before declaring support. No vehicle flash time is available. The final supported method may not require a firmware flash.
