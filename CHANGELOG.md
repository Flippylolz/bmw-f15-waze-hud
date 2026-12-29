# Change log

## Standalone Arm libraries · 2026-12-29

- Exercise [delayed display decisions](docs/VERIFICATION.md#delay-before-presentation) in CI, including cancellation, BMW warnings and the original expiry boundary. Run local SDK checks [after the Mac banner handback](docs/BANNER_STREAM.md#run-the-synthetic-test) to prevent a false startup timeout.
- Exercise [independent loading and unloading](docs/VERIFICATION.md#load-and-release-each-library) from an isolated Arm Linux test caller. Check the exact source revision and require a separate recovery decision after guidance closes. Include the same client in the Arm kit and support a [QNX link check](docs/ARM.md#test-a-client-that-starts-with-neither-library) without either F15 library on the link line.
- Parallelize independent build and coverage tasks. Keep the live pipe suite serial, pace 14 frames against one clock and report relative observation ages on failure. Keep the same deadlines and 100% gates.
- Bound the [Mac handback reply](docs/RECEIVER.md#timing-output-and-failures) from the end of decoder shutdown, keeping the original event expiry. Distinguish failed picture and handback I/O in [synthetic test reports](docs/BENCH_INSTALL.md#if-playback-stops).
- Build the [guidance and recovery pair](docs/ARM.md) with Clang and LLD. Generate distance lettering on the host. Require exact public functions, 4 KiB segment alignment and no runtime imports or relocations.
- Rebuild the [Arm bench ZIP](docs/ARM.md#build-and-verify) in isolation. Keep the standard kit source-only. Reject replaced, swapped and extra payloads, even with recalculated internal checksums.
- Compare every channel of 6,000 cards in an Arm Linux process using each of three inputs. Cover a simulated countdown, cancellation and repeated image disagreements. Hand off six selection records to a second process without the candidate. Verify lost acknowledgments, permission checks, rollback and stale requests.
- Rehearse [134 process interruptions](docs/VERIFICATION.md#process-exits-during-a-change) during selection and rollback. Check the full saved record and reject stale retries even when guidance is absent.
- Add [QNX compiler driver settings](docs/ARM.md#route-options-through-qcc) for all four provider checks. Test the command layout for GCC and `qcc` without treating a dry run as target qualification.
- Compare both libraries to a [checksum-verified private export](docs/ARM_PROFILE.md#compare-a-private-reference) without running its contents. Add joint and recovery-only QNX provider link tests. Hardware, supported installation and recovery remain open.

## Arm provider build · 2026-12-29

- Check [object files separately from final links](docs/BACKGROUND_KIT.md#check-a-provider-toolchain) and verify alignment inside provider adapters. Reject incompatible instruction attributes in the conservative Arm build.
- Bind a supervised trial to a [confirmed selection](docs/BACKGROUND_KIT.md#bind-a-supervised-trial-to-a-verified-selection). Reject a missing acknowledgement even when the saved marker looks correct. Preserve the original review identity on authorized restoration.
- Build the reader, supervised display and inactive selector with GNU 4.4.2 on ARM Linux. [Compare every pixel](docs/BACKGROUND_KIT.md#compare-every-turn-pixel) from both portable clients with the full renderer. QNX and physical recovery remain open.

## F15 recovery and provider testing · 2026-12-29

- Compare [proposed file changes](docs/PREFLIGHT.md#compare-proposed-file-changes) with the original archive records. Check a [separate copy](docs/RECOVERY_COPY.md) even when the originals are unavailable.
- Add an [inactive release selector and supervised display callbacks](docs/BACKGROUND_KIT.md). Test interrupted switches, failed dependencies, competing updates and loss of display priority. Extend both C99 and C++98 ARM checks.
- Compare [Arm build attributes](docs/ARM_PROFILE.md) from verified archives and generated clients. Exercise C++98 callbacks against all three libraries and keep the Linux calling conventions separate.
- Report runtime loader counts without printing private paths. Retain the original menu tests and add an optional [iDriveDeck 0.8.1 fixture](docs/DECK_VIEW.md).
- Document [what a workshop needs to establish](docs/VEHICLE_RECOVERY.md) before using a cable. Vehicle installation remains blocked.

## Mac upgrade and recovery rehearsal · 2026-12-28

- Added a [disposable rehearsal](docs/BENCH_INSTALL.md#rehearse-an-upgrade-and-rollback) that verifies playback before and after the switch and again after rollback. The optional [original archive check](docs/PREFLIGHT.md#compare-the-three-original-zips) compares the private transfer with Core, Layouts and Theme.
- Stage copies outside the active installation, detach a build before erasing it, report when the requested build is absent and check the active digest during `rollback-from`. Added [abrupt-exit tests](docs/VERIFICATION.md#mac-recovery-rehearsal).
- Compared [sukhk527 and st1ng](docs/INSTALLER_COMPARISON.md). The Mac kit leaves iDrive unchanged. On-car startup, activation recovery and windshield output remain unverified.

## BMW media and guidance handoff · 2026-12-28

- Added the factory steering-wheel media list to the offline windshield and instrument cluster checks. The [worksheet](docs/parked.html) covers 693,360 combinations. Missing speed, signs or list evidence prevents a positive comparison.
- Verified 12 new [simulated handoffs](docs/TARGET_READINESS.md#factory-media-and-long-idle) after another BMW display owner takes priority. A warning or missing factory visibility still withdraws guidance when the same cue returns after a long idle.
- Reviewed [two F15 reports](docs/UPSTREAMS.md#f15-display-reports), the HUD Plus 6WB trial and the original NBT prerelease. No change to the vehicle, installed audio or upstream channel.

## Damaged arrows and overlapping distances · 2026-12-28

- Fixed an offline reader error that could turn a partly hidden U-turn into an ordinary turn in the opposite direction. Both arrowhead wings must extend past the shaft and tip.
- Added a short curved U-turn and a second shape of 3 on centered black cards. Reject crowded loops in an 8. The [regression checks](docs/VERIFICATION.md#damaged-instruction-cards) include a pair of distance labels that could otherwise look like 880 m.
- Retained the requirement for independent, current confirmation of the maneuver and distance. Uncertainty withdraws the optional cue. BMW retains speed, signs and priority. This is a portable reader change with no vehicle installer.

## Independent checks for both picture areas · 2026-12-28

- Require separate, current measurements of both picture areas on the simulated F15 windshield. An absent, resized, replaced or duplicated area withdraws the optional turn. The speed and traffic sign reservations remain independently required.
- Added 512 initial combinations, 72 changes on receipt, timer or handoff, and 192 delayed presentation cases. [Recent reports](docs/UPSTREAMS.md#follow-up-on-28-december) concern different cars.
- Corrected the simulated host's response to a rejected display update. It now cancels local work without sending a cleanup command to a potentially reassigned area. The 416 denied cases check for subsequent writes through shutdown.
- Rebuild portable clients with the matching header and library. This changes their in-memory layout. There is no vehicle connection or automatic fallback.

## Read-only Mac recovery check · 2026-12-28

- Added [`switch-status`](docs/BENCH_INSTALL.md#identify-the-active-mac-build) to identify the active build after an upgrade or rollback while preserving the failed-start count. One local rollback returned `REFUSED` and the cause remains unknown. Repeated trials passed. Controlled failures before and after the selection changed showed why the message alone cannot identify the active build.
- A complete pending switch is reported separately. An unknown selection or an incomplete, altered or missing build gives no conclusion. This command never retries, clears a block or starts the receiver.

## Display service update for the F15 simulator · 2026-12-28

- Added `f15_background_recheck` to verify BMW speed and sign visibility again before a delayed picture appears. The simulated display leaves unrelated bars untouched through setup and removal. [256 handoff cases](docs/VERIFICATION.md) include late cancellation, priority changes and a sign area that moves. The test service also refuses conflicting saved bar, text and buffer assignments.
- Ported the [F15 host patch](docs/UPSTREAMS.md#display-service-review) to clusterhud 0.5.21. The simulator checks the selected profile before interpreting a bitmap. Another profile can have the same size and format.
- Yield to overlays and request an exclusive bitmap where supported. Preserve the F15's single-segment limit and check display ownership during late replies and withdrawal.
- Cancel queued simulated switches on withdrawal. Require exact replies, expire the previous card during a stalled replacement, and stop using the test connection if a reply can no longer be attributed to one picture. Added dedicated regressions for handoff, claim changes and delayed responses.
- Check 24 combinations of speed-limit sign changes and warning priority while an arrow is visible and its replacement is pending. Ending the warning cannot bring the old picture back.
- Distribute the complete upstream contributor notice in the source checkout, cockpit and Mac bench kit. There is no vehicle transport or installation change in this update.

## Independent Instruction Card and BMW display protection · 2026-12-28

- The [phone check](docs/INSTRUCTION_CARD.md) observed Waze Stop and restart behind Spotify in the simulator. The next turn changed. Current-turn progress within one trip is still unverified.
- Both background input paths now require fresh, independent evidence of [BMW speed and sign visibility](docs/TARGET_READINESS.md#protect-bmw-speed-and-road-signs). Unknown, overlapping or shifted areas withdraw the optional cue. Rebuild consumers of the changed public structures.
- The [portable kit](docs/BACKGROUND_KIT.md) recognizes a third dark layout. New regressions cover bright marks, the changed following turn and an old callback after Stop. The raw reader remains diagnostic.
- The [worksheet](docs/parked.html) records four outputs independently. Its checks distinguish a restart from a change during one trip.
- [HUD Plus 1.1.0](docs/UPSTREAMS.md) updates the reference revision and contributor notice. The selected files are unchanged. CarPlay stays on its beta channel.

## Testing a second Waze source · 2026-12-27

- The [windshield monitor](docs/TARGET_READINESS.md#recheck-the-layout-after-startup) checks the selected display on every input, timer and handoff. A changed layout withdraws a visible cue and any queued replacement. The simulated F15 compares both subscriptions over 6,000 turns.
- The [supervised trial](docs/PILOT.md) requires an external host to verify the exact package and spend one authorization before opening the subscription. The [process test](docs/VERIFICATION.md#one-use-trial) exercises interruption, revocation and competing starts. A vehicle launcher still needs separate verification.
- The [parked worksheet](docs/parked.html) keeps windshield, instrument cluster and simulator observations separate. It runs locally and stores no route data.
- The [phone comparison](docs/BACKGROUND.md) separates updates under Spotify from changes first seen on return. A visible Waze Stop now has a regression covering all 16 observed groups in both generated appearances.
- The [background library](src/f15_background.h) accepts authorized current maneuvers without using the foreground window. A separate instruction picture requires matching independent direction and distance. It clears on loss of authority and rechecks the owner after queuing. Tests cover 4,893 complete digit erasures. Its alternate-screen input is experimental.
- The [source kit](docs/BACKGROUND_KIT.md) packages the reader, C99 and C++98 clients and a [portable renderer](docs/PORTABLE_TURNS.md) separately from the Mac apps. Vehicle support still requires an authorized live provider, target runtime, proof of display ownership and recovery on matching hardware.
- [The upstream review](docs/UPSTREAMS.md) records new evidence on display layouts and protects the local F15 changes and notices during dependency updates.

## Partially covered distances in the Standard simulator · 2026-12-26

- The [Mac test runner](docs/VERIFICATION.md#coverage-gate) reports elapsed time per window test. The two largest instrumented tests can use more of the same five-minute allowance. Guidance deadlines are unchanged.
- The Mac reviewer checks the positions of strokes and loops before showing a distance. It withholds ambiguous digits. The separate 1440 × 540 reader is unchanged.
- In the [generated comparison](docs/VERIFICATION.md#partially-covered-distances), the stricter reader avoided 139 wrong confirmations and returned 3,440 fewer exact readings on damaged labels. The [stationary iPhone results](docs/WINDOW_REVIEW.md#stationary-iphone-check) apply to the earlier reader. No vehicle package is included.

## Standard Dashboard, U-turns and display handoff · 2026-12-26

This is a local Mac and bench candidate. No vehicle release is included.

- The [24-second demo](docs/WINDOW_REVIEW.md#replay-automatic-day-and-night) includes dark Dashboard and full-screen U-turns. Standard now checks explicit widget cards and rejects mixed layouts. All simulator sessions require a fixed unit group, including manual crops. The table after Stop groups redacted readings, delays, blanks and reminders. It stays in memory.
- The Standard reader also checks for a partially visible competing Dashboard arrow during a switch. This can only hide a full-screen cue. A severely obscured incoming card can still leave an older cue visible.
- The reviewer distinguishes stream and session interruptions without retaining error text. It checks the selected window’s owner before capture. The signed synthetic companion is bound to the reviewer by its code hashes. Offline demos need macOS 14 or newer. Sharing requires 15.2 or newer.
- The [1440 × 540 reader](docs/WAZE_F15.md#u-turns-on-a-native-size-picture) also checks U-turns. It requires the complete downward point and bend to agree with the proposed side. Four generated undersized arrows returned an opposite side upstream and stay blank here.
- Narrowed acceptance for hidden decimals and first digits. Added [recognition stress tests](docs/VERIFICATION.md#recognition-stress-tests) and a separate control where damaged miles can look like metres. The [Mac banner SDK](docs/BANNER_PROVIDER.md) and [pair replay](docs/WAZE_F15.md#replay-two-recorded-samples) now accept an independently selected unit family. These modes reject a new route observation at or before the previous capture.
- Added [independent owner reports and display checks](docs/WAZE_F15.md#check-a-maneuver-without-a-visible-banner). Generated ordinary and U-turn pairs cover both sides and 1–1,500 m. The paired owner retires the source and consumer together on cancellation or loss of authority. A fresh route and display check is required after queueing. The simulated consumer withdraws after 1,200 ms even if the source stalls.
- Added a [manual comparison](docs/WINDOW_REVIEW.md#read-the-results) to the Standard review. Score complete time groups as correct, wrong, stale, expected blanks or misses. Unknown groups stay unrated.
- Added a [paired secondary receiver](docs/RECEIVER.md#paired-secondary-pictures) to the Mac bench. It waits for fresh observation evidence and byte-for-byte agreement, withdraws a changed picture, and runs an installed client test before a supervised switch. Single-picture diagnostics remain separate.
- Improved [Mac startup and rollback](docs/BENCH_INSTALL.md) with local signature checks, a lock covering preparation and supervised execution, and a way to abandon a verified staged switch. These protections apply to the Mac kit.

## Automatic appearance and Dashboard review · 2026-12-23

- Added an 18-second [day and night demo](docs/WINDOW_REVIEW.md#replay-automatic-day-and-night) that runs without sharing. Standard fills in the map area automatically. The native manual area remains available.
- Added [Test Standard](docs/WINDOW_REVIEW.md#test-standard-with-automatic-day-and-night) for the measured Apple simulator window. It recognizes ordinary full-screen arrows at two heights, checks a follow-up arrow independently and displays a limited Dashboard path shape.
- Separated Mac history from current turns. App switches hide the distance and next turn immediately while an amber reminder shows the age. Ending the stream clears all three.
- Added per-picture contrast measurements, day and night transition tests, masked input regions and separate messages for interrupted window streams. Vehicle output and the original native reader are unchanged.

## Waze window review and live input on the Mac · 2026-12-23

- Added the [Mac reviewer](docs/WINDOW_REVIEW.md) for a single window chosen with the macOS picker. Two generated turns are available without sharing a window. A separate synthetic window exercises the picker without a phone. Both apps support Apple silicon and Intel. The preview has no vehicle output.
- Added the [banner sender](docs/BANNER_PROVIDER.md) for an application with independent guidance and priority observations. Tested partial transfers, missing replies, expiry and immediate withdrawal against the local receiver.
- Added the sender, handover worksheet and startup rehearsal to [Mac kit format 6](docs/BENCH_INSTALL.md). The window picker stays separate. The kit can upgrade from and roll back to format 5.
- The [phone and vehicle checklist](docs/INTEGRATION.md) still requires live Waze evidence, supported display control and a verified recovery path. No iDrive update is included.

## Continuous Waze input on the Mac · 2026-12-22

- Added a [private stream](docs/BANNER_STREAM.md) for original 1440 × 540 BGRX pictures. It requires two agreeing observations, expires stale guidance and closes on cancellation, BMW priority, competing guidance or loss of permission.
- Added a format 5 [installed trial](docs/BENCH_INSTALL.md) that verifies full-screen and Dashboard pictures, timing and handback under the existing Mac startup guard. Verified formats 1–4 remain eligible for rollback.
- Split Mac playback timing failures into [diagnostic labels](docs/BENCH_INSTALL.md#if-playback-stops). The trial still stops at the original deadline and records no pictures, timestamps or file paths.
- Added a [P6 inspector](docs/BANNER_EVIDENCE.md) that keeps saved reference crops separate from fresh observations. Even matching dimensions in a transfer leave the live source unverified.
- Added an [offline startup model](docs/STARTUP_MODEL.md) of the standard beta.7 guidance-only guard. Both 6WA profiles lack that guard. No vehicle installation is included.
- Checked all four Dashboard positions and corrected a [damaged-label case](docs/WAZE_F15.md#check-dashboard-positions-and-damaged-labels) where a partially covered 100 m could become 10 m. Added tests for overlapping arrows and independent expiry during a layout switch.

## Waze banner and supervised Mac starts · 2026-12-22

- Combined ftojke’s [banner recognition](docs/WAZE_F15.md) with sukhk527’s F15 symbol geometry. Added two-picture confirmation, turn shape checks, distance validation, original lettering and a C99 interface. Only ordinary left and right turns are enabled. The [offline cockpit](docs/cockpit.html) includes a native result in the English and Russian views.
- Added [format 4 startup protection](docs/BENCH_INSTALL.md#supervised-starts-and-recovery), an installed card self-test and a private two-sample replay. Three interrupted or failed supervised starts block further launches. A successful handback without a picture leaves earlier failures intact.
- Kept the three existing release channels unchanged. The two extra source groups are pinned separately. See [source notices](SOURCES.md) for the noncommercial terms and artwork credits.
- Tested with generated inputs. Live iPhone input, physical HUD output, vehicle installation and head-unit boot recovery remain open.

## Native Mac picture input · 2026-12-22

- Added [CoreVideo NV12 conversion](docs/MAC_DECODER.md#native-mac-pictures) for an application with a secondary picture source. The sender and the VideoToolbox decoder share checks for size, range, matrix and row stride.
- Sent converted pictures through the Mac receiver and test menu. The installed trial checks each output byte before forwarding pictures with their original capture times. Direct I420 and H.264 remain supported.
- Clarified the separate archive, manifest and transfer checksums in the [installer guide](docs/BENCH_INSTALL.md). Live vehicle installation remains blocked.

## Try a Mac build before activation · 2026-12-22

- Added [temporary trials and guarded upgrades](docs/BENCH_INSTALL.md#try-a-build-before-selecting-it). Playback, file verification and cleanup must pass before a requested switch. A changed active version stops the switch.
- Tested loss of a receiver halfway through a new picture. The same read-only menu can resume with a fresh session and rejects late callbacks from the old one.
- Reduced the number of calls needed for sustained video. Kept the fragmentation tests and original deadlines. Added [redacted playback diagnostics](docs/BENCH_INSTALL.md#if-playback-stops) to identify the failing stage.
- Kept vehicle installation blocked. A Mac trial cannot verify iDrive startup or recovery.

## CarPlay provider and Mac installer · 2026-12-22

- Joined the existing pipe writer and reader in a [nonblocking C99 session](docs/PROVIDER.md). The session preserves original timestamps and withdraws its display immediately on takeover, expiry or disconnection. Tests use synthetic inputs.
- Connected provider status to the proposed [My Vehicle Waze row](docs/MY_VEHICLE.md). Reopening a hidden page requires a fresh picture.
- Added a [one-minute playback check](docs/BENCH_INSTALL.md#test-a-longer-route) for two sustained sessions, including 600 synthetic pictures, repeated screen observations and handback to BMW.
- Added an optional [private transfer check](docs/PREFLIGHT.md) and a combined self-test to the [format 3 Mac package](docs/BENCH_INSTALL.md). Preserved formats 1 and 2 and repaired interrupted removal.
- A supported source, physical display access, a compatible head-unit build and tested recovery remain open. No in-car installer is included.

## My Vehicle menu comparison · 2026-12-22

- Added the [Factory view](https://flippylolz.github.io/bmw-f15-waze-hud/#factory) with eight BMW labels, a six-row scrolling list, red selection bar and separate Home and Back buttons. English opens first. Russian is available in Menu language.
- Kept Vehicle status fifth and placed six proposed features after it in Demo and Read-only. **F15 features** brings all six into view. The proposal remains [unverified on a head unit](docs/MY_VEHICLE.md).
- Added offline browser checks for both ends of the list, mode changes, keyboard focus and short landscape windows.

## Independent My Vehicle pages · 2026-12-18

- Added a [read-only prototype](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype) beside the existing Demo. Six proposed entries share titles, order and targets with the original [English and Russian XML](hmi/my-vehicle/README.md).
- Added [direct display callbacks](docs/MY_VEHICLE.md), typed visibility handling, explicit reads, expiry, failure isolation and a scripted handoff between Waze and factory guidance. The browser and native tests use the same read-only code.
- Added an [offline reference comparison](docs/MENU_PROFILE.md) and a [parked menu worksheet](docs/MY_VEHICLE.md#parked-menu-worksheet) to the [backup checklist](docs/BACKUPS.md). Live menu registration and vehicle installation remain unverified.

## Six BMW tiles and My Vehicle · 2026-12-18

- The [preview](https://flippylolz.github.io/bmw-f15-waze-hud/) now opens the first of two BMW pages with **My Vehicle** highlighted. Swipe, use the arrows or select a page indicator. The original configurable tiles remain under **Shortcuts**.
- Added [My Vehicle](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle) with sample **Vehicle status** first and six feature entries below. Back returns to the row you opened. Opening a row only navigates.
- Added English and Russian to the BMW menus. The preview starts in English each time. Feature screens and simulator controls use English.
- Verified both languages, the six tiles, feature navigation and the standalone HTML download in Chrome. The preview runs entirely in the browser. No vehicle software changed.

## Mac provider, display reader and installed self-test · 2026-12-18

- Added [C99 and C++98 interfaces](docs/PIPE_SDK.md) for independent source observations, picture headers and incremental display updates. The reader retires expired images during partial input and accepts an independent command to revoke the preview.
- Added an [optional installed check](docs/BENCH_INSTALL.md#optional-test-on-your-mac) that sends synthetic I420 and H.264 through the Mac receiver. It checks six output images and their deadlines and exercises route end, BMW priority and competing guidance.
- The new package includes both interfaces. Its installer verifies and switches between the original and expanded inventories. The receiver protocol remains at version 1. Vehicle deployment and a live Waze source remain unverified.

## Display priority and 32-bit compatibility · 2026-12-18

- Added an optional [startup announcement](docs/RECEIVER.md#process-contract-version-1). A sender can wait for the local receiver before taking a fresh route observation. The original observation and picture deadlines remain in force.

- The [Mac receiver](docs/RECEIVER.md#who-owns-the-display) now uses the pinned clusterhud decision function with the F15 test profile. The preview waits for fresh content, yields to a competing maneuver or BMW navigation, and requires a new session to resume.
- Added [display ownership tests](tests/arbiter_compat.c) and [32-bit Linux checks](docs/VERIFICATION.md#arm-compatibility). CI links three portable programs. An optional local test runs all three in isolation. BMW hardware and the QNX runtime remain unverified.
- Recorded the SHA-256 of the upstream inventory inside each [Mac bench package](docs/BENCH_INSTALL.md).

## CarPlay receiver, Mac installation and BMW menu · 2026-12-18

- Added a [real-time desktop receiver](docs/RECEIVER.md), [C callback library](docs/CARPLAY_HOST.md) and [VideoToolbox decoder](docs/MAC_DECODER.md). A producer supplies observed Waze activity, screen configuration, capture times and pictures independently. Readers can request event-only or expiring BGRA output. The display is simulated.
- Added a [Mac package](docs/BENCH_INSTALL.md) with an exact file inventory, independent manifest digest, private activation, verification, rollback and removal. CI tests the installed binary and builds new clients against its headers and library.
- Added a [BMW menu demo](docs/COCKPIT.md#bmw-menu-and-factory-navigation) with vehicle status, map browsing, BMW guidance and return to CarPlay. The browser never accesses BMW services or live data.
- Documented [open integration work](docs/INTEGRATION.md). This release provides no direct iPhone connection, vehicle installer or firmware.

## Guidance while using iDrive menus · 2026-12-18

- Fixed a stale turn in the [decoded player](docs/FEATURES.md#decoded-video-and-player-callbacks). Callbacks from a different session or the centre screen now retire a visible or queued turn at its deadline. Factory navigation still takes priority.
- Fixed [delayed guidance](docs/CARPLAY.md#delayed-video) after a blank frame. The next valid turn can arrive from the decoder queue. An actual timeout or a failed submission still blocks older work. Unrelated or duplicate inputs cannot resubmit a pending arrow.
- Tested [read-only menus and CarPlay together](docs/DECK_VIEW.md#menu-and-guidance-on-one-clock) with one clock, a simulated HUD and the pinned iDriveDeck test framework. No phone or car connection is involved.

## Private Waze sequence review · 2026-12-18

- Added [Open file](docs/COCKPIT.md#review-a-clip) with a five-frame example and local I420 review. Step forward or back, compare both pictures and drop the file without a server.
- Label expected turns with the HUD hidden, jump between differences and export your labels for the [continuous route check](docs/ROUTE_CHECK.md).
- The [native and WebAssembly interface](docs/CLIP_ABI.md) accepts one decoded frame at a time. Tests cover seek order, erased working buffers, malformed input, rapid screen changes and failed rereads. This path does not open a phone connection or a physical display.

## Split screen and eight favorites · 2026-12-17

- Added [Options](docs/COCKPIT.md#split-screen-and-favorites) for the map, turn arrow, compact guidance and eight view-only shortcuts. The next distinct demo turn appears on the centre display. The shortcuts never submit a request.
- Starting factory guidance now ends the simulated trip, clears imported pixels and blocks new steps until handback. Releasing the display leaves it empty until fresh guidance arrives.
- The [CarPlay adapter](docs/CARPLAY.md) also checks for queued ownership changes immediately before claiming, submitting or releasing a simulated HUD area. Physical display arbitration still needs hardware evidence.


## Waze card checks and app visibility · 2026-12-17

- [Turn filtering](docs/FEATURES.md) now rejects damaged banners and incomplete symbol patterns in the synthetic F15 layout. A fresh blank map clears the HUD without treating a healthy decoder as stalled.
- [Route checks](docs/ROUTE_CHECK.md) can compare individual foreground pixels against an independent sequence of reviewed HUD frames. The original visibility-only check remains available.
- Added an [app session](docs/DECK_VIEW.md) for the read-only menu bridge. Tested visibility, hidden clicks, repeated entry and finalization with the pinned iDriveDeck test framework. No installer or vehicle transport is included.

## Three-tile cockpit · 2026-12-17

- Added the [main menu](https://flippylolz.github.io/bmw-f15-waze-hud/#menu) with three rearrangeable tiles, keyboard navigation, a local clock and a summary of the new controls. Tile order stays in the current session.
- Added a direct return to the current demo turn, red focus indicators and a back chevron. Private images and imported fault details stay off the menu.
- Documented [what fits an F15 from newer BMW systems](docs/NEWER_IDRIVE.md). These changes affect the browser preview only.

## Private offline checks and screen confirmation · 2026-12-17

- Added [backup comparison](docs/BACKUP_CHECK.md), [labelled turn replay](docs/ROUTE_CHECK.md) and [native menu replay](docs/MENU_REPLAY.md). Tests use synthetic inputs only.
- Changed the [secondary display provider](docs/CARPLAY.md#confirming-the-active-screen) to require independent screen readback. An older binding without this callback fails closed. The adapter checks the session and geometry again before a queued retry.
- Kept installation and vehicle transport outside this release. These checks do not establish that a head unit can be restored or that a turn reached the windshield.

## Public cockpit preview · 2026-12-17

- Added [Driver view](https://flippylolz.github.io/bmw-f15-waze-hud/) with an illustrated F15 cluster, windshield and center display. **Compare** keeps the same turn card or private PNG in view.
- Added **Save offline** to the hosted page. The download contains the clean, self-contained [simulator](docs/COCKPIT.md) from this repository.
- Added [GitHub Pages publishing](docs/VERIFICATION.md#github-pages) after coverage and change scanning on the protected main branch.

## Failure handling and ID6 display integration · 2026-12-17

- Added [local recovery reports](docs/RECOVERY.md) to the browser and both desktop commands. Reports include a source build ID and a fixed set of fields. Browser recovery offers download, copy and deletion.
- Added failure callbacks to the [CarPlay adapter](docs/CARPLAY.md) and [native interface](docs/NATIVE_HOST.md). ABI 2 requires rebuilding callers. An unexpected provider exception stops the session and prevents replay.
- Added a [read-only iDriveDeck bridge](docs/DECK_VIEW.md), an independent C++98 caller and a compatibility test using hash-verified public HMI test files.
- Added CI checks for actual Chrome restarts, blocked storage, interrupted confirmations, throwing providers, failed output and preservation of the previous log.

## CarPlay sessions and iDrive controls · 2026-12-17

- Added the [offline cockpit](docs/COCKPIT.md), with local PNG conversion, five scenarios, read-only pasted engine reports and an exportable synthetic pre-clear report.
- Added the [CarPlay session adapter](docs/CARPLAY.md), secondary video negotiation, compressed and decoded input, factory handover, keyframe requests and continuous [I420 replay](docs/REPLAY.md).
- Implemented all 13 [mode choices](docs/CONTROLS.md) with capability checks, expiring prompts, acknowledgement handling and separate verification.
- Added the [engine fault workflow](docs/FAULTS.md), durable archive contract, stale-ticket protection, cancellation and post-clear reread. No vehicle provider is bundled.
- Mapped [iDrive menu actions](docs/IDRIVE.md) to a [C-compatible host interface](docs/NATIVE_HOST.md). Added permission and readback tests, a reproducible WebAssembly build, native pixel comparisons and complete coverage checks for the new code.

## Required change scanning · 2026-12-17

- Added four CodeQL security analyses and [a mandatory change scan](docs/VERIFICATION.md#change-scan) for PRs. Missing reports, findings and skipped scans fail the gate.
- Bound automatic refreshes to the expected GitHub repository, bot, protected base, workflow ID and exact tested commit. Added independent tree reconstruction on a read-only runner. Labels are ignored.
- Added tests for forged labels and identities, extra files, changed file modes and changed heads. Replaced regex-based script extraction with an HTML parser and restricted file creation in the simulator.

## Upstream release checks · 2026-12-17

- Added [daily release checks](docs/UPSTREAMS.md) for all three selected projects, with CarPlay kept on its existing beta channel.
- Added clean-update PRs, explicit CI dispatch, exact-commit merge checks and rejection tests for changed protected files, patches, author, base, head and CI status.

## Player callbacks and verification · 2026-12-17

- Added the decoded secondary-picture consumer, separate plane checks, stream selection, backpressure, stale-frame handling and factory handoff. A stale duplicate no longer clears a newer turn.
- Added layout and ownership rechecks before showing a pending card. The F15 simulation discards state when ownership changes.
- Added 50-frame H.264 replay on macOS, failure injection, sanitizer builds, coverage reports and the [100% CI gate](docs/VERIFICATION.md#coverage-gate).
- Added a [private backup and recovery checklist](docs/BACKUPS.md) for future work.

## Integration status · 2026-12-17

- Added feature-by-feature status labels and [vehicle acceptance criteria](docs/VEHICLE_FEATURES.md) for Waze, the three flap modes, the full supported bootmod3 suite and engine-code reading and clearing.
- Separated tested local behaviours from upstream capabilities and planned work. No vehicle changes are included.

## Initial offline prototype · 2026-12-17

- Added the explicit `bmw-f15-6wa` windshield profile and a patch against clusterhud-service v0.5.17. Generic 6WA behaviour stays separate.
- Added a CarPlay layout plan, software I420 conversion, a padded BGRA path and a centre crop from 288 × 150 to 286 × 150.
- Integrated the upstream Waze bar mask with checks for ambiguous dark regions, low foreground content and invalid buffers.
- Added a session clock, stale-card withdrawal, cancellation, ownership checks and a host adapter using clusterhud bitmap structures.
- Added an independent fixed-width ABGR encoder, complete-image staging, simulated reply checks, alternating surfaces and restoration of the guidance frame.
- Added a single-frame converter, five synthetic fixtures, an interactive offline preview and a reproducible PNG pipeline.
- Added encoder cross-checks, synthetic endpoint failures, host-only build guards, source provenance and patch verification.

See the [feature guide](docs/FEATURES.md) for behaviour and the [verification report](docs/VERIFICATION.md) for limits. This version contains no software for installation in a car.
