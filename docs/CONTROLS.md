# Flap and bootmod3 controls

**Beta.** The [C++14 controller](../src/f15_controls.hpp) handles all 13 choices, confirmation, rejection and independent readback. The included [test provider](../tests/controls.cpp) runs entirely in memory. An authorised vehicle provider, a verified backup and a test on the target hardware are still needed. This controller contains no vehicle transport, tuning files or flash operation.

## What the menu can report

| Menu | Available requests | Evidence displayed |
| --- | --- | --- |
| Exhaust flap | Auto, On (open), Off (closed) | Auto hands control back to the factory controller. A forced mode is available only if Auto is also supported. The reported mode and the physical valve position are separate observations. |
| Current map | Configured slots 1 through 4 | The reported active slot comes from the current calibration. An absent profile or unknown active slot blocks changes. |
| Active Sound | Off, On | The reported sound setting is independent of the valve. Verifying this setting cannot establish an audible change. |
| Burbles | Off, 4, 8, 12 | The matched profile and active map must support the choice. The numbers are menu labels. They imply no recommendation. |

These are the choices in the [iDriveDeck menu](https://github.com/inotbarnacle/iDriveDeck/blob/installer-v0.7.20/source/native/manifests/Bootmod3Suite.xml#L60-L128). Its [worker](https://github.com/inotbarnacle/iDriveDeck/blob/installer-v0.7.20/source/native/src/workers/bootmod3_suite_worker.c#L174-L231) treats the flap and sound separately from the map and burble profile. The [manufacturer’s CustomROM release notes](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/1962475521/bootmod3%2BCustomROM%2BRelease%2B-%2BBMW%2BS55%2BN55-EWG%2BN55-M2%2BGen1%2BB48%2Band%2BB58%2BGen2%2BB48%2Band%2BB58%2BEngine%2BSupport) describe up to four slots. A saved map, a Stage 1 label or an old flash record cannot establish which map or settings are active now.

## From selection to readback

1. Call `refresh(now)` and inspect `snapshot()`. An ordinary refresh invalidates any outstanding prompt. Build the menu from `supports(choice)` and the current lock state. The snapshot contains the last successful observation. Display unknown values explicitly.
2. Call `propose(choice, now)` when the user selects an option. No request goes to the provider. Only `Pending` supplies a nonzero `ticket()`. Display the exact setting and its proposed value, then wait for a separate confirmation. Capture that ticket with the prompt. Never substitute a later ticket for it.
3. Call `cancel()` if the user backs out. Call `confirm(captured_ticket, now)` only on a deliberate confirmation. The controller checks a new sample and consumes the ticket before making at most one request. A changed session, profile, capability mask, active map or selected setting blocks the request. The project requires positive evidence of Park, ignition on and engine off at selection and confirmation. A provider with stricter limits must enforce them too.
4. An `Accepted` response means only that the provider acknowledged the request. Call `verify(now)` once when a new observation is available. The only route to `Verified` is a fresh, matching mode read. A contradictory valve sensor reading fails verification. A matching mode with no position sensor still leaves the physical position unknown. Never infer physical movement from the pending choice or acknowledgement.
5. Call `tick(now)` between events and `disconnect()` on session loss. Neither makes a request. Cancellation cannot reverse an accepted action. If a reply is missing or stale, read the current state before deciding what to do. There is no automatic retry or automatic change when leaving the menu.

### Results

| Status | Meaning |
| --- | --- |
| `Unavailable` | No provider, no matching callback, a disconnected session or no reply. A lost reply leaves the actual result unknown. |
| `Ready` | A usable sample arrived and the three interlocks were positive. Each choice still needs its own capability. |
| `Unsupported` | Unknown choice, absent capability or no supported return to Auto. |
| `Missing` | Missing profile, current map, configured slot evidence or reported mode on reread. |
| `Locked` | At least one interlock was absent or false. Observations remain readable. |
| `Pending` / `Cancelled` | Awaiting user confirmation or dismissed before submission. |
| `Unchanged` | The mode was already reported and there was no conflicting position reading. No change was submitted. |
| `Accepted` / `Verified` | Acknowledged request or independently observed setting. These statuses never certify physical operation. |
| `Failed` | Rejected request, invalid report, mismatched mode or contradictory measured position. If the requested flap mode is already reported but the sensor shows the opposite, the controller returns this result without submitting a request. |
| `Stale` | Expired prompt, old observation, mismatched session or ticket, changed context or clock reversal. Refresh before proceeding. |

## Provider contract

Use one `f15::controls::Controller` on a serial event loop. Supply a `Provider` containing a context pointer and two synchronous callbacks. Neither callback may re-enter the controller. A read-only adapter can omit `submit`.

- **Read.** `read(context, now, out)` must return an independent observation. Give each connection a strictly increasing positive session number and each new observation a growing positive sequence within that session. Never increment these on a cached copy. A change of connection invalidates any prompt and retires earlier sessions. A newer observation with malformed settings still prevents reuse of an earlier sequence. Supply the actual monotonic capture time, using the same clock as `now`. Calls fail on a future timestamp, a sample aged two seconds or more, and a clock reversal. A pending prompt expires after ten seconds. An accepted request has five seconds for readback. These are local UI limits.
- **Capabilities.** Populate `Snapshot::supported` by combining `bit(Choice)` for the supported menu choices. For maps this includes the currently configured slot. Bit zero and all bits above 13 are reserved. Expose a nonzero `profile` only after identifying the active compatible calibration, and change that epoch whenever the match changes. Leave uncertain interlocks false, unknown modes at `Choice::Unknown`, and an unavailable independent sensor at `Position::Unknown`.
- **Submit.** `submit(context, request)` receives the final observed session and sequence, a one-use ticket and a typed menu choice. Revalidate session, permissions, observation and interlocks at the point of use. Return the matching session and ticket with the acknowledgement. The ticket correlates a prompt to one request. It cannot grant access. The numeric choice IDs are local UI identifiers.

The [tests](../tests/controls.cpp) exercise all choices, the seven unsafe combinations of the three interlocks for each choice, missing callbacks, malformed reports, cancellation, stale confirmations, reconnects, changes during confirmation, and readback after partial or contradictory results. See [the verification guide](VERIFICATION.md) for running the project suite and [the backup checklist](BACKUPS.md) before considering vehicle work.
