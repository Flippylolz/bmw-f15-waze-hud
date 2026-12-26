# Replay startup failures offline

**The installed watcher is unknown.** [Beta.7](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/README.md#L7-L40) lacks the newer guard on 6WA. [F15 v1.1.0](https://github.com/sukhk527/F15-X5-CarPlay-Plus/releases/tag/v1.1.0) extends the watcher to 6WA. Its author reports one normal startup after an upgrade on an F15 with 2403A and 6WA **without** a windshield HUD. This corrects the impression given by the older release. Recovery after repeated failures, fresh installations, windshield output and restoration of activation data are still unproven. See the [dated test scope](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/ee2334a9e2af999d408ca72ea38e0fef0a70b505/RELEASE-NOTES.md#L5-L16).

The [desktop model](../tools/startup_model.py) compares synthetic events against the guidance-only startup policy for the selected release. It never connects to a vehicle, reads a backup, changes an installation or waits on a real clock. Each invocation starts fresh. **No result establishes that an installation is safe or recoverable.** The [backup and recovery requirements](BACKUPS.md) still apply.

## What would establish startup protection

First identify the installed head unit, exact build, cluster, CarPlay provider and launcher from supported records. Treat unconfirmed hardware as `unknown`. The [CarPlay Advanced release candidate](https://github.com/st1ng/nbtevo-carplay-advanced/releases/tag/v2.0.0-rc.1) describes a guard in its own turn-by-turn installer. The [F15 beta.7 release](https://github.com/sukhk527/F15-X5-CarPlay-Plus/releases/tag/v1.1.0-beta.7) applies that change only to Base and 6WB. The presence of 6WA display graphics or a working factory HUD cannot identify the launcher.

Before any vehicle change, require a supervised rehearsal with the exact candidate and matching, authorised bench equipment. Check cold startup, sleep and wake, the factory menu and controls, optional guidance failure and repeated incomplete starts. Demonstrate that factory functions and warning priority survive, a stopped provider clears its cue and the optional component stays disabled after its documented failure limit. Rehearse a partial installation, a failed dependent service and recovery when the normal menu never appears. Keep a separate verified restoration path and compare the restored configuration with the original. Never induce these failures on the vehicle.

## Explore without a terminal

Open [startup.html](startup.html) in a browser from your local checkout. The self-contained
page starts with a **Base** example. It has no connection to the car or the Mac supervisor.
The history lives only in the open page.

1. Select **Three interruptions**. Start four suppresses optional guidance even though its interface stabilizes. Use **Undo** to see why start three is still pending.
2. Select **Planned restart** to see the same unresolved starts followed by an intentional restart. **Late arrival** compares two runs just ten seconds apart. **Second streak** shows the next warning.
3. Use **Reset** and **Add event** to build a custom sequence of up to 32 events. Expand **Repeat this sequence** to get the corresponding command for the Python model.
4. Choose **6WA** with Beta.7. The simulation disappears. Switch **Example policy** to **v1.1.0**. Start four now shows guidance suppressed. Select **v1.1.0 · safe mode set** to model an existing marker from the first start. Change to **Unknown** and the simulation and command disappear for every version. Your sequence remains in the open page.

The [browser tests](../tests/startup.test.cjs) compare every four-event sequence and every
eight-start sequence of stable and interrupted runs with the Python model. These comparisons
establish agreement between the two simulators only.

## Try a fourth start

From the repository root, run the following command with Python 3.

```sh
python3 -I -B tools/startup_model.py base interrupted interrupted interrupted stable
```

In the authenticated format 6 kit, set `parent` and `active` as in the
[installer guide](BENCH_INSTALL.md#supervised-starts-and-recovery). Use the
installed copy only after verification.

```sh
python3 -I -B bench_install.py verify "$parent" "$active" &&
  python3 -I -B "$parent/f15-carplay-bench/$active/startup_model.py" base interrupted interrupted interrupted stable
```

| Boot | Stored strikes | Optional guidance | Result for this boot |
| --- | --- | --- | --- |
| 1 | 0 | Unchanged | Pending |
| 2 | 1 | Unchanged | Pending |
| 3 | 2 | Unchanged | Pending |
| 4 | 0 | Suppressed | UI stable at 120 seconds |

Each boot accounts for the **previous** start. On boot 4 the third unresolved start triggers safe mode and the counter resets. Even if the UI stays up, optional guidance remains suppressed. Three further failures register another warning while the plugin stays enabled. The model never retries, repairs files or restores a previous build.

Try the same command with `6wa` in place of `base`. Without a version flag, beta.7 reports that its guard is unavailable. The commands below compare a synthetic v1.1.0 upgrade with an existing safe mode marker. These flags select a desktop example only.

```sh
python3 -I -B tools/startup_model.py --v1.1.0 6wa interrupted interrupted interrupted stable
python3 -I -B tools/startup_model.py --v1.1.0-safe 6wa stable planned stable
```

The first sequence suppresses guidance on the fourth start. The second begins with the marker already present. Both stable starts leave guidance suppressed. The model never changes a running session or tests a real recovery action.

| Profile | Result | Exit code |
| --- | --- | --- |
| `base`, `base_hud`, `6wb`, `6wb_hud`, `hud_only` | Simulate the standard guidance-only policy | 0 |
| `6wa`, `6wa_nohud` without a flag | Beta.7 lacks the watcher | 1 |
| Any known profile with `--v1.1.0` or `--v1.1.0-safe` | Rehearse the later watcher with or without prior safe mode | 0 |
| `unknown` | No protection assumed | 1 |
| Invalid profile, event or event count | Show usage | 2 |

Exit code 0 means the simulation completed, including sequences that leave a start pending. Use `unknown` whenever the equipment is uncertain. The `hud_only` profile is the 6WB windshield-only display option. Guidance-only describes the scope of the software, regardless of which display shows directions.

## Build a sequence

Supply 1 to 32 event names after the profile. The model assumes the optional plugin is present. A short power cycle can look like a crash. A stable UI identity alone cannot demonstrate that the display responds or that Waze works.

| Event | Synthetic observation |
| --- | --- |
| `stable` | The same UI instance appears in 13 consecutive samples from 0 through 120 seconds. This clears the pending mark. The next boot resets the failure count. |
| `interrupted` | The run ends after 12 matching samples at 110 seconds. The start remains pending. |
| `absent` | No UI appears throughout the observation window. |
| `changing` | The UI instance changes at every sample. Missing or changed identity restarts the stability timer. |
| `late`, `too-late` | The first matching sample arrives at 770 or 780 seconds respectively. The former qualifies at 890 seconds. The latter remains pending. |
| `planned` | Record a planned restart. The next boot consumes it and clears the streak even if the last start was pending. |
| `running` | The UI is already running. No boot is counted and the recorded state stays intact. |

The [beta.7 guidance-only watcher](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/F15-PowerShell/Standard/boot.sh#L56-L122) samples immediately and then every 10 seconds. Its nominal 900-second budget covers 90 samples ending at 890 seconds. The model ignores actual scheduling delays. It omits recovery actions and the [separate full-menu policy](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/F15-PowerShell/Standard/boot.sh#L20-L43), which can disable the plugin after a second streak.

The [v1.1.0 watcher](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/ee2334a9e2af999d408ca72ea38e0fef0a70b505/F15-PowerShell/Current/boot.sh#L47-L117) uses the same polling interval, maximum duration and three-start threshold. The [standard variant](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/ee2334a9e2af999d408ca72ea38e0fef0a70b505/F15-PowerShell/Standard/boot.sh#L47-L117) contains the same watcher. Its marker is independent of the menu timer. The [maintainer's limitations](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/ee2334a9e2af999d408ca72ea38e0fef0a70b505/README.md#L72-L84) include failures before the watcher can run and crashes after it stops. The rehearsal assumes readable, writable state, a functioning clock, an active watcher and an otherwise healthy factory interface. It cannot cover those failure modes.

The [upstream backport notes](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/docs/setup/Upstream-beta7.md#L12-L14) and [upstream simulated tests](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/tests/test_carplay_bootguard.py#L126-L175) describe the reference behavior. Run `python3 -I -B tests/startup_model.py` to check the timing boundaries and all 256 eight-boot sequences of stable and interrupted runs.

The [Mac supervisor](BENCH_INSTALL.md#supervised-starts-and-recovery) independently blocks the next managed launch after three incomplete starts. It checks playback and shutdown. [Cancelling an interrupted Mac switch](BENCH_INSTALL.md#cancel-an-interrupted-switch) preserves that count. Simulated UI observations cannot clear it or change a vehicle.
