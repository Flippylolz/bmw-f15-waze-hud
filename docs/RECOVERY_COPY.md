# Keep a second private copy of the four F15 archives

Use the reviewed source checkout and Python 3.9 or later on macOS or Linux. Leave ENET disconnected. Only `create` writes files. You can run `verify` later with the original drive disconnected.

## Prepare the drive

1. Choose **separate physical media** that you can unlock and read independently. Confirm encryption, local storage, ownership enforcement and private access, including inherited permissions. Keep it outside shared or synced folders, the checkout and the Mac installation. The tool rejects a destination on the same filesystem as **any** input. Separate partitions, volumes and disk images can still share one disk. A filesystem number cannot confirm physical separation, encryption or local storage.
2. Select an existing folder on that drive owned by your account with mode `0700`. It must have no `F15-recovery` entry. Allow room for all four ZIPs. Keep both locations quiet until the check finishes.
3. Use the reviewed development transfer and the original **Core, Layouts and Theme** ZIPs in that order. Each must be fully local, owned by your account, single-link and mode `0400` or `0600`. Use absolute paths without symbolic links or `..`. The [preflight limits](PREFLIGHT.md#what-the-transfer-must-contain) apply. Creation can hold up to 352 MiB of ZIP bytes in memory plus parsing overhead.
4. Keep a trusted **transfer ZIP SHA-256** record available independently of both drives. Use its 64 lowercase hexadecimal characters for both commands. The transfer contains the three original ZIP digests. Never substitute a digest computed from the copy being checked.

## Create and read back the copy

Run this from the checkout root in a private session. Replace the sample values locally. Paths and digests can appear in shell history and process listings.

```sh
destination='/absolute/path/to/private-folder-on-second-drive'
transfer='/absolute/path/to/transfer.zip'
expected='REVIEWED_TRANSFER_ZIP_SHA256'
core='/absolute/path/to/core.zip'
layouts='/absolute/path/to/layouts.zip'
theme='/absolute/path/to/theme.zip'

python3 -I -B tools/recovery_copy.py create "$destination" "$transfer" "$expected" \
  --originals "$core" "$layouts" "$theme"
```

`COPY_CREATED` with `separation=different_filesystem` means the [preflight](PREFLIGHT.md) and full archive survey passed before writing. The tool saved those exact in-memory bytes, flushed the four files and repeated the survey from the destination before writing the completion marker. It creates a new `0700` folder named `F15-recovery` containing exactly `Transfer.zip`, `Core.zip`, `Layouts.zip`, `Theme.zip` and `COMPLETE`, all mode `0600`. It never extracts or executes a member. It does not encrypt the files itself.

## Test independent access

Safely eject the second drive, then reconnect and unlock it with the original archives unavailable. Use the same private **parent folder** and independently recorded digest. This command needs only the reviewed checkout, the second copy and that digest.

```sh
python3 -I -B tools/recovery_copy.py verify "$destination" "$expected"
```

`COPY_VERIFIED` with `separation=unchecked` means the four archives passed the survey again. Verification also requires the exact folder contents, private permissions and intact completion marker. It cannot establish where the copy was created. Record the result privately and disconnect the second drive.

Both successes exit 0. The `archives` count covers the four ZIPs and `files` counts distinct saved file paths in the transfer. **UNVERIFIED** exits 2. Check the trusted digest, argument order, access, available space, filesystem separation and unexpected entries, including hidden files. Preserve the originals. Treat any creation error or interruption as a failed copy, even if a subsequent read succeeds. A failed final flush can leave readable data whose durability is unknown. The tool never overwrites, resumes or removes a failed copy. Retry creation in a fresh private parent folder.

**Vehicle installation remains blocked.** These checks cannot fill capture gaps or establish boot recovery, restoration of coding or licensed functions. Keep the [vehicle recovery plan](BACKUPS.md) separate.
