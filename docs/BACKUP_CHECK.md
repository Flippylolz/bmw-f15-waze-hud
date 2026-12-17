# Compare two private backup folders

The [backup checker](../tools/backup_check.py) compares an **existing export** with a separate copy on your Mac. It reads local files only. It never requests a vehicle connection, creates a backup, unpacks archives or attempts a restore.

Use this alongside the [pre-work checklist](BACKUPS.md). For example, [BimmerCode’s guide](https://bimmercode.app/manual/) describes backups of coding data for individual control units. Two identical copies of those files do not establish that the head unit, tune, installed extensions or even all control units were backed up.

## Run locally

1. Keep both folders private and outside the public checkout. Use two ordinary directories containing the same export, ideally on independent media. Confirm that the files are fully downloaded and no app is changing them. Avoid remote mounts and synced or on-demand storage. A mounted share can look like a local path.
2. In the repository root, use Python 3.9 or later and replace both placeholders with the actual folder paths. Use direct paths without symlinks or `..` components. The command needs no administrator privileges or third-party packages.

```sh
python3 -I -B tools/backup_check.py "SOURCE_DIR" "COPY_DIR"
```

The result fits on one line. The checker prints only a status and aggregate counts or a generic failure. It keeps names, contents and digests out of the report. Command arguments can still appear in shell history and process lists. Use neutral folder names. Never attach backups, sensitive paths or original reports to issues or CI artifacts.

| Status | Exit code | Meaning |
| --- | --- | --- |
| `MATCH` | 0 | Both trees contain the same relative entries, matching types, sizes and SHA-256 file digests. |
| `DIFFER` | 1 | At least one entry is missing from the copy, extra in the copy or changed. Preserve the originals and investigate privately. |
| `UNVERIFIED` | 2 | The inputs were unsafe, empty, unreadable, incomplete or changed during comparison, or usage or limits prevented a check. A match was not established. |

A synthetic example shows how to read the counts.

```text
DIFFER source_files=3 source_bytes=10 copy_files=3 copy_bytes=10 missing=0 extra=0 changed=1
```

In this example one file changed despite equal sizes. File and byte counts cover regular files, including hidden and empty ones. The three difference counts cover relative paths, including directories. A rename can count once as missing and once as extra. A file replaced by a directory counts as changed.

## What the check covers

The script reads files in blocks of at most 256 KiB. It compares paths exactly as the filesystem returns them. It checks file and directory identities and metadata while reading and reopens both trees for a second metadata pass. It never deliberately writes files or sets timestamps. The operating system may update access times. There is no atomic snapshot, so compare stable folders only. Background indexing or synchronisation can change metadata after an export and cause `UNVERIFIED`. Let the folders settle and repeat the check on fully local storage.

The checker refuses identical, nested or aliased roots, hard-linked files, symlinks, special files, device changes within a tree and known macOS dataless placeholders. Each tree needs a nonempty file outside dot-prefixed paths and common metadata entries such as `Thumbs.db`, `desktop.ini` or `__MACOSX`. All entries still participate in the comparison. Each folder argument is limited to 4,096 characters. Each tree can contain up to 8,192 entries and 32 directory levels beneath its root.

**A match alone cannot establish recoverability.** Both folders can contain the same incomplete or corrupt export. The checker cannot verify independence of the storage devices, completeness of the original backup, archive integrity, passwords, restoration access or a recovery procedure. It compares ordinary file contents and structure. It does not compare permissions, extended attributes, resource forks or timestamps between the two copies. Review these separately if required for recovery.

The [tests](../tests/backup_check.py) use disposable synthetic folders only. Keep real exports off GitHub and all CI runners.
