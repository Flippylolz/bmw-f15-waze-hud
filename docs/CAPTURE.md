# What to collect from an F15 before testing

**Start with the parked observations and existing exports below. A disk image is unnecessary for this step.** A firmware image could expose personal data and still cannot show what the iPhone sent, which display owned a turn, how long it stayed visible, or how the car recovered. Never attach a vehicle backup, photos, tune or real logs to this public repository.

[Blank private worksheet](OBSERVATIONS.md) · [Backup and recovery checklist](BACKUPS.md) · [Simulator](https://flippylolz.github.io/bmw-f15-waze-hud/) · [Vehicle acceptance criteria](VEHICLE_FEATURES.md)

## Before any changes

Track each item in your own copy of the [private checklist and menu table](OBSERVATIONS.md#before-any-changes).

- [ ] **My Vehicle (Мой автомобиль).** While parked, record every factory row in order, from the first to the last. Include Vehicle status, the first highlighted row, what appears on the right and where Back returns. A typed list is enough. If you prefer photos, crop them to the menu and repeat one row between screens. No ENET connection is needed.
- [ ] **Separate backup.** Verify the coverage of the available iDrive files and preserve a second copy offline. No coding export is required for the simulator.
- [ ] **iDrive recovery.** Confirm which parts of the existing iDrive and CarPlay setup are backed up. Record what the backup omits and how to recover if iDrive cannot start.

Keep the original photos and all backups private. Remove names, destinations and identifiers from any summary. Recording the menu helps check the proposed layout. Vehicle changes remain blocked until recovery is verified.

## 1. Start without connecting

1. Save a copy of the worksheet **outside** this repository, in a private local folder. Give each observation a short alias such as A or B. Use relative times. Record whether it comes from memory, a saved screen or the current session. Mark missing facts **unknown**.
2. Keep the dated originals and their file inventory together. Copy the verified transfer to a separate encrypted drive. Check its hashes on that drive, then keep it offline. Leave any missing data marked as unknown.
3. Check any existing build sheet, installer record or supported diagnostic report. Record **610** if the factory head-up display is listed, **6WA** or **6WB** if documented, and any retrofit separately. A factory option list can predate a retrofit. Keep the vehicle identifier out of the worksheet. [BMW Driver’s Guide](https://www.bmw.pl/pl/s/article/Aplikacje-smartfon-Aplikacja-BMW-Drivers-Guide-Opis-jM20W?language=pl) can help locate the vehicle’s menus.
4. Save the known-working CarPlay setup and previous installer’s recovery instructions privately. Record only the component names, versions and whether original files and a matching restore method are available. An unknown prior modification is a reason to pause before any changes.

### Check a development transfer privately

If you already have the [supported transfer format](PREFLIGHT.md), use its independently recorded digest. Keep the ZIP outside the checkout. The checker verifies the file inventory, framework pairs, saved CarPlay display options and the eight reference My Vehicle rows. An unsupported export does not require a new vehicle connection. Leave that check unknown.

On a Mac you can also run the [temporary receiver trial](BENCH_INSTALL.md#try-a-build-before-selecting-it) with the optional transfer check. A successful transfer check and a successful trial answer different questions. Record them separately in the [worksheet](OBSERVATIONS.md#offline-evidence). The trial sends generated pictures and leaves any existing installation selected. It cannot identify the negotiated phone display or prove that iDrive will recover.

## 2. Record the display the driver actually sees

Stay parked. Use existing observations where possible. No drive, coding, service menu, shell access, new software or hardware change is required. If a detail would require manipulating a device while driving, leave it unknown.

| Observation | Record privately | Why it matters |
| --- | --- | --- |
| iDrive home and one settings page | Tile count, page arrangement, language, split screen, focus band, Back destination. A cropped generic settings page is sufficient. | Identifies the visible skin and controller behaviour. |
| Version information | Navigation version screen, map region, software suffix. If available, also the actual HMI build, head-unit hardware/software IDs, integration level and cluster software from an existing report. | Avoids inferring the exact executable or cluster from the map label. |
| Factory navigation | Record visibility separately on the windshield, instrument cluster and centre display. Distinguish a simple arrow from a wide junction diagram. Note distance bar and which display clears on cancellation. | Confirms what was visible before testing. An ordinary arrow alone cannot establish bitmap support. |
| Existing CarPlay | iOS and Waze versions, connection type, full or split screen, distance units, day or night, centre display and whether any second display is actually visible. | Distinguishes pairing and centre-screen rendering from a secondary feed. |
| Controller | Move the highlight once, enter a harmless information page, and go Back. Note focus and any unavailable rows. | Tests input order and return focus without applying a setting. |

Only use non-identifying images. Prefer transcribing these observations. Keep originals private. For a copy, remove location metadata and crop out roads, destinations, faces, plates, notifications and paired-device names. Check the exported copy again. [Apple explains photo location metadata](https://support.apple.com/guide/personal-safety/manage-location-metadata-in-photos-ips0d7a5df82/web).

## 3. Use existing records without a diagnostic app

**Skip missing records.** No new scan, coding export or replacement app is needed for the preview. Keep the synthetic examples labelled as simulations and record missing evidence as **unknown**.

- **Installed equipment.** A dated workshop report may identify the head unit, instrument cluster and software versions. Compare it with the original equipment list and any retrofit records. Keep conflicting results separate.
- **Faults.** If a service report already exists, record the module, read status, code count and any reported codes, descriptions and freeze frames privately. Only a completed read with zero codes supports “no codes reported” for that module at that time. Leave a failed, partial or missing read unknown. Never trigger or clear a fault for testing.
- **bootmod3.** A saved map screen can show the engine family, software, CustomROM family and listed slots. Record the active slot and valve position only if independently confirmed. Keep the original tune, account and logs private. [User manual](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/2929819651/bootmod3+v3.0+User+Manual) · [CustomROM features](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/1962475521/bootmod3+CustomROM+Release+-+BMW+S55+N55-EWG+N55-M2+Gen1+B48+and+B58+Gen2+B48+and+B58+Engine+Support)

Keep workshop reports in their original format. The [offline fault reader](FAULTS.md) accepts EngineCodes text. Use its examples if a compatible export is unavailable.

### Questions for the installer

Ask the original CarPlay installer or a qualified NBT Evo specialist for a written answer based on existing records. No vehicle changes are requested.

> Can you identify the current CarPlay modifications and the original files and activation requirements needed to restore them? If iDrive still starts, how would you restore this exact setup? If it no longer starts, who can recover it on a bench, and what have they tested on matching hardware? Would any part of the current setup be lost?

Record coverage, missing items and evidence for each case separately. A factory-only restore could leave existing modifications out. Keep vehicle changes on hold while either recovery path is unknown.

Ask whether the current CarPlay provider documents a supported output for Waze guidance on the windshield, including cancellation and handback to BMW Maps. A product name, version and public documentation link are enough for an initial check. No access credentials, firmware, customer logs or account details are needed.

## 4. Optional evidence from a supported provider or bench

Only use exports already available from a legitimate provider, simulator or installer. **Leave this section blank if none exist.** A service report or map history cannot supply a decoded CarPlay secondary stream. Do not install an extension, alter protections or capture unrelated traffic to get one.

| Input | Useful form | Independent expected result |
| --- | --- | --- |
| Waze secondary picture | Original decoded 288 × 150 PNG, no scaling or banner edits. Use the private offline [Open file → Choose PNG](COCKPIT.md) feature. | Label a turn present or absent before processing. Note direction and units without road names. Compare the output, including clipping and background. |
| Short sequence | Ordered, tightly packed 288 × 150 full-range I420 frames with known frame rate, plus separate relative timing and expected labels. See [replay format](REPLAY.md). | Capture a changing distance, opposite turn, no banner and cancellation. Check unexpected and missed cards and stale pixels. Irregular timing and takeover need an event trace too. |
| Provider and display | Requested and actual dimensions and offsets, feed identity, mode, accepted or refused state, capabilities, ownership changes, acknowledgement, relative time and a separate observation of what was visible. | Compare approach, a close turn, cancellation, factory takeover and reconnect. Include any transition near 300 m when available. Keep observations separate from hypotheses. |
| Engine report | Original [iDriveDeck text format](FAULTS.md) with header, statuses and truncation markers, if already available. | Record the independently observed count, first and last row on each page, and whether the read was complete. A local import stays read-only. |

The current candidate requests 288 × 150 from the phone and uses the middle 286 × 150 pixels. Those are **test targets**. Preserve any different dimensions in the notes instead of resizing. [An F15 field report](https://github.com/LeongKY/HUD-Plus/blob/cc92d8056082a1caf7ed0d6ff03faed25cff5be3/docs/F15-Wide-HUD-Field-Guide.md#L1-L18) describes wide junction imagery on one car. [Another F15 report](https://github.com/st1ng/nbtevo-carplay-advanced/issues/60) shows why dimensions alone are insufficient. [Waze](https://support.google.com/waze/answer/9123774?hl=en) limits cluster navigation to supported vehicles.

## 5. Decide what can proceed

1. Run the existing synthetic examples first. Compare the same independently labelled private sample on the same project revision twice. Keep one different session aside for a blind check. Record false displays, missed turns, time to withdrawal and all untested cases. Never adjust the expected label after seeing the output.
2. Record just a non-identifying summary for discussion, such as **three tiles · windshield arrow present · cluster unknown · secondary feed unavailable · development copy checked · full recovery unknown**. Keep the filled worksheet and exports off GitHub, CI, issues and public chats.
3. Follow the [separate backup checklist](BACKUPS.md). Before any installation is considered, a qualified installer needs to confirm the installed modifications, the exact approved rollback and recovery if the unit will not boot. The project still requires a compatible runtime, a provider that reports the actual display state, bench evidence, physical display arbitration and an approved test plan. The simulator and this worksheet never authorise a flash.
