# Check a private F15 development transfer

**Optional, offline and read-only.** Use this check to choose screen sizes for the simulator and compare the saved dashboard with the eight-row My Vehicle preview. The [Mac installer](BENCH_INSTALL.md) and [synthetic receiver test](PIPE_SDK.md) work independently. Leave ENET disconnected. No diagnostic app is needed.

## Run the check

Use the original, fully downloaded **development transfer ZIP** on private local storage. Keep it outside the checkout and installation. The tool reads the ZIP into memory, checks its SHA-256 before parsing and never extracts, executes or uploads a member. It writes one summary line to the terminal.

Get the expected **transfer ZIP** digest from an independently trusted record of the reviewed backup. The Mac release ZIP and payload manifest have their own digests. A checksum supplied with an unknown archive cannot establish its origin. Use a private session. The path and digest may appear in shell history and process listings.

With Python 3.9 or later, substitute the transfer path and its 64 lowercase hexadecimal characters below. Use these same two variables for the optional `--backup` check during a [trial, upgrade or rehearsal](BENCH_INSTALL.md).

```sh
transfer='/absolute/path/to/private-transfer.zip'
expected='REVIEWED_TRANSFER_ZIP_SHA256'
```

For a standalone check, use an installed format 3 through 6 build. From the trusted `f15-bench` package directory, use the same `$parent` as in the [installation guide](BENCH_INSTALL.md). Set `$active` to the reviewed manifest digest of the selected build. In that guide this is `$first` after the initial install or rollback, and `$second` after a successful upgrade. Earlier formats lack the transfer checker.

```sh
active='ACTIVE_REVIEWED_MANIFEST_SHA256'
python3 -I -B bench_install.py verify "$parent" "$active" &&
  python3 -I -B "$parent/f15-carplay-bench/$active/bench_preflight.py" "$transfer" "$expected"
```

To require a match before testing the installed receiver, run the [combined check](BENCH_INSTALL.md) with `--backup`. The two-argument receiver test never reads the transfer.

In a reviewed source checkout, use the same transfer and digest from the repository root.

```sh
python3 -I -B tools/bench_preflight.py "$transfer" "$expected"
```

| Result | Exit | Next step |
| --- | ---: | --- |
| `OFFLINE_MATCH` | 0 | Use the reported `center_candidates` for offline layout tests. Keep vehicle installation blocked. |
| `DIFFER` | 1 | The transfer is internally consistent but the framework measurements differ from the [published dashboard reference](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/MENU_PROFILE.md). Check the revision separately. |
| `UNVERIFIED` | 2 | Check the paths, digest, ZIP order, supported format and completeness. Preserve the originals. Do not edit records to force a match. |

## Compare the three original ZIPs

If you also have the source archives, use `--originals` with **Core, Layouts and Theme in that order**. Supply all three alongside the development transfer and its independently reviewed digest. Keep all four files fully local, private and unchanged during the check. The two-argument check reads only the transfer.

From the reviewed source checkout, run the following command with your private paths.

```sh
core='/absolute/path/to/core.zip'
layouts='/absolute/path/to/layouts.zip'
theme='/absolute/path/to/theme.zip'
python3 -I -B tools/bench_preflight.py "$transfer" "$expected" \
  --originals "$core" "$layouts" "$theme"
```

In the current Mac kit, append the same `--originals` arguments to the installed preflight command above. For a [combined test](BENCH_INSTALL.md), place them immediately after `--backup "$transfer" "$expected"` and before any `--stream`. Earlier builds may support only the transfer check. An original that fails verification stops the combined test before the candidate's synthetic clients run.

The checker verifies each ZIP and its root `manifest.json` against the corresponding SHA-256 digests in `Records/Scope.json`. It compares the format, source read count, completion time, HMI build and ordered entries with the matching transfer record. Every regular entry must have exactly one matching `files/` member with the recorded size and digest. Private capture details remain in memory. The report omits paths, listings and digests.

A successful comparison adds counts like these to `OFFLINE_MATCH`. The numbers below come from a synthetic test.

```text
originals=3 inventory_entries=28 regular_entries=19 special=3 absent=3
```

`inventory_entries` counts all rows across the three manifests, including directories. `regular_entries` counts each regular file once per capture set. A path shared between two sets counts twice here and once in the transfer's `files` total. Special objects, including the HMI alias, and paths recorded as absent have no saved payload. **They remain unverified.** Matching all three archives cannot establish that the captures were complete or authorise vehicle recovery.

## Check restoration evidence

Run this optional check on the verified four archives. It reads each stored original against the corresponding decompressed transfer bytes, in memory. It checks the listing against the recorded mode, link count, ownership, size and displayed time. It also checks for inconsistent observations across capture sets. Nothing is written.

```sh
python3 -I -B tools/bench_preflight.py "$transfer" "$expected" \
  --originals "$core" "$layouts" "$theme" --survey
```

Read the result as follows.

