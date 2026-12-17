# Engine fault codes

**Beta.** The [C++14 controller](../src/f15_faults.hpp) displays engine-computer reports, preserves a report through a host callback, manages a separate confirmation and checks the result with a fresh read. Its built-in text importer is read-only. The included demonstration uses simulated requests and an in-memory archive. No vehicle provider or real vehicle clear has been tested here.

## Review a report

A complete report distinguishes an empty engine fault list from a partial response, unsupported operation, missing reply or invalid input. Each row has a code, a status and an optional description. A missing description stays blank. The controller does not guess the cause of the fault.

A host can supply six-digit hexadecimal BMW codes or five-character OBD codes such as `P0301`. For text copied from an existing iDriveDeck engine report, pass the bytes and their length, excluding any terminating NUL, to `f15::faults::decode_deck`. This synthetic example uses the read-only [iDriveDeck v0.7.20 text format](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/workers/engine_codes_worker.c#L127-L147).

```text
Engine: 2 codes
12AB34  status 08
10DC56  status 04
```

- A row has six uppercase hexadecimal digits, two spaces, `status`, one space and two hexadecimal status digits. LF and CRLF line endings are accepted. The last line can omit its newline. The header uses `1 code` or `N codes` as appropriate.
- The parser retains the raw status byte. `text(entry)` follows the [iDriveDeck display order](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/plugins/engine_codes.cpp#L17-L23) for known [UDS status bits](https://uds.readthedocs.io/en/latest/pages/knowledge_base/dtc.html). It shows **Active** first for bit 0, **Pending** for bit 2 and **Stored** for bit 3. Other flags alone show **Unknown**. Several bits can coexist. Only a trusted provider can explicitly classify a **Permanent** code. The exporting worker skips rows with an empty status mask, so `00` is invalid in an imported row.
- The input limit is 8,192 bytes. The view retains at most 32 entries. An announced count larger than the retained list, a restricted `(pending/confirmed only)` scope or a truncation notice yields **Partial**. Malformed rows, unrelated log lines and duplicate imported codes fail validation. A broken response cannot become a successful zero-code scan.
- Imported data is always marked `imported`. It cannot arm a clear, even when the text is complete. Keep genuine diagnostic data private.

## Clear workflow

Before considering a clear, follow the [backup checklist](BACKUPS.md) and have the fault diagnosed and repaired. [EPA guidance](https://nepis.epa.gov/Exe/ZyPdf.cgi?Dockey=P1002KRN.pdf#page=7) explains the diagnostic value of stored codes and freeze-frame data. Clearing can remove evidence. A normal scan-tool clear cannot erase a [permanent diagnostic trouble code](https://www.bar.ca.gov/arsc/newsletters/newsletter/fall-2019/permanent-diagnostic-trouble-codes). A fault may return.

1. **Read and inspect the report** with `read()`. This replaces the displayed results. `eligible()` requires a complete live report with at least one stored or pending code, no unknown classifications and an active review. An empty, imported, partial or permanent-only report cannot proceed.
2. **Preserve evidence** by calling `prepare(true)` only after the operator confirms repair. The provider must positively report a matching session, support, a parked vehicle, ignition on and engine off. The archive callback must succeed before a confirmation is offered. On a real host, durable evidence must include the original scan, relevant status and any separate freeze-frame information.
3. **Confirm separately** after showing an explicit warning about evidence loss and the scope of the operation. Capture `ticket()` when building the prompt. Only a later deliberate action may pass that same value to `confirm(ticket)`. This is a request for eligible engine fault memory. There is no per-row delete, all-module reset or warning suppression.
4. **The controller revalidates the report** by consuming the ticket and reading the engine again. It compares session, scope, order, codes, kinds, statuses and descriptions with the reviewed report. Any change cancels the request. The controller checks the interlocks again and issues at most one call to `clear_eligible`. The provider must independently enforce permission, safety and freshness at the point of use.
5. **Check the readback** after each request. One independent read runs even if the acknowledgement was missing. There is no automatic clear or retry. A further attempt requires a new review and confirmation.

| Result | Meaning |
| --- | --- |
| `Verified` | The request was acknowledged and a fresh, complete same-session report contains no engine codes. This does not establish a repair or guarantee the warning light stays off. |
| `Remaining` | The fresh report still contains codes. Review the returned list, including any permanent ones. |
| `Unverified` | The request was acknowledged but the reread was incomplete, unavailable, stale, imported or from another session. An unexpectedly empty report after a permanent code is also inconclusive. |
| `ClearFailed` | The provider did not confirm the request. Treat the outcome as uncertain even if the subsequent read was empty. |

## Host integration

Supply a `Provider` to one `Controller` on a serial event loop. The synchronous callbacks borrow references only for the duration of a call. A read-only host can leave all callbacks except `read` unset. The provider owns transport, compatibility, diagnostic scope and all external persistence.

- The **read callback** populates a fresh `Report`. Use a positive increasing session on connection changes and a positive increasing revision per observation within the session. For an import assign these IDs after decoding, keeping `imported` true. Do not assign new IDs to cached live observations. Return `Read::Partial` if the scope or list is incomplete. Use at most 127 bytes of plain UTF-8 per description before the NUL terminator. Leave unknown kinds explicit.
- The **conditions callback** returns current information for that session. Leave unknown interlocks false. `eligible()` only describes the report. It grants no permission.
- The **archive callback** must return true only after successful preservation. A simulated in-memory record is appropriate only for the included demonstration. Never publish private reports, route data or vehicle identifiers.
- The **clear callback** must use supported, authorised functionality on the same connection. Return true only on an explicit acknowledgement. Wait for a meaningful independent readback before supplying the next observation. Decline the request if conditions, evidence or authority have changed.
- **Cancel** pending prompts with `cancel()` on exit, focus loss or expiry. `prepare(false)` also revokes a pending confirmation. Call `reset()` on a session change to forget visible data and invalidate the prompt. The controller retains its counters to reject replayed samples and stale tickets. Tickets identify individual prompts within one controller. Drop pending events when destroying it.

The [standalone tests](../tests/faults.cpp) exercise all 255 nonzero status bytes, malformed inputs, unavailable descriptions, unsupported providers, archive failure, changing interlocks, stale sessions, cancellation, reentry and independent readback. Run them with the [project checks](VERIFICATION.md) or build the isolated provider simulation from the repository root.

```sh
mkdir -p build
c++ -std=c++14 -Wall -Wextra -Werror -Isrc tests/faults.cpp -o build/faults
./build/faults
```
