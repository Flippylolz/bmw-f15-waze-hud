# Install the Mac bench receiver

This installer copies a reviewed build to a private folder on your Mac. It never starts the receiver, contacts a vehicle, changes iDrive or reads backups. Leave ENET disconnected. Any vehicle work still depends on a [verified backup and recovery plan](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/BACKUPS.md).

## Establish trust first

The manifest covers `build.json`, including the architecture, build identifier and SHA-256 values for the installer, optional checker and [pinned vendor inventory](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/vendor/origins.json). To compare the inventory, run `shasum -a 256 vendor/origins.json` in the matching reviewed source checkout. Keep the independent package and manifest digests as well.

Build from a reviewed checkout with `make bench-package` on macOS 14 or newer using Command Line Tools and Python 3.9 or newer. The output is `build/f15-bench-macos-ARCH-CHECKSUM.zip` for the build Mac’s architecture. The build prints separate SHA-256 digests for the ZIP and the payload manifest. Save both outside the package after review. Building from modified sources requires a matching cockpit generated with `make cockpit`.

The Mac archiver records the permission bits of its inputs. To make the SDK repeatable with both a private and a default file creation mask, the build archives temporary owner-only copies and preserves the original files. The coverage job compares all ten objects at modes `0600` and `0644`. Keep the toolchain and architecture fixed when comparing two builds.

The linker adds local ad hoc signatures to both executables on Apple silicon and Intel. The packager checks each program name, build identifier and signature against the bytes going into the ZIP. The package tests repeat the signature checks after extraction and after installation. These signatures detect damage but establish no publisher identity. The ZIP, Python scripts and static library rely on the independent trust record below.

For a distributed build, authenticate the complete ZIP through a trusted, independent release record **before running any Python from it**. Obtain the expected manifest digest for that exact build from the trusted record. The digest of a manifest inside the same download cannot establish who supplied it. Stop if the distribution or digest cannot be authenticated. The installer cannot authenticate itself or assess whether a receiver binary is safe or compatible with your Mac.

Substitute the path to the downloaded Mac kit and check the whole archive.

```sh
kit='/absolute/path/to/mac-kit.zip'
shasum -a 256 "$kit"
```

Compare all 64 hexadecimal characters with the trusted ZIP digest. The generated filename contains only the first 16. After a match, extract the ZIP into a new local directory. Enter the extracted `f15-bench` folder, which contains `bench_install.py`, `bench_check.py` and `payload/`. This is a developer build without Developer ID distribution signing or notarization. If macOS prevents execution, stop and build from reviewed source on that Mac. Leave system protections enabled.

## Try a build before selecting it

Use the scripts distributed with the candidate. The current kit uses format 6 and requires macOS Command Line Tools and Python 3.9 or newer for its trial. From the authenticated package directory, replace the placeholder with your independently reviewed manifest digest.

```sh
candidate='REVIEWED_MANIFEST_SHA256'
python3 -I -B bench_check.py --trial payload "$candidate" --stream
```

Look for **TRIAL_PASSED**. The checker verifies a temporary Mac installation, checks that the two scripts belong to this exact build, plays generated pictures through the receiver and removes the test copy. It never selects a version in your regular installation. Omit `--stream` for the short test. To include a [private transfer check](PREFLIGHT.md), insert `--backup "$transfer" "$expected"` immediately before `--stream`.

The trial runs trusted local code with your account’s permissions. It is not a sandbox for unknown packages. Use the same architecture as the Mac that built the kit.

## Rehearse an upgrade and rollback

Run this before changing a regular Mac installation. Authenticate both ZIPs separately, unpack them into different local folders and enter the **new** kit’s `f15-bench` directory. Both receivers must run on this Mac. The old payload can use formats 2 through 6. The candidate must be a current format 6 build with its matching checker and installer. Format 1 has no receiver check.

Use the two different, independently reviewed **payload manifest** digests. The ZIP digests are for the download check only. Pass the old `payload` directory, never an installer parent or a ZIP.

