# Cold-boot recovery lab

**Tested on Arm Linux. QNX execution and vehicle installation remain blocked.** The main test boots a whole virtual machine 21 times. Three further profiles use separate disks for [21 boots with explicit cache loss](#discard-unflushed-virtual-disk-writes), six portable recovery boots and [three storage pressure boots](#three-boots-with-no-space-left). The same disposable disk survives 20 forced VM stops. It exercises the real [bench installer](../tools/bench_install.py) with inert payloads and the two [Arm libraries](ARM.md) with synthetic hosts. No vehicle, phone, backup, firmware or user account is needed.

## Can I boot the backup?

The [local inventory](GUEST_EVIDENCE.md) checks a development transfer against its three original archives. It counts possible guest components and distinguishes an application's request for a loader from a file that could supply one. Keep the four archives private. **A second copy protects the files you have. It cannot fill omissions in the original capture.**

A [QNX OS image](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_building/building_nto.html) needs suitable startup code, the kernel and supporting resources for its board. An Arm ELF profile and library names cannot identify the exact software release or reconstruct that image. A QNX 8 64-bit VM has a [different list of targets](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/m/mkqnximage.html).

[IDEmu lists NBT Evo as an Arm QNX 6.5 target](https://github.com/herrbimmer/IDEmu/blob/b6bb8087b423184a814d82c1344d4a5c8d931310/README.md#L49-L60). It [requires separately supplied BMW firmware](https://github.com/herrbimmer/IDEmu/blob/b6bb8087b423184a814d82c1344d4a5c8d931310/README.md#L65-L69). Its stated gaps include USB storage, media and some vehicle menus. The [installer report on a different build](https://github.com/st1ng/nbtevo-carplay-advanced/pull/2) is useful precedent. In the [four-start experiment](https://github.com/st1ng/nbtevo-carplay-advanced/pull/107), a contributor manually carried the guard data between starts. Our lab requires independent boots on one persistent virtual disk with no manual transfer of state. It contains no IDEmu code or BMW files.

## Run locally

Use a reviewed checkout, a non-root account, Python 3.9 or later, a native C and C++ toolchain, Make, Clang and Zig 0.15.2. The native tests also run on macOS without Docker.

```sh
python3 -I -B tests/guest/check.py
python3 -I -B tests/guest/run.py --build-only
```

The first command exercises independent processes and failure controls. The second builds the checkout's Arm kit, seals the inputs, then links the separate callers and compiles the Linux test init. Neither boots a guest.

For a real VM run, use an already running, local Linux Docker engine on Apple silicon or x86-64 Linux. Select a local Unix socket context. **The following build downloads public Debian packages** using APT's repository verification. Only the Dockerfile goes to the builder. Keep the image locally to rerun the lab offline.

```sh
docker build --tag f15-recovery-cold:lab - < tests/guest/Dockerfile
lab_image=$(docker image inspect --format '{{.Id}}' f15-recovery-cold:lab)
python3 -I -B tests/guest/run.py --image "$lab_image"
```

The base image is pinned. Debian kernel and tool updates can change between fresh builds. Save the image ID, kernel, QEMU version, kit and library digests with the result. The host checks a complete ordered transcript before displaying success. A missing phase, timeout, unexpected replay, changed reference file, incomplete restore or filesystem error fails the run. A failed trial must start again on a fresh synthetic disk.

### Test a particular release

For a release comparison, supply a [verified, extracted Arm kit](ARM.md) and its **independently recorded full ZIP SHA-256**. The launcher checks the sealed inventory and compares every source against the checkout before linking. It never runs code from the extraction as a host script. Only the two verified libraries enter the virtual machine from that kit. Without these flags, the result covers the local rebuild. Different compilers can produce different bytes.

```sh
python3 -I -B tests/guest/run.py --image "$lab_image" \
  --kit "$EXTRACTED_ARM_KIT" --sha256 "$ARM_KIT_SHA256"
```

Optionally add `--footprint FILES BYTES` with only the `files` and `file_bytes` totals from the [local inventory](GUEST_EVIDENCE.md). The default is 512 files totaling 80 MiB. The limits are 1–1,024 files, at least one byte per file and at most 96 MiB in total. The lab divides the bytes evenly among generated files. It checks every name and content hash after recovery. This approximates storage use only. It does not reproduce original bytes, file sizes, permissions, directory layout or free space.

## What the 21 boots prove

| Boots | Workload | Required observation |
| --- | --- | --- |
| 1–2 | [Storage](../tests/guest/storage.c) | Exclusive creation and replacement work. An existing reader sees the prior file. A fresh reader and the next boot see the new one. |
| 3–9 | [Actual bench installer](../tests/bench_restart.py) | Install two inert revisions. Three incomplete supervised sessions consume three starts. The fourth is refused. Reject the wrong target, restore the previous build, reject stale replay and compare both payloads byte for byte. A second private installation in the same seven boots checks [interrupted guard rollback](BENCH_INSTALL.md#roll-back-an-interrupted-start-or-close). |
| 10–15 | [Live interruption inside the transaction](../tests/guest/power.py) | Stop the VM inside a partial copy, with a complete staged selector, immediately after rename before directory sync, and after a synced rollback before acknowledgement. Resolve the observed pair on the next boot. |
| 16–17 | [One-use guidance approval](../tests/pilot_restart.c) | Across two simulated input types, 12 trials include eight interrupted approval paths. A later boot refuses spent, partial and changed requests and makes no display calls. |
| 18–21 | [Selection and independent restore](../tests/selector_restart.c) | Six first selections and six upgrades exercise 42 killed child processes. Retain all 32 draft files, restore the prior selection or empty state, block replay and keep output held off. The last three boots have no guidance library. |

Boots 10 and 11 also check whether we actually lost an unsaved write. Before the installation, the test creates two 4 KiB files outside the installer tree, syncs both files and their directory, then writes and syncs a new control value. Just before the cut during copying, it changes the second file without a sync. Both new values must be readable before `CANARY_READBACK_PASS`. The next boot must recover the saved control and one complete version of the second file.

- `CANARY_UNSYNCED_LOST` means the earlier value returned despite successful readback.
- `CANARY_UNSYNCED_RETAINED` means this interruption kept both changes. It provides no evidence of a lost write.

A missing, mixed or stale control fails the test. The next phase removes only recognized test files and checks their absence after restart. A native process exit leaves the kernel running, so the native test must see the fresh value. The VM test allows either observed outcome. These checks do not simulate losing the physical flash controller's cache.

The extra guard trial starts a separate child before each primary installer phase. Two unfinished starts precede a third start that reports a healthy close. The child stops before publishing that close, leaving the full three strikes and a synchronized draft. The next boot refuses launch, stages the verified fallback under the same lock and stops the rollback child before selection. Another boot observes `INTERRUPTED ROLLBACK 3/3`, denies both launch and ordinary cancellation, then promotes the same fallback record. The last check requires `REQUESTED 0/3` and rejects replay. Each child interruption happens before the VM itself is stopped. These checks add no boots and never run a payload.

The most ambiguous case is the unsynced rename. `OBSERVED_BEFORE` leaves the old revision selected. `OBSERVED_INTERRUPTED_BEFORE` leaves it selected with a reviewed draft that must be cancelled first. `OBSERVED_REQUESTED` means the switch has already taken effect. The fixture accepts only these states for the known pair, rereads both builds and retries the switch only when appropriate. The separate post-sync case requires the exact restored revision. The test pauses real installer functions at controlled boundaries. It never runs an installed payload.

[QEMU's Arm virt machine](https://www.qemu.org/docs/master/system/arm/virt.html) runs a Cortex-A15 under software emulation. The launcher sends an allowlist of test artifacts over standard input. The container has no network, host mounts or added privileges. It uses a read-only root and private RAM-backed scratch. The guest has one generated 192 MiB ext4 disk, no network adapter, no host shares and no vehicle interfaces. Each boot starts a fresh kernel. Only the test init manages the virtual disk. Test callers run without root privileges on a non-executable data volume.

The supervisor requires an ext4 recovery flag after each forced VM exit, a journal replay message on each subsequent boot and a clean final unmount. It runs `e2fsck -fn` against the closed disk, rereads the synthetic reference and checks all twelve pilot files against their expected bytes. Only the two partial files may end at 48 bytes. The other ten must also carry the correct guidance library digest. Killing QEMU removes guest memory. The host's write cache survives. Neither the physical flash controller nor sudden loss of vehicle power is modeled.

## Discard unflushed virtual disk writes

The ordinary run kills QEMU while the host's write cache survives. The independent `--cache-loss` run repeats the 21 boots on a fresh synthetic disk. This time the supervisor explicitly drops every write that the virtual device has acknowledged but has not committed at a flush. The ordinary profile still uses QEMU's raw image driver. Both must pass in CI.

```sh
python3 -I -B tests/guest/run.py --cache-loss --image "$lab_image"
```

Use the same `--kit` and `--sha256` arguments as the [release comparison](#test-a-particular-release) to test specific library bytes. This mode is separate from `--pressure` and `--scratch`. It uses no additional packages or Docker permissions.

### Prove that a write really vanished

1. Before the storage test, the disposable Linux init allocates two 4 KiB blocks in a separate file. It syncs their baseline and a changed value for the first block. The test process cannot inherit the file descriptor.
2. After the storage test reports success, init changes the second block without a flush. It uses direct I/O to read both new values and reports `LAB_CACHE_VISIBLE`. There is no further sync before the cut.
3. At the serial boundary the supervisor rejects any incomplete request, pending reply or unread command. It kills QEMU without asking for a clean shutdown. All eight saved sectors must match the stable image. Exactly the eight changed but uncommitted sectors of the second block must revert. An unchanged control or collateral data loss fails this cut.
4. The next boot reopens the stable image and checks the first block's new value and the second block's baseline independently. It can only report `LAB_CACHE_LOST` after both reads agree. No later boot may produce another control receipt.
5. The remaining boots repeat the failed starts, interruption points, rollback and independent recovery with the same cache policy. The final unmount must leave no changed sector outstanding. The external filesystem, reference and one-use record checks must all pass.

Each `CACHE_… pending=N changed=M` line counts distinct 512-byte sectors since the last flush. Some pending writes can be identical to stable data. `changed` counts only the sectors whose contents would differ. The first cut requires exactly eight changes. Later forced stops can have none. The host checks a complete, ordered transcript ending in `CACHE_LAB_PASS`. The final `control_saved` and `control_lost` byte counts refer only to the two 4 KiB test blocks on boot 1. A loss in the test block does not show that an installer sector was lost. A regular lab transcript cannot substitute for this profile.

### Model limits

The [single-client fixture](../tests/guest/cache_disk.py) uses a private Unix socket inside the unprivileged container and a [small subset of the NBD protocol](https://github.com/NetworkBlockDevice/nbd/blob/master/doc/proto.md). There is no IP listener. It accepts only bounded aligned reads, writes and flushes on the generated image. A private copy-on-write mapping makes writes readable immediately. Only an explicit flush writes the modified sectors to the backing file. The serial reader and disk share one event loop, with no background writer at the cut.

This represents a device that honors completed flushes and loses every remaining write at the observed boundary. It cannot simulate a torn sector, reordered persistence, controller firmware, loss during a flush, physical power failure or the actual QNX filesystem. Never induce these failures in a vehicle.

## Six more boots using writable-file sync only

The [portable scratch test](../tests/guest/scratch.c) answers a separate question. Can the two Arm libraries still reject spent requests and restore the old selection when the host only synchronizes writable files? Use the same reviewed checkout and tools image as above. Each run creates a fresh disk. Both runs leave the existing Docker engine running.

```sh
python3 -I -B tests/guest/run.py --scratch --image "$lab_image" \
  --kit "$EXTRACTED_ARM_KIT" --sha256 "$ARM_KIT_SHA256"
```

Omit the last two options for a local rebuild. The six boots reuse the same 12 one-use pilot cases and 12 selector cases as the final six boots of the main lab. The new path uses only single-component names on private, single-writer storage. It checks owner, mode, link count, device, inode, record size and content, then syncs the replacement again through a writable descriptor. It avoids directory sync, descriptor-relative path calls and loader probes. Path checks cannot defend against a concurrent writer. The provider must guarantee exclusive use of the scratch tree. On a provider bench, preserve the scratch volume after a failure. The Linux runner removes its disposable disk when the container exits.

The selector checks all twelve prior pilot records before and after every phase, including the final verification without the guidance library. This run must finish with `SCRATCH_LAB_PASS`. The strict run must finish with `GUEST_LAB_PASS`. The transcripts are different and cannot be substituted for each other. Both require the final unmount, filesystem check and byte comparison of the generated reference. An ext4 pass cannot establish the durability of directory entries on other filesystems.

[Native controls](../tests/guest/scratch_check.py) include aliases, unexpected files, invalid modes, inherited drafts, changed bytes and injected sync failures. If a sync fails after a rename, the new marker may already be visible. Stop and inspect the state before deciding what happened. Repeating a failed publication blindly can overwrite evidence.

## Three boots with no space left

Run the [storage pressure fixture](../tests/guest/pressure.py) through the launcher with a **separate disposable virtual disk**. Use only the local tools image built above.

```sh
python3 -I -B tests/guest/run.py --pressure --image "$lab_image"
```

This tests the real bench installer with three inert revisions. It uses no Arm kit, vehicle or private data. The allocator runs only as the unprivileged test child inside the dedicated Arm Linux guest. It checks the sentinel, parent, account, directory, block device and volume size before reserving any blocks. The allocation is bounded by the 192 MiB virtual disk. No host directory is mounted. Never induce a space shortage on the host or car.

| Boot | Required result |
| --- | --- |
| 1 · Exhaust | Preinstall two revisions and finish writing a third source before the test. Charge one supervised start, then reserve the remaining space. A healthy close cannot clear that charge. A third install, another start and a rollback must also report `ENOSPC`. Require zero available blocks, the original two complete payloads, the unchanged source and one charged attempt after **each** error. Never enter the denied start. |
| 2 · Recover | Observe journal replay, confirm the disk is still full and repeat the state checks. Release only the test reservation. Confirm available space, restore the previous build and check zero pending attempts. |
| 3 · Verify | After another unclean stop, verify the restored selection and reject stale rollback. After unmount, run the filesystem check and audit the generated reference and entire installer tree independently from outside the guest. |

The expected tree fingerprint covers four directories and 95 files, including both manifests and the exact selection marker. [Native controls](../tests/guest/space_audit_check.py) mutate and omit each file, add unexpected entries and change the selector. The external check uses the known fixture fingerprint. No stored manifest or guest success message can substitute for the final byte check.

The supervisor requires `SPACE_FULL_CLOSE`, `SPACE_FULL_INSTALL`, `SPACE_FULL_START` and `SPACE_FULL_ROLLBACK` separately and in order. Only `SPACE_LAB_PASS` qualifies this profile. A generic I/O error, a charge reset, entry to an unreserved trial, a missing journal replay or a changed final file fails the run. The same [mandatory scan](VERIFICATION.md) requires all four profiles. A real device with insufficient space still needs the provider's recovery procedure. No automatic cleanup or blind retry is authorized.

## Next step for an authorized QNX lab

1. Confirm a legally supplied board image or matching bench with the correct loader, libraries, persistent storage, non-root test account and a provider-owned rollback path. Record the OS build, board, filesystem and mount policy. Keep proprietary materials private.
2. Use the [standalone probe](#start-with-the-storage-probe) to build only [storage.c](../tests/guest/storage.c) with the provider's matching C99 compiler. In an empty, private, owner-only `0700` scratch directory on an isolated test volume, run `storage-test publish`. Require `STORAGE_PUBLISH_PASS`. With no other writer, have the provider cold-start the **lab** and run `storage-test inspect` from the same directory. Require `STORAGE_INSPECT_PASS`. Do not copy, reset or reseed the directory between starts. A saved VM snapshot does not test cold persistence.
3. The probe checks explicit writable-file syncs on the old file, draft and replacement. Linux adds directory syncs. [QNX 6.5 documents a writable descriptor for fsync](https://www.qnx.com/developers/docs/6.5.0SP1/neutrino/lib_ref/f/fsync.html) and [Power-Safe documents filesystem snapshots](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_utilities/f/fs-qnx6.so.html). The probe leaves any failed state intact. It assumes exclusive disposable storage. A pass establishes only those observed behaviors. The Linux hosts also use newer interfaces such as [O_NOFOLLOW](https://www.qnx.com/developers/docs/6.6.0.update/com.qnx.doc.neutrino.lib_ref/topic/o/open.html). Test a provider-specific adapter before attempting the larger scenarios.
4. Require the [independent restore and loader checks](ARM.md), persistent failed-start tests and supervised service rollback with the candidate absent. Test the real Waze source and cancellation separately. The [vehicle checklist](VEHICLE_RECOVERY.md) still requires proof that BMW retains its menus, speed, road signs, warnings, camera and media.

### Start with the storage probe

The standalone test needs only the reviewed checkout. It links one small C program against the platform C runtime. It does not open either extension library, connect to a car or use an image from a backup. Print the plan on any development host with Python 3.9 or later.

```sh
python3 -I -B tests/guest/scratch_run.py --qnx-probe-plan
```

Have the provider confirm the supported Armv7 little-endian configuration and record the actual SDK, target, linker and compiler versions privately. [QNX documents how qcc selects a target and version](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_utilities/q/qcc.html). A bare target follows the SDK default. To reproduce a specific configuration, set `QCC_VERSION` to the exact three-part version shown by that provider’s `qcc -V` listing. Use the same selection for every plan and link. A plan describes arguments only. It cannot confirm which software is installed.

For **link checks only**, use the matching licensed host SDK. The scripts keep the host’s `QNX_HOST`, `QNX_TARGET` and `QNX_CONFIGURATION` settings. An explicit `QCC_CONF_PATH` must be an existing absolute directory. An invalid override stops the check before compilation. A scratch directory is created privately for the source snapshot. `PROBE_EVIDENCE` names a new directory under a trusted existing parent using its canonical absolute path.

```sh
python3 -I -B tests/guest/scratch_run.py --qnx-probe-plan --qcc-version "$QCC_VERSION"
python3 -I -B tests/guest/scratch_run.py --qnx-probe-link "$PROBE_EVIDENCE" --qcc-version "$QCC_VERSION"
```

The probe and the three restart callers use C99, `_QNX_SOURCE` and `_FILE_OFFSET_BITS=64`. The object and linked program must match the Arm profile. Only the expected QNX interpreter and C library may supply this standalone program. Its imports must include `fsync` and `rename` with distinct Arm jump slots. Extension and dynamic loader calls fail this check. The host compares the source again and records the output SHA-256 after readback. The linker never runs the target.

The host saves `storage-test` with mode `0400`. Before testing, the provider must verify the digest on a separate executable, read-only lab medium. Keep the executable outside the empty working directory. Have a non-root lab account run `publish` and, after an independent cold restart, `inspect` as described above. Keep the filesystem and mount settings constant. A pass records just these observations. It gives no authority to install on a vehicle.

### Older compiler check

An additional local run compiled the three portable callers and the standalone storage probe with GCC 4.4.2 for Arm Linux, using Debian armel headers and libraries. Its warnings caught two incomplete initializers. After the fix, the three linked callers passed the Arm profile checks and all six boots with the same guidance and restore libraries used by the Zig test. The final disk audit recovered the expected twelve pilot records. This extra experiment uses a Linux C library. The CI compiler remains Zig 0.15.2 and the QNX compiler, loader and filesystem remain unverified.

### Prepare a provider link test

After the storage probe passes, give the lab the verified checkout and matching Arm kit. The kit pins the library and header bytes. The extra callers and storage adapter belong to the separately reviewed checkout. Use the same kit digest throughout. The compiler plan is available without a QNX SDK.

```sh
python3 -I -B tests/guest/scratch_run.py "$EXTRACTED_ARM_KIT" "$ARM_KIT_SHA256" --qnx-plan --qcc-version "$QCC_VERSION"
```

The next command is for a provider's **licensed development host** with the correct [Armv7 little-endian SDK](https://www.qnx.com/developers/docs/6.5.0SP1/neutrino/technotes/QNX_for_ARMv7_Cortex_Processors.html). First confirm the target, loader, C library, ABI, SDK configuration and lab image. Assign `LINK_EVIDENCE` a new absolute directory name outside the extracted kit. The command builds from a private snapshot, checks all caller objects, dependencies and API imports, and saves three non-executable files with their SHA-256 values. It cannot deploy or run the binaries on a target.

```sh
python3 -I -B tests/guest/scratch_run.py "$EXTRACTED_ARM_KIT" "$ARM_KIT_SHA256" --qnx-link "$LINK_EVIDENCE" --qcc-version "$QCC_VERSION"
```

Use the same compiler selection as the storage probe. For a provider using the SDK default, omit `--qcc-version` and its value in both commands. Use canonical absolute paths for the extracted kit and evidence directory. Keep the three `0400` host outputs intact. The provider prepares executable read-only lab media and verifies each file against the recorded digest before running it.

The following is a qualification sequence for an isolated provider lab. Require a working [pipe manager](https://www.qnx.com/developers/docs/6.5.0SP1/neutrino/lib_ref/p/pipe.html), [single-threaded fork](https://www.qnx.com/developers/docs/6.5.0SP1/neutrino/lib_ref/f/fork.html), child status, signals and a monotonic clock. Use a fresh, empty, owner-only `0700` working directory. Supply the verified callers and libraries from separate, read-only media. Keep the same scratch volume across the six starts. The lab owner controls each restart. No startup files are modified by the tests.

| Boot | Caller and argument | Sole F15 library available | Exact success line |
| --- | --- | --- | --- |
| 1 | `pilot-restart consume` | guidance | `SCRATCH_PILOT_CONSUME_PASS` |
| 2 | `pilot-restart replay` | guidance | `SCRATCH_PILOT_REPLAY_PASS` |
| 3 | `select-restart prepare` | guidance | `SCRATCH_RESTART_PREPARE_PASS` |
| 4 | `restore-restart interrupt` | restore | `SCRATCH_RESTART_INTERRUPT_PASS` |
| 5 | `restore-restart recover` | restore | `SCRATCH_RESTART_RECOVER_PASS` |
| 6 | `restore-restart verify` | restore | `SCRATCH_RESTART_VERIFY_PASS` |

Capture the boot boundaries and verify the exit code and exact line at each phase. Record the result separately from Linux, along with filesystem, mount policy, shutdown method and test artifact identities. A process restart, a restored snapshot and a cold boot are different experiments. Stop on any failure, unexpected state, missing evidence or manual transfer of test state. Keep privately held assets, hardware identifiers and paths out of public reports.

The portable test never opens a display, starts the installed app or connects to a vehicle. It does not verify physical power interruption, the QNX loader lifecycle, service timing, rollback of the factory image or continued BMW ownership of safety displays. Those remain separate checks.

Leave ENET disconnected for this work. There is no head-unit upload, activation, autostart or firmware change in this lab.
