# Read-only iDriveDeck view

[Session owner](../src/f15_deck_session.hpp) · [Bridge](../src/f15_deck_view.hpp) · [Native host](NATIVE_HOST.md) · [Menu reference](IDRIVE.md) · [Incident handling](RECOVERY.md)

**Beta, verified on a computer.** This C++98 bridge can bind Engine Fault Codes to a host display and render four Bootmod3 Suite values. The tests use invented data. The bridge has no vehicle provider, plugin factory, installer or control commands. It has never run on an F15. The dashboard labels alone cannot confirm actuator position, a current tune or compatibility with a specific car.

The [continuous banner test](BANNER_STREAM.md#my-vehicle-status) sends the read-only Waze label five confirmed turns from the Mac receiver. The pinned iDriveDeck test double checks five withdrawals, including expiry and BMW priority. An interrupted or retired pipe cannot revive a previous turn. This test does not place a new row on a vehicle.

## Six independent My Vehicle entries

The [direct entry prototype](MY_VEHICLE.md) is a separate path from the grouped display below. Each descriptor opens one root. The [entry owner](../src/f15_vehicle_entry.hpp) binds only that root and permitted read actions. An optional [typed event adapter](../src/f15_vehicle_dispatch.hpp) separates map visibility from action parcels. It requires an owner-provided boolean extractor. The upstream fake accepts the map registration but never delivers an event. A separate [typed dispatcher](../tests/vehicle_dispatch.cpp) tests map delivery and rejection of missing, malformed and delayed input.

## What the grouped bridge does

| Screen | Explicit request | Display |
| --- | --- | --- |
| Engine Fault Codes, app 102, state 101 | Read action 23 calls the configured report reader once. Page action 29 cycles through the cached report. | Header 80, codes 81–84 and details 91–94. Unused rows are emptied. |
| Bootmod3 Suite, app 111, states 100, 102, 103 and 104 | An external owner calls `refreshSettings()` after the user requests it. No HMI button is repurposed. | Map 50, requested flap mode 51, Active Sound 52 and burble setting 53 from one validated snapshot. |

Opening the view, showing a page, repainting, navigating and ticking the clock never fetch data. The engine reader may use [captured text](NATIVE_HOST.md#read-an-existing-idrivedeck-export) with local session and revision numbers. Preserve its imported flag and quality. The C host renders up to 32 validated rows in groups of four. Unknown settings stay marked unknown.

**Use an isolated dispatcher.** This adapter must be the only handler owner for these screens. Existing upstream plugins have their own handlers and workers. Layering a read-only view over those plugins cannot disable them. The bridge rejects write permissions and cross-app read permissions. It never binds engine clear, map switching, flap, sound or burble actions. The owner must hide unavailable controls. The fake framework cannot prove how physical buttons look or behave.

## App lifecycle on the test framework

The [compatibility test](../tests/deck_compat.cpp) includes an original `F15Display` test app derived from the [public reconstructed PluginApp declaration](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/sdk/bmw_list.h#L181-L237). It exercises a complete read-only session through the framework's virtual callbacks and delegates. Choose the session owner when the dispatcher supplies visibility events, or the direct view below when the caller manages visibility. Use only one owner for each dispatcher.

```cpp
#include "bmw_list.h"
#include "f15_deck_session.hpp"

typedef bmw::Delegate<bool, const bmw::Parcel&> Handler;
typedef f15::DeckSession<bmw::PluginApp, bmw::BasicString<char>,
                         bmw::Parcel, Handler> Session;
```

Construct `Session session(display, clock)` with a dedicated display and a `uint64_t` monotonic millisecond clock variable. Both must outlive the session. Update the clock before events, keep the session at a fixed address and serialize callbacks on one owner thread.

| Event | Owner behavior |
| --- | --- |
| `onInit` | Call `session.onInit(appId, config)` once with the read-only configuration described below. Registration performs no read. A second initialization is rejected, including after failed setup. |
| Visibility | The session binds event 11 by state. A visible page paints cached labels. Showing the same page twice preserves the page offset. An unreadable visibility event hides the page. A late hide for another screen is ignored. |
| Engine screens | State 101 accepts Read and Next after the app becomes visible. Visibility of the unsupported state 102 prevents further reads. No clear handler exists. |
| Settings screens | States 100 and 102–104 display the four cached models. Call `session.refreshSettings()` only in response to a separate user request. Call `session.repaint()` to advance expiry and refresh the visible labels. |
| `deactivate` | Forward to `session.deactivate()` to stop accepting actions until the next visible screen. The owner must discard queued events from the old screen. |
| `onFinalize` | Forward to `session.onFinalize()` on teardown or loss of the source. It closes the C host and rejects delayed clicks and visibility events. Remove borrowed delegates before destroying the session. Use a fresh session for a new connection. |

The upstream [fake visibility test](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/tests/test_drive_deck_host.cpp#L20-L28) sends a boolean parcel for state 100 and event 11. The [Bootmod3 app](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/plugins/bootmod3_suite.cpp#L159-L161) uses this registration too. Applying the same event convention to states 101–104 is an **offline assumption**. The test drives lifecycle callbacks explicitly because the [fake framework](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/tests/fake_bmw.cpp#L85-L99) does not deliver them automatically.

Nested calls are rejected. An exception during registration, parcel handling, provider access or display update retires the session. `session.incident(event, saved)` can inspect the last numeric incident through finalization until the session is destroyed. Exceptions outside a timed host dispatch use zero elapsed milliseconds. The owner must hide any stale content and release the dispatcher's handler references even if registration stopped halfway through. The test uses `fake_reset()` before destroying each app. The physical framework's handler lifetime and event ordering remain unverified.

## Connect a display owner

For a directly managed view, supply the HMI type, text wrapper, event parcel and delegate type. The same read-only configuration rules apply to the session owner above.

```cpp
#include "bmw_list.h"
#include "f15_deck_view.hpp"

typedef bmw::Delegate<bool, const bmw::Parcel&> Handler;
typedef f15::DeckView<bmw::PluginApp, bmw::BasicString<char>,
                      bmw::Parcel, Handler> View;
```

1. Keep the display object and a `uint64_t` monotonic millisecond clock variable alive for the life of `View view(display, clock)`. The view owns a fixed-address [C host](NATIVE_HOST.md). Keep it outside small stacks. Supply fresh clock values before each event and serialize all dispatch, including teardown.
2. Start from `f15_config_init()`. For Engine Fault Codes set `context`, `read_engine` and only `F15_READ_ENGINE`, then call `view.open(F15_ENGINE_CODES, config)`. For Bootmod3 Suite set `context`, `read_settings` and only `F15_READ_SETTINGS`, then open `F15_BOOTMOD3`. Set `config.rescue` before opening for automatic incident persistence. No read permission is granted by default.
3. When the owner knows the visible state, call `view.show(state)`. Engine actions are registered with the action-only overload of `addHandler`. The fake invokes them with state 0. The bridge checks that its own engine view is on state 101. State 102 in Engine Fault Codes hides the read-only view. In Bootmod3 Suite the same number denotes the flap page. The owner must call `view.hide()` when leaving the supported screens or losing focus.
4. Call `view.tick()` on the serial loop and `view.repaint()` to refresh visible labels from cached data, including after expiry. Settings reads require an explicit `view.refreshSettings()`. A true return from dispatch does not establish a successful read. Check the displayed status and `view.incident(event, saved)`.
5. On session loss hide the old display, call `view.disconnect()` and discard queued callbacks. Remove all handler references before destroying the view. If setup fails partway through binding, still remove the borrowed delegates. The public subset has no general handler removal API. A host that cannot guarantee this lifetime must leave the bridge detached.

An exception during setup leaves the view inactive. In exception-enabled builds, a provider or display exception quarantines its C host. Inspect the incident before destruction, retire the entire view and hide any partially painted content. The bridge never retries. In builds without exception support every callback must return normally. Save failures are visible through `saved=0`. Incident files contain no diagnostic payload. Keep [pre-work backups](BACKUPS.md) separately.

## Reproduce the checks

Run the independent [C++98 tests](../tests/deck_view.cpp) from the project root using the local library.

```sh
make host-lib build/deck_view
build/deck_view
```

## Menu and guidance on one clock

The Waze entry has its own scripted run. The [portable session](../src/f15_carplay.hpp) exposes only an accepted picture's absolute deadline through `guidance_expires_ms(now)`. The test passes a deadline to the status model without forwarding pixels, app credentials or a phone session. The fake user can leave and return to the menu without restarting the route. An explicit factory observation takes precedence. Expiry alone supplies no evidence of BMW ownership.

The [C++98 menu test](../tests/deck_compat.cpp) shares a simulated monotonic clock with the [C++14 CarPlay session](../tests/carplay.cpp). A [test-only C interface](../tests/deck_route.h) carries scripted events and counters. The route uses two different synthetic I420 images, the F15 encoder and a simulated HUD. The two apps take turns using the same fake dispatcher.

| Action | Expected result |
| --- | --- |
| Open EngineCodes and request a report | The phone source and display remain unopened. An independent route event starts guidance. |
| Page the report, hide and close EngineCodes | The first card stays visible. No extra readback, picture or release occurs. |
| Refresh settings once, then hide the menu | The HUD retains its card at 1,199 ms, withdraws it at 1,200 ms and accepts the second turn at 1,201 ms. No hidden menu update occurs. |
| Show settings at 1,999 ms, then repaint at 2,000 ms | The simulated Map 3 changes to Unknown without another read. The second turn is still current. |
| Start factory guidance during readback, close settings and deliver a late picture | The session yields without clearing the new owner's area. Neither display receives a late update. |

These intervals are independent software limits. The replay exercises serial callbacks on a desktop. It cannot establish physical display timing, thread safety or a working phone session.

The [provider test](../tests/deck_provider.cpp) also drives the pinned menu with the actual [C session](PROVIDER.md). Refreshing an observation cannot prolong a picture. Back hides the label and returning requires a new picture. On macOS, the same test opens a local receiver process for each of three synthetic routes. It checks I420, H.264, blank images, cancellation and both kinds of takeover. A test observer passes only the result and clock to the menu adapter. This test never registers an app with iDrive.

To run it locally, use a checkout of [iDriveDeck installer-v0.7.20](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.7.20), pinned to [ce31e123ec4a20b44a8579f2da3d5a0af8463de1](https://github.com/inotbarnacle/iDriveDeck/tree/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source). The following command reads the local files, including the license one directory above `native`.

```sh
make host-lib carplay-lib
# On macOS, also build the local receiver for the pipe test.
make receiver
python3 -I -B tests/deck_compat.py /path/to/iDriveDeck/source/native
```

To test the second supported fixture, use the [installer-v0.8.1 source](https://github.com/inotbarnacle/iDriveDeck/tree/06931b40211482b0e99132efbc12626d4975e34a/source) and append `0.8.1` to that command. The only test source changes are an SDK string accessor and property change callbacks. The [fake callbacks](https://github.com/inotbarnacle/iDriveDeck/blob/06931b40211482b0e99132efbc12626d4975e34a/source/native/tests/fake_bmw.cpp) are empty. The simulation verifies the view and handoff without establishing access to live vehicle data, startup or uninstall. It fetches no upstream installer or binary. Keep the four files and license together for the selected release.

To retrieve just the four pinned files over HTTPS, use the download option. If the raw file transfer fails with a connection, name resolution, timeout or interrupted read error, the test discards any partial bytes and tries the [GitHub Contents API](https://docs.github.com/en/rest/repos/contents#get-repository-content) at the same commit and path. Both requests are anonymous and require HTTPS. The same 128 KiB limit and SHA-256 checks apply. A checksum mismatch, HTTP refusal, TLS verification failure or oversized file stops the test. No fallback is used for a local checkout.

```sh
make host-lib carplay-lib
# On macOS only
make receiver
python3 -I -B tests/deck_compat.py --download
python3 -I -B tests/deck_compat.py --download 0.8.1
```

The [test runner](../tests/deck_compat.py) checks SHA-256 digests before compiling in temporary storage. It uses the [MIT license](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/LICENSE), [SDK subset](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/sdk/bmw_list.h), [fake declarations](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/tests/fake_bmw.h) and [fake implementation](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/tests/fake_bmw.cpp#L29-L92). Only the upstream fake translation unit receives its required private-member access flag. Each fake app runs independently because the fake dispatcher stores global handlers. The test verifies delegate dispatch, text transcripts, page wraparound, blank rows, inactive controls, visibility changes, deactivation and late events after finalization. No implicit reads or timers are scheduled.

The [engine XML](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/EngineCodes.xml#L9-L34) separates HMI navigation 10 and 25 from application actions 23, 27 and 29. The [settings XML](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/Bootmod3Suite.xml#L9-L36) defines the four text models. The fake cannot verify native focus delivery, visual layout or target ABI. A deployable build still needs a compatible host, a verified way to link the C++14 core with the older native toolchain, licensed QNX inputs and matching private frameworks described in the [upstream build notes](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/BUILD.md#L13-L40).
