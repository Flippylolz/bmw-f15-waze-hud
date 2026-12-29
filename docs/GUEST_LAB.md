# Cold-boot recovery lab

**Tested on Arm Linux. QNX execution and vehicle installation remain blocked.** This test boots a whole virtual machine 21 times. The same disposable disk survives 20 forced VM stops. It exercises the real [bench installer](../tools/bench_install.py) with inert payloads and the two [Arm libraries](ARM.md) with synthetic hosts. No vehicle, phone, backup, firmware or user account is needed.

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
| 3–9 | [Actual bench installer](../tests/bench_restart.py) | Install two inert revisions. Three incomplete supervised sessions consume three starts. The fourth is refused. Reject the wrong target, restore the previous build, reject stale replay and compare both payloads byte for byte. |
| 10–15 | [Live interruption inside the transaction](../tests/guest/power.py) | Stop the VM inside a partial copy, with a complete staged selector, immediately after rename before directory sync, and after a synced rollback before acknowledgement. Resolve the observed pair on the next boot. |
| 16–17 | [One-use guidance approval](../tests/pilot_restart.c) | Across two simulated input types, 12 trials include eight interrupted approval paths. A later boot refuses spent, partial and changed requests and makes no display calls. |
| 18–21 | [Selection and independent restore](../tests/selector_restart.c) | Six first selections and six upgrades exercise 42 killed child processes. Retain all 32 draft files, restore the prior selection or empty state, block replay and keep output held off. The last three boots have no guidance library. |

The most ambiguous case is the unsynced rename. `OBSERVED_BEFORE` leaves the old revision selected. `OBSERVED_INTERRUPTED_BEFORE` leaves it selected with a reviewed draft that must be cancelled first. `OBSERVED_REQUESTED` means the switch has already taken effect. The fixture accepts only these states for the known pair, rereads both builds and retries the switch only when appropriate. The separate post-sync case requires the exact restored revision. The test pauses real installer functions at controlled boundaries. It never runs an installed payload.

[QEMU's Arm virt machine](https://www.qemu.org/docs/master/system/arm/virt.html) runs a Cortex-A15 under software emulation. The launcher sends an allowlist of test artifacts over standard input. The container has no network, host mounts or added privileges. It uses a read-only root and private RAM-backed scratch. The guest has one generated 192 MiB ext4 disk, no network adapter, no host shares and no vehicle interfaces. Each boot starts a fresh kernel. Only the test init manages the virtual disk. Test callers run without root privileges on a non-executable data volume.

The supervisor requires an ext4 recovery flag after each forced VM exit, a journal replay message on each subsequent boot and a clean final unmount. It runs `e2fsck -fn` against the closed disk and rereads the synthetic reference. Killing QEMU removes guest memory. The host's write cache survives. Neither the physical flash controller nor sudden loss of vehicle power is modeled.

## Next step for an authorized QNX lab

1. Confirm a legally supplied board image or matching bench with the correct loader, libraries, persistent storage, non-root test account and a provider-owned rollback path. Record the OS build, board, filesystem and mount policy. Keep proprietary materials private.
2. Build only [storage.c](../tests/guest/storage.c) using the provider's matching C99 compiler. In an empty, private, owner-only `0700` scratch directory on an isolated test volume, run `storage-test publish`. Require `STORAGE_PUBLISH_PASS`. With no other writer, have the provider cold-start the **lab** and run `storage-test inspect` from the same directory. Require `STORAGE_INSPECT_PASS`. Do not copy, reset or reseed the directory between starts. A saved VM snapshot does not test cold persistence.
3. The probe checks explicit writable-file syncs on the old file, draft and replacement. Linux adds directory syncs. [QNX 6.5 documents a writable descriptor for fsync](https://www.qnx.com/developers/docs/6.5.0SP1/neutrino/lib_ref/f/fsync.html) and [Power-Safe documents filesystem snapshots](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_utilities/f/fs-qnx6.so.html). The probe leaves any failed state intact. It assumes exclusive disposable storage. A pass establishes only those observed behaviors. The Linux hosts also use newer interfaces such as [O_NOFOLLOW](https://www.qnx.com/developers/docs/6.6.0.update/com.qnx.doc.neutrino.lib_ref/topic/o/open.html). Test a provider-specific adapter before attempting the larger scenarios.
4. Require the [independent restore and loader checks](ARM.md), persistent failed-start tests and supervised service rollback with the candidate absent. Test the real Waze source and cancellation separately. The [vehicle checklist](VEHICLE_RECOVERY.md) still requires proof that BMW retains its menus, speed, road signs, warnings, camera and media.

Leave ENET disconnected for this work. There is no head-unit upload, activation, autostart or firmware change in this lab.
