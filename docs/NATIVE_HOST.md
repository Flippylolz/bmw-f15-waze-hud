# C interface for an ID6 host

[Menu contract](IDRIVE.md) · [C header](../src/f15_host.h) · [Implementation](../src/f15_host.cpp) · [C caller tests](../tests/host.c) · [Backup checklist](BACKUPS.md)

**Beta, host only.** A C99 or C++98 caller can send menu events to the same [IDriveHost](../src/f15_idrive_host.hpp) used by the C++ tests. The library implements the event and model boundary. The caller supplies its own display and authorised high-level providers. This code contains no vehicle protocol, installer, BMW libraries, or registered menu. Opening an app performs no read.

## Direct read-only pages

Use a dedicated host for each [My Vehicle entry](MY_VEHICLE.md). On confirmed visibility call `f15_host_show_readonly(host, app, state, now_ms)`. Allowed roots are settings 111/100 and 111/102–104, or engine codes 102/101. Pass zero access or only the corresponding read bit. The first valid show binds one app until close, even across disconnects. The same state shown twice retains the current page. No page change initiates a read.

Only a separate, explicit settings refresh or engine action 23 can request data. Engine action 29 pages an existing report. Back exits the direct page, clears its values and preserves sample sequence checks. Reject late actions until the next visible event. Signal a lost provider separately with `f15_host_disconnect`. The Waze status entry consumes only a guidance state and deadline and has no settings or engine context.

## Build and smoke test

Run in the repository root with a C compiler and a C++14 compiler for the same host target. The [Makefile](../Makefile) builds a static library and links two independent callers from the same test source.

```sh
make host-lib build/host build/host98 build/host_rescue build/recovery
build/host
build/host98
build/host_rescue
build/recovery
```

Use `src/f15_host.h` as the public include and `build/libf15_host.a` as the link input for matching host binaries. The caller uses only C declarations and a default configuration helper. The implementation and linked controller code require C++14. To build a separate C caller using a source file named `caller.c`, use the same target architecture and ABI. Keep the final link step on the C++ driver.

```sh
cc -std=c99 -pedantic-errors -Isrc -c caller.c -o build/caller.o
c++ build/caller.o build/libf15_host.a -o build/caller
```

