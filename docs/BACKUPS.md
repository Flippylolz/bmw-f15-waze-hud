# Before changing a vehicle

Start with the [parked observation guide](CAPTURE.md) and its [blank worksheet](OBSERVATIONS.md). Offline testing requires neither a coding export nor a diagnostic app. [Ask about recovery](CAPTURE.md#questions-for-the-installer) separately before planning a vehicle change.

**Keep the first session read-only.** Make a separate private backup on your computer, verify it, and stop to review recovery options before authorising a change. The offline demo, CI and source refreshes never access a car. They cannot back up iDrive or the engine computer.

## Preserve the starting point

- [ ] **Record My Vehicle (Мой автомобиль) while parked.** Open the tile, scroll from top to bottom and list every factory row in order, including Vehicle status. An alternative is to keep cropped photos with one row overlapping between screens. Note the first selection, what appears on the right, and where Back returns. No ENET connection is needed. Use the [menu worksheet](MY_VEHICLE.md#parked-menu-worksheet). Keep photos private and remove identifiers and destinations from any shared summary.
- [ ] **Inventory the installation.** While parked, record the date, head-unit hardware and software build, iDrive layout, cluster and HUD configuration, existing CarPlay behaviour, installed extensions and any previous installer’s recovery instructions. Keep vehicle identifiers private.
- [ ] **Back up iDrive independently.** Use an authorised read-only export or your installer’s supported backup method. Save startup configuration, settings, CarPlay components and layouts, plugin originals and any existing rollback files that could be affected. Record the original paths, permissions, ownership and links, as well as anything the export omits. Keep the existing setup separate from a proposed release.
- [ ] **Preserve the tune separately.** Record the last confirmed active map, ROM version, map slots, fuel requirements and custom settings. Save configuration exports where supported and confirm access to the matching tuned map with the tuner or account. The [bootmod3 manual](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/2929819651/bootmod3+v3.0+User+Manual) distinguishes the factory tune from custom map settings. A stock tune, screenshot or flash history alone cannot restore a specific MultiMap configuration. Leave the DME and coding unchanged for HUD work.
- [ ] **Record existing faults before clearing anything.** Preserve the dated diagnostic report, module, code, fault status and available freeze-frame data. Clearing can remove diagnostic evidence. See [engine fault scope and limits](VEHICLE_FEATURES.md). A saved report cannot put erased history back.

## Check the backup before relying on it

1. Store each export in its own dated folder outside this public checkout and any shared drive. Protect it with encryption and make a second, offline copy. [CISA recommends testing backups and restoration](https://www.cisa.gov/sites/default/files/publications/AA22-040A_2021_Trends_Show_Increased_Globalized_Threat_of_Ransomware_508.pdf#page=6).
2. Make a private manifest with each file’s path, size and SHA-256 digest. Compare against source hashes or a second independent read. The [local backup checker](BACKUP_CHECK.md) can compare two existing exports without printing names or digests. A hash of a single local copy cannot show whether the transfer was complete.
3. Extract the archive into a fresh local folder. Recheck the manifest, readability and metadata. Record missing files, access failures or any mismatch. Stop if anything needed for recovery is missing.
4. Write down who can recover the exact pre-existing installation. If the head unit still starts, identify the supported rollback for that release and prior modifications. If it cannot start or be reached, identify a qualified BMW head-unit recovery specialist before proceeding. A verified file copy alone cannot guarantee boot recovery.
5. Review the backup location, verification results, omissions and recovery plan with the owner. Stop here for separate approval. An installer’s automatic backup can be partial, and a command labelled “status” or “dry run” can still stage files. Verify its behaviour first.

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
