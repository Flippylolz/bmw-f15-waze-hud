# Refreshing upstream sources

## Instruction Card and BMW displays · 28 December 2026

The [new phone check](INSTRUCTION_CARD.md) distinguishes the content of a separate CarPlay display from the Navigation data panel. None of the following projects establishes an installation path for this particular NBT Evo, cluster and windshield.

### Extension or replacement

The proposed F15 extension adds guidance only. The six BMW tiles, BMW navigation and car status remain part of the factory interface. The browser's additional My Vehicle rows are a placement study. An add-on may still affect the phone service or boot sequence. Qualify those changes separately before considering a vehicle trial.

| Reference | What the project describes | Limitation for this car |
| --- | --- | --- |
| [F15 X5 CarPlay Plus](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/v1.1.0/README.md#L167-L169) | Keeps the iDrive interface executable and adds startup and phone-service integration. | Its [reference X5 lacked a windshield HUD](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/v1.1.0/RELEASE-NOTES.md#L14). |
| [CarPlay Advanced](https://github.com/st1ng/nbtevo-carplay-advanced/blob/v2.0.0-rc.1/README.md#L174-L180) | Guidance-only mode avoids interface code patches. Startup integration remains. | The [phone-drawn card](https://github.com/st1ng/nbtevo-carplay-advanced/blob/v2.0.0-rc.1/docs/DETAILS.md#L121-L133) warrants separate testing on this receiver. |
| [ftojke's Waze reader](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/v0.9.2-rc7/README.md#L53-L61) | Uses a phone-service wrapper and visible instructions. | A covered main-screen banner cannot prove a fresh maneuver. |
| [HUD Plus](https://github.com/LeongKY/HUD-Plus/blob/v1.1.0/README.md#L67-L73) | Adds a gauge overlay that yields to factory guidance. | Its [F15 measurements](https://github.com/LeongKY/HUD-Plus/blob/v1.1.0/docs/F15-Wide-HUD-Field-Guide.md#L5-L7) apply to one configuration. |
| [Original NBT projection](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/docs/CLUSTER-GUIDANCE.md#L40-L56) | Describes independent instruction pictures even when another app is open. | [NBT Evo is excluded](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/README.md#L80-L88). An old card can also remain during rerouting. |

### Changes reviewed

- **Reference update.** [HUD Plus v1.1.0](https://github.com/LeongKY/HUD-Plus/releases/tag/v1.1.0) adds G30 support and reports F15 and F30 regression checks. We updated the pin and retained the expanded contributor notice. The three selected files matched the preceding release byte for byte. CarPlay Advanced stays on beta.19. The [display service review](#display-service-review) is separate because the old host patch requires manual changes.
- **Preserve BMW information.** [The F15 with an F85 cluster](https://github.com/Metsavend/nbt-aacp/discussions/1#discussioncomment-20775137) and the [6WA warning conflict](https://github.com/PirouetteFlip/bmw-evo-id6-carplay-advanced-6wb/issues/18#issuecomment-8116528669) make loss of native signs or warnings a stop condition. [PlayNav 0.9.0](https://github.com/nbte-online/nbte-playnav/blob/c9086b0/README.md#L101-L108) describes a warning disappearing when another area toggles. Exercise withdrawal and switching as well as drawing. [Dark map sign recognition in another fork](https://github.com/Metsavend/nbt-aacp/commit/c5af03785) is unrelated to preserving a BMW sign. This project leaves sign generation to BMW.
- **Identify the real display owner.** A [6WB report](https://github.com/PirouetteFlip/bmw-evo-id6-carplay-advanced-6wb/issues/19#issuecomment-8113092431) describes a conflict with another extension despite an apparently clean status. [An F25 with 6WA](https://github.com/PirouetteFlip/bmw-evo-id6-carplay-advanced-6wb/issues/17#issuecomment-8114567389) had only one usable area. The [F80 Build 71 report](https://github.com/st1ng/nbtevo-carplay-advanced/issues/131) describes responsive arrows but slow map output. Verify the fitted equipment, all active components and timed physical withdrawal. The [2015 X5 report](https://github.com/valinet/nbt-aacp/discussions/364) names Apple Maps and Google Maps on earlier NBT with 6WB.
- **Follow the right hardware family.** [Original F11/F15 PR 73](https://github.com/valinet/nbt-aacp/pull/73) closed without merging. At review time the [6WA extended startup change](https://github.com/valinet/nbt-aacp/pull/396), [6WA full rendering change](https://github.com/valinet/nbt-aacp/pull/406) and [roundabout and imperial support](https://github.com/valinet/nbt-aacp/pull/397) were open. A [Waze field report](https://github.com/valinet/nbt-aacp/discussions/327#discussioncomment-20807564) predates the [numbered-exit correction](https://github.com/valinet/nbt-aacp/commit/895e2972). Our reader still requires an ordinary turn or U-turn in whole metres.
- **Keep other platforms separate.** [NEXTHUD 1.7.7 beta](https://github.com/G30-ID6/NEXTHUD/blob/d43c9fa/README.md) targets the G30. [iDrive Apps](https://github.com/robertnisipeanu/idrive-apps/blob/fde3b8c/README.md) describes an experimental map display and different rendering services on iDrive 7 and 8. Neither establishes F15 compatibility.

## F15 observations · 27 December 2026

Keep the existing source pins. CarPlay Advanced RC.1 is outside our beta channel. The [6WB report on a 2017 X5](https://github.com/st1ng/nbtevo-carplay-advanced/issues/124) describes an arrow and distance on Build 153 without naming the navigation app. Our reference is Build 66 and the cluster is unconfirmed. The [F30 6WA regression](https://github.com/st1ng/nbtevo-carplay-advanced/issues/127) is another reason to identify both the equipment and the software before comparing results. The [Waze report on an F83](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/issues/19#issuecomment-8091096333) distinguishes windshield output from cluster output.

The following observations change what to check on a bench. None certifies this configuration.

- **Measure progress, including the first update.** In [a 2014 F15 test](https://github.com/Metsavend/nbt-aacp/issues/2#issuecomment-8091678482), a distance bar appeared below about 320 m but stayed full. The maintainer [published a proposed fix for retest](https://github.com/Metsavend/nbt-aacp/issues/2#issuecomment-8097833407). Record whether the distance changes, the bar moves and both clear when guidance stops. The thread concerns earlier NBT hardware.
- **Watch for a late change of layout.** The [same F15 owner's follow-up](https://github.com/Metsavend/nbt-aacp/issues/2#issuecomment-8111423301) reports garbled output with `v2026.12.26.169-f39dbcb`. Their log shows the software switching from standard 6WA to colour HUD layout at 20.945 seconds. On 27 December the [owner reported a working countdown after the layout change](https://github.com/Metsavend/nbt-aacp/issues/2#issuecomment-8115227752). The follow-up does not name the active navigation app. This is a report on a different system. Our [simulated handoff](VERIFICATION.md#late-display-changes) tests withdrawal when the host reports a change. It cannot detect a physical layout change itself.
- **Check both displays during handover.** Follow the [cluster and HUD redraw discussion](https://github.com/valinet/nbt-aacp/discussions/268). Confirm the old surface is blank and the new surface has a fresh instruction. The [2015 X5 discussion](https://github.com/Metsavend/nbt-aacp/discussions/4) is about Android Auto on original NBT. Its simulator can illustrate expected behavior without validating NBT Evo.
- **Verify the source while the map is hidden.** [Original NBT guidance](https://github.com/valinet/nbt-aacp/blob/f564d09ddc48075878b978aab59e8b067515a42d/docs/CLUSTER-GUIDANCE.md#L35-L56) describes a separate card behind other apps. [Evo documentation](https://github.com/st1ng/nbtevo-carplay-advanced/blob/3351152ff998bb1462a4e81aaaca3c0340f02262/docs/DETAILS.md#L121-L133) distinguishes a map from instructions. The [new local test](BACKGROUND.md) accepts only independently identified, current observations. Neither project establishes a working Build 66 Waze source on this X5.
- **Require exclusive ownership.** A [6WA driver reports simultaneous guidance and HUD Plus output](https://github.com/LeongKY/HUD-Plus/issues/12). Include a mode change, warning, factory guidance, cancellation and reacquisition in the same bench run. Any overlap or old turn after handover fails the test.
- **Preserve existing indicators.** An [F15 driver with an F85 cluster](https://github.com/Metsavend/nbt-aacp/discussions/1#discussioncomment-20765892) reported a missing alert after opening the phone camera. A later [speed-limit report](https://github.com/Metsavend/nbt-aacp/discussions/1#discussioncomment-20775137) describes a sharper HUD image and a missing sign. Compare indicators before, during and after a handover on matching hardware. The [generated interruption tests](OWNER_TRACE.md#multiple-interruptions-during-one-run) check only our cue.
- **Record which app actually worked.** The [2015 X5 compatibility report](https://github.com/valinet/nbt-aacp/discussions/364) names Apple Maps and Google Maps on USB CarPlay, earlier NBT and a 6WB cluster. It reports both cluster and windshield guidance. Waze on NBT Evo remains untested in that report.

[Supra Android Auto v1.9.134](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases/tag/v1.9.134) discusses dropping stale map updates on F-series 6WB systems and returning to iDrive with MENU. Test a burst of old updates after factory navigation releases the display and verify that MENU still returns to the original tiles. The release covers different software and equipment.

The [stationary phone check](WAZE_SESSION.md) also distinguishes a visible Waze widget from an independent background feed. No new upstream version or installer was imported.

## Compatibility review · 26 December 2026

The existing local pins remain in force. The latest applicable HUD-Plus tag is 1.0.9. The [G30-specific branch](https://github.com/LeongKY/HUD-Plus/releases/tag/v1.0.7-g30.3) serves different equipment. CarPlay remains on beta.19. The [RC.1 comparison](https://github.com/st1ng/nbtevo-carplay-advanced/compare/v2.0.0-beta.19...v2.0.0-rc.1) changes the source of the video extracts. Keep this release outside the beta workflow. A local clusterhud comparison again stopped at the notice change described below.

- The [Build 66 thread](https://github.com/st1ng/nbtevo-carplay-advanced/issues/1) concerns the same HMI revision on a different BMW. A matching build alone cannot establish the F15 display profile.
- [A 6WA X5 report](https://github.com/st1ng/nbtevo-carplay-advanced/issues/92) describes intermittent arrows. [A separate 6WB report](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/issues/19#issuecomment-7968670578) describes interference with warnings on another car. Require matching-bench priority and handback tests before any vehicle rollout.
- [F15 beta.7](https://github.com/sukhk527/F15-X5-CarPlay-Plus/releases/tag/v1.1.0-beta.7) and [the Waze reader RC7](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/releases/tag/v0.9.2-rc7) remain the manually selected sources. [F15 v1.1.0](https://github.com/sukhk527/F15-X5-CarPlay-Plus/releases/tag/v1.1.0) adds a 6WA startup watcher. The two selected drawing headers, license and notice are unchanged. Compare the [offline policies](STARTUP_MODEL.md) separately from the rendering code. Reports on the [older NBT family](https://github.com/valinet/nbt-aacp/discussions/271) suggest additional camera, expiry and unit checks. No original NBT package belongs on NBT Evo.

## Scheduled checks

The [refresh workflow](../.github/workflows/refresh.yml) checks the three release channels below every day at **04:17 UTC**. The jobs run one at a time against the latest `main`. A conflict in one project leaves the other two eligible for checking.

The [visible banner reader and F15 artwork](WAZE_F15.md) use two additional, manually reviewed source pins. The audit checks all ten imported files on each build, including a reverse and reapplication of the reader’s [row offset fix](../patches/ftojke-rc7-row-offset.patch). Changing those pins requires a regular review of the reader, rendering, notices and synthetic regressions. None of the three refresh channels can update them.

| Source | Release selection | What is preserved |
| --- | --- | --- |
| [clusterhud-service](https://github.com/st1ng/clusterhud-service/releases) | Highest numeric `vX.Y.Z` release, including numerically tagged prereleases | The F15 host patch, profile, encoder, line positions used for coverage and the original family separation |
| [HUD Plus](https://github.com/LeongKY/HUD-Plus/releases) | Highest numeric `vX.Y.Z` release marked stable | The reference encoder excerpt and its local wrapper |
| [CarPlay Advanced](https://github.com/st1ng/nbtevo-carplay-advanced/releases) | Highest `v2.0.0-beta.N` on the current beta channel | Crop, conversion, Waze mask and callback excerpts in their local wrappers |

See [current revisions](../SOURCES.md) and [the machine-readable inventory](../vendor/origins.json). The checker compares numeric versions among the latest 100 releases. It ignores drafts and downgrades. The CarPlay channel stays on the 2.0.0 beta line until a maintainer deliberately changes it. GitHub may delay scheduled jobs. No release means no branch or PR.

## What qualifies for an automatic merge

1. [The release checker](../tools/refresh.py) checks the allowlisted repository name and numeric ID, current files and the existing tag against its pinned commit. The candidate must be a descendant. The updater reads the Git tree and selected blobs through GitHub’s API. It never runs a downloaded installer or a program from the candidate in the publishing job.
2. The checker works in a disposable copy. It refuses changed license files, notices and detected attribution lines in imported files, non-regular files, altered or ambiguous wrapped blocks, corrupt blobs and shifted patch hunks. An unchanged excerpt can move to another line. The checker records its new position. A changed excerpt requires human review.
3. [The publisher](../tools/refresh_pr.py) checks that the current default branch still requires **F15 coverage gate** and **F15 change scan** from GitHub Actions. It builds a Git tree containing only changes to selected existing upstream files, `vendor/origins.json` and the revision table in `SOURCES.md`. Each source and upstream commit gets a dedicated branch and PR. A closed PR stays closed. An existing branch can be reused only with its original expected tree and parent.
4. The publisher explicitly [dispatches](https://docs.github.com/en/actions/how-tos/write-workflows/choose-when-workflows-run/trigger-a-workflow) [the read-only CI workflow](../.github/workflows/ci.yml) on that branch. GitHub can suppress bot-triggered push runs or hold a PR run for approval. The publisher requires the coverage job, the offline preview test, all four CodeQL analyses and the change scan to succeed on the same SHA. It verifies the returned run ID, workflow ID, actor, event, repository and branch and rejects reruns. It never approves its own PR or writes a synthetic check result.
5. An independent job checks out **protected main** to reconstruct the release from GitHub. It verifies the bot’s numeric identity, same-repository head and base, current main parent, exact release and every file, mode and object ID in the proposed Git tree. An unexpected extra file, missing path, changed bit, new submodule or stale revision fails the scan. Even a branch with the expected name fails if it belongs to a fork.
6. The publisher independently compares the complete Git tree again and rereads the PR and the branch rule. The PR must be open, clean, owned by GitHub Actions, in this repository, and still on the same base and head. A successful check alone is insufficient if another required review or check blocks the merge. The [squash merge request](https://docs.github.com/en/rest/pulls/pulls#merge-a-pull-request) includes the tested head SHA. GitHub rejects a changed head. No administrator override, force push or permanent personal token is used.

**Labels never trigger or authorise merging.** The publishing workflow accepts only its scheduled run or a manual run on the original repository’s `main`. It never responds to a PR label, issue comment, push tag or arbitrary PR. An upstream tag must also be a published release from the expected project and pass the ancestry and content checks. See [the required change scan](VERIFICATION.md#change-scan).

A failure before publication leaves the current pins in place. Failures after PR creation leave the PR available for investigation. Review the [Actions logs](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/refresh.yml), inspect upstream changes and resolve the conflict explicitly. Changes to release channels, wrappers, license terms or the F15 patch require a separate reviewed change. Neither a refresh nor a merge changes a car.

## Running a check

Open [Refresh pinned sources](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/refresh.yml) and select **Run workflow** on `main`. Leave **Check releases without creating branches or pull requests** selected for a read-only comparison. Uncheck it to use the normal scheduled publication path. The public workflow runs only in the original repository. The publishing job needs the repository’s [permission to create pull requests](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/enabling-features-for-your-repository/managing-github-actions-settings-for-a-repository), plus the permissions scoped to that workflow.

For a local comparison, use Python 3 and an authenticated GitHub CLI. These commands leave tracked files unchanged.

```sh
python3 -I -B tools/refresh.py clusterhud
python3 -I -B tools/refresh.py hudplus
python3 -I -B tools/refresh.py carplay
```

For manual review in a clean development checkout, append `--write` to one of the local commands. Review the diff and run [`make ci`](VERIFICATION.md#coverage-gate). The local command cannot publish a PR.

## Display service review

**27 December 2026 · Keep clusterhud 0.5.17.** The read-only checks found HUD Plus 1.0.9 and CarPlay Advanced beta.19 current in their channels. The [clusterhud 0.5.21 release](https://github.com/st1ng/clusterhud-service/releases/tag/v0.5.21) is two commits ahead. The updater stopped at the same notice check as the [22 December run](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/runs/51048206837).

The [upstream comparison](https://github.com/st1ng/clusterhud-service/compare/v0.5.17...v0.5.21) leaves the MIT license and generic BMW 6WA profile byte-identical. The new [NOTICE](https://github.com/st1ng/clusterhud-service/blob/a6d981583e57cee558a0fb5e39ec9899650bedac/NOTICE) credits PirouetteFlip and shinjy0720 for BMW 6WB and MINI findings. A future port needs to retain that notice alongside the license in the source inventory, offline cockpit and Mac kit.

A separate check verified Git blob IDs for all 42 selected files, the notice and the newly referenced [`rr-nbt` profile](https://github.com/st1ng/clusterhud-service/blob/a6d981583e57cee558a0fb5e39ec9899650bedac/src/profile/rr_nbt.c). No candidate code ran. Of the 42 files, 21 changed. The patch check and source review found two further blockers.

- Running `git apply --check --verbose` with the [F15 patch](../patches/clusterhud-v0.5.17-host.patch) fails in `draw.c`, `most.c`, `render.h` and `test_profiles.c`. Hunks in `term.c`, `null.c`, `profiles.c` and `test_most.c` move by 1 to 794 lines. The [coverage gate](VERIFICATION.md#coverage-gate) uses the patch line numbers.
- The new Rolls-Royce profile shares format `0x01` and 286 × 150 geometry with the simulator. The [upstream encoder path](https://github.com/st1ng/clusterhud-service/blob/a6d981583e57cee558a0fb5e39ec9899650bedac/src/backend/most_hudterm/draw.c#L1292-L1317) can reduce colours and strips a size header. The F15 encoder already omits that header. Applying both would discard image data. A port must separate the families and preserve the F15 single-frame limit of 24,576 bytes, exact reply before a swap, factory priority and private host state paths. The [new overlay claims](https://github.com/st1ng/clusterhud-service/blob/a6d981583e57cee558a0fb5e39ec9899650bedac/include/clusterhud.h#L248-L260) also need explicit ownership tests.

The [upstream beta.19 bundle](https://github.com/st1ng/nbtevo-carplay-advanced/releases/tag/v2.0.0-beta.19) includes clusterhud 0.5.21. This project selects its own two source sets independently. Its [pinned inventory](../vendor/origins.json) determines the exact inputs. The [vehicle installer notes](INTEGRATION.md#upstream-installer-notes-reviewed-on-22-december-2026) describe the separate startup and recovery checks.

## Offline tests

[Release tests](../tests/upstream.py) use invented releases and the checked-in source files to check version selection, dry runs, all three clean updates and rejection paths. A simulated clusterhud release must preserve a reviewed notice exactly. Adding, removing or changing it blocks the update. A conflicting patch still fails with matching notices. [PR tests](../tests/refresh_pr.py) use local API responses to exercise publication, a retry, an intentional closure, a forged label, lookalike owners, unexpected files, changed modes, a changed head, skipped or failed scans and blocked merges. The coverage gate runs both suites without reaching GitHub.