Both strict C99 and C++98 caller modes have been tested with Clang. `make check-arm` uses Clang to compile a freestanding ARMv7 EABI object. This checks compilation only. It establishes no compatibility with an NBT Evo, QNX, an older vendor compiler or a particular framework. The [upstream native requirements](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/BUILD.md#L13-L41) still apply to a real native port.

## Minimal session

This desktop example opens the engine menu with no vehicle permissions or providers. The caller owns the storage and supplies a display callback. It enables automatic local incident saving in a trusted working directory.

```c
#include "f15_host.h"
#include "f15_recovery_file.h"

int show_initial_menu(void *display, f15_update put, uint64_t now_ms) {
    f15_host host = F15_HOST_INIT;
    f15_config config = f15_config_init();
    config.rescue = f15_desktop_rescue();
    if (!f15_host_open(&host, &config)) return 0;
    int shown = f15_host_action(&host, F15_ENGINE_CODES, 0, 10, now_ms, 0)
             && f15_host_render(&host, display, put);
    f15_host_close(&host);
    return shown;
}
```

Use one host per live session at a fixed address. Its 16 KiB aligned payload holds private state. Pass a real `f15_host` with normal target alignment and matching headers on both sides. Never pack, move, serialise or modify an open handle. Use separate storage for all function arguments and outputs. Place long-lived hosts outside small stacks and measure peak stack use on the target, including provider callbacks and report validation.

The implementation copies the configuration. Keep its context and function pointers valid through `f15_host_close`. Calls on one handle must be serial. Reentry on the same host fails, including attempted teardown from inside a callback. This is a recursion guard, with no thread synchronisation. Callbacks run synchronously. Bound their execution time, return normally and never retain borrowed pointers. Dispatch on a suitable serial worker if a callback could block a display thread.

## Automatic incident saving

**Recompile callers with ABI 2.** The configuration now has a separate [rescue sink](../src/f15_rescue.h). The default configuration keeps the last incident in memory only. The example uses the [desktop file sink](../src/f15_recovery_file.h) included in the static library. It saves one local file at `.f15-recovery/last-incident.json` in the working directory. To select a different existing trusted parent directory, set `config.rescue.context` to a stable, null-terminated directory path before opening the host. A custom sink must synchronously copy the incident and return exactly 1 only after saving it. Keep the sink and its context valid for the session.

For a failed action, prompt, timer or display callback, inspect the latest incident **before closing**. A successful dispatch can still have an unsuccessful operation. Keep checking the controller status.

```c
#include "f15_host.h"

/* A nonzero result means the caller must retire this session. */
int requires_close(f15_host *host, f15_incident *out, uint32_t *saved) {
    return f15_host_incident(host, out, saved)
        && out->reason == F15_REASON_EXCEPTION;
}
```

- `f15_host_incident` returns 1 when a record exists. Both outputs are required. The record persists through later successful calls until another incident replaces it or the host closes. `saved=0` means the sink was absent, failed or threw. The host retains the original incident and never retries the save. Ignore the outputs on a failed lookup.
- The record contains only the schema version, area, stage, reason and elapsed monotonic milliseconds from the first accepted clock sample. On a backwards clock the host records the last valid time and disconnects. The file sink adds a build identifier and timestamp. No report rows, route, ticket, identifiers, callback output or exception text go to the sink.
- Explicit failures include unsuccessful settings or engine reads, invalid reports, inconclusive readback, failed submissions, conditions checks, archiving or clearing. They preserve normal controller behaviour. Cancellation, disabled choices, stale button clicks and a valid interlock preventing an action are expected. No operation is retried automatically.
- In an exception-enabled build, a provider or display exception stops dispatch immediately. The host wipes its private payload, discards pending confirmations and drops the original callbacks before attempting to save. The failed API returns zero. Only incident lookup and close remain available. Stop displaying old data, discard queued events, close the handle and investigate before opening a fresh session. Treat an interrupted change as having an unknown outcome.
- In a `-fno-exceptions` build every callback must return normally. Explicit failure reporting remains available. The exception guard cannot recover from a signal, process termination, power loss, a hanging callback or a corrupted address space. The incident record cannot replace backups or the separate pre-clear evidence archive.

The [throwing callback tests](../tests/host_rescue.cpp) cover every provider stage, display interruption, failed logging and late confirmations. The [desktop integration test](../tests/recovery.cpp) checks the saved file and the quarantined handle together.

## Explicit permissions and provider data

`f15_config_init()` supplies the ABI version, structure size, zero permissions and null callbacks. An incompatible configuration or unknown access bit fails at open. Missing callbacks leave the affected features disabled. For inspection, grant only the read bits and supply approved read providers. Vehicle inspection requires separate permission and a verified recovery plan.

| Access bit | Required callback | Contract |
| --- | --- | --- |
| `F15_READ_SETTINGS` | `read_settings` | Fill a fresh `f15_settings`. Supply a positive session ID, increasing sequence, capture time in monotonic milliseconds, a matched profile if known, supported choices, observed values and interlocks. |
| `F15_CHANGE_SETTINGS` | `submit` plus settings read access | Check current conditions and the request identity at use. Return the matching session, ticket and acceptance. A separate read verifies the result. |
| `F15_READ_ENGINE` | `read_engine` | Fill `f15_report` and return a `F15_REPORT_*` quality. The caller must explicitly select Read. |
| `F15_CLEAR_ENGINE` | `conditions`, `archive` and `clear_eligible` plus engine read access | Check current safety conditions, preserve the pre-clear record, and only act after repair acknowledgement and a separate matching confirmation. The controller checks again and requests a reread. |

Providers return exactly 1 for a successful boolean result. Use 0 for false. The engine read callback instead returns Complete, Partial, Unsupported, Unavailable or Failed. Its default zero is failure. A successful dispatch alone never means the car accepted an operation. Check `f15_host_view` for controller status and data quality.

- Use bits `1u << choice` for [supported controls](CONTROLS.md). Bit zero is reserved. The requested flap mode and independently observed physical position use different fields and constants. Leave unknown data unknown.
- For [engine reports](FAULTS.md), supply positive session and revision IDs. Increment revisions for new observations and change the session on reconnect. Include at most 32 rows with a null-terminated six-digit uppercase BMW hex code or five-character OBD code, a kind, a status byte and optional null-terminated plain UTF-8 description of at most 127 bytes. Mark partial scope explicitly. A missing kind defaults to unknown. Set `imported=1` for imported reports. Partial, imported, unknown-kind and permanent-only reports are ineligible for clearing.
- `archive` must return success only after preserving the original evidence durably, including related freeze-frame information held separately. The test callback only models this in memory. `clear_eligible` receives a newly checked report, must recheck its own authorisation and current conditions at the point of use, and must never retry automatically. Clearing does not repair the cause.

## Read an existing iDriveDeck export

`f15_decode_deck(text, length, &report)` parses a captured [engine-code report](FAULTS.md) directly. It needs no host instance or callbacks and makes no requests. Pass the exact byte length, excluding any C string terminator, with an upper bound of 8,192 bytes. The result is a `F15_REPORT_*` quality. The following C example uses invented data.

```c
#include "f15_host.h"

int parse_example(f15_report *out) {
    const char sample[] = "Engine: 1 code\nA00100  status 08\n";
    return f15_decode_deck(sample, sizeof sample - 1, out) == F15_REPORT_COMPLETE;
}
```

The result has `imported=1` and zero live IDs. Unsupported or malformed input fails without exposing partial rows from a failed parse. A limited scope or more than 32 valid rows yields a partial report. A display-only provider may supply its own local session and increasing revision to display the rows. Preserve both the original quality and the imported flag. A captured report cannot authorise clearing.

## Event loop

1. Call `f15_host_tick` with monotonic milliseconds on the serial loop, including while showing prompts. A backwards clock disconnects the session. Pass current time to actions and prompts too.
2. Enter `F15_BOOTMOD3` or `F15_ENGINE_CODES` using state 0 and action 10. Use the [app-specific action table](IDRIVE.md#routing) and `f15_host_enabled` for subsequent selections. Route through `f15_host_action`. The last argument is zero except for final engine confirmation.
3. Call `f15_host_view` to copy current permissions, states, choices and prompt handles. Use `f15_host_render` to update visible model IDs. Copy each string during the callback. `f15_host_report` copies the last validated report and returns zero if none is available. Inspect quality and session before displaying it. Ignore output from a failed API call.
4. Deliver the user’s separate interactions through `f15_host_prompt`. Capture the ID at the time the corresponding prompt is displayed. Bind it to that prompt **and that host session**. Discard old queued events when replacing a session. Never substitute whatever ticket happens to be current at click time.
5. Call `f15_host_back` when leaving a page. On session loss call `f15_host_disconnect`. At teardown call `f15_host_close` to destroy the instance and wipe its private payload. Other copies of diagnostic data are the caller’s responsibility.

| Interaction | Route | Captured value |
| --- | --- | --- |
| Manual refresh on any Bootmod3 Suite page | Prompt `F15_REFRESH` | 0 |
| Confirm the proposed mode or map | Prompt `F15_CONFIRM_CONTROL` | `control_ticket` |
| Cancel a proposal | Prompt `F15_CANCEL_CONTROL` | 0 |
| Acknowledge diagnosis and repair after engine action 25 | Prompt `F15_REPAIR_CONFIRMED` | `report_id` of the reviewed report |
| Confirm the prepared clear | Engine action 27 in state 102 | `clear_ticket` from the prepared confirmation |
| Cancel a clear | Prompt `F15_CANCEL_CLEAR` | 0 |

Zero never authorises confirmation. Provider IDs are 64-bit. UI handles are 32-bit and an out-of-range ID is rejected instead of truncated. Start a fresh session before exhaustion. If the host cannot bind the original prompt, keep the relevant change permission disabled. Do not retry an uncertain operation.

The C tests use synthetic observations to exercise both apps, denial by default, model rendering, separate sessions, expired prompts, changed conditions, malformed and incomplete records, read-only report import, reentry attempts, cancellation, stale confirmations, archive failure and a permanent code remaining after a simulated clear.
