# What to collect from an F15 before testing

**Start with the parked observations and existing exports below. A disk image is unnecessary for this step.** A firmware image could expose personal data and still cannot show what the iPhone sent, which display owned a turn, how long it stayed visible, or how the car recovered. Never attach a vehicle backup, photos, tune or real logs to this public repository.

[Blank private worksheet](OBSERVATIONS.md) · [Backup and recovery checklist](BACKUPS.md) · [Simulator](https://flippylolz.github.io/bmw-f15-waze-hud/) · [Vehicle acceptance criteria](VEHICLE_FEATURES.md)

## Before any changes

Track each item in your own copy of the [private checklist and menu table](OBSERVATIONS.md#before-any-changes).

- [ ] **My Vehicle (Мой автомобиль).** While parked, record every factory row in order, from the first to the last. Include Vehicle status, the first highlighted row, what appears on the right and where Back returns. A typed list is enough. If you prefer photos, crop them to the menu and repeat one row between screens. No ENET connection is needed.
- [ ] **Coding copies.** Save and verify the available BimmerCode exports. Keep two independent copies and note any modules missing from the export.
- [ ] **iDrive recovery.** Confirm which parts of the existing iDrive and CarPlay setup are backed up. Record what the backup omits and how to recover if iDrive cannot start. A coding export covers only part of this.

Keep the original photos and all backups private. Remove names, destinations and identifiers from any summary. Recording the menu helps check the proposed layout. Vehicle changes remain blocked until recovery is verified.

## 1. Start without connecting

1. Save a copy of the blank worksheet **outside** this repository, in a private local folder. Give each observation a short alias such as A or B. Use relative times. Record whether it comes from memory, a saved screen or the current session. Mark missing facts **unknown**.
2. On iPhone, check **Files → On My iPhone → BimmerCode → Backups**. Preserve existing exports before reading anything else. Copy the complete folder to an encrypted private location on the Mac and keep another offline copy. Preserve the originals, including older versions. Record the module and date privately. [BimmerCode’s iOS guide](https://bimmercode.app/manual/) explains what the app stores.
3. Check any existing build sheet, installer record or supported diagnostic report. Record **610** if the factory head-up display is listed, **6WA** or **6WB** if documented, and any retrofit separately. A factory option list can predate a retrofit. Keep the vehicle identifier out of the worksheet. [BMW Driver’s Guide](https://www.bmw.pl/pl/s/article/Aplikacje-smartfon-Aplikacja-BMW-Drivers-Guide-Opis-jM20W?language=pl) can help locate the vehicle’s menus.
4. Save the known-working CarPlay setup and previous installer’s recovery instructions privately. Record only the component names, versions and whether original files and a matching restore method are available. An unknown prior modification is a reason to pause before any changes.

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

## 3. Optional supported reads

**Use one app and one supported adapter at a time.** Follow the app’s instructions for that adapter. For a stationary read, park safely in P, apply the parking brake, leave the engine off and use ignition as directed by the app. Stop on a battery warning, loss of communication or a prompt to make a change. End one session before switching apps. Skip anything inaccessible.

- **BimmerCode on iOS.** Open a supported control unit only to let the app read its coding data. Prioritise the instrument cluster and, only if available, the head unit. Check for the dated backup in Files. Record the names the app actually displays. **Do not choose Code, Recovery, Restore or Expert Mode.** [The F15 support list](https://bimmercode.app/vehicles/f15/) covers multiple equipment variants. [BimmerCode warns that third-party CarPlay or navigation changes may prevent head-unit coding](https://bimmercode.app/faq/). If the unit is missing, blocked or altered, leave it alone. Do not remove prior modifications to complete this worksheet.
- **BimmerLink.** Use the [error-memory read](https://bimmerlink.app/) only. Save an existing report privately or transcribe the result. Separate engine (DME), head unit and cluster. Record module, success or incomplete response, row count, code, available status, description and any existing freeze frame. Never clear, reset, actuate the flap, start a service function or induce a fault. A failed read and an empty successful read are different outcomes.
- **bootmod3, if already available.** Compare a connected, read-only view with the saved map history. Note engine family, software, CustomROM family, enabled slot count, current slot if reported, and which options actually appear. An existing Map Slot reading can corroborate the selected slot. Do not touch choices, sliders or the flash button. A saved sport setting does not establish a physical valve position. Keep the exact map, account and logs private. [User manual](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/2929819651/bootmod3+v3.0+User+Manual) · [CustomROM features](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/1962475521/bootmod3+CustomROM+Release+-+BMW+S55+N55-EWG+N55-M2+Gen1+B48+and+B58+Gen2+B48+and+B58+Engine+Support)

A BimmerCode export covers the selected module’s **coding data**. BimmerLink supplies **diagnostic evidence**. Neither establishes that the iDrive files, existing CarPlay changes, licenses or tune are recoverable. A BimmerLink or bootmod3 report is not an iDriveDeck export. Never invent missing fields to make it parse.

## 4. Optional evidence from a supported provider or bench

Only use exports already available from a legitimate provider, simulator or installer. **Leave this section blank if none exist.** The phone and the two apps above are not expected to produce a decoded CarPlay secondary stream. Do not install an extension, alter protections or capture unrelated traffic to get one.

| Input | Useful form | Independent expected result |
| --- | --- | --- |
| Waze secondary picture | Original decoded 288 × 150 PNG, no scaling or banner edits. Use the private offline [Open PNG](COCKPIT.md) feature. | Label a turn present or absent before processing. Note direction and units without road names. Compare the output, including clipping and background. |
| Short sequence | Ordered, tightly packed 288 × 150 full-range I420 frames with known frame rate, plus separate relative timing and expected labels. See [replay format](REPLAY.md). | Capture a changing distance, opposite turn, no banner and cancellation. Check unexpected and missed cards and stale pixels. Irregular timing and takeover need an event trace too. |
| Provider and display | Requested and actual dimensions and offsets, feed identity, mode, accepted or refused state, capabilities, ownership changes, acknowledgement, relative time and a separate observation of what was visible. | Compare approach, a close turn, cancellation, factory takeover and reconnect. Include any transition near 300 m when available. Keep observations separate from hypotheses. |
| Engine report | Original [iDriveDeck text format](FAULTS.md) with header, statuses and truncation markers, if already available. | Record the independently observed count, first and last row on each page, and whether the read was complete. A local import stays read-only. |

The current candidate requests 288 × 150 from the phone and uses the middle 286 × 150 pixels. Those are **test targets**. Preserve any different dimensions in the notes instead of resizing. [An F15 field report](https://github.com/LeongKY/HUD-Plus/blob/cc92d8056082a1caf7ed0d6ff03faed25cff5be3/docs/F15-Wide-HUD-Field-Guide.md#L1-L18) describes wide junction imagery on one car. [Another F15 report](https://github.com/st1ng/nbtevo-carplay-advanced/issues/60) shows why dimensions alone are insufficient. [Waze](https://support.google.com/waze/answer/9123774?hl=en) limits cluster navigation to supported vehicles.

## 5. Decide what can proceed

1. Run the existing synthetic examples first. Compare the same independently labelled private sample on the same project revision twice. Keep one different session aside for a blind check. Record false displays, missed turns, time to withdrawal and all untested cases. Never adjust the expected label after seeing the output.
2. Record just a non-identifying summary for discussion, such as **three tiles · windshield arrow present · cluster unknown · secondary feed unavailable · coding copy present · full recovery unknown**. Keep the filled worksheet and exports off GitHub, CI, issues and public chats.
3. Follow the [separate backup checklist](BACKUPS.md). Before any installation is considered, a qualified installer needs to confirm the installed modifications, the exact approved rollback and recovery if the unit will not boot. The project still requires a compatible runtime, honest provider readback, bench evidence, physical display arbitration and an approved test plan. The simulator and this worksheet never authorise a flash.
