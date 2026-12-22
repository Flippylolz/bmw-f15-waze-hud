# Recovery and support logs

[Offline cockpit](COCKPIT.md#recovery-after-an-unexpected-error) · [Native host](NATIVE_HOST.md) · [CarPlay adapter](CARPLAY.md#handling-provider-failures) · [Backup checklist](BACKUPS.md)

An unexpected exception ends the affected session. **Never repeat a setting change or fault clear to find out whether it worked.** A provider might have processed the request before the error. Preserve the report and use an independent read to establish the actual state. The offline demo cannot affect a vehicle.

## Where to find a report

| Component | Automatic handling | What to keep |
| --- | --- | --- |
| Browser cockpit | Closes confirmations, discards pending work, clears private working data and attempts to save one error report in this browser. | Select **Save JSON** on the recovery screen. The download is `F15-recovery.json`. |
| `build/card` and `build/replay` | On unexpected I/O, encoder or C++ failures, try to save one private file and print the outcome on standard error. | Look in `.f15-recovery/last-incident.json` in the working directory where the command ran. |
| [Mac receiver](RECEIVER.md) and [Waze card reader](WAZE_F15.md) | Stop on unexpected failures and attempt a local report. Discard output on loss of the stream. | For a [supervised launch](BENCH_INSTALL.md#supervised-starts-and-recovery), look in `$parent/.f15-recovery/last-incident.json`. Direct executables use `.f15-recovery/last-incident.json` in their private working directory. |
| ID6 host and read-only menu bridge | Preserve a minimal incident in memory. An exception invalidates the affected instance. | Supply a storage callback for persistence and check `f15_host_incident` before closing. |
| CarPlay route | Records failed setup, decoder and client errors. A provider exception stops delivery, drops pending pixels and attempts cleanup once. | Supply a storage callback. Inspect `last_incident()` and `incident_saved()` before destroying the session. |

A supervised run can consume a start attempt even if no report is saved, for example after a truncated card input or a forced quit. Check the build and `unix_seconds` before using a report. A successful run or removing the Mac installation can leave a previous report in the parent directory. Synthetic checks use temporary folders and return diagnostic labels only.

### In the browser

1. Preserve the report before reloading. The recovered page also offers **Copy** and **Select all**.
2. **Reload simulator** starts a clean session. A pending action never resumes. The same browser and build can show a saved report on the next launch.
3. **Delete report** removes this browser’s entry. Remove downloads separately. Storage for a [locally opened file](https://developer.mozilla.org/en-US/docs/Web/API/Window/localStorage#description) varies by browser. If a save cannot be verified, use the manual export before closing the page.

This report contains the schema, source build ID, UTC time, error category and source, screen, operation, up to eight predefined activity names, and a local line number when available. It excludes routes, input files, images, text from the engine computer, exception messages, stack traces, arbitrary URLs and personal or vehicle identifiers. Rejected input and normal cancellation do not create an error report.

### In a native app

The [incident interface](../src/f15_rescue.h) accepts only enumerated fields and a numeric tick. The desktop [file writer](../src/f15_recovery_file.c) adds a timestamp and build ID. Supply a private, persistent location appropriate to the host. A callback must return 1 only after saving, and must never retain borrowed pointers. No callback means memory only. There is no implicit vehicle filesystem location.

```c
#include "f15_host.h"
#include "f15_recovery_file.h"

f15_config desktop_config(void) {
    f15_config config = f15_config_init();
    config.rescue = f15_desktop_rescue();
    return config;
}
```

This example leaves vehicle permissions disabled. The desktop library includes the file writer. For a trusted existing parent directory, set `config.rescue.context` to a null-terminated directory path that remains valid throughout the session. When using the [CarPlay constructor](../src/f15_carplay.hpp), pass the same sink after the decoder argument. Use a separate working folder per instance if you need to keep independent reports.

The file writer uses a private directory (0700) and a new file (0600). It checks ownership, rejects a symbolic link as the destination and rejects hard-linked or shared destination files. It writes, syncs and closes a temporary file before [replacing the previous report](https://man7.org/linux/man-pages/man2/rename.2.html). A failed write leaves the previous report in place. Check the save status and timestamp before treating a file as new. Separate runs in the same folder share one most recent report. A forced stop can leave an incomplete temporary file. Only `last-incident.json` is a published report.

The native JSON includes `schema`, `build`, `unix_seconds`, `area`, `stage`, `reason` and `tick_ms`. The last field is a decimal string to preserve large integers. The clock describes the local event or replay, with zero when timing is unavailable. It is not a GPS or vehicle timestamp. A normal unsupported selection, busy display or invalid command-line argument does not trigger a retry.

## Getting help

Review the JSON first. Share only the report and a short description of the screen and steps with someone you trust. Keep personal screenshots, original diagnostic reports and backups private. Nothing is sent automatically. The 16-character [build ID](../tools/build_id.py) identifies the product source inputs. Run `python3 -I -B tools/build_id.py` in a checkout to compare. It is separate from the Git commit and does not authenticate a build.

These records describe application failures. They cannot restore cleared codes, provide a recovery image or replace a pre-change backup. A hung callback, memory corruption, a fatal process signal, a killed tab, power loss or a failure before startup may prevent the handler from running. On a build without C++ exceptions, providers must return explicit failures. Storage denial or exhaustion can prevent saving.

## Verification

- [Chrome restart test](../tests/browser_recovery.py) interrupts a simulated confirmation, tries the delayed callback and reopens the same local page twice to verify restoration, export and deletion.
- [Browser tests](../tests/cockpit.test.cjs) cover startup, asynchronous failures, WebAssembly traps, denied storage, malformed stored reports, cleanup and duplicate errors.
- [Provider tests](../tests/host_rescue.cpp) and [CarPlay tests](../tests/carplay.cpp) inject exceptions, including logging and cleanup failures.
- [Desktop tests](../tests/recovery.cpp) and [I/O tests](../tests/recovery_io.c) check privacy and permissions, write failures, atomic replacement and the previous record after a failure.
