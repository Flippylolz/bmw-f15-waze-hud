# Install the Mac bench receiver

This installer copies a reviewed build to a private folder on your Mac. It never starts the receiver, contacts a vehicle, changes iDrive or reads backups. Leave ENET disconnected. Any vehicle work still depends on a [verified backup and recovery plan](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/BACKUPS.md).

## Establish trust first

The manifest covers `build.json`, including the architecture, build identifier and SHA-256 values for the installer, optional checker and [pinned vendor inventory](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/vendor/origins.json). To compare the inventory, run `shasum -a 256 vendor/origins.json` in the matching reviewed source checkout. Keep the independent package and manifest digests as well.

Build from a reviewed checkout with `make bench-package` on macOS 14 or newer using Command Line Tools and Python 3.9 or newer. The output is `build/f15-bench-macos-ARCH-CHECKSUM.zip` for the build Mac’s architecture. The build prints separate SHA-256 digests for the ZIP and the payload manifest. Save both outside the package after review. Building from modified sources requires a matching cockpit generated with `make cockpit`.

For a distributed build, authenticate the complete ZIP through a trusted, independent release record **before running any Python from it**. Obtain the expected manifest digest for that exact build from the trusted record. The digest of a manifest inside the same download cannot establish who supplied it. Stop if the distribution or digest cannot be authenticated. The installer cannot authenticate itself or assess whether a receiver binary is safe or compatible with your Mac.

Check the entire archive with `shasum -a 256` and compare every character to the trusted ZIP digest. Extract the verified ZIP into a new local directory. Enter the extracted `f15-bench` folder, which contains `bench_install.py` alongside `payload/`. This is a developer build without Developer ID distribution signing or notarization. If macOS prevents execution, stop and build from reviewed source on that Mac. Leave system protections enabled.

## Install and verify

Use Python 3.9 or later as your ordinary user. In the directory containing `bench_install.py` and `payload/`, replace the quoted digest placeholder with the reviewed 64 lowercase hexadecimal characters. Use a new private directory with mode `0700` on fully local storage. Keep it separate from the package, backups, shared folders, cloud storage and network mounts. Avoid symbolic links or `..` anywhere in either path. Stop other programs that could edit these files.

```sh
parent="$HOME/F15BenchBuilds"
mkdir -m 700 "$parent"
first='REVIEWED_MANIFEST_SHA256'
python3 -I -B bench_install.py install "$parent" payload "$first"
python3 -I -B bench_install.py verify "$parent" "$first"
```

Continue only after `ACTIVE` and `VERIFIED`. To check the installed receiver manually without a stream, use the exact digest you verified.

```sh
"$parent/f15-carplay-bench/$first/f15-receiver" --version
```

The same folder contains the [receiver guide](RECEIVER.md), [C interface](CARPLAY_HOST.md), [Mac decoder guide](MAC_DECODER.md), static library, headers, offline cockpit, build record and notices. Write any outputs to a separate private folder. Each installation must retain its exact contents, including hidden files.

## Optional test on your Mac

From the reviewed `f15-bench` directory, run the separate checker with the verified installation and its manifest digest. This step requires macOS Command Line Tools.

```sh
python3 -I -B bench_check.py "$parent" "$first"
```

The checker verifies the active build, compiles its test client in a temporary directory, runs the installed receiver over local pipes and verifies the files again. Expect `Mac bench passed` after six synthetic images, three clear events and three different route endings. No iPhone, ENET or BMW session is needed. See the [pipe integration guide](PIPE_SDK.md) for what the check proves. If it fails, stop and check the package, host architecture, permissions and Command Line Tools. The installer itself never starts these programs.

## Update, roll back and remove

Use the format 2 installer for directories that contain both versions. It recognizes the exact original format 1 inventory and the new format 2 inventory. The original tool cannot manage a mixed directory. Only format 2 includes the two pipe headers, synthetic test client and integration guide. The process protocol stays at version 1.

Keep the independent record for each build. From the directory of a second trusted package, install and check that build with its own digest. Repeating an install with the same verified files leaves the active build unchanged.

```sh
second='SECOND_REVIEWED_MANIFEST_SHA256'
python3 -I -B bench_install.py install "$parent" payload "$second"
python3 -I -B bench_install.py verify "$parent" "$second"
```

Rollback selects any retained version by its trusted digest. It does not launch a program or stop a running process.

```sh
python3 -I -B bench_install.py rollback "$parent" "$first"
python3 -I -B bench_install.py verify "$parent" "$first"
```

Removal targets exactly one unchanged version. Remove inactive versions first. The last removal also removes the managed directory. The private parent and its unrelated contents stay in place.

```sh
python3 -I -B bench_install.py remove "$parent" "$second"
python3 -I -B bench_install.py remove "$parent" "$first"
```

| Result | Exit | Meaning |
| --- | --- | --- |
| `ACTIVE` | 0 | The reviewed version is selected. |
| `VERIFIED` | 0 | The requested version is active and all retained files match their inventories. |
| `REMOVED` | 0 | The specified installation was removed. |
| `ABSENT` | 0 | That version was already absent. Check the digest if this was unexpected. |
| `REFUSED` | 2 | Stop and inspect the command, permissions, digest and contents privately. |

## Checks and limitations

The installer regenerates the canonical manifest from a fixed list of filenames, byte counts and SHA-256 digests. It compares the exact bytes with `manifest.json` and checks the independently supplied digest. Each payload file must be nonempty and at most 8 MiB. The total limit is 16 MiB, plus a manifest of up to 4 KiB. Only ordinary, single-link files are allowed. The receiver has mode `0700` and other installed files have mode `0600`. The installer rejects unexpected entries and checks every retained build before changes. At most 32 builds can be retained. Remove an unused version before adding another at that limit.

A private directory named for the manifest digest holds each build. After copying, the installer rereads the files and atomically replaces a plain text `current` file with the selected digest and a newline. A directory lock coordinates installer invocations. It cannot stop other programs using the same account. The checks cover file bytes and installed permissions. They cannot verify extended attributes, ACLs, mount provenance or independence of the trust record.

On a failed install, the installer attempts to remove its unchanged staged files. On interrupted removal, it attempts to restore deleted bytes without overwriting existing files. If the OS refuses to delete the final empty app folder after the build and selector are gone, a repeat removal returns `ABSENT`. A later verified install can reuse the empty private folder.

A process kill, power loss, storage failure or concurrent edits can leave incomplete files. Preserve the folder, avoid running a failed build and verify against your trusted records. If verification keeps failing, start in a fresh private parent with a reviewed package. There is no force removal or automatic cleanup of unexpected files.
