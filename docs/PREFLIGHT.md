# Check a private F15 development transfer

**Optional, offline and read-only.** Use this check to choose screen sizes for the simulator and compare the saved dashboard with the eight-row My Vehicle preview. The [Mac installer](BENCH_INSTALL.md) and [synthetic receiver test](PIPE_SDK.md) work independently. Leave ENET disconnected. No diagnostic app is needed.

## Run the check

Use the original, fully downloaded **development transfer ZIP** on private local storage. Keep it outside the checkout and installation. The tool reads the ZIP into memory, checks its SHA-256 before parsing and never extracts, executes or uploads a member. It writes one summary line to the terminal.

Get the expected **transfer ZIP** digest from an independently trusted record of the reviewed backup. The Mac release ZIP and payload manifest have their own digests. A checksum supplied with an unknown archive cannot establish its origin. Use a private session. The path and digest may appear in shell history and process listings.

With Python 3.9 or later, substitute the transfer path and its 64 lowercase hexadecimal characters below. Use these same two variables for the optional `--backup` check during a [trial or upgrade](BENCH_INSTALL.md).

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
| `UNVERIFIED` | 2 | Check the path, digest, supported format and completeness. Preserve the originals. Do not edit records to force a match. |

## What the transfer must contain

This checker supports one specific transfer format. It cannot consume the three source ZIPs individually, a coding backup, an installer package or a firmware image.

- A single dated `BMW-F15-YYYY-MM-DD/` folder holds `SHA256SUMS`, `Checklist.pdf`, `Read first.md`, the seven records below and the saved files under `files/`. The checker verifies every member against the internal checksum list.
- `Records/Core.json`, `Records/Layouts.json` and `Records/Theme.json` must record two source reads and agree on the HMI build. The individual records, shared entries, byte counts and hashes must reproduce `Records/File inventory.tsv` and the saved files. The checker cannot repeat the original vehicle reads or verify an independent second copy.
- `Records/menu-profile.txt` must agree with both saved AppFramework and CoreFramework pairs. A matching pair occurs on more than one software revision.
- `Records/My Vehicle.tsv` must match the [eight factory labels](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/MY_VEHICLE.md#factory-menu-reference) in the two overlapping views. The transfer must include both My Vehicle layouts, the home, CarPlay and quick access layouts and matching copies of the saved CarPlay components and settings.
- `Records/Scope.json` must agree with the counts, menu observations and candidate sizes from the saved width, height and frame-rate groups. The active display, live Waze feed and boot recovery remain unconfirmed.

Use an ordinary, single-link file without symbolic links, network mounts or cloud placeholders. The checker limits input to 64 MiB compressed, 192 MiB total expanded data, 2,048 ordinary deflated members and 2 MiB per parsed record. It rejects duplicate or unsafe names. Local filesystem checks cannot establish whether a mount is remote.

## What remains untested

The reported dimensions describe possible centre-screen layouts. Never use them as a live [provider](PROVIDER.md) acknowledgement. The active phone session must supply its own route evidence, observed stream geometry and timing. Physical HUD output, native menu placement, cluster type, recovery and a vehicle installer all need separate verification. **Every result leaves vehicle installation blocked.**
