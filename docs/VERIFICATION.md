# Build and verification

Run the following from the repository root on a POSIX host. The checked-in fixtures are synthetic. Nothing in these commands talks to an iPhone or car.

## Build targets

GNU Make, Git, `nm`, Python 3.9 or later, a GNU C99 compiler, C++14 and zlib headers and library are required for `make verify`. This portable target needs no Python packages or downloads. The full CI job also runs the macOS fixtures, the video codec and the coverage tools below. Verification here used Apple clang 21 on arm64 macOS. Other toolchains have not been independently verified.

```sh
# Portable build, unit tests and the five-step preview
make -j 4 verify

# Separate build with AddressSanitizer and UndefinedBehaviorSanitizer
make -j 4 D=build-memory SAN=1 verify
```

Use a fresh `D=build-NAME` when changing compilers or flags. Use letters, digits and underscores for NAME. Make does not track changes to command-line options in existing object files.

| Target | Result |
| --- | --- |
| `make` | Build the display, controller, iDrive adapter and simulator tests, card converter and stream tool. |
| `make host-lib` | Build the [ID6 host library](NATIVE_HOST.md) at `build/libf15_host.a`. |
| `make window-review` | Build the universal [F15 Window Review and Synthetic Window](WINDOW_REVIEW.md) ZIP. Check both architectures and local signatures again after extraction. No capture starts at build time or on launch. |
| `make check-recognition` | Run the [extended recognition stress tests](#recognition-stress-tests) with local macOS fonts, including clipping and independently specified units. |
| `make check-covered` | Repeat ten [generated Dashboard cards](#partially-covered-distances) with previously misread digits. The required Mac CI job runs this short test. |
| `make window-test` | Check the single-window picker with substitutes, generated Apple samples, cropping, duplicate times, expiry, user cancellation and an offscreen AppKit window. Check the app for unexpected vehicle and network dependencies. |
| `make check-vehicle` | Compare the six pairs of [entry descriptors](MY_VEHICLE.md) and generated route table, validate targets and button permissions, and exercise the [offline reference comparison](MENU_PROFILE.md). |
| `make carplay-lib` | Build [the CarPlay host library](CARPLAY_HOST.md). On a Mac the archive also contains the [decoder factory](MAC_DECODER.md). |
| `make build/arbiter_compat && build/arbiter_compat` | Check application claims, factory priority, competing guidance, expiry and reconnection with [the pinned upstream arbitration code](../vendor/clusterhud/src/svc/arbiter.c). All events and vehicle data are simulated. |
| `make receiver-test` | On a Mac, run [pipe tests](../tests/receiver_checks.py) with real clocks, synthetic packed pictures and compressed H.264. The [paired path](RECEIVER.md#paired-secondary-pictures) checks eight exact I420 outputs, a repeated generated IDR, changed distances, independent receipt renewal, expiry during comparison and handback. Inspect decoder failure paths and bounded output waits. A [separate process test](../tests/owner_watchdog.py) exercises independent expiry, loss, priority and reconnection on the host. The [banner sender](BANNER_PROVIDER.md) also checks padded rows, fragmented pipes, exact pixels, original deadlines and four handbacks. |
| `python3 -I -B tests/banner_cadence.py` | Exercise 31 synthetic center pictures at the [active and idle rates](BANNER_STREAM.md#check-timing-at-the-two-upstream-rates). The macOS CI job includes this test. |
| `make check-banner-positions` | Run the [extended synthetic checks](WAZE_F15.md#check-dashboard-positions-and-damaged-labels) for all Dashboard positions, transitions, labels and two-frame output. |
| `make build/provider build/vehicle_guidance` | Build the C99 [nonblocking provider](PROVIDER.md) and C++98 [read-only label](MY_VEHICLE.md) tests. Both run in `make test`. |
| `python3 -I -B tests/bench_preflight.py` | Check the [backup comparison](PREFLIGHT.md) on synthetic archives, including internally consistent changes to one mirrored component and missing or stale evidence. |
| `make build/receiver_writer build/receiver_reader` | Build both portable [pipe interface](PIPE_SDK.md) tests. They also run under `make test` with malformed, late and partial data. |
| `python3 -I -B tests/bench_package.py --stream` | After building the Mac package and running `make receiver-test`, verify the installed SDK, the opt-in self-test, a changed-file refusal and C99 and C++98 clients against the installed receiver. |
| `make bench-package` | Rebuild a Mac release and [package the executable, library, headers, notices, cockpit and guides](BENCH_INSTALL.md) in a ZIP. The build prints both digests. Nothing is installed automatically. |
| `make build/menu_replay` | Link the [read-only report verifier](MENU_REPLAY.md) against the same ID6 host library used by the adapter. |
| `make check-arm` | Compile the menu interface, the selector, the display interface and CarPlay callers in C99 and C++98 for freestanding ARMv7 EABI. Checks sizes, selected offsets, alignment and the conservative instruction profile. These are relocatable objects only. |
| `make turn-lib` | Build the [portable turn archive](PORTABLE_TURNS.md) from C99 and C++98 sources without the vendor tree or a host generator. |
| `make check-turn-core` | Check isolated C99 and C++98 clients and compare the [portable turn library](#compact-turn-check) against 6,000 complete reference images and the independent ownership model. |
| `make build/idle_dispatch && build/idle_dispatch` | Check [withdrawal and restart](TARGET_READINESS.md#retrying-a-picture-after-stop) with 366 idle attempts, 244 pairs of retries after Stop, four fresh sessions, four stale deliveries and six BMW priority cases. Included in `make check-background`. No display or vehicle is accessed. |
| `make check-background` | Exercise both [background paths](BACKGROUND.md), independent confirmation, expiry, source changes and 9,786 numeral erasures across two layouts. |
| `make check-update` | Check selection, service qualification and restoration with the [extension held off](BACKGROUND_KIT.md#keep-the-extension-off-through-an-update). |
| `make check-update-process` | Interrupt real processes around each simulated selection. SQLite stores only generated markers. |
| `python3 -I -B tests/recovery_copy.py` | Exercise the [archive copier](RECOVERY_COPY.md) with generated data, including incomplete writes and independent verification. |
| `make check-pilot-process` | Interrupt a disposable [pilot host](#one-use-trial) on a Mac. SQLite is used only by the test. |
| `make background-kit` / `make check-background-kit` | Create the portable [source ZIP](BACKGROUND_KIT.md) or test isolated rebuilds, contents and repeatability. |
| `make check-arm-background-link` | Statically link four provider tests and both portable turn clients for ARMv7 Linux. |
| `make check-arm-card-link` | Also link the full renderer with C99 and C++98 clients and the generated Waze flow for ARMv7 Linux. |
| `make check-arm-link` | Use Zig 0.15.2 to statically link seventeen [ARMv7 Linux test programs](#arm-compatibility), including those nine. |
| `make check-arm-base-link` | Link seven [base calling convention](ARM_PROFILE.md) Linux clients and check their individual object files and final metadata. |
| `python3 -I -B tests/guest/check.py` | Run the [native restart exercises](GUEST_LAB.md) and negative controls for guest isolation, journals and incomplete reports. |
| [Arm Linux guest job](GUEST_LAB.md#run-locally) | Verify 21 boots on one disposable disk and [six portable file-sync boots](GUEST_LAB.md#six-more-boots-using-writable-file-sync-only) on another. A [three-boot disk-full test](GUEST_LAB.md#three-boots-with-no-space-left) requires four real `ENOSPC` failures, persistent start accounting and rollback once space returns. The [cache-loss profile](GUEST_LAB.md#discard-unflushed-virtual-disk-writes) repeats 21 boots with verified loss of eight unsaved sectors. All four profiles are required. A separate pinned run is needed to claim results for a particular release. |
| `make check-arm-run` | Optionally run all twenty-four programs on a local Docker builder that already supports 32-bit ARM Linux. |
| `make card` | Build the [single-frame converter](FEATURES.md#2-convert-one-decoded-frame). |
| `make test` or `make check` | Check linked imports and input hashes. Run suites in a temporary directory, compare all five output hashes and verify converter output. |
| `make audit` | Reverse the host and Waze reader patches in disposable copies, verify upstream Git blob IDs and local SHA-256 values, then reapply the patches and compare every byte. |
| `make guard` | Check the profile rejects a QNX target macro and the adapter rejects a build without the host flag. |
| `make check-preview` | Run tests, check all embedded pixels and verify the HTML, metadata and README thumbnails. |
| `make preview` | Run tests and regenerate `docs/preview.html` and the two PNG files in `docs/assets/` from the fixed fixture list. |
| `make verify` | Run the audit, host guards, tests and preview verification. |
| `make check-evidence` | Check bounded P6 inputs and replay standard guidance-only startup histories. No images, account or vehicle required. |
| `make cockpit` / `make check-cockpit` | Rebuild or compare [the interactive HTML](COCKPIT.md), including the exact WebAssembly bytes. Both require the pinned Zig toolchain. |
| `make video` | On macOS, run the portable tests and [H.264 replay](../tests/video_mac.cpp). |
| `make browser` | Use isolated Chrome profiles to check recovery across restarts, responsive layouts, the download and offline use. |
| `make coverage` | In the test environment below, regenerate the native, Python and JavaScript coverage reports in an isolated tree. |
| `make ci-macos` | Run the ARM compile and link checks, sanitizer build, video replay, bench install, two [300-picture provider streams](BENCH_INSTALL.md#test-a-longer-route), reproducible cockpit build, coverage and browser restart test. |
| `make preview-browser` | Test the exact offline download and the English and Russian My Vehicle lists at nine viewport sizes. These include all four saved center-screen candidates from the [backup check](PREFLIGHT.md). |
| `make ci` | Run both `ci-macos` and `preview-browser` locally. |

The [receiver clock test](../tests/receiver_faults.cpp) checks 18 terminal replies. For Stop, BMW takeover and yield it simulates 121, 1,199 and 1,200 ms between accepting the event and preparing the reply. Each runs with a writable and a stalled pipe. The reply deadline is the earlier of event expiry and 120 ms after the reply becomes ready. A prior Mac job stopped with `stream factory eof output`. Pausing the synthetic reader mid-picture for 170 ms reproduced that label locally. This establishes one possible cause. The older label did not identify the failing record. The [updated test client](BENCH_INSTALL.md#if-playback-stops) separates frame exchange from handback while keeping the receiver limits intact.

The Mac job checks executable imports and runs the four independent command-line playback suites in groups of up to four workers. Two workers split the synthetic Dashboard positions. A separate writer streams each generated pair through a pipe while the test reads replies. The tests still use separate processes and require every result. Real-time receiver tests, video decoding and supervised trials run separately from those groups.

After testing, `build/frames/` contains five 286 × 150 raw BGRA files and `sequence.json` with the measured image sizes and surface sequence. With a custom build directory, use that directory in place of `build`. The test binary uses private temporary preference files. Run it through Make to create and isolate that state.

## Compact turn check

The [portable turn archive](PORTABLE_TURNS.md) links the [common confirmation and timing code](../src/f15_turn.cpp) and [delivery gate](../src/f15_delivery.c) with a [C++98 renderer](../src/f15_turn_render.cpp). The full Mac library uses the normal [renderer](../src/f15_card.cpp). Only the host verification step runs the [C++14 artwork generator](../tests/turn_atlas.cpp). It checks both pairs of left and right silhouettes against the pinned artwork and reproduces the checked-in [row data](../src/f15_turn_rows.hpp). See [source notices](../SOURCES.md).

- The timing and drawing objects use C++98 mode with pedantic errors and without exceptions or RTTI. The delivery gate uses C99. The [isolated build](../tests/turn_isolation.py) needs no vendor headers. It checks the archive members and external references. Full banner recognition retains ordinary project instrumentation and C++14.
- The [C99 and C++98 clients](../tests/card_caller.c) link with the C driver. [Every direction from 1 through 1,500 metres](../tests/turn_match.cpp) must match the full reference surface byte for byte, with two distinct observations, a fresh display decision, a scheduled retirement and handback to BMW. The [independent owner model](../tests/owner_model.cpp) also runs against the archive.
- Only generated inputs are accepted by these tests. The standalone archive, clients and ARM binaries stay outside both Mac packages. No supported vehicle provider, QNX build, hardware timer or display transport is implied.

### One-use trial

The [parked worksheet test](../tests/parked.test.cjs) checks all 693,360 combinations of display and observations. Each BMW output has 345,600 combinations. Each simulator output has 1,080. A new route or changed following turn behind Spotify cannot qualify as a change to the current instruction. A positive factory result also needs readable BMW speed, signs and a working steering-wheel media list. A missing baseline sign or list leaves the comparison open. A lost or altered list stops the test. The [12 handoff cases](TARGET_READINESS.md#factory-media-and-long-idle) verify that a returning cue still yields to warnings or missing factory information.

The [display readback tests](../tests/lab.cpp) compare explicit reports, a charcoal card and a centered black card byte for byte with the paired owner for all 6,000 turns. One corroborated image enters the simulated display per turn. The endpoint has a separate clock. These checks cannot measure physical presentation or retirement latency. Capability checks reject inconsistent owner names and levels, side area conflicts, unknown flag values and origin bounds that exclude the nominal box.

The [subscription suite](../tests/background.c) exercises 258 cases with a picture visible and another queued. It changes one of 43 display or protection conditions on receipt, timer or handoff for both source types. It separately rejects unknown or intersecting BMW areas on the first observation. Other cases cover sign absence with a fixed reservation, cancellation and restart with the same primary turn, superseded observations and bright marks on distance labels. The original scope is also checked in the [startup approval](PILOT.md).

The [two-area model](../tests/background_model.c) checks 16 possible observations in each position for both sources. Of 512 ordered cases, 24 had two valid, distinct areas and 488 were rejected. These include one empty area next to a 286 × 150 area in either order. After initial acceptance, separate tests withdraw on identity changes or swapped areas even when the sizes still agree. The delayed handoffs below exercise the same failures after submission.

Each delayed test has its own simulated display link. The observer checks single operations and the separate batch callback. A negative control verifies that even a batch attempt fails the check. The 32 accepted cases verify the expected picture and normal cleanup. All 416 denied cases cancel local work and require **zero further display writes** through the delayed reply, expiry and shutdown. A clear command could affect a new owner. Local cancellation alone cannot prove physical erasure. The matching bench still has to demonstrate independent retirement and continuing BMW visibility.

The [instruction fixtures](../tests/instruction_reader.c) exercise 12,000 clean drawings, 9,786 complete numeral erasures, a compact layout and negative controls. The centered black layout admits some additional icon and label positions. Real pixels can still be ambiguous. No original plane from the [visual phone check](INSTRUCTION_CARD.md) was used. Keep the uncorroborated reader diagnostic.

### Damaged instruction cards

`make check-background` includes the following original drawings and [independent confirmation tests](../tests/background.c).

- A covered U can resemble an ordinary arrow pointing the other way. Mask one corner, then cut a second notch across the arch. Check both orientations, including a wide notch. Neither may produce an arrow.
- Keep an intact 880 m reading. Superimpose 380 m and 830 m with 25 relative placements, including exact alignment. Reject all 25. Check two occlusions on an 8 separately from an inset 3.
- Repeat a damaged picture or even a perfectly legible conflicting direction or distance. Require immediate withdrawal, no pending ticket, a blank guidance surface and fresh agreement before recovery.

The following comparisons ran separately from CI. Attempts include related drawings, equivalent masks and layouts used to refine the checks. The figures describe those inputs only.

| Generated challenge | Earlier reader | Revised reader |
| --- | --- | --- |
| 531,379 icon attempts with a fixed 120 m label | 32,517 wrong directions | No wrong directions. Gained 3,748 correct short U-turns and withheld 3,130 previously correct damaged turns |
| 24,000 centered black cards with a Latin metre mark | 14,742 exact | 24,000 exact |
| 24,000 equivalent cards with a Cyrillic metre mark | All blank | All blank |
| 1,440 kilometre labels in each unit family | All blank | All blank |

The fixed card sets combine four directions, four shape selections and every distance from 1 to 1,500 m. They use numerical observations of [alternate shapes](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/src/carplay/cp_alt_tpl.h#L1-L8) with the [unit families separated](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/scripts/alt_card_templates.py#L100-L102). No external glyph tables are included in this reader. The icon challenges also used original drawings. Do not combine counts across panels or extrapolate to a phone.

In a separate 10 fps H.264 check, 1,920 generated Latin metre labels were each tested as raw luma and after three libx264 encodes. The revised reader returned 1,920 exact raw readings and 1,589, 1,302 and 899 exact readings at CRF 16, 23 and 32. The rest were blank. All 480 empty or kilometre controls stayed blank at each setting. These are local codec experiments. Real format, contrast, timing, route identity, permission and factory display ownership still need independent evidence.

A second panel held back for evaluation varied label, position and contrast on 3,840 more generated cards. The revised reader returned 3,840 exact raw readings, 3,305 at CRF 20, 2,072 at 27 and 854 at 34. All other results were blank, including 960 additional controls at each setting. In the most compressed version one previous wrong reading disappeared and two previously correct readings were withheld.

### Priority and supervised starts

The [background model](../tests/background_model.c) predicts the outcomes of 12,500 generated operations on both input paths. It checks display retirement, pending ticket identity and 500 final vetoes. Alternating the order at overlapping expiry boundaries protects a newer update when the previous image must clear.

The same model compares 78,732 synthetic layout decisions against independent 64-bit intersection lengths. It varies all four edges of each of the three reservations on both paths with signs visible and reserved. Of these, 7,008 qualify and 71,724 fail, including 960 conflicts between the BMW areas even though neither touches the guidance interior. A real monitor still needs to verify ownership and visibility independently.

Run `make check-pilot-process` on macOS with the standard SQLite headers, library and Python module. The [supervisor test](../tests/pilot_process.py) starts fresh processes against a private, disposable ledger. It kills its own [fixture](../tests/pilot_process.c) at five boundaries including before and after the database commit. It also changes the approved digest or revokes the grant while a request is in flight. All eight competing processes must pass their initial check together. Exactly one can spend the grant and open a subscription. No other process may start using the same spent grant. For an interrupted request before commit, the supervisor explicitly withdraws the unused grant.

These are real local processes and synthetic approvals. The test makes no claim about survival across loss of storage power, authentication of a vehicle package, automatic startup or removal on actual hardware. The separate [pilot contract](PILOT.md) requires the deployed supervisor to handle those responsibilities.

### Late display changes

Run `make build/waze_flow && build/waze_flow`. The [paired owner test](../tests/display_handoff.hpp) refreshes a turn every half second, then queues another picture while the old one is still valid. At 21 seconds on a simulated clock, the next operation is a source update, a monitor check or final presentation. Each operation must withdraw both pictures when the destination changes, becomes unknown or loses permission. A late callback with the original permission restored must fail. In three controls with unchanged ownership, the delivered pixels must match the initial nonblank turn. A new source update replaces the pending picture. Each deadline must still derive from the accepted observation, never from delivery time.

The time models a [late report on an older F15](https://github.com/Metsavend/nbt-aacp/issues/2#issuecomment-8111423301). It sets no startup waiting period. The test supplies the status explicitly. [Detecting a layout change and clearing real displays](TARGET_READINESS.md#recheck-the-layout-after-startup) remain bench requirements.

### Delay before presentation

A [reported distance lag on an F36 with 6WB](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/555) prompted a check at the last handoff. The car, source and physical display path differ from our F15 target. The test clock models delay before presentation. A real display owner must also enforce the original deadline after accepting a picture.

Run `make check-dispatch-delay` in the complete checkout for the [660 cases in CI](../tests/dispatch_delay.c). Then run `build/dispatch_delay --sweep` for 12,603 cases. Both use a direct report, a dark instruction image and a centered black instruction image. The sweep adds 0 through 4,000 ms of delay in 1 ms increments to the earliest presentation attempt. It keeps the original timer running.

With the simulated source, 3,579 attempts arrived in time and 8,424 expired. All timely submissions retired at the original deadline. All 600 cancellation, priority and changed-display cases suppressed the prepared turn. These include BMW guidance and warnings, unknown speed or sign protection, camera and media priority, a changed step, a changed picture area and Stop. A late completion after closure must never revive the picture. The counts measure synthetic decisions. They cannot establish actual HUD latency.

### Display timing in a separate process

`make receiver-test` also runs a [display worker](../tests/display_isolation.py) against a [local client](../tests/display_isolation.cpp). Sixteen generated cases use 17 client processes. They exercise stop and end of stream, partial delivery, priority before and after a handoff, old callbacks, recovery and stalls. The worker times the erasure of a local buffer even if the client hangs. A deliberate stall of the worker itself must expose a late erasure. The measured margin only applies to that run. Timing and actual disappearance on a physical display need separate tests on the matching bench.

## Freestanding Arm libraries

`make check-freestanding` builds the [shared guidance and recovery libraries](ARM.md), checks their metadata and compiles seven dynamic test clients. CI links the Arm clients and runs native selection, recovery and restart processes. The recovery process also links independently when the guidance file is missing. `make check-background-kit` reconstructs the optional ZIP twice from isolated snapshots. Local checks also cover invalid role assignments, unexpected payloads, incomplete loader evidence, unwanted imports and runtime paths. The original source-only kit carries no generated binaries. The exact pair test reconstructs the trusted archive digest and checks the inputs again after linking. Tests reject a changed byte with valid ELF metadata, stale static archive members, unlisted headers and modified records.

The optional `make run-freestanding` test uses a trusted armel runtime. A local Armv7 Linux rehearsal passed with Zig 0.15.2 callers. A separate GNU 4.4.2 caller build passed against the same two Clang-built libraries. The expanded sweep compares every byte of 6,000 cards per source through the dispatch API. It supplies semantic maneuvers and two synthetic dark instruction layouts for 18,000 comparisons. Separate regressions check a same-step countdown, repeated conflicting images and cancellation without a new frame. Six generated records transfer to an isolated restore process. Its separate restore tests mutated each of 112 record bytes across four starting states, then exercised competing selection, read failure, lost acknowledgment and failed qualification. In each rehearsal a third process reloaded the restored selection and rejected a second rollback. Both rehearsals used emulation.

The compiler's Linux import libraries are link-time aids. An early attempt to use one as the runtime interpreter failed before the host test started. The runner now checks for an executable entry in both real Linux runtime files. QNX execution and production display behavior remain unverified.

### Process exits during a change

Run `make check-background-kit` from the checkout. The host test uses the matching C selector source with the freshly built guidance digest. CI also links separate Arm Linux callers. To run these callers against both shipped libraries, verify and extract the [Arm kit](ARM.md), then run from the corresponding trusted checkout

```sh
python3 -I -B tests/selector_exits.py "$EXTRACTED_ARM_KIT" "$ARM_KIT_SHA256" --armel "$LOCAL_ARMEL_ROOT"
```

`EXTRACTED_ARM_KIT` is the absolute path to the folder containing `QUALIFICATION.json`. Supply the trusted full ZIP digest and the same Linux armel sysroot used for `make run-arm-kit`. The optional Arm test uses a local Docker builder, no network and no host mounts. It passes only synthetic test records to a second filesystem containing the recovery library alone. Omit `--armel` and its argument to run native code and link both Arm callers without Docker.

Each execution starts 500 child processes. The fixture exits immediately at 102 points during selection or automatic reversal and 32 during explicit recovery. The cases include an empty or populated prior slot, refusal at each new selection phase, partial and complete temporary records and exits after atomic replacement. A separate caller checks the complete marker at restart, including its revision and disabled state. It refuses to use leftover temporary files as authority when the actual record is absent, truncated or overlong. All 140 stale requests are blocked.

This is a serialized, single-writer process test. Its raw records share one test ABI. A committed marker alone cannot prove final readback, grant a new trial or establish recovery after power loss. A real provider still owns durable storage, independent permissions, startup and the verified return to the original system.

### Load and release each library

Run this optional test from the matching reviewed repository checkout or a trusted extraction of the matching Arm kit. Use the same absolute paths and independent full ZIP digest as the process exit test.

```sh
python3 -I -B tests/loader_cycle.py "$EXTRACTED_ARM_KIT" "$ARM_KIT_SHA256" --armel "$LOCAL_ARMEL_ROOT"
```

With no mode selected, this checks the kit and links a test caller that has no dependency on either optional library. CI exercises this path, rejects a bad digest and a separately valid kit with different test sources, and checks compiler input isolation. The test rebuilds the exact archive bytes in memory and checks every declared source against the trusted test harness. It compiles from a private copy of the matching headers, [dispatch fixture](../tests/dispatch.c) and [loader client](../tests/loader_cycle.c). The build uses a private snapshot with isolated includes.

With `--armel`, the local unprivileged Linux test first starts in a scratch filesystem missing both libraries. It verifies both opens fail. In a second filesystem with both files present it repeats six synthetic handovers six times inside one process. It covers populated and empty previous slots with either a successful response or a lost first or final acknowledgement. Each cycle exercises dispatch, drops the call table, closes guidance, restores through a separately opened recovery library and reopens recovery to reject the stale request. The simulated owner must receive and deny the first read before granting separate permission. Selection stays off throughout.

The fixture verifies the source library for each function. It confirms the loader can see a resident module 108 times, balances those references, then checks the loader reports both modules absent after each of 108 lifecycle closes. The [QNX provider mode](ARM.md#test-a-client-that-starts-with-neither-library) is designed to link the equivalent client on a licensed host. CI inspects the actual command plan, verifies generated metadata and uses a test double to exercise output handling. This tests the Linux loader and an in-memory selector. A close cannot prove physical memory reclamation, QNX behaviour, power-loss safety or recovery of an unbootable system. The separate process test covers recovery with guidance missing from disk.

## ARM compatibility

The [backup inventory tests](../tests/guest_evidence.py) use disposable transfers. They split each QNX startup marker at all three possible points across a read boundary, distinguish repeated observations from separate paths, ignore unrelated documents and reject damaged archives before the marker scan. Read the [limits of these counts](GUEST_EVIDENCE.md#a-clue-when-the-filename-is-unfamiliar) before interpreting a match.

CI checks caller layout and [24 compiler configurations, four packing cases, ten instruction profiles and twelve divide settings](../tests/arm_compilers.py) with Clang and links seventeen static test executables for the ARMv7 hard-float Linux ABI with musl. All inputs are generated. None of the executables belongs in a release package.

- Three link the portable C++14 CarPlay host without exceptions or RTTI to C99 and C++98 clients and the display arbitration test.
- Four cover the pipe reader, writer, nonblocking provider and [visible banner provider](BANNER_PROVIDER.md). They include cancellation during a partial write, row padding and original picture deadlines.
- One links the C++98 [My Vehicle caller](../tests/vehicle_arm.cpp) with the C host and its C99 tests.
- Three link the [card renderer](../src/f15_card.cpp) with both [SDK clients](../tests/card_caller.c) and the [generated Waze flow](../tests/waze_flow.cpp). These include the independent owner path. The renderer retains C++ exceptions so it can retire a failing reader at the C interface.
- Two link the [portable archive](PORTABLE_TURNS.md) to C99 and C++98 clients using the C linker. Run `make check-arm-turn-link` for these two alone. On the host, `make check-turn-core` streams the complete 6,000-image sequence from the full renderer and each portable client. [The verifier](../tests/turn_pixels.py) checks exact length and SHA-256, including transparent padding. The kit tests also check empty, short, oversized and changed streams.
- Four exercise [background guidance](BACKGROUND.md) and the supervised trial, the [separate instruction reader](../tests/instruction_reader.c), [display callbacks](../tests/dispatch.c) and [inactive release selection](../tests/update.c). Test assertions stay enabled in optimized ARM builds.

For optional execution, use a trusted local Docker engine with Buildx and working `linux/arm/v7` support. The selected `default` or `desktop-linux` context must use an existing local Unix socket. Run `make check-arm-run`. Only the seventeen hard-float programs and seven additional [base AAPCS clients](ARM_PROFILE.md) enter the build context. The build starts from scratch and runs the tests as an unprivileged user with networking disabled. It leaves local build cache and publishes no image. A missing runtime or unsupported architecture fails the target. No change to Docker is required for the normal CI suite.

An earlier local ARM run passed 789 checks per CarPlay caller, 190 display checks, 259 sender checks, the incremental reader suite and 1,091 host checks including all six C++98 entry lifecycles. That result predates the five card and turn links. The clients exercise the callback boundary with a test decoder. Check the current release report for execution status. Mac VideoToolbox, QNX, target libraries, physical output and an iPhone session each need separate evidence.

## Mac recovery rehearsal

The [rehearsal](BENCH_INSTALL.md#rehearse-an-upgrade-and-rollback) checks a previous build, the candidate in isolation, the selected candidate and the restored previous build. The optional stream runs once. Cleanup must leave the disposable installation empty. The [package tests](../tests/bench_package.py) also stop on stale selections, invalid digests, incompatible checkers and failed playback. CI uses generated data only.

The packaged command also runs with real video playback under `make ci-macos`. The two manifests differ by a guide change. This tests the packaged lifecycle offline without downloading a prior binary. Testing an actual older release requires its separately reviewed kit.

[Abrupt-exit tests](../tests/bench_interruptions.py) stop a disposable child without running its Python cleanup callbacks. After each exit a different process checks the surviving filesystem. The 29 cases cover first install, upgrade, failed-copy cleanup, start reservation, rollback, cancellation of a pending switch, recovery of a blocked start, and both inactive and final removal. They check which generation can run, the retained bytes and the start count. Related tests cover a destination created during publication and a rollback requested against an outdated active digest.

The [interrupted guard tests](../tests/guard_interruptions.py) add 44 hard exits. Four stop a first reservation, a third reservation, a healthy close or a close with no published picture. Each resulting installation starts ten more trials around publishing the rollback record, removing the guard, selecting the fallback and syncing directories. Until selection succeeds, a pending record blocks the suspect build. After selection the fallback can reserve a start and close cleanly. A stale rollback is refused. [Additional controls](../tests/guard_rollback.py) cover 13 I/O errors, an ordinary upgrade interrupted at zero strikes, replaced records with identical bytes, a legacy fallback, a busy lock and missing or modified packages. The [cold-boot lab](GUEST_LAB.md) also checks an interrupted close and interrupted rollback on one persistent virtual disk.

The [archive tests](../tests/bench_preflight.py) build synthetic ZIPs and check mismatched sources, revisions, names, records and bytes. A private local run can additionally compare all three originals with the trusted transfer. A successful comparison establishes internal consistency of the saved data. Process interruption and a physical power failure have different recovery requirements. See the [installer comparison](INSTALLER_COMPARISON.md) before interpreting any of these results as vehicle evidence.

## Coverage gate

On macOS, `make ci` also tests the released Mac package in a private disposable directory. [The test](../tests/bench_package.py) verifies the archive, installs its exact payload, compiles callers against the installed headers, runs the installed receiver with real pipes, checks the inventory again and removes the package. [Installer fault tests](../tests/bench_install.py) use disposable files. Neither test runs a vehicle installer or reads an actual backup.

The [GitHub Actions workflow](../.github/workflows/ci.yml) runs **F15 coverage gate** for pushes to `main`, pull requests, merge groups and manual runs. The job uses a macOS 26 Intel runner, read-only repository access, pinned action commits and Node.js 24. A failing command, missing counter set, unmeasured implementation file or missed covered-scope line or branch fails the job. The [`main` branch rule](https://github.com/Flippylolz/bmw-f15-waze-hud/rules/29839233) requires this check from GitHub Actions on an up-to-date branch.

The five programs in each `make window-test` run share a five-minute limit. In the sanitizer and coverage runs, `standard` and `window_app` process large batches of synthetic pictures and can each use up to 120 seconds within that total. The other programs and ordinary builds retain the 60-second limit per program. The runner reports elapsed time per program and stops on the first failure. The reader still expires a turn after 1.2 seconds.

The full suite also runs locally on Apple silicon. Neither host architecture establishes support on a BMW head unit.

To reproduce the job on macOS, install the Xcode command line tools, a recent Python 3 with `venv`, Chrome and Node.js 24. The [GitHub runner image](https://github.com/actions/runner-images/blob/main/images/macos/macos-26-Readme.md) includes Chrome. Each browser test uses a new temporary profile. The test-only [coverage.py wheel](../.github/coverage-requirements.txt) has a pinned SHA-256. Install [Zig 0.15.2](https://ziglang.org/download/#release-0.15.2) on `PATH` to compile the native logic for the browser. Confirm the archive hash against the [official download index](https://ziglang.org/download/index.json). CI rotates through three [Zig-listed mirrors](https://ziglang.org/download/community-mirrors.txt) and falls back to the official release site on download errors. The [archive verifier](../tests/zig_archive.cjs) requires the exact Intel macOS size, SHA-256, archive signature and signed filename against the [published release key](https://ziglang.org/download/) before extraction. A failed integrity check stops the job. See [Zig’s mirror guidance](https://ziglang.org/download/community-mirrors/). No system-wide installation is needed. Tests work offline once the tools are available.

```sh
python3 -m venv build-ci
build-ci/bin/python3 -I -m pip --disable-pip-version-check install --no-index --no-deps --require-hashes -r .github/coverage-requirements.txt
PATH="$PWD/build-ci/bin:$PATH" make ci
```

The mandatory job first exercises connection failures, partial transfers and checksum rejection offline with `python3 -I -B tests/deck_transport.py`. It also runs `python3 -I -B tests/deck_compat.py --download`. This separate [compatibility check](DECK_VIEW.md) downloads four test files from the pinned iDriveDeck revision, verifies all four SHA-256 values before compilation and builds the test in a temporary directory. A local checkout of the same revision can provide the files offline.

| Implementation | Required result | How it is measured |
| --- | --- | --- |
| Native C and C++ | 100% lines, functions and branches | Apple Clang source instrumentation, separate profiles for each executable and LLVM’s LCOV counters. Both mapped definitions and emitted functions must reach 100%, including the standalone and fault-injection builds. |
| Python utilities | 100% statements and branches | [coverage.py](https://coverage.readthedocs.io/en/latest/branch.html) records execution and branch destinations. The gate checks individual missing lines and arcs. |
| Inline JavaScript for all five pages | 100% lines, functions and branches | Node executes the [preview](../tests/preview.test.cjs), [cockpit](../tests/cockpit.test.cjs), [startup rehearsal](../tests/startup.test.cjs), [guidance worksheet](../tests/handover.test.cjs) and [parked test](../tests/parked.test.cjs) scripts. The cockpit tests use the real WebAssembly module. The startup tests compare 4,352 histories with the Python simulator. The worksheet tests cover all 16 four-turn blank patterns and both handover checkpoints. |

Clang can record an unused inline definition for every including file, even when it emits no code there. The gate preserves the full profile, including zero counters. It checks each definition by source, line and name, then separately checks each emitted full symbol. Hits for the same source, line and full symbol are pooled across executables. Symbols with distinct translation-unit prefixes stay separate. [A negative control](../tests/coverage_native.py) keeps one copy uncalled while its sibling runs, leaves a distinct helper unused and misses a branch. All three must block coverage. No source file, line or branch is removed by this distinction.

The [coverage script](../tests/coverage_gate.py) measures `src/`, `tools/`, the F15 encoder and executable edits in the [host patch](../patches/clusterhud-v0.5.21-host.patch) and [reader patch](../patches/ftojke-rc7-row-offset.patch). The gate fails if either patch loses its coverage counters. The branch and line counts can vary with the compiler. The browser build uses the same native source as the instrumented executable. It is also checked with [direct WebAssembly tests](../tests/wasm.cjs). Other test harnesses, the coverage runner itself, build configuration, unchanged third-party code and wrapped excerpts, declarations, data-only initialisers, documentation and generated media are outside the coverage denominator. Profile lookup, source hashes and fixture comparisons check the data. A green check covers the simulator, with no inference about the real vehicle.

The runner builds from scratch in a temporary directory. It exercises a corrupted preview and the [converter](../tests/card_faults.cpp) and [fixture](../tests/fixture_faults.c) failure paths with private test doubles. These include terminal input and output, failed reads, compression, encoder rejection, short writes and failed flushes. The production converter contains none of the fault injection.

### My Vehicle entries

The [six-entry prototype](MY_VEHICLE.md) shares a single generated table with the two sets of XML and the browser. The gate checks regenerated bytes, root targets, text models, distinct relative weights, permitted actions and translated titles. [WebAssembly tests](../tests/wasm.cjs) compare all twelve XML files to the compiled module. [Browser tests](../tests/browser_preview.cjs) exercise both menu modes and languages, Back, repeat entry and expiration of an offline reading.

The pinned fake checks the public callback declarations and the parcel-based lifecycle. It cannot deliver a native visibility map. The [independent dispatcher test](../tests/vehicle_dispatch.cpp) exercises typed extraction, distinct events, invalid inputs, owner failures and late callbacks. [CarPlay tests](../tests/carplay.cpp) verify the original expiry survives a busy retry and that a suppressed, expired or unrepresentable result cannot become a fresh turn. No coverage figure asserts physical BMW support.

## Change scan

The second required check, **F15 change scan**, depends on four [CodeQL](https://docs.github.com/en/code-security/how-tos/find-and-fix-code-vulnerabilities/configure-code-scanning/configuring-advanced-setup-for-code-scanning) jobs, **F15 offline preview** and **F15 Arm cold boots**. GitHub runs the extended security queries for C/C++, Python, JavaScript/TypeScript and Actions. Each job reads its own local SARIF reports and rejects findings, missing results or unsuccessful analyses. No scan database or source snippets are published by the scan. The [report reader](../tests/check_scan.py) has [negative tests](../tests/scan_cases.py). A clean report establishes only that these queries raised no findings on the scanned revision.

The offline preview job runs the [download test](../tests/browser_preview.cjs) on Ubuntu with Chrome. The macOS job checks the exact embedded WebAssembly build and tests browser recovery separately. The [Arm guest](GUEST_LAB.md) job runs on Ubuntu using a separate build, isolated Docker containers and software emulation. Both the strict profile and portable storage profile must pass. A failure or skipped result in the security matrix, download test or guest job blocks the change scan.

The preview process reports success only after completing the checks and closing its temporary session. Run `node --test tests/browser_exit.test.cjs` to simulate six interruptions during setup, including a browser that exits with status zero before answering. The coverage job runs these tests separately from the real browser check.

For a proposed automatic refresh the job also uses the verifier from protected `main`, independently retrieves the upstream release and compares the entire proposed Git tree. The publisher checks both required checks, the four analysis jobs, the offline browser result and the exact head again before it requests a merge. [Refresh safeguards](UPSTREAMS.md) cover the bot identity, workflow ID, branch and content checks. A label cannot opt a PR into this flow. The read-only CI jobs receive no repository write permission.

The simulator, fixture generator and test backend request owner-only file access when creating test output. The [shared file helper](../src/f15_private_file.h) rejects a symlink as the destination file. Tests also check the permissions of newly written frames, backend state and the local simulation log.

## GitHub Pages

The offline [My Vehicle checks](../tests/browser_preview.cjs) compare the first and last six visible rows in Factory at six browser sizes. They verify the eight-row order in both languages, the 14-row layout in Demo and Read-only, the six-entry shortcut and focus on return to Factory. Short landscape windows also check that the full menu panel fits vertically. These checks cover the browser layout only.

The [public preview](https://flippylolz.github.io/bmw-f15-waze-hud/) serves [the checked HTML](cockpit.html). The same bytes back the homepage and the **Save offline** download. The browser test also downloads the embedded [parked worksheet](parked.html) from that offline copy, checks every byte, then opens and exercises it with the network disabled. The [browser test](../tests/browser_preview.cjs) uses a loopback server and a disposable Chrome profile. At ten widths it checks both BMW menu pages in English and Russian, opens each My Vehicle entry and verifies the return selection. It also checks the two HUD views, route handoff, shortcuts and split screen. The test downloads the standalone page, compares every byte, stops the server and reopens the file with networking disabled. It checks the default BMW page, `#vehicle`, `#menu`, favorites, tile reordering, reset, simulated map selection and engine reports.

The [CI workflow](../.github/workflows/ci.yml) packages the site after **F15 coverage gate** and **F15 change scan** both pass on a push to this repository's `main`. It reads only the tested HTML and the [share image](assets/cockpit.png) from that Git commit. The resulting [Pages artifact](https://github.com/actions/upload-pages-artifact) contains `index.html`, `cockpit.html` and `cockpit.png`. No working directory, logs or diagnostic data are uploaded.

The separate publish job has no checkout. It checks the current `main` revision again before calling [deploy-pages](https://github.com/actions/deploy-pages). Only this job receives Pages write and identity token permissions. The [GitHub Pages workflow](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages) uses the `github-pages` environment, restricted to the `main` branch. Pull requests, forks, merge groups and manual refresh checks skip both publishing jobs.

## Test results

| Check | Result | What it establishes |
| --- | --- | --- |
| [Profile suite](../vendor/clusterhud/tests/profile/test_profiles.c) | Passed | The new family can be explicitly selected. The existing families still resolve. |
| [Simulated MOST backend](../vendor/clusterhud/tests/most/test_most.c) | 1,318 checks, 0 failures | The upstream regression suite runs with the actual rendering functions and fake link. |
| [F15-specific lab](../tests/lab.cpp) | 259,741 assertions, 0 failures | Cropping, torn banners, missing symbols, isolated marks, negotiation, bitmap rendering, queues and clearing. Counts include per-row and per-column checks. |
| [Decoded player](../tests/stream.cpp) | 185 checks, 0 failures | Padded YUV planes, busy and partial callbacks, clock rollback, delayed frames after rejection, expiry during unrelated video, handoff at the deadline and two pictures through the fake backend. |
| [CarPlay provider](../tests/carplay.cpp) | 6,160 checks | Explicit selection, confirmed feed and geometry, handoff inside callbacks, blanks with a one-second delay, display reacquisition, replacement after a timeout, duplicate access units and bounded recovery. |
| [Private route comparison](../tests/route_check.py) | 1,296 four-frame patterns and up to 600 frames | Independent labels, optional opaque or transparent masks, mirrored arrows, one-pixel changes, stale output, file changes and final withdrawal. |
| [Engine menu replay](../tests/menu_replay.py) | 0–32 retained rows | Read-only access, actual labels, paging, wrap, partial or malformed input, privacy and output errors. |
| [Local backup comparison](../tests/backup_check.py) | Synthetic directories | Correct copies, equal-size changes, missing entries, links, incomplete reads and concurrent changes. |
| [Stream replay](../tests/replay_checks.py) | Four playback rates | Continuous I420 input, exact output, split writes, early EOF and broken pipes. |
| [Control choices](../tests/controls.cpp) | All 13 choices | Confirmation, session and sensor mismatches, interlocks, unsupported modes and independent readback. |
| [Engine faults](../tests/faults.cpp) | Passed | Import, stale reports, unavailable or partial data, permanent faults, archive failures, duplicate confirmation and failed rereads. |
| [Menu integration](../tests/suite.cpp) | Passed | Uses the same simulator as the browser and the [ID6 menu](../tests/idrive.cpp). Actions are scoped by application, screen and ticket. |
| [Native host](../tests/host.c) | C99 and C++98 callers passed | Both link against the same C++14 archive. Tests cover permission defaults, imported reports, validation, reentrant callbacks, renderer output and ticket lifetimes. |
| [Read-only display](../tests/deck_view.cpp) | C++98 caller and [upstream HMI checks](../tests/deck_compat.cpp) | Exercises initialization, state-specific visibility, manual reads, paging, deactivation, late callbacks and shutdown without granting write access. |
| [Menu and guidance together](DECK_VIEW.md#menu-and-guidance-on-one-clock) | 194 grouped HMI checks, 528 independent entry checks, 32 Waze status checks and two sets of 64 CarPlay checks | The scripted route survives menu changes. The Waze row uses the original accepted picture deadline, withdraws a stale turn and yields to explicit factory navigation. Late events leave both displays alone. |
| [Recovery](RECOVERY.md) | Browser, native and desktop tests | Interrupt a pending confirmation, verify redaction and retention, refuse replay and preserve a previous record on storage failure. |
| [Mac candidate trial](BENCH_INSTALL.md#try-a-build-before-selecting-it) | Temporary installation and guarded upgrade | Check mixed formats, a wrong digest, compiler timeout, a changed active build, an interrupted switch and rollback. |
| [Mac selection check](BENCH_INSTALL.md#identify-the-active-mac-build) | Read-only after simulated sync failures on both sides of the rename | Check both digest orders, partial and changed staging records, a blocked or interrupted switch, missing builds, lock contention, changed payloads and an inconsistent second read. Verify that inspection preserves the active selection and start count. |
| [Interrupted navigation](../tests/deck_provider.cpp) | Pinned test menu | Drop the receiver halfway through a replacement picture. Withdraw the old turn and reject late results. Reuse the same menu with a new session. |
| [Cockpit](../tests/cockpit.test.cjs) | Passed | Five scenarios, all mode choices, local image and report handling, cancellation, recovery and guardrails. [Native and browser output](../tests/wasm.cjs) agree on every pixel of the five images. |
| [H.264 replay](../tests/video_mac.cpp) | 50 frames, 40 cards, 10 blanks, one clear | Apple VideoToolbox encodes a moving synthetic map at 25 fps. The session accepts Annex B access units and decodes the received bytes. The two display paths must agree pixel for pixel. Each accepted card has at least 94% bright-pixel mask intersection over union with its uncompressed reference, no output below the banner and a size within budget. |
| Software I420 cover | All 42,900 positions matched | The software player’s colour conversion at each intended source position matches the 286-column crop. A separate greyscale card produces the same BGRA and planar result. |
| [Encoder comparison](../vendor/hudplus/src/reference.c) | 6,059 of 6,059 byte-identical | One marker, two solid images, 48 deterministic stress images, four secondary turn cards, four recognized banners and 6,000 generated owner-report cases. Independently decoded pixels also matched. |
| [Display handoff](../tests/display_handoff.hpp) | 51 takeover and invalidation cases plus queue, paired-owner and timing tests | Test a separate consumer timer, loss of display ownership, wrong destination or step, stale callbacks, cancellation, delayed handoff and independent expiry. |
| [Standard results](WINDOW_REVIEW.md#read-the-results) | 95 generated observations at fixed times | 55 visual matches, four blanks including initial checks, 26 dated reminders and 10 map-only previews. No phone, live stream or driving claim. |
| Reference marker | 2,408 compressed bytes plus 10 envelope bytes | The total of 2,418 matches the published test length. This is a reconstructed pattern. The original captured payload was unavailable for a byte comparison. |
| Simulated card sequence | 21 → 22 → 21 → 22 → clear | All four uploads match the checked encoder. Each full image precedes its visibility change. Both image slots clear. |
| [Display replies](../tests/bench.c) | 114 cases across picture replies, delays, identity, state changes, disconnects and shutdown | Tests verify that a response is still pending when a fault is injected. A genuine delayed replacement works. Cancellation, BMW activity, geometry and ownership changes stop queued promotion. Tests cover a delayed release, send status, malformed data, wrong peer or target, a switch for another picture, silent replacement, brief disconnects during release, closure with a pending switch and attempted reuse of an ambiguous endpoint. An unrelated size query still receives its normal response. |
| [Consecutive warnings](../tests/background.c) | 24 sequences across both sources and four visible or reserved sign transitions. Each first warning cancels pending and visible work. A separately authorized subscription with the same turn and revision rejects the old callback, validates its own picture and withdraws at the second warning. Clearing the warning cannot bring that picture back. |
| [BMW speed and signs during a delayed update](../tests/lab.cpp) | 448 simulated handoffs, including 32 allowed and 416 withdrawn | Both input paths exercise upload, a pending switch, a visible turn and a replacement, with two bar mappings. A fresh observation checks speed and signs again. Loss of either reading, overlapping or moving areas, stale data, a warning, BMW activity, Stop, expiry or a step change withdraws the optional picture. The check also rejects a changed layout, generation, offset, competing overlay or a missing, reassigned or incorrectly sized picture area. A continuous observer rejects calls outside the permitted picture operations from setup through shutdown. |
| [Conflicting controls](../tests/bench.c) | 120 injected conflicts and 25 saved mappings | A bar, street label, distance, unit or either drawing buffer can conflict with one of two frames or two picture slots. Test before submission and at four later stages. On startup, all 19 conflicting saved layouts issued no picture or cleanup commands and six disjoint remaps displayed and cleared correctly. |
| Corrupt or unsupported input | Passed | Truncation, invalid dimensions, extreme pitch, stale frames, ambiguous bars, wrong capabilities and excess compressed size are rejected. The encoder checks a one-byte-short output buffer with sentinels. |
| [Converter checks](../tests/card_checks.py) | 11 PNGs and raw outputs verified | The suite verifies the file structure, checksums and RGB data, plus valid, invalid and over-budget inputs. |
| [Clip viewer](COCKPIT.md#review-a-clip) | Native and WebAssembly pixels match | The [caller tests](../tests/cockpit.test.cjs) compare demo I420 frames against the native converter, check the last slice of a 600-frame file, reject stale reads, and verify blind labels and recovery. The [browser test](../tests/browser_preview.cjs) opens a raw File, exercises the built-in demo and verifies the exported text offline. |
| [Waze banner and F15 symbol](WAZE_F15.md) | Offline beta | Full and split views, 432 synthetic lookalikes, four roundabout cases, guarded typed input, two-picture agreement, expiry, turn changes, handback and PNG parity with the cockpit. A plain entry and a compact exit exercise the local reader patch. Both are suppressed. |
| [Continuous banner stream](BANNER_STREAM.md) | Mac only | The [installed client](../tests/banner_session.cpp) checks 11 generated pictures, five full bitmaps, six clears, independent expiry and BMW priority. Real pipes also exercise interrupted records, conflicting sessions, mixed protocols and loss of permission. |
| [P6 reference check](BANNER_EVIDENCE.md) | Offline only | The [inspector tests](../tests/banner_evidence.py) distinguish a complete reference image from either crop. Even a structurally valid image withholds timing and guidance. |
| [Annotated owner trace](OWNER_TRACE.md) | Generated only | The C99 client scores provider reports and final deliveries independently. A strict hidden-change check requires a different turn or distance confirmed during a switch from a visible phase in the same session. |
| [Upstream startup policy](STARTUP_MODEL.md) | Simulation only | The [model tests](../tests/startup_model.py) check all 256 sequences of eight stable or interrupted starts, planned restarts, changing UI identity and observation boundaries. 6WA requires explicit v1.1.0 simulation. Prior safe mode survives a stable run. Unknown equipment stays blocked. |
| [Supervised launches](BENCH_INSTALL.md#supervised-starts-and-recovery) | Mac only | Three unfinished attempts block the next start. A neutral stop retains the count. A [real pipe test](../tests/bench_package.py) terminates each temporary supervisor after the receiver announces readiness. The surviving receiver retains the lock until it closes. Checks also cover broken exchanges, selector interruption and verified recovery. |
| Source and isolation checks | Passed | 62 pinned files including license and notice files, six additions or wrapped extracts, two build guard checks and an import screen across the portable test binaries and tools. |
| [Upstream release checks](UPSTREAMS.md) | Three clean synthetic updates, 15 rejection cases and 40 PR scenarios | Checks source selection, unchanged local files, patch and notice preservation, revision matching and merge refusal when required checks fail or the browser job is absent. |
| [Standalone comparison](preview.html) | 10 embedded images verified | The two comparison thumbnails in the README match the first pair. Every step has the test suite’s measured size and surface. |
| [Cockpit](COCKPIT.md) | Six BMW tiles, My Vehicle, shortcuts, driver view and comparison | Both HUD layouts use the same rendered frames and preserve the display handoff. Chrome verifies the download and offline navigation. |

The lab uses st1ng’s fake MOST link. The simulated backends accept only `state-lab` and `state-upstream` under the temporary working directory. Unknown and missing directory names fail before any state file is opened. The fallback link constructor aborts. The Makefile has no vehicle or network driver. The runner screens the host executables for selected networking and process-creation imports with `nm`. The import screen only covers the symbols on its list. The QNX guard is a host compiler test and makes no statement about a real SDK.

## Recognition stress tests

Run `make -j 4 check-recognition` on macOS with the same fonts used by the local holdout tests. It prints aggregate CSV. The extended sweeps are separate from the required coverage run. The ordinary and U-turn regressions in `make window-test` and the fixed distance cases in `make check-covered` run in CI.

| Suite | Test result on the development Mac |
| --- | --- |
| [Distance and glyphs](../tests/recognition_matrix.cpp) | 25,236 generated frames, 3,981 exact, 21,255 withheld, zero wrong in the scored groups. Controls with indistinguishable labels are reported separately. |
| [U-turns](../tests/recognition_uturn.cpp) | All 324 clean pairs matched. All 2,268 damaged pairs were withheld. |
| [Negative controls](../tests/recognition_negatives.cpp) | 21,932 generated frames, 1,151 exact and 20,781 withheld. Includes Cyrillic units, lost decimals, erased first digits, unsupported symbols and mixed layouts. |
| Occlusion with independently known units | 22,620 frames, 2,746 exact, 19,874 withheld, zero wrong in that sweep. |
| [Partially hidden digits](../tests/recognition_covered.cpp) | Ten generated Standard Dashboard labels. Of 100 covered variants, 22 were exact and 78 were withheld. No wrong readings. Eight of ten clean controls and three of seven faint-edge controls were exact. |

### Partially covered distances

The [earlier phone-tested reader](WINDOW_REVIEW.md#stationary-iphone-check) and the [first stricter Standard reader](https://github.com/Flippylolz/bmw-f15-waze-hud/tree/034860b64e76e3576b981cc9b974bccc7d62da75) saw the same synthetic labels. In the original five-card regression, the stricter reader withheld all five wrong confirmations and two correct covered readings. It also withheld 12 more correct readings in the distance suite and three more in the known-unit sweep.

| Generated covered labels | Cases | Wrong confirmations, earlier → stricter | Exact readings, earlier → stricter |
| --- | ---: | ---: | ---: |
| Eight development seeds | 408,780 | 103 → 0 | 55,478 → 53,164 |
| Four additional seeds | 204,230 | 36 → 0 | 29,035 → 27,909 |
| All twelve seeds | 613,010 | 139 → 0 | 84,513 → 81,073 |

Across the twelve seeds, the stricter reader returned 3,440 fewer exact readings. On 93,700 clean or faint-edge controls, both readers gave 44,702 exact readings, 48,998 blanks and no wrong readings. The additional seeds use the same fonts and damage model. The [original per-seed CSV](standard-distance-results.csv) labels the earlier reader `phone_build` and the stricter one `lab`. All rows are generated.

**New regression cases.** Twelve more seeds exposed five wrong confirmations in 613,740 covered labels. The reader displayed 26, 39, 60, 260 and 476 metres instead of 28, 38, 80, 280 and 470. Repeating the same damaged picture was enough to confirm the error. The Standard reader now checks the outer curve of a six or nine for the inward bend of an eight. A six must also have its enclosed space low enough to rule out the observed slashed zero. These checks only reject readings. They never substitute another digit.

The [32-seed comparison](standard-occlusion.csv) records the first stricter reader in the `before` columns and the new curve checks in the `after` columns. The eight check seeds have no baseline. An empty field means no measurement.

| Covered labels | Cases | Exact before | Wrong before | Exact now | Blank now | Wrong now |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Earlier twelve seeds | 613,010 | 81,073 | 0 | 79,729 | 533,281 | 0 |
| Additional twelve seeds | 613,740 | 79,340 | 5 | 77,934 | 535,806 | 0 |
| Eight check seeds | 408,690 | — | — | 51,601 | 357,089 | 0 |

Across the 24 comparable seeds, the reader returned 2,750 fewer correct answers on covered labels and eliminated the five observed wrong confirmations. Clean and faint-edge totals were unchanged for these seeds. Across all 32 seeds, 92,068 of 172,800 clean labels and 27,757 of 76,941 faint-edge controls were exact. The rest were blank. All three groups use the same generator and local fonts. These are synthetic stress tests and include genuine missed readings.

To stress the reader further, run `build/recognition_covered 2296133` or `build/recognition_covered 915633712 --four-corners` after building the suite. A positive 32-bit seed generates 5,400 metric labels using 12 local fonts. Each separable label gets ten partial masks. The original distribution omits the lower right and samples the lower left twice. The four-corner mode samples corners equally and allows repeated digits. Exact counts vary with rasterization. A missing font stops the run.

Exact counts describe a single reading. The short regression repeats all 117 inputs with advancing timestamps and requires the first sample to wait, the second to confirm a correct reading and blanks to remain unconfirmed. At least one mask must change pixels on each card. Every readable clean control must also have a masked variant that the reader withholds. Seeded runs repeat only wrong readings to check whether they could be confirmed. The program fails on any wrong reading, missing sample, empty control group or absence of either correct readings or blanks in the covered group. It saves no images. Only the short regression runs in required CI. The latest digit checks still need an independent phone comparison.

For a deliberate unfiltered challenge, run `build/recognition_negatives --occlusion` after building the suite. This **exits 1** because 24 damaged miles labels looked like metres. In 20 of them the remaining pixels were identical to the clean metre label. With `--occlusion --known-family`, the test supplies the correct group independently and rejects those 24 results. It never uses the displayed symbol to infer the group. Both simulator profiles require confirmation of this setting. [The window test](../tests/window_app.mm) covers exact, cropped and restarted streams. An incorrect selection, an untested font or a different layout may still produce an error. The low-level raw parser has no independent unit evidence. The Mac app calls `f15_visual_begin` before checking native samples.

A blank can mean a correct rejection or a missed turn. These stress cases deliberately include damage and unsupported inputs. They do not measure live accuracy. A matching pair of redrawn, frozen images cannot establish an active route.

## Reproducing fixtures

[`inputs.sha256`](../fixtures/inputs.sha256) identifies the five inputs. [`expected.sha256`](../fixtures/expected.sha256) identifies the five post-mask output buffers. The preview generator verifies those outputs before writing its embedded images. All examples are drawn in [`tools/fixtures.c`](../tools/fixtures.c) with schematic roads and invented turns.

To inspect locally redrawn fixtures on macOS, use a separate directory. This leaves the committed originals untouched.

```sh
mkdir -p build-redraw/fixtures
cc -std=c99 -O2 tools/fixtures.c -framework CoreGraphics -framework CoreText \
  -framework CoreFoundation -o build-redraw/draw
(cd build-redraw && ./draw)
(cd build-redraw/fixtures && shasum -a 256 -c ../../fixtures/inputs.sha256)
```

Rasterisation can differ across OS or font versions. For an intentional fixture change, review both input and output visually before updating the two manifests, measured values in the documentation and generated preview. Avoid replacing a manifest merely to silence a regression.

## Remaining questions

1. **Vehicle identity and hardware.** An F15 body, an NBT Evo version screen and a cluster photograph do not establish the fitted display’s complete capabilities. A returned image size alone cannot establish that the junction layer is visible. The [F15 and Wraith evidence](../SOURCES.md) comes from individual configurations.
2. **CarPlay integration.** The session accepts an upstream compressed access unit or an already decoded picture. The bundled source and arbiter are scripted. A live session would have to provide the actual secondary stream, the selected app and route lifecycle. A real, consented, de-identified sample is needed to evaluate different Waze and iOS versions, dark maps, overlapping notifications and banner timings.
3. **Transport and ownership.** The host path tests type 2 and a synthetic reply shape. The published F15 demonstration used type 3. An independent bench would need to validate transport, real acknowledgements, stale or duplicate replies, queue behaviour, factory navigation priority and hand-back. A repeated reply for the same surface cannot be uniquely identified by its slot and segment alone.
4. **Visibility.** Simulated acceptance does not prove correct placement, contrast, refresh rate, flicker, preserved vehicle warnings or recovery after interruption. Real-world validation remains outside this repository. Do not rely on the prototype for navigation.

5. **Vehicle controls.** Hardware testing requires an approved host, reliable live capability and interlock data, an independent reference for readback, and a durable evidence archive. A passing provider test cannot establish which map is active, whether a valve moved or whether a real DME fault has been resolved.

## Reporting results publicly

A useful issue includes the commit ID, compiler, host OS, test command, failing assertion and a minimal synthetic example. For independent observations, distinguish a display photo, a capability report and a simulation. Keep VINs, credentials, private routes, coordinates, personal images, raw logs, captures and device identifiers out of the public issue and Git history.
