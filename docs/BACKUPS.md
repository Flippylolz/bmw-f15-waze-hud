# Before changing a vehicle

Start with the [parked observation guide](CAPTURE.md) and its [blank worksheet](OBSERVATIONS.md). Offline testing requires neither a coding export nor a diagnostic app. [Ask about recovery](CAPTURE.md#questions-for-the-installer) separately before planning a vehicle change.

**Keep the first session read-only.** Make a separate private backup on your computer, verify it, and stop to review recovery options before authorising a change. The offline demo, CI and source refreshes never access a car. They cannot back up iDrive or the engine computer.

Start with existing service records. Leave ENET disconnected for software builds, private copy comparisons, simulator work and ordinary menu observation. A parked vehicle connection needs separate approval and a documented read-only method for a specific missing observation. Only use ENET if that method expressly calls for it. [BMW’s workshop interface requirements](https://aos.bmwgroup.com/technical-requirements) list ICOM Next or a compatible J2534 interface. Do not assume a generic ENET cable can replace either one.

## Preserve the starting point

- [ ] **Record the native display baseline.** While parked, record which factory displays normally show speed, road signs and BMW navigation. Record any missing sign as unverified. Use the [worksheet](parked.html) to keep windshield and cluster results separate. Verify changing signs and speeds on a matching bench. Never drive to fill out this checklist.
- [ ] **Check the BMW media list.** Compare the steering-wheel selector and scroll direction on each display with the same audio source before, during and after guidance. Record each source separately. Keep track names and personal information private.

- [ ] **Record My Vehicle (Мой автомобиль) while parked.** Open the tile, scroll from top to bottom and list every factory row in order, including Vehicle status. An alternative is to keep cropped photos with one row overlapping between screens. Note the first selection, what appears on the right, and where Back returns. No ENET connection is needed. Use the [menu worksheet](MY_VEHICLE.md#parked-menu-worksheet). Keep photos private and remove identifiers and destinations from any shared summary.
- [ ] **Inventory the installation.** While parked, record the date, head-unit hardware and software build, iDrive layout, cluster and HUD configuration, existing CarPlay behaviour, installed extensions and any previous installer’s recovery instructions. Keep vehicle identifiers private.
- [ ] **Back up iDrive independently.** Use an authorised read-only export or your installer’s supported backup method. Save startup configuration, settings, CarPlay components and layouts, plugin originals and any existing rollback files that could be affected. Record the original paths, permissions, ownership and links, as well as anything the export omits. Keep the existing setup separate from a proposed release.
- [ ] **Preserve the tune separately.** Record the last confirmed active map, ROM version, map slots, fuel requirements and custom settings. Save configuration exports where supported and confirm access to the matching tuned map with the tuner or account. The [bootmod3 manual](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/2929819651/bootmod3+v3.0+User+Manual) distinguishes the factory tune from custom map settings. A stock tune, screenshot or flash history alone cannot restore a specific MultiMap configuration. Leave the DME and coding unchanged for HUD work.
- [ ] **Record existing faults before clearing anything.** Preserve the dated diagnostic report, module, code, fault status and available freeze-frame data. Clearing can remove diagnostic evidence. See [engine fault scope and limits](VEHICLE_FEATURES.md). A saved report cannot put erased history back.

## Check the backup before relying on it

The [v1.1.0 F15 release](https://github.com/sukhk527/F15-X5-CarPlay-Plus/releases/tag/v1.1.0) reports repeated reads of the raw activation stores. Its [backup guide](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/ee2334a9e2af999d408ca72ea38e0fef0a70b505/FSC-BACKUP.md) says those files cannot be imported directly. Matching snapshots establish that the copies agree. Ask the qualified provider to demonstrate restoration of individual activations, coding and the system itself on matching equipment.

1. Store each export in its own dated folder outside this public checkout and any shared drive. Encrypt it, make a second encrypted copy on independent media and test that it can be unlocked and read without the original. Disconnect the second copy after verification. [CISA recommends testing offline, encrypted backups](https://www.cisa.gov/sites/default/files/2023-10/StopRansomware-Guide-508C-v3_1.pdf#page=5).
2. Make a private manifest with each file’s path, size and SHA-256 digest. Compare against source hashes or a second independent read. The [local backup checker](BACKUP_CHECK.md) can compare two existing exports without printing names or digests. A hash of a single local copy cannot show whether the transfer was complete.
3. Extract the archive into a fresh local folder. Recheck the manifest, readability and metadata. Record missing files, access failures or any mismatch. Stop if anything needed for recovery is missing.
4. Write down who can recover the exact pre-existing installation. If the head unit still starts, identify the supported rollback for that release and prior modifications. If it cannot start or be reached, identify a qualified BMW head-unit recovery specialist before proceeding. A verified file copy alone cannot guarantee boot recovery.
5. Review the backup location, verification results, omissions and recovery plan with the owner. Stop here for separate approval. An installer’s automatic backup can be partial, and a command labelled “status” or “dry run” can still stage files. Verify its behaviour first.

## Before any supervised change

Require a compatible target package, a complete list of affected components, independent restoration access and [startup and recovery evidence on matching hardware](STARTUP_MODEL.md#what-would-establish-startup-protection). A [coding backup](https://bimmercode.app/manual/) covers selected control-unit coding. A [development transfer](PREFLIGHT.md) checks saved files. Neither establishes that the head unit will boot or that the previous CarPlay installation and authorised features can be restored.

This project supplies no vehicle programming procedure. If a separate BMW service operation is required, the workshop must obtain current instructions for the vehicle and its market. [BMW’s TIS guide, page 5](https://bmwtechinfo.bmwgroup.com/tisUI/assets/site_information.pdf#page=5) requires stable external programming power and refers to SI B04 23 10 for approved equipment. Have the workshop confirm the supply, settings, connection points, load capacity and monitoring before any work. A charging voltage alone cannot establish suitability.

Stop before any write if power, communication, the proposed changes, backups or recovery remain uncertain. An [F15 NBT Evo service bulletin](https://static.nhtsa.gov/odi/tsbs/2018/MC-10138410-9999.pdf#page=1) illustrates that a programming plan can change multiple modules. That bulletin concerns a phone call list fault. It supplies no Waze procedure. Decline any expansion into coding, tuning or unrelated modules.

If a later authorised operation fails, preserve the session record and follow the tool’s documented failure procedure with the responsible specialist. Avoid repeated restarts or interrupting an active write. If the normal menu is unavailable, the recovery plan must work without it. Avoid donor-unit swaps. [BMW SIB 65 13 16](https://static.nhtsa.gov/odi/tsbs/2023/MC-10241369-9999.pdf#page=1) describes component protection and the need for authorised restoration of enabling codes on affected head units. The Mac `recover`, `abort-switch` and `rollback` commands cannot recover iDrive.

### Make an independent development copy

If you have the four reviewed ZIPs, use the [private recovery copy](RECOVERY_COPY.md). Keep a trusted transfer digest and the means to unlock the second drive available separately. Verify from the second medium after reconnecting it with the original storage unavailable. The [archive survey and change check](PREFLIGHT.md#check-restoration-evidence) identify which operations still lack recovery evidence. Ask the provider for the minimum records that cover those gaps.

### Verify the development copy separately

If you have the three original ZIPs, use the [four-archive comparison](PREFLIGHT.md#compare-the-three-original-zips) against the reviewed transfer. Keep the originals and the checksum record on separate, private storage. A match can confirm that a file survived assembly. A recorded absence or metadata-only entry has no restorable bytes. Matching archives on the same disk share a single point of failure.

Record a [successful Mac rollback rehearsal](BENCH_INSTALL.md#rehearse-an-upgrade-and-rollback) separately from recovery of the vehicle. Neither its result nor a raw activation snapshot establishes that licensed functions or coding will come back. See the [upstream recovery comparison](INSTALLER_COMPARISON.md) for what was actually tested on the F15.

## Private record

Copy this table to your private backup folder. Keep the completed record, backups, logs, screenshots and connection details out of GitHub, CI artifacts and public issues.

| Item | Record privately |
| --- | --- |
| Baseline | Date, hardware, software, installed modifications and known issues |
| My Vehicle | Ordered row titles, Vehicle status position, right pane, original selection and Back behavior |
| Copies | Primary location, offline copy, encryption and recovery access |
| Verification | File count, source comparison, manifest location, extraction result and omissions |
| Tune and faults | Map and settings export, tuner contact, diagnostic report location |
| Recovery | Supported rollback, specialist contact and what remains unrecoverable |
| Decision | Read-only report complete, further changes pending owner approval |

[Return to the project](../README.md) · [Vehicle feature status](VEHICLE_FEATURES.md)
