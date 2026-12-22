# Can these six entries appear under My Vehicle?

[Open the read-only prototype](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype) · [Full simulator](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle) · [Backup checklist](BACKUPS.md) · [Parked worksheet](#parked-menu-worksheet)

**The browser preserves the eight BMW rows observed on an F15. Native placement of the six additions remains unverified.** Two six-row views overlap by four labels. They establish the order below and the position of Vehicle status. The starting selection, right pane and behavior after Back are simulator choices.

## Factory menu reference

[![Factory view with the first six My Vehicle rows and Vehicle settings highlighted](assets/vehicle-factory.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#factory)

| Row | English preview | Russian label | Row with additions |
| ---: | --- | --- | ---: |
| 1 | Vehicle settings | Автомобильные настройки | 1 |
| 2 | iDrive settings | Настройки iDrive | 2 |
| 3 | Main menu contents | Содержание главного меню | 3 |
| 4 | Driver profiles | Водительские профили | 4 |
| 5 | Vehicle status | Состояние автомобиля | 5 |
| 6 | Technology in action | Техника в работе | 12 |
| 7 | Driving information | Информация по движению | 13 |
| 8 | Owner's Manual | Руководство по эксплуатации | 14 |

[Factory](https://flippylolz.github.io/bmw-f15-waze-hud/#factory) shows only these labels. The English names are translations. Other cars can have different entries. The browser opens a sample Vehicle status screen and displays descriptions for the remaining labels. It contains no BMW settings pages or manual.

**Demo** and **Read-only** place the six proposed entries in positions 6–11. The original items keep their relative order. **F15 features** jumps directly to the six additions. A physical implementation must preserve all existing items, including any extra rows on a different vehicle.

## What the public evidence establishes

| Question | Evidence | What remains open |
| --- | --- | --- |
| Can ID6 show a custom app here? | [iDriveDeck documents My Vehicle entries](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/README.md#L7-L11). Its [compatibility table](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/docs/COMPATIBILITY.md#L1-L13) reports working dashboard menus on an N18032I reference unit. | The same version label on a different unit cannot establish the installed framework pair, modifications, available slots, display size or reliability. Use the [private comparison](MENU_PROFILE.md) only if both measurements already exist. |
| Has this been reported on an F15? | HUD Plus documents [My Vehicle → HUD Plus](https://github.com/LeongKY/HUD-Plus/blob/cc92d8056082a1caf7ed0d6ff03faed25cff5be3/README.md#L44-L48) and a [different F15 configuration](https://github.com/LeongKY/HUD-Plus/blob/cc92d8056082a1caf7ed0d6ff03faed25cff5be3/docs/COMPATIBILITY.md#L3-L6). | Its head unit and cluster do not establish this vehicle's windshield or instrument display support. |
| Are the six direct shortcuts already available upstream? | The pinned [Bootmod3 Suite descriptor](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/Bootmod3Suite.xml#L1-L28) enters a map page and routes to its subpages. [Engine Fault Codes](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/manifests/EngineCodes.xml#L1-L25) is a separate app. [CarPlayDeck settings](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/README.md#L23) live in Media/Radio. | Six individually selectable rows, their order, a section heading, inline values and a right-hand picture are our design. The factory menu owns the final composition. |
| Can selecting the Waze row launch navigation? | [Waze describes starting the app in CarPlay](https://support.google.com/waze/answer/9123774?hl=en). [Apple documents CarPlay app templates](https://developer.apple.com/documentation/carplay/building-your-apps-initial-carplay-interface). | We found no documented BMW menu-to-Waze launch path. The row can show the status of independently observed guidance. No phone app starts when the row opens. |

Owner reports help choose tests. [One owner opened several apps but still had display and data issues](https://github.com/inotbarnacle/iDriveDeck/issues/55). [Another reported a temporary loss of Vehicle status after adding apps](https://github.com/inotbarnacle/iDriveDeck/issues/308). Neither report establishes a cause or a capacity limit. Treat a missing or displaced stock function as a failed test.

## What works offline

The **Read-only** switch runs the [C++98 entry adapter](../src/f15_vehicle_entry.hpp) and [C host](NATIVE_HOST.md) in WebAssembly. Highlighting a row only changes the browser preview. Opening a page, redrawing it or pressing Back never calls a settings or engine reader. There is no handler to change a setting, launch Waze, transmit a card or clear a code in these entries.

[![The six Read-only entries together after selecting F15 features](assets/vehicle-prototype.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype)

| Entry | Host context | Root state | Text model | Explicit action |
| --- | --- | --- | --- | --- |
| Waze HUD | Status only | 105 | 54 | None. The simulator can supply one sample turn from outside the entry. |
| bootmod3 maps | 111 | 100 | 50 | Refresh (41) |
| Exhaust flap | 111 | 102 | 51 | Refresh (41) shows requested mode. Physical position is separate. |
| Active Sound | 111 | 103 | 52 | Refresh (41) |
| Burble | 111 | 104 | 53 | Refresh (41) |
| Engine codes | 102 | 101 | 80, 81–84, 91–94 | Read (23) and Next page (29). Paging reuses the cached result. |

Each [English and Russian XML file](../hmi/my-vehicle/README.md) describes one experimental **VehicleInformation** entry, one local root and its own display controls. The files are original proposals in a 1280 × 480 design space. The [generator](../tools/menu_descriptors.py) also produces the [routing table](../src/f15_vehicle_routes.h) used for both menu modes. Weights 230 through 235 describe a preferred relative order only. The numbers 111 and 102 select existing code paths inside the host, and 0 means status only. They reserve no native connector, icon or registration. Component identifiers repeat across isolated entries. Never combine these into one dispatcher.

**Demo** opens the wider browser simulator, including simulated changes and a separate simulated clearing flow. **Read-only** opens one dedicated page with its own narrow callback set. The switch, the sample-turn control and both surrounding toolbars belong to the simulator. No XML places them on the vehicle. Neither mode connects to a vehicle.

## Visibility and data lifetime

1. One owner supplies the monotonic clock and an isolated dispatcher per entry. It creates a fresh entry, calls `onInit` once with a feature number from 1 through 6 and an initialized, default-deny `f15_config`. Only the appropriate read bit and matching reader are eligible. Without a reader, do not expose a working read button.
2. The XML entry action 10 navigates to its own root. The [public interface declaration](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/sdk/bmw_list.h#L200-L205) distinguishes a map visibility event from an action parcel. The optional [typed bridge](../src/f15_vehicle_dispatch.hpp) registers state event 11 via `addHandlerWithMap`. Its owner must supply a verified boolean extractor for key 23. The value 23 here is unrelated to engine read action 23. Missing or invalid visibility hides the page. The pinned fake does not dispatch these maps. The [independent dispatcher test](../tests/vehicle_dispatch.cpp) exercises typed events, reentry and failure handling. A production event source and extractor are outstanding.
3. For Waze, supply the independently observed status and the original absolute expiry, then repaint. An active turn has at most 1,200 ms remaining. A duplicate paint cannot extend the turn. Stop or hand back when evidence expires. Only an explicit factory indication warrants the BMW navigation label. A busy display or an unknown owner cannot establish this.
4. For a setting, an explicit refresh starts a read. Repaint on the owner clock so a two-second-old snapshot becomes unknown. For engine codes, four rows fit each page. The browser uses a separate five-row synthetic report and never reads a pasted report into this page.
5. On hide or Back, deactivate and discard any retained labels. The next show starts without previous readings. Repeated visibility on the same visible page keeps its page number. On provider loss call `disconnect()`. A new settings session must have a higher identifier. Retire the entry with `onFinalize()` and release all borrowed delegates before destruction, including on partial registration. Exceptions stop the entry and route a numeric incident to the optional [local rescue sink](RECOVERY.md).

### Waze status from a provider

The [C++98 adapter](../src/f15_vehicle_guidance.hpp) connects a [provider session](PROVIDER.md) to the read-only Waze row. It updates text model 54 without storing pixels or calling any vehicle control. This path is tested with a scripted source and receiver replies. A real iPhone session, BMW menu registration and windshield output remain unverified.

1. Construct `f15::VehicleGuidance<Entry> status(entry, now_ms)` once per session. Use the same monotonic clock variable as the entry. Keep both alive until the session ends.
2. Call `status.accept(result)` on the owner thread for **every** provider result, including writes, timer ticks and shutdown. Process each result before the next provider call. The owner still handles display withdrawal, pipe traffic and deadlines independently. A false return means the status update failed or the session already ended.
3. Only a complete, current bitmap activates the visible Waze label. The original expiry survives a redraw or an observation refresh. A timer or keyframe request alone cannot turn the label on. After Back, the next visit starts without guidance until a new bitmap arrives.
4. On source loss, forward the abort result and call `entry.disconnect()`. A terminal event retires this adapter, even while the page is hidden. A factory takeover withdraws Waze immediately. Only an independent ongoing BMW observation can justify displaying a BMW guidance label.

The [integration test](../tests/vehicle_guidance.cpp) exercises the provider, reply parser and entry together. It checks fragmented replies, expiry, visibility changes, cancellation, lost authority and a model update failure.

## Parked menu worksheet

Copy this section privately. **No cable, coding or additional software is needed.** While parked, open **My Vehicle (Мой автомобиль)** and scroll all the way down. Write down titles exactly as shown in order. Alternatively keep a series of cropped photos with one row in common between screens. Omit names, addresses, notifications, maps, destinations and vehicle identifiers from anything shared. A typed list is sufficient.

| Position | Original row title | What appears on the right when highlighted |
| --- | --- | --- |
| 1 | | |
| 2 | | |
| 3 | | |
| 4 | | |
| 5 | | |
| 6 | | |
| 7 | | |
| 8 | | |

Add rows as needed. Record the initial selection, language and split-screen setting. Note whether Vehicle status opens, and which row has focus after Back. Preserve the starting point alongside the [private backup record](BACKUPS.md). The parked observation can improve the illustration now. It cannot verify an installation.

## Vehicle acceptance remains blocked

- [ ] Compare the full menu with the target car and confirm the installed display, head unit and optional equipment. Verify the [backup and recovery path](BACKUPS.md) independently. Offline development requires no coding export. Recovery of the current iDrive software and prior CarPlay modifications needs separate evidence.
- [ ] On a matching supported bench, verify independent app identity, descriptor recognition, real visibility events, localized text, layout dimensions and complete withdrawal. There is no deployable plugin, registration package or vehicle installer here.
- [ ] Compare every factory row and the six home tiles to the original. Check Vehicle status, BMW navigation, media, phone, ConnectedDrive and notifications. Exercise controller focus, Back, a call or overlay, interruption, a cold start and sleep/wake. Stop on any missing row, stuck focus, frozen view, startup regression or unrecoverable fault.
- [ ] Verify the actual placement, order, heading, right pane, row values and focus restoration separately. If the factory shell cannot reproduce them, document the difference before considering a single grouped entry. A grouped entry would add a selection step.
- [ ] Verify a real Waze route, cancellation, stale input and BMW navigation priority on each display independently. Confirm read providers separately. Successful menu rendering cannot establish a working HUD, tune control or fault clearing.

There is no vehicle flash duration to quote until a supported installation and recovery have been measured on matching hardware.