```sh
old_payload='/absolute/path/to/previous/f15-bench/payload'
first='PREVIOUS_MANIFEST_SHA256'
second='CANDIDATE_MANIFEST_SHA256'
python3 -I -B bench_check.py --rehearse "$old_payload" "$first" payload "$second" --stream
```

The checker creates its own temporary parent. Both packages run local code with your account’s permissions. Keep the originals and both trust records separate from that temporary installation.

1. Install the previous build and check synthetic playback.
2. Try the candidate in a second private directory. Only this trial runs the optional long stream and the optional backup check.
3. Switch only if the previous selection still matches. Check the selected candidate again.
4. Roll back only if the candidate is still selected. Verify the previous build and repeat playback. Each selected build must finish at `READY 0/3`.
5. Remove both temporary builds and check that the parent is empty.

For the [private comparison](PREFLIGHT.md#compare-the-three-original-zips), set the variables described there and run the following command **instead**. Omit `--originals` and its three arguments if you have only the transfer. With no `--backup`, the checker never opens private archives. Omit `--stream` for the short test.

```sh
python3 -I -B bench_check.py --rehearse "$old_payload" "$first" payload "$second" \
  --backup "$transfer" "$expected" --originals "$core" "$layouts" "$theme" --stream
```

Require **REHEARSAL_PASSED** at the end. `OFFLINE_MATCH` alone only covers saved data. A failure at any step stops the rehearsal. It makes no selection in a regular installation. It cannot restore a head unit or establish whether a physical display works.

## Install and verify

Use Python 3.9 or later as your ordinary user. In the directory containing `bench_install.py` and `payload/`, replace the quoted digest placeholder with the reviewed 64 lowercase hexadecimal characters. Use a new private directory with mode `0700` on fully local storage. Keep it separate from the package, backups, shared folders, cloud storage and network mounts. Avoid symbolic links or `..` anywhere in either path. Stop other programs that could edit these files.

```sh
parent="$HOME/F15BenchBuilds"
mkdir -m 700 "$parent"
first='REVIEWED_MANIFEST_SHA256'
python3 -I -B bench_install.py install "$parent" payload "$first"
python3 -I -B bench_install.py verify "$parent" "$first"
```

Continue only after `ACTIVE` and `VERIFIED`. Check the start count with the exact digest you verified. A new installation reports `READY 0/3`.

```sh
python3 -I -B bench_install.py status "$parent" "$first"
```

The same folder contains the [receiver guide](RECEIVER.md), [C interface](CARPLAY_HOST.md), [Mac decoder guide](MAC_DECODER.md), static library, headers, offline cockpit, build record and notices. Write any outputs to a separate private folder. Each installation must retain its exact contents, including hidden files.

Formats 3 through 6 include the [provider interface](PROVIDER.md) and a separate [offline backup check](PREFLIGHT.md). Format 4 adds the [F15 maneuver card](WAZE_F15.md). Keep the private transfer outside the installation. The copy-only installer `bench_install.py` never opens a backup. The separate checker `bench_check.py` reads a transfer only when you include `--backup`. A successful comparison does not establish a live Waze feed or a way to restore iDrive.

Format 5 adds a [continuous Waze banner receiver](BANNER_STREAM.md), its installed test client, a [P6 file inspector](BANNER_EVIDENCE.md) and a [startup simulator](STARTUP_MODEL.md). The last two tools are independent offline checks. Neither supplies images to the receiver or changes the start count.

Format 6 adds the [banner provider](BANNER_PROVIDER.md) for a local application that already has permission to process full-size pictures and can independently observe the active route. The kit includes no window capture or phone pairing. You can open the [guidance worksheet](handover.html) and [startup rehearsal](startup.html) directly in a browser. Both pages work offline and leave the receiver and its startup history alone.

## Optional test on your Mac

From the reviewed `f15-bench` directory, run the separate checker with the verified installation and its manifest digest. The short test requires macOS Command Line Tools and an active build in formats 2 through 6. Format 1 lacks the test client.

```sh
python3 -I -B bench_check.py "$parent" "$first"
```

The checker verifies the active build, compiles its test clients in a temporary directory, runs the installed receiver over local pipes and verifies the files again. In this build it tests [CoreVideo input](MAC_DECODER.md#native-mac-pictures), packed I420 and H.264. Across the three base routes, eleven generated input pictures produce six visible turns and three clear events. The two repeated blank inputs have no visible effect. Expect `Mac bench passed` after all applicable checks finish. This revision also checks a separate [paired secondary](RECEIVER.md#paired-secondary-pictures) route. The client verifies the greeting, three clears, two exact images and handback. It runs inside the supervised trial before any optional switch. No iPhone, ENET or BMW session is needed. See the [pipe integration guide](PIPE_SDK.md) for what the check proves. If it fails, stop and check the package, host architecture, permissions and Command Line Tools. The installer itself never starts these programs.

If you already have a compatible [private development transfer](PREFLIGHT.md), formats 3 through 6 can also verify it before the test. Use the transfer path and independently verified ZIP digest from that guide.

```sh
python3 -I -B bench_check.py "$parent" "$first" --backup "$transfer" "$expected"
```

This optional mode checks the active installation, runs its transfer checker and requires `OFFLINE_MATCH` before compiling the synthetic client. The receiver gets no backup bytes or file names. The final package check still runs after the receiver. A matching backup and a passing test only establish desktop readiness.

In formats 5 and 6, the short test also checks 11 generated **center** pictures in a separate process. It expects six clears and five full F15 bitmaps, a timed expiry and a simulated handback to BMW. The checker verifies this exchange before accepting a trial or upgrade. It never uses the backup as a picture source.

The format 6 packager checks for the banner provider and maneuver session symbols and rejects known window capture dependencies. Before reserving a start, the checker compiles the installed provider header and requires the sender entry point at link time. The package tests build and run C99 and C++98 callers against the installed library. These checks do not confirm a live source or a physical display.

### Test a longer route

For formats 3 through 6, add `--stream` at the very end of either command. Allow about one extra minute on the Mac.

```sh
python3 -I -B bench_check.py "$parent" "$first" --stream
```

After the three short tests, the checker launches two fresh sessions. Each sends 300 generated pictures at a target of 10 per second. It refreshes the simulated route and screen, then checks each returned image, original deadline and clear event. The I420 route ends normally. The H.264 route yields to BMW navigation. Look for **Provider stream passed**. This measures a local exchange. It cannot establish a frame rate on a phone or vehicle.

When a pacing tick is already past, the synthetic client still reads and verifies the entire first turn before preparing the following blank frame. This prevents a slow conversion from occupying the same thread while the receiver waits for pipe space. The 120 ms output limit, original observation and capture times, frame count and expiry checks still apply. A genuinely stalled reader must stop.

### If playback stops

A message such as `Bench check failed. Synthetic session stream end eof output` gives four details. The first is the short test (`smoke`) or longer test (`stream`). The second identifies the route. The third reports why the test client stopped. The fourth gives the receiver’s recorded stage, or `unknown` when unavailable. The checker discards the temporary files. Keep only the four labels and the public build ID for diagnosis.

| Route | Synthetic input | Expected handback |
| --- | --- | --- |
| `end` | I420 | Route cancelled |
| `factory` | H.264 | BMW navigation |
| `yield` | I420 | Another display owner |
| `banner` | BGRX center pictures in formats 5 and 6 | BMW navigation |
| `paired` | Two I420 pairs separated by a blank in this kit | Another display owner |

For example, `eof output` means the client lost the stream and the receiver recorded an output failure. These labels narrow the investigation. They do not identify the root cause. When a trial fails, leave the prior build selected and investigate before trying another upgrade.

The secondary test client in this build also distinguishes an interrupted picture exchange from a failed final handback. An older client can still return `eof` or `pipe` during either phase. The labels describe the point where the client detected the failure. They contain no times or input bytes. The last label may be `unknown` when the test client stops first.

| Third label | What the client observed |
| --- | --- |
| `frame-eof` or `frame-io` | The stream closed or an I/O operation failed during picture exchange, before handback |
| `finish-eof` or `finish-io` | The stream closed or an I/O operation failed while sending the final event or waiting for the reply |
| `expiry` | An unexpected expiry or a failed banner expiry check |
| `dropped` | An image expired before the reader could present it |
| `revoked` | The secondary provider retired the session, which can include stale observations |
| `wrong-deadline` | The returned deadline differed from the one computed from the original observations |
| `late-check` | The deadline passed before pixel verification finished |
| `visibility` | Visible image state disagreed with the expected state |
| `wake` | The secondary provider returned no future timer deadline |
| `refresh` | A synthetic observation intended to follow a capture failed to advance the clock |

Every case fails the check. The 1,200 ms freshness limit, 120 ms output budget and supervised start counter apply unchanged.

## Supervised starts and recovery

The format 6 tools supervise installed checks and launches on the Mac. The [startup simulator](STARTUP_MODEL.md) separately models the upstream guidance-only policy. Neither tool protects iDrive at boot. The checker holds one installation lock from verification through any transfer check, compilation, playback and final verification. A competing managed command on the same parent refuses while that lock is held. Nothing restarts automatically.

The checker requires macOS 14 or newer and a build record that matches the Mac architecture, local bench target, package format and minimum OS. It rejects a vehicle flag other than `false`. A copy-only install can retain a build without qualifying it for playback. Failed preparation leaves the previous count intact. After preparation, the checker verifies the retained files again and records one pending attempt before launch.

**One counter covers all supervised modes in the installation.** After three failed or unfinished starts without successful playback, the next supervised launch is blocked. For example, three truncated `--card` inputs also block the receiver. A forced quit during playback leaves its pending attempt recorded. Transfer verification and compilation happen before a start is reserved, so failures at those steps do not count.

Each managed check counts once across all its synthetic routes. A successful check must validate the expected playback, clean receiver shutdown and installed files. A supervised `--run` clears prior failures only after it publishes an image and closes cleanly. This includes failures from a different mode. A clean cancellation before the first image or a card replay with no match leaves the previous count unchanged.

For `--run`, look for `$parent/.f15-recovery/last-incident.json` and check its build and `unix_seconds`. A malformed input or a forced stop can count without producing a report. A successful run or removal can leave an older report in place. The synthetic checks use a disposable working directory and report only diagnostic labels.

Use the reviewed digest of the **currently active** build. In these examples that is `$first` after initial installation or rollback, or `$second` after an upgrade.

```sh
active='CURRENT_REVIEWED_MANIFEST_SHA256'
python3 -I -B bench_install.py status "$parent" "$active"
```

Direct supervised launches require format 4, 5 or 6. Have your [local pipe client](PIPE_SDK.md) start `python3 -I -B bench_check.py --run "$parent" "$active"`. The default receiver mode uses `--stream --announce`. Append `--pixels` for `--pixels --announce`. Both require separate private input and output pipes and a clean handback. For a [two-sample offline replay](WAZE_F15.md), use `--card-metric` or `--card-imperial` with the confirmed Waze setting and follow its private input and PNG output instructions. Close the input after the second sample and drain the output. The supervisor enforces a 30-second limit on this card replay while it is running.

For the two-picture secondary test, the local client starts `python3 -I -B bench_check.py --run "$parent" "$active" --paired` with private pipes. Only format 6 builds with explicit `paired_secondary` support can launch this mode. The supervisor rejects an incompatible build before consuming a start. Require the exact `listening paired 1\n` greeting, enforce the [fresh observation rule](RECEIVER.md#paired-secondary-pictures) and withdraw on the first clear. The older diagnostic modes can publish a single picture. No mode is a vehicle adapter.

For a continuous center-screen source, use the [banner protocol](BANNER_STREAM.md) and append `--banner-metric` or `--banner-imperial` with the same setting. All four unit-specific options require format 6 with `checked_units` true. The installed trial tests both families and missing suffixes. Older `--card` and `--banner` modes skip the unit check and are for generated diagnostics only. Its caller owns both pipes, the original observation times and the independent timer that clears the display. Without a local source, use the synthetic check above.

**If the supervisor disappears, close the producer’s private pipes.** A surviving receiver or card replay keeps the installation locked until it exits. The supervisor's timeout cannot end a stalled replay once the supervisor is gone. Retire any displayed image, wait for the remaining process to finish and check `status` before taking further action. A forced exit leaves the pending attempt in place.

If you see `BLOCKED 3/3`, stop launching the receiver. Save the diagnostic labels and investigate the cause. You can [roll back](#update-roll-back-and-remove) to a different reviewed build or remove the installation. To keep the current build after addressing the issue, explicitly reset its count.

`INTERRUPTED N/3` means a complete same-build record remains in staging after a start, close or manual reset was interrupted. The record alone cannot distinguish every cause. N is the count in the last committed record. Ordinary starts and version changes remain disabled. If you want the previous build, [roll back the interrupted guard](#roll-back-an-interrupted-start-or-close) directly. **Only to keep the current build**, the recovery command below verifies the installation, discards that exact staged transition and clears the count.

```sh
python3 -I -B bench_install.py recover "$parent" "$active" &&
  python3 -I -B bench_install.py status "$parent" "$active"
```

Expect `RECOVERED` followed by `READY 0/3`. Recovery verifies the selected digest and all retained files. It does not repair software or start a process. Run the short check once with the recovered digest to confirm playback. If it fails, stop and investigate.

If `status` or `recover` reports `REFUSED`, check the digest and whether another managed run is in progress. A malformed record, partial write or staged switch to a different digest cannot be recovered as a start attempt. **Preserve the folder. Never edit or delete `current`, `.next` or `.rollback` to clear a failure.** If `rollback-interrupted` was in progress, [inspect the interrupted guard rollback](#roll-back-an-interrupted-start-or-close). For a known ordinary switch, use the [separate cancellation procedure](#cancel-an-interrupted-switch). If the installation cannot be verified, investigate before rebuilding from reviewed sources in a new private parent.

The counter belongs to one installation. Reinstalling, upgrading, or selecting the same build again preserves it. A rollback to a different verified build clears it. Disposable `--trial` and `--upgrade` checks use temporary copies and keep no trial history. Direct execution outside the supervised tools has no guard. This protection applies only to the Mac bench.

## Update, roll back and remove

Use the format 6 installer to manage a directory containing multiple package formats. It checks every retained build against its original inventory. Older installers cannot manage a directory containing a format 6 build. Installers without supervision support also reject pending start records. Rolling back changes which local tools and headers are available.

| Format | Files before the manifest | Contents |
| --- | ---: | --- |
| 1 | 18 | Original receiver, library, host and decoder interfaces, cockpit, guides and notices |
| 2 | 22 | Format 1 plus the two pipe headers, synthetic test client and pipe integration guide |
| 3 | 26 | Format 2 plus the provider header, offline backup checker and their two guides |
| 4 | 34 | Format 3 plus the F15 card executable, header, guide, licenses and notices |
| 5 | 42 | Format 4 plus the stream header, test client, generated fixture source, two offline tools and three guides |
| 6 | 46 | Format 5 plus the banner provider header and guide, guidance worksheet and startup rehearsal |

Use the checker and installer from the same package as the trial candidate. After rolling back to format 5, use its existing stream interface. Its library has no format 6 sender.

From the new, trusted package’s `f15-bench` directory, keep `$parent` set to the existing private parent. Use the reviewed manifest digests for both builds. Set `$first` to the currently active version and `$second` to the new candidate. They must differ.

```sh
first='CURRENT_REVIEWED_MANIFEST_SHA256'
second='NEW_REVIEWED_MANIFEST_SHA256'
```

**Choose one upgrade command.** To test the candidate using only generated pictures, run the following command.

```sh
python3 -I -B bench_check.py --upgrade "$parent" "$first" payload "$second" --stream
```

To also require a matching [private transfer](PREFLIGHT.md), set `$transfer` to its path and `$expected` to its reviewed ZIP digest. Use this version of the upgrade command.

```sh
python3 -I -B bench_check.py --upgrade "$parent" "$first" payload "$second" --backup "$transfer" "$expected" --stream
```

Both commands verify the current installation and test a temporary copy of the candidate. A failed trial leaves the current selection alone. Before switching, the installer locks the private directory, rechecks the candidate and all retained files, and requires the active digest to still equal `$first`.

After **UPGRADE_ACTIVE**, verify the new selection.

```sh
python3 -I -B bench_install.py verify "$parent" "$second" &&
  python3 -I -B bench_install.py status "$parent" "$second"
```

After **VERIFIED** and **READY**, use `$second` for checks on the active build. Keep `$first` for rollback. A successful candidate trial cannot clear a block on the permanent installation.

If a switch is interrupted or verification fails, stop and identify the active build. A rename may already have completed. The copy-only `bench_install.py install` command still works independently and never runs a playback test.

### Identify the active Mac build

After an unexpected `REFUSED`, **do not repeat the switch**. If you have both reviewed manifest digests, use the new kit to inspect the Mac installation. Put the digest that was active **before** the attempt first, then the requested one. For the upgrade above, run

```sh
python3 -I -B bench_install.py switch-status "$parent" "$first" "$second"
```

For a rollback from the second build to the first, reverse the two digests. The check locks the parent and verifies every retained build twice. It leaves files and failed-start counts unchanged. Older kits can check each saved digest separately with `verify` and `status`.

Use fully local storage for both the extracted kit and the installation. A change to file metadata during a check can trigger a refusal even if the contents look identical. Preserve the affected folder. Keep all integrity checks enabled.

- `REQUESTED 0/3` means the requested build is selected. `BEFORE 0/3` means the original is selected. The count always belongs to the active build.
- `BLOCKED` means the selected build has reached three failed starts. `INTERRUPTED BEFORE` means the original remains selected with a complete switch pending. Check the count even on an interrupted switch.
- `INTERRUPTED ROLLBACK` identifies a [guard rollback](#roll-back-an-interrupted-start-or-close) in progress. Ordinary cancellation is disabled.
- `BEFORE MISSING` means the previous build verified and the requested build is absent from the managed folder. Check both digests. A copy may have stopped before publication. This result never authorises a retry.
- `REFUSED` gives no conclusion. The previous build and every retained build must be intact, the digests must differ and the lock must be available. Preserve the folder and investigate privately if any check fails.

For example, consider rolling back a blocked build. A failure before the selection changes can leave `BLOCKED BEFORE 3/3`. A failure after the change can leave `REQUESTED 0/3` because the rollback itself resets the count. Reading either result preserves it.

This identifies the selection visible now. It cannot prove the previous command completed cleanly or that a disk write survived a power loss. Investigate the original failure. For a settled selection, run `verify` and `status` on the selected digest before considering another action. While a switch is pending, use its recovery procedure. Single-build checks intentionally refuse during an interrupted rollback.

### Roll back an interrupted start or close

**Mac bench only.** This procedure also applies to a staged same-build reset. If the selected build is suspect, leave its startup count in place. Use an intact, previously reviewed fallback already in the same private installation. Stop managed activity and keep the original records. From the new kit, supply the two independently reviewed **manifest** digests. In this example `second` is the interrupted build and `first` is the known fallback.

```sh
python3 -I -B bench_install.py status "$parent" "$second"
```

An expected `INTERRUPTED N/3` exits with status 2. After reviewing that result, run the following separately.

```sh
python3 -I -B bench_install.py rollback-interrupted "$parent" "$second" "$first" &&
  python3 -I -B bench_install.py verify "$parent" "$first" &&
  python3 -I -B bench_install.py status "$parent" "$first"
```

Expect `ACTIVE`, `VERIFIED` and `READY 0/3`. No process starts. Under a single lock, the installer verifies both digests, every retained build and the pending guard. It publishes a separate `.rollback` record, syncs both directories and only then removes `.next`. After another directory sync, it promotes `.rollback` to `current` and syncs again. This keeps the suspect build ineligible even at `2/3` while the rollback is pending. The completed operation selects the fallback. It leaves the suspect payload on disk for review.

If an operation stops without a receipt, **inspect before taking further action**. Record the results of both checks separately, even if the first exits with status 2.

```sh
python3 -I -B bench_install.py status "$parent" "$second"
python3 -I -B bench_install.py switch-status "$parent" "$second" "$first"
```

| Evidence after an interruption | Decision |
| --- | --- |
| `status` reports the original `INTERRUPTED N/3` | The same-build guard remains. The switch check may refuse. Reconfirm the pair and investigate the cause before attempting the checked rollback. |
| `switch-status` reports `INTERRUPTED ROLLBACK N/3` | The suspect build is selected and the verified fallback record is pending. Single-build checks refuse. Reconfirm the original intent and both reviewed digests before using the same `rollback-interrupted` command to finish. |
| `switch-status` reports `INTERRUPTED BEFORE N/3` | An ordinary switch is staged. Stop. The interrupted guard command refuses it, even at zero strikes. |
| `switch-status` reports `REQUESTED 0/3` | The fallback is already selected. Verify it and inspect its status. A replay is refused. |
| No matching result, uncertain history or changed files | Preserve the folder and stop. A refusal gives no permission to edit the records, clear strikes or guess another digest. |

Use the independent operator record to confirm intent. Neither `abort-switch` nor `recover` accepts the dedicated `.rollback` record. A missing or corrupt retained package requires separate recovery. A stopped process can leave an inert private preparation file. No unrelated file is reclaimed by this procedure.

### Cancel an interrupted switch

**Only for an ordinary install or rollback with `INTERRUPTED BEFORE N/3`.** For `INTERRUPTED ROLLBACK N/3`, follow [interrupted guard recovery](#roll-back-an-interrupted-start-or-close) above.

If either saved digest verifies, use that result to identify the active build. If neither verifies, stop other managed activity and preserve the installation. Only if you know the original and intended selections from trusted records, use the following Mac command. Here `$first` is the build active **before** the interruption and `$second` is the proposed selection. For an ordinary interrupted rollback, put the previously active digest first and the intended rollback digest second.

```sh
python3 -I -B bench_install.py abort-switch "$parent" "$first" "$second" &&
  python3 -I -B bench_install.py verify "$parent" "$first" &&
  python3 -I -B bench_install.py status "$parent" "$first"
```

`SWITCH_ABORTED` means the previous selection was still active and every retained build verified. The command discards only a complete pending switch to the exact second digest. It keeps both builds and the previous start count, even `BLOCKED 3/3`. It refuses a committed switch, a missing or incomplete record, a first install without a predecessor or a modified build. On refusal, preserve the folder and investigate. Do not retry with guesses.

### Roll back or remove a verified installation

Use the current kit to name both the active version and the fallback. The installer checks the pair under the same lock as the switch. An unexpected selection, a repeated command or a missing fallback gives `REFUSED` and leaves the start count unchanged. Rollback does not launch or stop a program.

```sh
python3 -I -B bench_install.py rollback-from "$parent" "$second" "$first" &&
  python3 -I -B bench_install.py verify "$parent" "$first" &&
  python3 -I -B bench_install.py status "$parent" "$first"
```

After a successful rollback, `$first` is active again. The older `rollback` command accepts only the fallback and cannot compare the active digest. Prefer `rollback-from`. To remove both versions, remove the inactive `$second` first. If you kept `$second` active, reverse the order. The last removal also removes the managed directory. The private parent and its unrelated contents stay in place.

```sh
python3 -I -B bench_install.py remove "$parent" "$second"
python3 -I -B bench_install.py remove "$parent" "$first"
```

| Result | Exit | Meaning |
| --- | --- | --- |
| `ACTIVE` | 0 | The reviewed version is selected. |
| `VERIFIED` | 0 | The requested version is active and all retained files match their inventories. |
| `REQUESTED N/3` | 0 | The requested build is selected and below the start limit. |
| `BEFORE N/3` | 2 | The original build is selected and below the start limit. |
| `BEFORE MISSING N/3` or `BLOCKED BEFORE MISSING 3/3` | 2 | The original is selected. The requested build is absent. Three failed starts still block the original. |
| `BLOCKED BEFORE 3/3` or `BLOCKED REQUESTED 3/3` | 2 | The named side is selected and blocked. |
| `INTERRUPTED BEFORE N/3` | 2 | The original build is selected and a switch to the requested build is staged. |
| `INTERRUPTED ROLLBACK N/3` | 2 | The dedicated fallback record is pending. Confirm both digests and follow [guard recovery](#roll-back-an-interrupted-start-or-close). |
| `READY N/3` | 0 | The guard allows a supervised run. N counts incomplete attempts since the last successful playback or reset. |
| `BLOCKED 3/3` | 2 | Further supervised starts require recovery or rollback to another verified build. |
| `INTERRUPTED N/3` | 2 | A verified same-build transition is still staged. Investigate, then [select the reviewed fallback](#roll-back-an-interrupted-start-or-close) or explicitly recover the current build. |
| `RECOVERED` | 0 | The verified installation's start count is zero. |
| `SWITCH_ABORTED` | 0 | The staged switch was cancelled. The previous build and its start count remain active. |
| `REMOVED` | 0 | The specified installation was removed. |
| `ABSENT` | 0 | That version was already absent. Check the digest if this was unexpected. |
| `REFUSED` | 2 | Stop and inspect the command, permissions, digest and contents privately. |

## Checks and limitations

The installer regenerates the canonical manifest from a fixed list of filenames, byte counts and SHA-256 digests. It compares the exact bytes with `manifest.json` and checks the independently supplied digest. Each payload file must be nonempty and at most 8 MiB. The total limit is 16 MiB, plus a manifest of up to 5 KiB for formats 5 and 6 or 4 KiB for earlier builds. Only ordinary, single-link files are allowed. The receiver and card executables have mode `0700` and other installed files have mode `0600`. The installer rejects unexpected entries and checks every retained build before changes. At most 32 builds can be retained. Remove an unused version before adding another at that limit.

A private directory named for the manifest digest holds each build. The private `current` file records the selected digest and a newline. A pending attempt adds a count before that newline. The installer writes and syncs a staged record, verifies it, atomically replaces `current` and syncs the containing directory. The record contains no backup details, routes or timestamps. A directory lock coordinates managed invocations. It cannot stop other programs using the same account. The checks cover file bytes and installed permissions. They cannot verify extended attributes, ACLs, mount provenance or independence of the trust record.

On a failed install, the installer attempts to remove its unchanged staged files. If the switch may already have committed, it preserves both builds unless it can confirm the original staged record is still pending. After an interruption, check which build is active with `verify` before retrying. Use [the interrupted switch procedure](#cancel-an-interrupted-switch) only with the known pair of reviewed digests.

The installer prepares the first installation, new versions and pending selectors in private `.f15-preparing-*` siblings. On first install, selection happens when the complete directory moves into place. A failed move can leave a complete private copy with no active installation. The destination must be absent or a verified empty private root from an earlier removal. On later switches, the installer publishes new versions and pending records only into free slots. Replacing `current` changes the selection. Filesystems without exclusive rename support cannot publish a build.

Removal first moves the inactive build, or the whole last installation, into a private `.f15-removing-*` sibling. A partial deletion there cannot invalidate the retained build. On a handled failure the installer attempts to restore missing files from memory and reattach only a complete verified copy. It preserves any replacement files. Once the build directory has been deleted, removal stands. `ABSENT` covers the managed folder only.

After a refusal or abrupt exit, preserve any private siblings for review. They may contain partial copies. The installer never selects or automatically deletes those leftovers. Keep them out of support uploads. For a first install with no previous digest, use `verify` and `status` with the candidate digest. If either fails, preserve the parent and investigate before continuing.

A process kill, power loss, storage failure or concurrent edits can leave incomplete files. Preserve the folder, avoid running a failed build and verify against your trusted records. If verification keeps failing, start in a fresh private parent with a reviewed package. There is no force removal or automatic cleanup of unexpected files.