| Field | What it establishes |
| --- | --- |
| `compared_bytes` and `distinct_paths` | Bytes counted once per distinct file path. The path total also includes directories, special objects and recorded absences. |
| `directories`, `metadata_only` and `recorded_absent` | Distinct directories, special objects lacking contents and paths observed absent at capture time. These provide no file bytes. |
| `multiple_links` and `without_equal_copy` | Regular files reporting more than one link, and the subset without even a second path of equal size and digest. [QNX distinguishes a link count from file identity](https://www.qnx.com/developers/docs/6.6.0.update/com.qnx.doc.neutrino.lib_ref/topic/s/stat_struct.html). The receipts lack device and inode pairs. Identical contents cannot establish a shared file. |
| `elf_files` and `arm32_le_eabi5` | Files beginning with ELF magic and the subset reporting a little-endian 32-bit Arm executable or shared object with [Arm EABI version 5](https://github.com/ARM-software/abi-aa/blob/main/aaelf32/aaelf32.rst#elf-header). This reads header fields only. For the separate [Arm calling convention check](ARM_PROFILE.md), use the full source checkout. Neither tool identifies the actual CPU, OS, active software or loader compatibility. |

Use the [separate copy tool](RECOVERY_COPY.md) from the matching source checkout to create and check a second private copy.

## Compare proposed file changes

If a provider supplies an approved file list, translate it to the following **local review format**. The project has no approved vehicle list. The checker accepts only data and never applies an operation. Keep the list, paths, digests and installer package private. Verify provenance and review every action independently, including shared services. Confirm the provider can restore all affected components even if the menu cannot open.

```json
{
  "format": "f15-file-changes-v1",
  "transfer_sha256": "<reviewed transfer digest>",
  "package_sha256": "<reviewed package digest>",
  "items": [
    {"path": "/example/existing", "action": "replace", "before": {
      "sha256": "<reviewed original digest>", "size": 321,
      "mode": "-rw-------", "links": 1, "uid": 1, "gid": 1
    }},
    {"path": "/example/new", "action": "create", "before": null}
  ]
}
```

Use exact absolute inventory names. A `remove` entry takes the same fields as `replace`. Use numeric byte counts and ownership values and the ten-character regular file mode. Replace every digest placeholder with 64 lowercase hexadecimal characters. Obtain the list’s own SHA-256 from the independent review. The checker accepts a UTF-8 list up to 2 MiB with 1 to 2,048 unique file operations and an opaque package up to 64 MiB. No package contents are executed or extracted. The tool cannot infer unlisted effects.

```sh
python3 -I -B tools/bench_preflight.py "$transfer" "$expected" \
  --originals "$core" "$layouts" "$theme" \
  --changes "$plan" "$reviewed_plan_sha256" "$package"
```

- **0 · OFFLINE_MATCH** counts exact single-link file matches and explicit absences for proposed creations with a recorded parent directory or a direct child of the root. Confirm the current state separately. The backup could predate later changes.
- **1 · FILE_EVIDENCE_GAPS** identifies the first 12 affected rows by one-based number and reason. `links` means matching bytes with unverified relationships, `metadata` a directory or special object, `unknown` an unrecorded path or missing parent evidence and `conflict` a contradictory prior state. The summary counts every row. `DIFFER` still identifies an incompatible dashboard reference.
- **2 · UNVERIFIED** means the inputs or comparison could not be verified. No path, package data or digest is printed.

A file match cannot certify missing directory structure, ACLs, timestamps, extended attributes, storage aliases, vehicle coding, activation recovery or the operator’s authority. It does not answer whether a system can boot. All results leave vehicle installation blocked. The `--survey` and `--changes` options belong to `bench_preflight.py` alone.

## What the transfer must contain

This checker supports one specific transfer format. It cannot consume the three source ZIPs individually, a coding backup, an installer package or a firmware image.

- A single dated `BMW-F15-YYYY-MM-DD/` folder holds `SHA256SUMS`, `Checklist.pdf`, `Read first.md`, the seven records below and the saved files under `files/`. The checker verifies every member against the internal checksum list.
- `Records/Core.json`, `Records/Layouts.json` and `Records/Theme.json` must record two source reads and agree on the HMI build. The individual records, shared entries, byte counts and hashes must reproduce `Records/File inventory.tsv` and the saved files. The checker cannot repeat the original vehicle reads or verify an independent second copy.
- `Records/menu-profile.txt` must agree with both saved AppFramework and CoreFramework pairs. A matching pair occurs on more than one software revision.
- `Records/My Vehicle.tsv` must match the [eight factory labels](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/MY_VEHICLE.md#factory-menu-reference) in the two overlapping views. The transfer must include both My Vehicle layouts, the home, CarPlay and quick access layouts and matching copies of the saved CarPlay components and settings.
- `Records/Scope.json` must agree with the counts, menu observations and candidate sizes from the saved width, height and frame-rate groups. The active display, live Waze feed and boot recovery remain unconfirmed.

Use ordinary, single-link ZIP files without symbolic links, network mounts or cloud placeholders. Local filesystem checks cannot establish whether a mount is remote. The checker rejects duplicate or unsafe names and enforces these limits.

- The transfer can contain up to 64 MiB compressed and 192 MiB expanded, with ordinary deflated members.
- Each original can contain up to 96 MiB of stored, uncompressed data including ZIP headers. The checker reads one original at a time. Each source manifest can list up to 2,048 entries.
- Each ZIP can contain up to 2,048 members. The limits are 64 MiB per member and 2 MiB per parsed record or manifest.

## What remains untested

The reported dimensions describe possible centre-screen layouts. Never use them as a live [provider](PROVIDER.md) acknowledgement. The active phone session must supply its own route evidence, observed stream geometry and timing. Physical HUD output, native menu placement, cluster type, recovery and a vehicle installer all need separate verification. **Every result leaves vehicle installation blocked.**
