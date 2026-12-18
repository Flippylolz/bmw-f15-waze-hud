# Check the N18032I dashboard reference

The [iDriveDeck compatibility table](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/COMPATIBILITY.md#L1-L13) reports working dashboard menus on a reference N18032I unit. It also reports the same framework pair on N18092I. The version on a map screen alone cannot establish a match.

Use the [offline checker](../tools/menu_profile.py) only if you already have both SHA-256 values from an authorized report for the same head unit and software revision. Otherwise record **UNVERIFIED**. No new vehicle connection is needed.

## Compare privately

Keep the report outside the checkout. Prepare exactly two lines of plain text in this order, replacing each placeholder with 64 hexadecimal characters. Use no spaces or additional fields.

```text
AppFramework=<AppFramework SHA-256>
CoreFramework=<CoreFramework SHA-256>
```

From the repository root, redirect the two lines into the checker. Replace the example path with the private report location.

```sh
python3 -I -B tools/menu_profile.py < "$HOME/private/menu-profile.txt"
```

The checker accepts redirected input only, checks at most 160 bytes and prints just the result and a fixed note. It never opens framework binaries, connects to a vehicle or uploads the report. Keep the measurements private. Share only the status.

| Result | Exit code | Meaning |
| --- | --- | --- |
| **MATCH** | 0 | Both supplied values match the published reference pair. |
| **DIFFER** | 1 | At least one value differs. Confirm the measurement labels and revision with the report provider. |
| **UNVERIFIED** | 2 | The comparison could not be completed. Check the format and that both measurements are available. |

Even a match cannot establish the provenance of the report, display resolution, placement of the six rows under My Vehicle, controller behavior or working Waze guidance. It grants no permission to change the car. [Backup and recovery requirements](BACKUPS.md) still apply.
