# Check a development transfer for possible QNX guest inputs

**Offline inventory only.** Use this check to distinguish saved application files from possible inputs for a provider's QNX virtual machine. A program can request a particular loader even when the archive contains no copy of that loader. The check never starts a guest, extracts files to disk, uploads content or connects to a vehicle.

## Run locally

Use the complete reviewed checkout and Python 3.9 or later. Follow the [private transfer instructions](PREFLIGHT.md#compare-the-three-original-zips) to set the five variables. Use an independently trusted transfer digest and the three original ZIPs in Core, Layouts, Theme order. Keep all four files on private, fully local storage outside the checkout. Paths and digests can appear in process listings and shell history.

```sh
python3 -I -B tools/guest_evidence.py "$transfer" "$expected" \
  --originals "$core" "$layouts" "$theme"
```

The checker requires a matching dashboard reference and repeats the [four-archive survey](PREFLIGHT.md#check-restoration-evidence) in memory. It compares original file bytes, metadata and digests with the verified transfer. The same input limits apply. The report contains a single line of fixed labels and aggregate counts.

| Result | Exit | Meaning |
| --- | ---: | --- |
| `NO_GUEST_EVIDENCE` | 0 | The scan found no recognised image or package names and no matching standalone startup or kernel component. Treat the transfer as a partial collection of files. |
| `CANDIDATE_REVIEW_REQUIRED` | 0 | At least one image name, package name or matching startup or kernel component warrants review by the authorised provider. |
| `UNVERIFIED` | 2 | Usage, reference or archive verification failed. Discard any prior conclusion about this input. |

**Exit 0 means the inventory completed.** Every outcome leaves guest boot and recovery unverified and vehicle installation blocked.

## Read the counts

- `files` counts distinct saved regular paths. Repeated observations of one path count once. Directories, recorded absences and metadata-only aliases supply no file bytes.
- `file_bytes` sums regular file lengths over those same paths. To reproduce the approximate storage load, pass only these two totals to the [synthetic lab](GUEST_LAB.md). Keep your archives outside the lab.
- `package_names` counts filenames beginning with `swfl_`, `swfl-`, `btld_` or `btld-`, or ending in `.swfl` or `.btld`, ignoring case. These include possible metadata and unrelated files. They cannot establish package completeness or provenance.
- `elf_files` counts files beginning with ELF magic. `arm_elf` counts those matching the [Arm build profile](ARM_PROFILE.md#what-counts-as-a-match). A truncated or unsupported ELF can appear in the first count alone.
- `loader_requests` counts matching Arm files whose interpreter field requests the expected QNX loader. `loader_elf` and `libc_elf` count separately saved files named `ldqnx.so.2` and `libc.so.3`. These counts cannot establish how a loader resolves dependencies.
- `startup_elf` and `kernel_elf` count saved files named `startup` or `procnto`, including variants beginning with the same name and a hyphen. All four component counts require an exact, case-sensitive basename, the Arm profile and either no interpreter request or the expected QNX request. `unconfirmed_names` counts matching names whose bytes fail those checks.
- `image_names` counts names equal to `ifs`, starting with `ifs-` or ending in `.ifs`, `.img`, `.raw`, `.iso`, `.qcow`, `.qcow2`, `.vmdk`, `.vdi`, `.vhd`, `.vhdx` or `.ova`, ignoring case. These are filename clues only. Even unrelated data can have such a name.

The scan does not inspect nested images, reconstruct links or infer the contents of missing paths. A packed image may contain components absent as standalone files. Nonstandard names may go undetected. The result describes only this transfer.

Before treating a candidate as usable, have the provider verify provenance and licensing, the startup and kernel components, board or VM support, filesystems, runtime and dependencies. A boot test on an isolated matching bench and [independent vehicle recovery](VEHICLE_RECOVERY.md) require separate evidence.
