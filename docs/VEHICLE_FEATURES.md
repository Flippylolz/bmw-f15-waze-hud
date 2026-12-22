# Vehicle features and compatibility

[Status in the README](../README.md) · [Backup checklist](BACKUPS.md) · [Rendering features](FEATURES.md) · [Lab results](VERIFICATION.md)

**Scope.** The [offline cockpit](COCKPIT.md) and [host adapters](IDRIVE.md) implement the menu workflows on a computer. Waze targets the windshield. Engine and audio tools target the centre display under **My Vehicle**. The [installer](BENCH_INSTALL.md) is for a Mac bench only. The project includes no iDriveDeck plugin binary, phone receiver, DME transport or vehicle installer. All bundled changes go to a simulated provider. See [the remaining integration work](INTEGRATION.md).

## What counts as working

| Label | Evidence required |
| --- | --- |
| **100% passing · offline** | Every named test case passed in a clean build. This measures a defined test set. It cannot measure vehicle reliability. |
| **Beta** | Code exists for part of the feature. At least one real input, output or lifecycle check is still missing. |
| **Planned** | A target or separate upstream capability. The repository has no usable vehicle implementation for it yet. |
| **Vehicle verified** | A specific hardware, firmware and software combination has a recorded successful end-to-end check with cancellation, recovery and relevant failure checks. |

A test on a different chassis or ECU cannot promote a row to “vehicle verified”. A menu opening, a stored DME software version or a request being accepted is also insufficient.

## Waze via wireless CarPlay

The target is a readable arrow, distance and street name on the factory HUD, with the original centre display unaffected. The [CarPlay session adapter](CARPLAY.md) accepts compressed video units or decoded pictures and asks its provider for a separate 288 × 150 display. The source must confirm Waze route activity. The adapter crops to 286 × 150, submits a turn when eligible and relinquishes the area on factory takeover. [Waze limits cluster navigation to supported vehicles](https://support.google.com/waze/answer/9123774?hl=en). Seeing Waze on the centre screen is a separate capability.

To mark this vehicle verified, record a genuine Waze turn, a changing distance, an opposite turn, the transition to no banner, a cancelled route, factory navigation taking over and a reconnect. Check that the normal display, warning indicators and existing CarPlay behaviour remain intact. Day and night contrast and competing overlays also need assessment. The simulated transport difference is documented in [Sources](../SOURCES.md).

## iDrive controls and diagnostics

The [iDriveDeck project description](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/README.md#L43-L48) and its [Bootmod3 menu](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/source/native/manifests/Bootmod3Suite.xml#L102-L127) provide the reference for these controls. The [mode controller](CONTROLS.md) and [diagnostic controller](FAULTS.md) implement these choices independently. The [C host interface](NATIVE_HOST.md) starts with access disabled. Actual head-unit integration requires a compatible runtime, trustworthy observations and an authorised provider for each operation.

| Menu item | Implemented behaviour in the simulator | What blocks a vehicle-verified label |
| --- | --- | --- |
| **Exhaust flap · Auto / On / Off** | Auto returns control to BMW. On requests open. Off requests closed. Display the result as a request unless position is actually verified. | Confirm the fitted valve and actuator, controller support, all three physical outcomes and restoration of automatic operation. A software acknowledgement cannot prove motion. |
| **bootmod3 · Current map / Maps 1–4** | Read the currently selected slot, present only configured slots and verify any requested change by reading the slot back. | Identify the active compatible CustomROM and its specific supported profile. Confirm the configured slots. Selecting a slot is different from flashing a tune. |
| **Active Sound · Off / On** | Offer only on a compatible setup. Keep it separate from the physical flap. | Verify actual support and state. A request accepted by a controller alone does not establish an audible change. |
| **Burble settings** | The upstream menu lists Off, 4, 8 and 12. Show only settings supported by the active calibration. | Confirm feature support for the exact ROM and verify the returned state. These labels describe the upstream menu and imply no recommended setting. |
| **Engine Fault Codes · Read** | Read engine computer (DME) codes, status and available descriptions, flag incomplete results and preserve the original report. | Compare with an independent diagnostic report. Distinguish no faults, an unsupported request, no reply, unavailable descriptions and partial results. |
| **Engine Fault Codes · Clear** | A separate confirmation after diagnosis and repair. Keep the pre-clear record, request a clear of eligible engine faults, then reread and show what remains. | Validate that the vehicle is parked with ignition on and engine off. Require a deliberate separate confirmation and successful post-clear read before reporting a clean result. No automatic clear or retry. |

### Why these checks are separate

- **Tune support.** The [bootmod3 manual](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/2929819651/bootmod3%2Bv3.0%2BUser%2BManual) describes Live Adjust under CustomROM. The [manufacturer’s CustomROM release notes](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/1962475521/bootmod3%2BCustomROM%2BRelease%2B-%2BBMW%2BS55%2BN55-EWG%2BN55-M2%2BGen1%2BB48%2Band%2BB58%2BGen2%2BB48%2Band%2BB58%2BEngine%2BSupport) identify supported engine variants. A Stage 1 label or a vehicle registration page alone cannot identify the current CustomROM profile. The [iDriveDeck worker](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/source/native/src/workers/bootmod3_suite_worker.c#L175-L231) checks a ROM profile for map and burble functions. Flap and Active Sound requests have separate paths. Support for one cannot establish support for all four.
- **Fault scope.** The [engine fault menu](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/source/native/manifests/EngineCodes.xml#L118-L123) offers a separate confirmation. The [worker](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/source/native/src/workers/engine_codes_worker.c#L103-L146) reads fault memory again and distinguishes an unavailable reread from remaining codes. This is an engine-memory operation, with no promise of selective removal of one code, all-module diagnostics or permanent warning suppression.
- **Evidence preservation.** Clearing can discard diagnostic context. [EPA guidance](https://nepis.epa.gov/Exe/ZyPURL.cgi?Dockey=P1002KRN.TXT) explains why codes and freeze-frame data matter. A recurring fault can return. [Permanent OBD codes](https://www.bar.ca.gov/obd-test-reference) cannot be erased by a normal scan-tool clear. Clearing faults does not repair the cause.
- **Compatibility.** [The dashboard compatibility list](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/source/docs/COMPATIBILITY.md#L7-L13) reports the scope of each test. In [one F15 N55 report](https://github.com/inotbarnacle/iDriveDeck/issues/105) the owner could read engine codes and also reported instability with multiple apps installed. That report does not establish the cause or the behaviour of a later release.
- **Coexistence.** The reviewed [CarPlayDeck downloader](https://github.com/inotbarnacle/iDriveDeck/blob/9c947a55efd6a197d061fc9aa2828380d62a6ebb/source/tools/desktop-installer/carplay.go#L16-L24) references CarPlay Advanced 1.5.3. The video code here uses selected excerpts from the [tracked beta release](../SOURCES.md). Treat the two CarPlay implementations as potentially conflicting until there is an inventory of what owns the display and a tested recovery path. The diagnostics and tune menus should be evaluated separately from the video feature.

## Boundaries for future testing

The Mac can build and test the media code without ENET. Live validation needs a compatible iPhone, a functioning CarPlay session and the actual display. ENET is a separate service connection when an authorised inspection or backup needs it. A vehicle backup and recovery plan must be evaluated separately from this source repository. This project has no backup of any vehicle or calibration.

Keep the original tune and existing head-unit changes intact. Do not publish identifiers, real route frames, diagnostic reports or screenshots containing personal information. If a capability cannot be established, leave it unavailable and keep the reason visible.
