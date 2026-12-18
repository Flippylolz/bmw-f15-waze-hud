# iDrive menu adapter

For the [six independent My Vehicle entries](MY_VEHICLE.md), use the [dedicated read-only pages](NATIVE_HOST.md#direct-read-only-pages). The grouped model below is still used for the existing compatibility tests. A direct page renders only its own labels, and Back exits the page without going through the map selector.

[Feature status](../README.md) · [Read-only display bridge](DECK_VIEW.md) · [Adapter](../src/f15_idrive.hpp) · [Tests](../tests/idrive.cpp) · [Backup checklist](BACKUPS.md)

**Beta, host only.** The adapter accepts menu events and fills the text labels of the regular ID6 **Bootmod3 Suite** and **Engine Fault Codes** screens. It uses the layout in [iDriveDeck v0.7.20](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.7.20), a prerelease. It registers no app, provides no vehicle connection and sends no diagnostic traffic. A compatible host must supply the actual menu events, text updates and authorised providers.

## Routing

Use one `f15::idrive::Menu` per serial host session. Pass a fresh `View` for every event. Match all three fields, app, current state and action, before interpreting a click. Action 27 on state 102 makes a flap proposal in one app and can confirm a clear in the other. The adapter rejects events for another app or an inactive state.

The app enum uses the existing Etch connector IDs [111 for Bootmod3 Suite](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/Bootmod3Suite.manifest#L3-L17) and [102 for Engine Fault Codes](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/EngineCodes.manifest#L3-L17). Both are Vehicle Information apps. State 0 in this adapter means the host is delivering entry action 10 from outside an app. It is a local convention. These numbers must never be allocated to additional plugins.

### Bootmod3 Suite

| Current state | Action | Result | Text model |
| --- | --- | --- | --- |
| Entry | 10 | Open state 100 | 50 |
| 100 | 21, 22, 23, 24 | Propose map 1, 2, 3 or 4 | 50 |
| 100, Options | 12, 13, 14 | Open state 102, 103 or 104 | 51, 52 or 53 |
| 102 | 25, 26, 27 | Propose Auto, request open or request closed | 51 |
| 103 | 28, 29 | Propose Active Sound off or on | 52 |
| 104 | 30, 31, 32, 33 | Propose burbles off, 4, 8 or 12 | 53 |

The [menu description](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/Bootmod3Suite.xml#L9-L38), [options](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/Bootmod3Suite.xml#L101-L128) and [registered callbacks](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/plugins/bootmod3_suite.cpp#L130-L161) define the event numbers. This adapter deliberately ignores the upstream visibility callback 11. Opening a page never starts a read. The [upstream map identification path](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/HYBRID-AND-TUNING.md#L34-L43) can modify temporary diagnostic state. A host should only offer a manual refresh through an approved provider. On states 100, 102, 103 and 104 the user can request fresh readings without leaving the selected page, including after a sample expires. This requires read access and no pending ticket. It never requests a setting change.

### Engine Fault Codes

| Current state | Action | Result | Text models |
| --- | --- | --- | --- |
| Entry | 10 | Open state 101 | 80, 81–84, 91–94 |
| 101 | 23 | Request a fresh engine report | 80 |
| 101, Options | 29 | Next four rows, wrapping at the end | 81–84, 91–94 |
| 101, Options | 25 | Open review state 102 if a complete eligible report is available | 80, 89, 90 |
| 102 | 27 | Confirm an already prepared clear with the ticket captured when the prompt appeared | 80 |

See the [engine menu](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/EngineCodes.xml#L9-L36), [confirmation page](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/EngineCodes.xml#L118-L124) and [four-row renderer](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/plugins/engine_codes.cpp#L165-L191). Model 80 carries the report heading, 81–84 show each code and status, and 91–94 carry descriptions. Models 89 and 90 warn about fault memory and loss of diagnostic evidence. Missing text and unused rows are blanked to clear old values.

## Using the standard host

[IDriveHost](../src/f15_idrive_host.hpp) connects these menus to [Suite](../src/f15_suite.hpp). The [integration tests](../tests/suite.cpp) show the complete event flow. A default-deny host can enter either app with no provider installed.

```cpp
#include "f15_idrive_host.hpp"
void openEngineMenu(void* display, f15::idrive::Menu::Update put, uint64_t now) {
  f15::vehicle::IDriveHost host({}, {}, {});
  host.action(f15::idrive::App::EngineCodes, 0, 10, now);
  host.render(display, put);
}
```

For an interactive session retain the same host object for the lifetime of the screen and its prompts. Inject the [controls](CONTROLS.md) and [fault](FAULTS.md) providers separately. `Access{}` denies all four operations by default. Grant only the authorised capabilities. To request inspection only, `Access{true,false,true,false}` enables explicit settings and engine reads when those providers exist. The settings provider must be appropriate for the permitted inspection.

- Use `host.action(app, state, action, now)` for normal menu clicks and `host.prompt(kind, value, now)` for separate host interactions. The time is monotonic milliseconds.
- Save `host.view().reportId` when the user enters the repair review. Only after a separate acknowledgement of diagnosis and repair call `host.prompt(Prompt::RepairConfirmed, capturedReportId, now)`. A missing or mismatched report ID cannot arm the clear.
- Capture `host.view().controlTicket` or `host.view().clearTicket` when displaying the respective confirmation. Use `host.prompt(Prompt::ConfirmControl, capturedTicket, now)` for a confirmed control change and `host.action(App::EngineCodes, 102, 27, now, capturedTicket)` for the final engine confirmation. Reject callbacks from an expired host or session.
- Refresh the displayed labels through `host.render(context, put)`. Invoke `host.back()` when leaving a subpage and `host.disconnect()` on session loss. Do not retain a borrowed view across events.

## Custom host contract

1. Start with `Menu menu{}` and `View view{}`. All requests are disabled until the host supplies trusted capabilities and fresh interlock results. Entry and visibility never authorise a vehicle action.
2. On entry call `menu.translate(app, 0, 10, view)`. On a selection call `menu.translate(app, state, action, view, capturedTicket)`. The final argument defaults to zero for ordinary navigation and proposals. Use `menu.enabled(app, state, action, view)` to disable unavailable actions. Selection checks the same conditions again.
3. For an explicit host prompt use `menu.prompt(event, value, view)`. Send the resulting `Command` once to the [suite dispatcher](../src/f15_suite.hpp) with a monotonic timestamp. Treat operation 0 as no request. Update the view from the actual response. Keep proposal, acknowledgement, readback and physical valve position separate.
4. Call `menu.render(view, context, put)` with a synchronous callback `void put(void*, uint32_t model, const char* text)`. Copy text if the display retains it. Alternatively, `menu.model(model, view)` returns one borrowed string. Do not retain pointers after their host snapshot expires. `menu.app()` and `menu.state()` track the active screen. `menu.page()` is the last selected zero-based page. Rendering falls back to the first page when a report changes or shrinks.
5. On navigating away, call `suite.leave()` to cancel open tickets and `menu.back()` to return from a subpage or exit a root screen. On loss of focus or a session change invalidate the outstanding prompts, queued events and reports, call `menu.reset()` and disconnect the suite on session loss. Menu navigation alone only resets local state.

### View fields and limits

- `supported` uses `1u << choice` with bit 0 reserved. Choices 1–3 are Auto, Open and Closed, 4–7 are maps 1–4, 8–9 are Active Sound off and on, 10–13 are burbles off, 4, 8 and 12. Use `suite.available()` after an explicit refresh. An option group with no supported choices is disabled.
- `controls[0..3]` are the host strings for models 50–53 in order. Supply the actual status for current map, flap, Active Sound and burbles. A request accepted by a controller proves neither movement nor audible effect. The [upstream worker](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/workers/bootmod3_suite_worker.c#L185-L231) distinguishes the two kinds of response.
- `rows` points to `count` readable `Row{code,detail}` values. Each string is null or a valid host-owned, null-terminated plain text value. Format the code with its status. The adapter accepts up to 128 rows, matching the [upstream output limit](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/workers/engine_codes_worker.c#L139-L146). A provider may have a smaller bound. Never report a truncated list as complete. Put quality, unavailable descriptions and any partial result warning in the appropriate visible text. `header` supplies model 80.
- `reportId` is a nonzero, session-scoped revision. Change it whenever the report changes. `controlTicket` and `clearTicket` identify mutually exclusive live prompts. Only accept tickets returned by the controller for the same request and session. The adapter uses 32-bit handles, with 0 meaning absent. Keep authentication data out of the menu. Never truncate a 64-bit ID or token. Map opaque handles back to their full values in the host, invalidate old mappings and start a fresh session well before wraparound.
- `canRefresh` and `canRead` enable explicit reads. `canControl` combines permission and known interlocks. `canClear` indicates permission and report eligibility for review. The provider must verify the live safety conditions during preparation and again before acting. `complete` applies to the current engine report. Imported, stale, unsupported, ambiguous, incomplete, unarchived or permanent-only results must never authorise a clear. The menu can begin a review before archiving. The diagnostic controller must preserve the evidence before issuing a clear ticket.

### Command boundary

These opcodes belong to this project's host. They have no meaning as BMW messages. Refresh, control confirmation, repair acknowledgement and cancellations use separate host prompts. The stock XML does not declare action IDs for these extra prompts.

| Operation | How the host obtains it | Value |
| --- | --- | --- |
| 0 | Navigation, disabled action, ignored or invalid event | 0 |
| 1 | `Prompt::Refresh` on any Bootmod3 Suite page | 0 |
| 2 | Enabled control selection | Choice 1–13 |
| 3 | `Prompt::ConfirmControl` with the ticket shown to the user | Matching nonzero control ticket |
| 4 | `Prompt::CancelControl` | 0 |
| 5 | Engine read action 23 | 0 |
| 6 | `Prompt::RepairConfirmed` with the nonzero ID captured for the reviewed report, after separate user acknowledgement | 1 |
| 7 | Engine action 27 after operation 6 for the same report | Matching nonzero ticket saved with that prompt |
| 8 | `Prompt::CancelClear` | 0 |

**Bind a ticket to the displayed prompt.** When operation 6 returns a valid clear ticket, capture it in the callback for that exact prompt. Pass it as the fifth argument of `translate` with the fresh view on click. Never fetch the current ticket to fill in a missing one. A bare action 27 or a delayed click after cancellation and rearming cannot confirm the new prompt. If the host cannot bind each callback to its original report and prompt, keep clearing disabled even when the report is eligible. Apply the same rule to the control confirmation prompt.

A click on a control only proposes a change. Never derive confirmation from a proposal, a returning callback, a visible screen or a timer. An engine clear requires a complete nonempty report with visible codes, eligible faults, separate repair acknowledgement, successful evidence preservation and a final confirmation. After use the local confirmation is consumed. The provider remains responsible for safety conditions, report equality, ticket expiration and rechecking the result.

## Verification and provenance

The [independent host tests](../tests/idrive.cpp) cover all 13 choices, unsupported masks, action collisions, prompt cancellation, changed reports, ticket replay, blank rows and page boundaries. To run just these tests from the project root on a C++14 host, use the following commands.

```sh
mkdir -p build
c++ -std=c++14 -Wall -Wextra -Werror -Isrc tests/idrive.cpp -o build/idrive
build/idrive
```

An independent comparison used both app manifests and their matching XML at [commit ce31e12](https://github.com/inotbarnacle/iDriveDeck/tree/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests). It checked six screens, 20 button actions and 16 label placements, including model 80 on both engine screens. The comparison used public source data only. The repository ships an independently written adapter and test cases. The referenced source has [MIT terms](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/LICENSE). The adapter includes no upstream plugin code, images, SDK, BMW libraries, transport or installer.

A host build cannot establish head-unit compatibility. The [upstream native build](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/BUILD.md#L13-L41) targets a licensed QNX toolchain with an older compiler and a private framework pair. Its [HMI interface](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/sdk/bmw_list.h#L1-L5) is a reconstructed subset. This C++14 adapter has no verified QNX ABI. Native integration still requires a compatible toolchain, a separate framework and display check, a recovery plan, and a parked validation session.
