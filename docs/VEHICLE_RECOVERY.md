# Recovery for a modified F15

**Do not install on the car yet. Leave ENET disconnected.** The product goal is an optional Waze instruction in the windshield guidance area. BMW keeps the main menu, built-in maps, Vehicle status, existing CarPlay, speed, road signs, warnings, camera and steering-wheel media list. Nothing in this project authorizes replacing iDrive or flashing firmware. There is no verified F15 upload package or measured installation time.

## Start without the car

1. **Check the private copy.** Run the [four-archive survey](PREFLIGHT.md#check-restoration-evidence), preserve its trusted digest separately and make a [checked second copy](RECOVERY_COPY.md) on independent encrypted storage. Confirm access after remount. A development transfer preserves selected files. It cannot restore a whole head unit.
2. **Check the equipment record.** A workshop can look up the BMW vehicle details and service history by VIN in [AIR, pages 17–19](https://aos-i.bmwgroup.com/api/v2/downloads?key=Starter+Guide%2FAOS_Starter_Guide-195_en-GB.pdf#page=17). An eligible owner in Poland can request a [BMW CarData archive](https://www.bmw.pl/pl-pl/mybmw/api/policy/download/CARDATA_TAC#page=4). If the optional equipment list is available, check it privately. BMW describes `bmwcardata_fullSAList` as sporadic in its [catalogue, page 17](https://www.bmwgroup.com/content/dam/grpw/websites/bmwgroup_com/innovation/Innovation_Mobilitaet/CarData/3PP-CarData--Telematics_Data_Catalogue-en.pdf#page=17). An omission is inconclusive.
3. **Identify the fitted parts.** [BMW service information, page 1](https://static.nhtsa.gov/odi/tsbs/2015/MC-10147831-9999.pdf#page=1) distinguishes 0610 (head-up display), 06WA (extended cluster) and 06WB (multifunctional instrument display). A factory turn on the windshield establishes where that instruction appeared. Compare the original options with any retrofit invoice or later component record. Keep the actual cluster unknown if records disagree.
4. **Identify the existing CarPlay installation.** Obtain the installer or supplier’s package record, exact build, settings export, controller and startup owner, and recovery instructions. If an old BimmerCode error is already available, check its number privately. [BCE-009 and BCE-011](https://bimmercode.app/faq/) share the same wording and have different causes. No new diagnostic app session is required.

Use the [guest inventory](GUEST_EVIDENCE.md) to check for possible OS inputs without expanding the archives. The [21-boot recovery test, six portable boots and three disk-full boots](GUEST_LAB.md) use generated files and disposable Arm Linux systems. They can verify the project's local decisions while a second copy is in progress. A provider still has to demonstrate recovery on the correct hardware and filesystem.

## Ask the provider for three specific answers

- **Can this receiver supply live Waze guidance?** Identify a supported interface for the actual head unit. Verify the current app, route, step, direction, whole metres, timestamps, cancellation and ownership while another app is visible. A [phone test](INSTRUCTION_CARD.md) established a hidden stop and a new trip in CarPlay Simulator. A changing distance on one hidden trip remains open.
- **Can it display a cue without disturbing BMW?** Confirm the actual display type, geometry, two picture areas and how the independent service protects speed and signs. Require display priority at presentation, expiry even after a crash, and withdrawal of only this extension’s cue. See the [provider source kit](BACKGROUND_KIT.md). [Compare the Arm build attributes](ARM_PROFILE.md) with the reference first. The [QNX link check](BACKGROUND_KIT.md#check-a-provider-toolchain) takes a licensed, configured toolchain. The test binary has no vehicle entry point.
- **How is the current state restored if iDrive cannot start?** Obtain the exact supported package and affected-file list, current coding, recoverable activation records for authorized functions, previous integrations and dependency versions. Require the previous package, an independent recovery route and a responsible specialist. Compare the [proposed file changes](PREFLIGHT.md#compare-proposed-file-changes). For any affected multiple-link file, obtain the confirmed relationships from the provider or a supported restoration method that preserves them. Extra copies of identical bytes cannot prove that relationship.

A factory repair can leave aftermarket changes unrestored. The [BMW AOS guide, pages 27 and 29](https://aos-i.bmwgroup.com/api/v2/downloads?key=Starter+Guide%2FAOS_Starter_Guide-195_en-GB.pdf#page=27) limits the described ISTA workflow to unmodified vehicles. Confirm with the responsible workshop which existing features it can recover before agreeing to any service.

## When a cable helps

Only request a separately approved, parked inventory if a specific fact remains unknown and a supported tool can answer it without changes. Examples include fitted cluster identification, the current head-unit version or an affected component’s actual state. Ask for the tool and exact read-only report in advance. A status or preview action can still stage files. Stop if it requires a write, code change, reboot or software update.

Use ENET only if that specific procedure accepts it. BMW’s [AOS requirements](https://aos.bmwgroup.com/technical-requirements) list ICOM Next or compatible SAE J2534 passthrough equipment. The LAN connection to an ICOM does not describe a direct ENET procedure. A cable cannot supply a missing software interface or prove emergency restoration.

## Before any supervised installation

Use matching bench hardware first. Keep automatic start disabled. Have the workshop confirm the [power, backup and recovery plan](BACKUPS.md) for its documented operation. Compare [what upstream installers actually tested](INSTALLER_COMPARISON.md) with the exact installed hardware. Require a supported target package and original installer recovery path. Measure each phase separately.

| Bench check | Pass condition |
| --- | --- |
| Factory baseline | Original six tiles, all eight My Vehicle rows, Vehicle status, routes, MENU, Back, controller and existing CarPlay work without the extension. |
| Failed selection | An unavailable dependency, interrupted selection or unconfirmed result leaves guidance off. A changed baseline cannot be overwritten. Confirm what is selected independently. |
| Manual trial | One fresh authorization starts one trial. Repeated start failures, missing supervision and a failed service cannot block the factory system. Verify cold start and sleep/wake. |
| Display and cancellation | Compare windshield and cluster separately in day and night. Preserve speed, road signs and warning visibility. Yield to BMW navigation, camera and the media list. Verify updates in one hidden trip and withdrawal after Stop, disconnect or owner loss. Measure visible countdown delay from source to glass and confirm unsupported roundabouts never become straight arrows. See the [reported symptoms](UPSTREAMS.md#display-reports-from-29-december-2026). |
| Recovery | Demonstrate a return to the exact previous installation with the main menu unavailable, including licensed features, settings, dependencies and the original diagnostic baseline. Repeat the factory checks and record elapsed time. |

A test of the [independent selector](BACKGROUND_KIT.md#keep-the-extension-off-through-an-update) covers only a provider-managed optional release. A [Mac rollback](BENCH_INSTALL.md#rehearse-an-upgrade-and-rollback) only changes a Mac installation. Neither can repair a head unit. Never induce failures in a vehicle. If a real service operation is interrupted, preserve its record, follow the servicing tool’s documented failure procedure and avoid repeated restarts or speculative retries.

Keep all private documents, personal details, identifiers, full reports, paths, photos, activation data and archive digests out of GitHub. Return to the [project](../README.md) or the [parked worksheet](parked.html).
