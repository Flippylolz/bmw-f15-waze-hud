# BMW X5 F15 · Waze HUD and iDrive controls

[![F15 CI](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/ci.yml)

**Mac release candidate and Arm bench build. Vehicle installation is blocked.** The CI badge refers to public main. In this build, the [Apple Standard reviewer](docs/WINDOW_REVIEW.md) reads ordinary turns and U-turns from a visible card. The [bench SDK](docs/WAZE_F15.md#check-a-maneuver-without-a-visible-banner) accepts independent guidance reports. Its separate 1440 × 540 reader checks both types of turn in generated pictures. A verified Waze feed, compatible NBT Evo application, confirmed display hardware, bench recovery and independent backups remain open. See [target readiness](docs/TARGET_READINESS.md) before considering any vehicle work.

**[Arm guidance and recovery kit](docs/ARM.md)** · Two passive libraries now build without firmware files. Under Arm Linux emulation the dispatcher matched 6,000 complete images for each of three input cases and the recovery process restored six selections with the guidance library absent. A QNX provider still needs to demonstrate both on matching hardware. Keep ENET disconnected for these tests.

**[Cold-boot recovery lab](docs/GUEST_LAB.md)** · The Arm Linux lab runs 21 boots on one disposable disk and [six with a portable storage adapter](docs/GUEST_LAB.md#six-more-boots-using-writable-file-sync-only) on another. A [third virtual disk](docs/GUEST_LAB.md#three-boots-with-no-space-left) checks that a full disk cannot erase a failed start. A [cache-loss run](docs/GUEST_LAB.md#discard-unflushed-virtual-disk-writes) discards unsaved data and verifies a saved control after reboot. Three interrupted starts block the fourth. The test restores the previous build and exercises independent recovery with guidance absent. The [read-only backup survey](docs/GUEST_EVIDENCE.md) checks filenames and QNX startup markers. A match needs provider review before any boot test.

**[Recovery on a modified F15](docs/VEHICLE_RECOVERY.md)** · Start with a [backup check](docs/PREFLIGHT.md#check-restoration-evidence) and [independent copy](docs/RECOVERY_COPY.md) while ENET is disconnected. [Check the compiler profile](docs/ARM_PROFILE.md) before preparing a provider build. The goal is to add one optional cue while BMW retains its menus, speed, road signs and warnings. No upload or firmware change is available.

**[Waze while Spotify is open](docs/INSTRUCTION_CARD.md)** · With an iPhone connected to CarPlay Simulator, the separate **1280 × 200 Instruction Card** stayed visible while Spotify was in front. Stop cleared it. A new route brought it back with a different following turn. We still need to see the current turn or distance change during one hidden trip. Apple's Navigation data panel showed no active Waze route. The [portable receiver](docs/BACKGROUND.md) has only processed generated inputs. Its [damaged card tests](docs/VERIFICATION.md#damaged-instruction-cards) cover obscured U-turns and overlapping distances. It still needs an independent, current maneuver and distance. Choose [Save parked Waze worksheet](https://flippylolz.github.io/bmw-f15-waze-hud/#parked) in the preview or open the [local file](docs/parked.html).

**[Display service 0.5.21](docs/UPSTREAMS.md#display-service-review) · Tested offline.** The simulated F15 display cancels pending switches on withdrawal and checks for BMW activity before sending any further work. A late reply cannot authorize a new picture after the test connection has been retired. The [test matrix](docs/VERIFICATION.md) keeps these checks separate from the phone observations.

**BMW keeps the speed readout and road signs.** The proposed extension may use a separate guidance area only. The [background receiver](docs/TARGET_READINESS.md#protect-bmw-speed-and-road-signs) withdraws its cue if BMW ownership, visibility or separation is uncertain. This protection has been tested with a simulated monitor. Actual windshield and cluster behavior remains unverified. The factory iDrive menus stay in place in the design. The added My Vehicle rows are a preview.

**[Check the BMW media list](docs/TARGET_READINESS.md#factory-media-and-long-idle).** The [parked worksheet](https://flippylolz.github.io/bmw-f15-waze-hud/#parked) now asks whether the steering-wheel list works as before. Compare one audio source at a time. Stop if BMW speed, signs, warnings or controls are affected.

**[Open the six-tile preview](https://flippylolz.github.io/bmw-f15-waze-hud/)** · [Go straight to My Vehicle](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle) · [Standalone HTML](https://flippylolz.github.io/bmw-f15-waze-hud/cockpit.html) · [Simulator guide](docs/COCKPIT.md)

**[How the reader works and what happened when we switched to Spotify](docs/WAZE_SESSION.md)** · The Mac reads the visible Waze card. During the stationary test it kept an aged arrow without a distance while Spotify covered the map. The Standard reader now clears reminders when it recognizes Waze’s idle controls. This last check is experimental. A route cancelled behind another app still needs an independent signal.

Open **My Vehicle** on the [first page](https://flippylolz.github.io/bmw-f15-waze-hud/#bmw). In Demo or Read-only, go down one row from **Vehicle status** to **Waze HUD**. Select **F15 features** to see all six additions together. The [placement study](docs/MY_VEHICLE.md) explains what still needs a head-unit test.

- **[Factory](https://flippylolz.github.io/bmw-f15-waze-hud/#factory)** shows eight observed BMW menu labels in order, six at a time. Vehicle status opens a sample screen. The other seven labels show descriptions.
- **[Read-only prototype](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype)** opens each entry on its own page. Try **Waze HUD → Play a sample turn**, **Exhaust flap → Refresh** or **Engine codes → Read engine codes → Next page**. Only synthetic data is available. The read-only pages have no tuning or fault-clearing handlers.
- **[Demo](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle)** opens the simulated windshield, bootmod3 maps, exhaust flap, Active Sound, burble and diagnostics controls. The switch changes how these six rows open in the browser.

[![First page of the F15 simulator with My Vehicle selected between Media/Radio and ConnectedDrive](docs/assets/cockpit.png)](https://flippylolz.github.io/bmw-f15-waze-hud/)

Swipe left or use the red arrow for **Communication**, **Navigation** and **Notifications**. The BMW menus open in English. Choose **Menu language → Русский** to try them in Russian. The feature screens stay in English. [See the second page and My Vehicle list](docs/COCKPIT.md#main-menu).

[Try a Waze turn](https://flippylolz.github.io/bmw-f15-waze-hud/#waze) or [arrange the three shortcuts](https://flippylolz.github.io/bmw-f15-waze-hud/#menu). Press **4** to open the exhaust flap row with the route alongside, then **1** to return to the windshield. **Options** changes the split screen and eight favorites. **Save offline** downloads [the self-contained simulator](docs/cockpit.html).

The target is a BMW X5 F15 with NBT Evo. The simulator assumes a 6WA cluster. **The fitted cluster and the physical HUD output still need verification.** The simulator runs the compiled C++ logic in your browser and never connects to a vehicle. The [Mac receiver](docs/RECEIVER.md) can process real-time pictures from a separate provider. The [Mac installer](docs/BENCH_INSTALL.md) installs that desktop build only. The stationary iPhone test used Apple’s simulator. We still need a supported connection to the car’s existing CarPlay provider, a verified display interface and a compatible iDrive package.

> **Before any vehicle work, [record the original My Vehicle list and verify the backup](docs/BACKUPS.md).** Keep a private, dated iDrive backup. Record the active bootmod3 map, slot settings and diagnostic evidence separately. Test the backup and confirm a recovery plan before approving any change.

## Try a Waze turn on your Mac

On macOS 14 or later, run `make -j 4 window-review` and extract the [window review ZIP](docs/WINDOW_REVIEW.md) from `build/`. Open **F15 Window Review** and choose **[Day & night demo](docs/WINDOW_REVIEW.md#replay-automatic-day-and-night)**. The 24-second replay includes a light Dashboard map, full-screen cards, switching apps, a U-turn on the dark Dashboard, and a return to daylight. **Try example** runs two shorter native examples. Neither needs a phone. Window sharing requires macOS 15.2 or newer. Choose only the matching synthetic companion or the main Apple CarPlay Simulator window.

**[Test Standard](docs/WINDOW_REVIEW.md#test-standard-with-automatic-day-and-night)** runs for 30 seconds at the measured 800 × 480 preset. Select the distance units Waze actually uses. The reader adapts to appearance changes, checks both full-screen positions and reads the explicit turn widget above the Dashboard media tile. A purple line shows map shape only. An amber reminder has an age and no distance. A white arrow and distance require two fresh matching pictures. After Stop, **Review readings…** shows relative times, results and delays in memory. The separate 1440 × 540 profile handles ordinary turns and U-turns in generated samples. It also asks for Waze’s units before examining either an original window or a crop.

The window reviewer and [banner provider](docs/BANNER_PROVIDER.md) are separate. A window can show a turn even when BMW owns the route. Only a source that independently observes navigation, visibility and priority can use the provider. Neither tool needs ENET.

## Test existing material privately

These desktop tools work on files you already have. Keep private files outside the checkout and never attach them to public issues. Each guide explains how to interpret incomplete evidence.

| What you have | Offline check | What remains unknown |
| --- | --- | --- |
| An existing private F15 development transfer and its independently saved checksum | [Check the transfer](docs/PREFLIGHT.md) before the [Mac stream test](docs/BENCH_INSTALL.md#test-a-longer-route) | Which screen is active, whether Waze can supply turns and how to restore a head unit |
| An existing AppFramework and CoreFramework measurement report | [Compare two SHA-256 values](docs/MENU_PROFILE.md) to the published N18032I reference | A match leaves native placement, available slots, existing modifications and actual behavior unverified |
| Two local copies of an export | [Compare backup folders](docs/BACKUP_CHECK.md) using SHA-256 without printing names or contents | What the original export omitted and whether it can restore a unit |
| An existing F15W pair | [Inspect both observations](docs/BANNER_EVIDENCE.md#check-a-recorded-pair) before replay. Check the declarations, capture order, 1,200 ms window and whether the visible pixels differ. | Independence, consent, turn recognition and handover to BMW |
| An existing decoded secondary-display clip without labels | [Review each frame](docs/COCKPIT.md#review-a-clip) in the offline cockpit. Record expected turn visibility before revealing the computed HUD. | Frame rate, route ownership and the actual windshield image |
| A decoded Waze sequence and independent visibility labels | [Check the sequence](docs/ROUTE_CHECK.md) for missing, unexpected or retained cards. Add optional reviewed HUD frames to detect altered arrows and lost text. | The checker cannot read street names, infer a turn or verify physical HUD ownership and timing |
| An existing iDriveDeck EngineCodes text report | [Replay the read-only menu](docs/MENU_REPLAY.md) and check every four-row page, including wraparound | The underlying engine diagnosis and the physical display |
| Two complete EngineCodes reports | [Compare codes and raw status bytes](docs/COCKPIT.md#compare-two-local-reports) locally. Use the built-in examples to try it without private data. | Whether the reports came from the same vehicle or any fault has been repaired |

## What works today

**100% passing** applies to the specified offline checks. **Beta** means the integration code exists but needs a compatible provider and hardware verification. The tests cannot establish the reliability of a real vehicle.

| Function | Status | What was tested or remains open |
| --- | --- | --- |
| [Driver view and comparison](docs/COCKPIT.md) | **100% passing · simulator** | Both views share the same turn pixels and factory navigation priority. The Pages preview offers a standalone HTML download with the same controls. |
| [Customizable shortcuts and guidance](docs/COCKPIT.md#shortcuts) | **100% passing · simulator** | Keyboard navigation, changing tile order, status updates, direct return to the active demo turn, display handoff and private import handling. |
| [BMW menus and My Vehicle](docs/COCKPIT.md#my-vehicle) | **100% passing · simulator** | Six tiles, eight original rows in English and Russian, six proposed entries after Vehicle status, Back and [BMW navigation handoff](docs/COCKPIT.md#bmw-menu-and-factory-navigation). The browser uses sample data. |
| [Six independent My Vehicle entries](docs/MY_VEHICLE.md) | **100% passing · offline** / **Beta · vehicle** | Two sets of six XML descriptors, C++98 callback routing, typed visibility events, timed Waze status, manual sample reads and engine paging. Native registration, final order, right pane and in-car controls remain unverified. |
| [Split screen and eight favorites](docs/COCKPIT.md#split-screen-and-favorites) | **100% passing · simulator** | Map, turn arrow, next demo junction, compact layout and editable view shortcuts. No physical preset keys are connected. Starting factory navigation discards the previous turn. |
| [Waze turn extraction and encoding](docs/FEATURES.md) | **100% passing · offline** | Five scenes, incomplete arrows, torn banners and isolated marks. All 55 encoder comparisons match the reference byte for byte. |
| [Private PNG import](docs/COCKPIT.md) and [raw video replay](docs/REPLAY.md) | **100% passing · offline** | WebAssembly and native pixels match on every fixture. The stream tool handles multiple frames, partial input and final withdrawal. |
| [Local clip review and label export](docs/COCKPIT.md#review-a-clip) | **100% passing · offline** | Step through 1–600 decoded I420 frames. Blind review, jumps to differences, bounds checks, invalidation of failed reads, late replies and cleanup have automated tests. |
| [CarPlay session and HUD adapter](docs/CARPLAY.md) | **100% passing · offline** | H.264 encode/decode of 50 synthetic frames. The adapter checks the provider’s observed stream and geometry before delivery and rejects missing, stale or mismatched reports. |
| [Mac receiver](docs/RECEIVER.md) and [C interface](docs/CARPLAY_HOST.md) | **100% passing · bench** | C99 and C++98 callers, live local pipes, VideoToolbox H.264 and I420, [two-picture agreement](docs/RECEIVER.md#paired-secondary-pictures) in the optional paired process, exact BGRA output, delayed data and cancellation. The portable session tests also ran on 32-bit ARM Linux. |
| [Native Mac picture input](docs/MAC_DECODER.md#native-mac-pictures) | **100% passing · Mac** | Converts full-range BT.601 NV12 to packed I420. Tests cover row padding, color order, failed conversion and withdrawal, plus the synthetic receiver and menu path. An authorized live source is still required. |
| [Windshield display priority](docs/RECEIVER.md#who-owns-the-display) | **100% passing · bench** / **Beta · vehicle** | The upstream display policy chooses between fresh simulated requests. BMW guidance and competing near turns end the preview. A physical display still needs a verified owner. |
| [CarPlay provider and display interfaces](docs/PIPE_SDK.md) | **100% passing · bench** | A sender preserves observed route, screen and capture times. The reader handles partial pictures, original deadlines and immediate revocation. Test inputs are synthetic. |
| [Nonblocking provider](docs/PROVIDER.md) and [My Vehicle status](docs/MY_VEHICLE.md) | **100% passing · bench** / **Beta · vehicle** | Reads and writes progress independently. The Waze row clears on expiry, takeover or disconnect. A real session owner still needs to supply actual route, screen and picture data. |
| [Waze behind Spotify](docs/INSTRUCTION_CARD.md) | **Observed · iPhone and simulator** | Hidden Stop and restart changed the separate instruction card. Continuous progress, withdrawal latency and BMW output are unverified. |
| [Background Waze subscription](docs/BACKGROUND.md) | **Beta · provider required** | Generated tests cover an independent turn and distance change, Stop, queue expiry and priority. Both dark card placements passed all 6,000 clean examples per placement. Other fonts can fail. The receiver requires independent current facts. |
| [BMW speed and traffic sign protection](docs/TARGET_READINESS.md#protect-bmw-speed-and-road-signs) | **100% passing · simulated guard** / **Blocked · vehicle** | All three areas must be separate, even when BMW has no sign to show. A fresh observation is mandatory at receipt, on timers, at handoff and before any delayed display. The [448 simulated handoffs](docs/VERIFICATION.md) cover both input paths. This profile also requires two distinct, independently measured picture areas. No physical monitor is connected. |
| [Idle and canceled guidance](docs/TARGET_READINESS.md#retrying-a-picture-after-stop) | **100% passing · simulated inputs** / **Blocked · vehicle** | Two input paths reject left arrows without matching active guidance, delayed pictures after Stop and callbacks from the previous session. Tests include loss of BMW speed or sign visibility before display. |
| [One-use trial guard](docs/PILOT.md) | **100% passing · Mac host tests** / **Blocked · vehicle** | Competing clients, interrupted launches and approval changes run against a temporary ledger. The vehicle launcher and recovery remain unverified. |
| [Portable turn renderer](docs/PORTABLE_TURNS.md) | **100% passing · offline** | Both standalone clients build without the phone or Mac frameworks. All 6,000 generated drawings match the full reference renderer. A physical HUD still requires a supported provider and display service. |
| [Visible Waze banner → F15 symbol](docs/WAZE_F15.md) | **Beta · Mac only** | Two agreeing 1440 × 540 observations in full screen or Dashboard can show an ordinary turn or a U-turn and distance. Confirm the Waze unit setting separately. [Generated cases](docs/WAZE_F15.md#check-dashboard-positions-and-damaged-labels) include all four Dashboard positions. Damaged numbers, overlapping turns and some legible labels stay blank. |
| [Continuous Waze banner stream](docs/BANNER_STREAM.md) | **100% passing · synthetic Mac tests** / **Beta · recognition** | The Mac reads locally supplied pictures, clears on a layout change or 1.2-second expiry and yields to BMW. It has no connection to the car. [Saved P6 crops](docs/BANNER_EVIDENCE.md) are single-image evidence only. |
| [Waze window review](docs/WINDOW_REVIEW.md) | **Beta · Mac visual check** | The [earlier phone test](docs/WINDOW_REVIEW.md#stationary-iphone-check) covered light and dark views. The [27 December retest](docs/WAZE_SESSION.md) with the stricter digit checks recognized a 120 m U-turn on both layouts and a right in 30 m on return. No fresh distance was available behind Spotify. See the [limits with covered digits](docs/VERIFICATION.md#partially-covered-distances). |
| [Independent maneuvers and handoff](docs/WAZE_F15.md#check-a-maneuver-without-a-visible-banner) | **100% passing · synthetic bench** / **Blocked · live** | 6,000 generated ordinary and U-turn pairs, a [C++98 comparison](docs/VERIFICATION.md#compact-turn-check), separate queue and ownership checks, a timer independent of the producer and priority withdrawal. No supported route owner is connected. |
| [Banner provider](docs/BANNER_PROVIDER.md) | **100% passing · synthetic Mac tests** / **Beta · live** | An authorized caller can stream padded rows, keep the original timestamps and withdraw an active result on any of four handoffs. No phone or BMW session is supplied. |
| [Mac installer and rollback](docs/BENCH_INSTALL.md) | **Beta · Mac** | Format 6 adds the banner sender and two offline pages. Trials verify the secondary receiver, banner stream and Waze card before a guarded upgrade. The kit supports rollback to format 5. The [combined check](docs/BENCH_INSTALL.md#optional-test-on-your-mac) can read a private transfer. |
| [Private backup and change list](docs/PREFLIGHT.md#check-restoration-evidence) | **Tested offline** | Compare the three originals with the transfer, verify a [separate copy](docs/RECOVERY_COPY.md) and review which proposed changes have enough file evidence. A vehicle recovery still needs the provider’s restore procedure. |
| [QNX storage probe and compiler selection](docs/GUEST_LAB.md#start-with-the-storage-probe) | **100% passing · offline plans and synthetic link checks** / **Blocked · real QNX** | Checks the compiler selection, expected C runtime, file sync and rename imports, output readback and separate recovery callers. An authorized provider still needs to demonstrate persistence across two starts on the matching lab system. |
| [Installer and recovery across cold boots](docs/GUEST_LAB.md) | **100% passing · synthetic Arm Linux tests** / **Blocked · QNX and vehicle** | 21 boots, 20 forced VM stops, four cuts during live installer transactions, persistent launch limits and independent rollback. Six more boots exercise writable-file sync and recovery with guidance absent. Three disk-full boots check rollback after space returns. Another 21 boots check explicitly dropped writes on a separate disk. Payloads are inert. |
| [Standalone Arm libraries](docs/ARM.md) | **100% passing · synthetic Arm Linux tests** / **Blocked · vehicle** | Nine guidance and update functions and two independent recovery functions. The [loader test](docs/VERIFICATION.md#load-and-release-each-library) checks 36 simulated handovers and 108 module closes. Provider qualification remains open. |
| [Provider build checks](docs/ARM_PROFILE.md) | **Tested offline · QNX pending** | Check 17 Arm objects before linking. Compare C and C++ layout and 6,000 synthetic turn images per client. The legacy GCC run used ARM Linux. |
| [Inactive release selection](docs/BACKGROUND_KIT.md#keep-the-extension-off-through-an-update) | **Beta · library only** | Switch between two verified, staged extension builds under a provider’s control. All states keep the extension off. An unconfirmed switch cannot qualify for a new supervised trial. No iDrive storage or startup integration. |
| [Supervised turn display](docs/BACKGROUND_KIT.md#dispatch-turns-to-a-supervised-display-owner) | **Beta · generated inputs** | Pass an accepted turn to a display provider. Yield to factory priority and withdraw the exact cue when it expires. Requires a compatible provider. |
| [Upgrade and recovery rehearsal](docs/BENCH_INSTALL.md#rehearse-an-upgrade-and-rollback) | **Beta · Mac only** | Test two reviewed builds in disposable folders. Verify the previous build, try the candidate, switch, play, roll back, play again and remove both. [Interruption tests](docs/VERIFICATION.md#mac-recovery-rehearsal) cover partial copies and interrupted removal. [Upstream recovery limits](docs/INSTALLER_COMPARISON.md) still apply to vehicle planning. |
| [Interrupted guard rollback](docs/BENCH_INSTALL.md#roll-back-an-interrupted-start-or-close) | **Beta · Mac bench** | Return to a reviewed, intact fallback after an interrupted start or close. Keep the suspect build blocked throughout the change. The new tests interrupt both the guard and rollback. This cannot repair a missing payload or an unbootable head unit. |
| [Mac switch status](docs/BENCH_INSTALL.md#identify-the-active-mac-build) | **Tested offline** | Identify the active build after an uncertain switch. Reading the result leaves the selection and failed-start count unchanged. A committed rollback resets the count. One earlier local rollback refusal remains unexplained. |
| [Startup protection](docs/BENCH_INSTALL.md#supervised-starts-and-recovery) | **100% passing · supervised Mac runs** | Three incomplete starts block the next launch. A clean run with a published picture resets the count. No vehicle startup script or boot protection is installed. |
| [iDrive startup policy](docs/STARTUP_MODEL.md) | **Simulation only · vehicle blocked** | Open the [startup rehearsal](docs/startup.html) locally to compare beta.7 and v1.1.0, with 6WA examples on the latter. The installed watcher remains unknown. |
| [Private backup preflight](docs/PREFLIGHT.md) | **100% passing · offline tests** | Compare the development transfer against all three original archives, or check the transfer alone. Check both framework pairs, saved CarPlay display options and the eight factory menu labels locally. Live screen selection and boot recovery stay unverified. |
| [Try a candidate or upgrade the Mac kit](docs/BENCH_INSTALL.md#try-a-build-before-selecting-it) | **100% passing · Mac** | Test a temporary build before switching. Keep the prior version for rollback. No vehicle files are written. |
| [Backup comparison](docs/BACKUP_CHECK.md), [labelled clips](docs/ROUTE_CHECK.md) and [engine menu replay](docs/MENU_REPLAY.md) | **100% passing · offline** | Synthetic copies, true and false turn labels, malformed clips and imported reports across one to eight menu pages. |
| [Local recovery logs](docs/RECOVERY.md) | **100% passing · offline** | Interrupted actions stop. The browser and desktop tools save one redacted incident locally. Native integrations require a storage callback. |
| Live Waze via iPhone CarPlay on the windshield | **Blocked · vehicle** | Mac simulator testing is separate. A supported live source, compatible vehicle package, matching bench, physical HUD output, priority and recovery remain unverified. |
| [iDrive menu routing](docs/IDRIVE.md) and [C host interface](docs/NATIVE_HOST.md) | **100% passing · offline** | C99 and C++98 clients, typed events, four-row reports, permission checks and confirmation replay. ARMv7 compiles. A compatible iDrive host is still needed. |
| [iDriveDeck display bridge](docs/DECK_VIEW.md#menu-and-guidance-on-one-clock) | **Beta · test interface verified** | Read-only engine reports and manual settings refresh share a simulated clock with CarPlay. Closing a menu leaves the current route alone. After factory takeover, late frames stay off the HUD. No vehicle changes are enabled in this bridge. |
| [Exhaust flap](docs/CONTROLS.md) · Auto / On (open) / Off (closed) | **Beta · simulator tested** | Verified controller mode and independent sensor handling. Physical valve movement and automatic handback remain unverified. |
| [bootmod3](docs/CONTROLS.md) · current map and slots 1–4 | **Beta · simulator tested** | Matches available slots to a supported calibration and rereads the selected slot. No tune is flashed. |
| Active Sound · Off / On and burble · Off / 4 / 8 / 12 | **Beta · simulator tested** | Each setting is checked independently. Actual support depends on the active profile and hardware. |
| [Read engine codes](docs/FAULTS.md) | **100% passing · local reports** / **Beta · live** | Import existing EngineCodes text read-only. Distinguish no codes, partial reads, failed reads and permanent codes. |
| Clear eligible engine faults | **Beta · simulator tested** | Archive, repair acknowledgement, explicit confirmation, one request and independent reread. The bundled demo has no ability to clear a real DME. |

The [CI gate](docs/VERIFICATION.md#coverage-gate) requires **100% line and branch coverage** of the measured first-party code. It also checks native and JavaScript functions. Dependencies, test harnesses and generated data are outside that metric. The separate [required change scan](docs/VERIFICATION.md#change-scan) requires all four security scans and a successful Chrome download and offline test.

[Which newer iDrive features fit an F15?](docs/NEWER_IDRIVE.md) · [Vehicle acceptance criteria](docs/VEHICLE_FEATURES.md) · [Verification](docs/VERIFICATION.md) · [Source revisions](SOURCES.md)

| Synthetic CarPlay input · 288 × 150 | Simulated HUD output · 286 × 150 |
|:---:|:---:|
| ![Invented right turn in 450 m above a schematic street map](docs/assets/approach-input.png) | ![Only the arrow, distance and street remain on an unlit background](docs/assets/approach-output.png) |

**[Download the five-step preview](https://raw.githubusercontent.com/Flippylolz/bmw-f15-waze-hud/main/docs/preview.html)** and open it locally in a browser. Use the buttons or arrow keys. All ten images are embedded in the [HTML file](docs/preview.html). GitHub’s file viewer shows its source.

### If an error interrupts the app

Choose **Save JSON** on the recovery screen before reloading. The browser tries to keep the latest redacted report. It never uploads it or replays an interrupted action. [Find, export and delete a log](docs/RECOVERY.md).

### Recognize a visible Waze turn

Open [Rehearse a Waze route](docs/cockpit.html#rehearsal) in the local cockpit. Step through 12 scripted observations in English or Russian to check turn changes, the last millisecond before expiry and handover to BMW. The rehearsal is independent of your main route and any private clip.

Open [Waze HUD](https://flippylolz.github.io/bmw-f15-waze-hud/#waze) and expand **Waze banner recognition**. The example below comes from the Mac tool processing two synthetic pictures. [Try the replay](docs/WAZE_F15.md) to check the same output on your computer.

![F15 preview of a right turn in 100 m from two synthetic Waze observations](docs/assets/f15-waze-turn.png)

The [ftojke banner reader](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/tree/c803d18c03e77c09e36f431811e6d553e2958c1e) and [sukhk527’s F15 drawing code](https://github.com/sukhk527/F15-X5-CarPlay-Plus/tree/62ffe77f1c44b0669f6fb11582586ff6560a8575) are pinned for manual review. This path accepts visible center-screen pictures from an authorized owner. It shares the existing My Vehicle status and handback logic with the secondary provider.

## Why a separate profile

[LeongKY’s F15 report](https://github.com/LeongKY/HUD-Plus/blob/v1.0.8/docs/F15-Wide-HUD-Field-Guide.md) describes two 286 × 150 image surfaces. [st1ng’s Wraith test](https://github.com/st1ng/clusterhud-service/issues/4#issuecomment-7803169005) showed how to ask the phone for 288 × 150 and preserve the middle 286 columns. We combined those observations in a separate `bmw-f15-6wa` profile and an offline adapter. The upstream `bmw-6wa` profile is unchanged.

The [clusterhud 0.5.21 host port](docs/UPSTREAMS.md#display-service-review) treats existing overlays as occupied and checks the exact profile before accepting a bitmap. It preserves the upstream license and notice. CarPlay Advanced remains on the beta channel.

**What the tests establish** — the crop, turn-card mask, compression, surface changes and clearing work with the included synthetic images and a simulated display. All 6,059 encodings match the HUD Plus reference byte for byte, including four banner examples and the 6,000 independent maneuver cases.

**What remains open** — a real Waze secondary stream, the particular car’s display configuration and physical transport still need independent validation. The F15 report used transmission type 3. The simulated service uses type 2. A pass here cannot establish that the real windshield will show a readable card.

The [upstream refresh job](docs/UPSTREAMS.md) checks three release channels daily. The two banner and drawing pins require manual review. It preserves the F15 patch and license files. A clean bot PR can merge only after the [two mandatory checks](docs/VERIFICATION.md#change-scan) pass on the proposed commit. The scan covers C/C++, Python, JavaScript and GitHub Actions. A label, branch name or release tag alone never authorises a merge.

## Build and explore

The [portable build](docs/VERIFICATION.md) uses GNU Make, Git, `nm`, Python 3.9+, C99, C++14 and zlib. A browser can open the checked-in cockpit without these tools.

```sh
make -j 4 verify
build/card bgra png < fixtures/approach.bgra > build/approach.png
```

Run `make check-cockpit` with Zig 0.15.2 for the reproducible browser build. Run `make ci` on macOS with the documented dependencies for sanitizers, VideoToolbox, WebAssembly parity, the browser checks and coverage. See [the stream replay guide](docs/REPLAY.md) for a decoded I420 example.

On a developer Mac, run `make -j 4 receiver-test` to see the receiver handle synthetic live input. Use `make bench-package` to build a desktop ZIP, then [verify the package before installing](docs/BENCH_INSTALL.md). Leave ENET disconnected. The [phone and vehicle checklist](docs/INTEGRATION.md) explains what still needs an independent source and a physical test.

## Project guide

| Area | Start here |
| --- | --- |
| Interactive examples | [Live preview](https://flippylolz.github.io/bmw-f15-waze-hud/), [cockpit guide](docs/COCKPIT.md), [standalone HTML](docs/cockpit.html), [five-step pixel comparison](docs/preview.html) |
| Waze and display | [Session adapter](docs/CARPLAY.md), [rendering](docs/FEATURES.md), [continuous replay](docs/REPLAY.md), [F15 profile](vendor/clusterhud/src/profile/bmw_f15_6wa.c) |
| Engine and audio | [Mode controller](docs/CONTROLS.md), [fault workflow](docs/FAULTS.md), [iDrive event mapping](docs/IDRIVE.md), [C host interface](docs/NATIVE_HOST.md) |
| Verification and safety | [Backup checklist](docs/BACKUPS.md), [vehicle criteria](docs/VEHICLE_FEATURES.md), [build and tests](docs/VERIFICATION.md) |
| Maintenance | [Upstream refreshes](docs/UPSTREAMS.md), [notices](SOURCES.md), [change log](CHANGELOG.md) |

This is an independent noncommercial research project. BMW, Apple and Waze have no affiliation with it. The [CarPlay excerpts](vendor/carplay/NOTICE), [banner recognizer](vendor/ftojke/LICENSE) and [F15 drawing code](vendor/f15/NOTICE) carry [PolyForm Noncommercial 1.0.0 terms](vendor/carplay/LICENSE) with separate credits for the artwork and typeface. See [SOURCES.md](SOURCES.md) for all component notices.
