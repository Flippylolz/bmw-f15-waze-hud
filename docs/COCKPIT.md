# Try the F15 cockpit

**[Open the cockpit on GitHub Pages](https://flippylolz.github.io/bmw-f15-waze-hud/)** in a modern browser with JavaScript and WebAssembly enabled. Choose **My Vehicle → Waze HUD** to try a turn or select another feature from the same list. The windshield, dashboard and center display are illustrations. Their size, position, gauge readings and menus do not establish how a specific vehicle will look.

For offline use, select **Save offline** in the header and open `BMW-F15-Cockpit.html` in your browser. You can also save [the standalone HTML](https://flippylolz.github.io/bmw-f15-waze-hud/cockpit.html) or open [docs/cockpit.html](cockpit.html) from a repository download. The file includes the simulator, images, layout and licenses. No installation or local server is required. If a phone's file viewer only shows a blank preview, open the file in a browser that runs local HTML.

The hosted page offers a fresh copy. It never includes your current settings, image, report or recovery log in the download. Opening the site or requesting the file contacts GitHub Pages. There are no analytics or external runtime dependencies. The local file hides the web links and shows **Offline simulator**.

The page starts in **Parked**. You can try every feature without an account, a cable or a running vehicle. This is a desktop and mobile demonstration of the menu logic. Every setting and clear request goes to an in-memory simulator. Closing or resetting the page discards the simulation state. A separate local error report can survive a reload if the simulator stops unexpectedly.

## Compare Waze behind Spotify

Select [Save parked Waze worksheet](https://flippylolz.github.io/bmw-f15-waze-hud/#parked) below the controls. Open `BMW-F15-Parked.html` in your browser. The empty worksheet is built into both the online preview and the offline HTML. It separates the simulator's Instruction Card and Navigation panel from the BMW windshield and instrument cluster. The two factory outputs also have separate results for BMW speed, road signs and the steering-wheel media list. Keep the audio source unchanged within a comparison. The page sends nothing and clears your selections on reload. See the [stationary test](INSTRUCTION_CARD.md) for what to observe.

## Rehearse a Waze route

Open [the route rehearsal](cockpit.html#rehearsal) or choose **Waze HUD → Rehearse a Waze route** below the five route buttons. Select **Next** or drag the slider. With the slider focused, the arrow keys move one step and **Home** or **End** jumps to either end. **Restart** returns to the first step. The clock moves only when you change steps.

| Steps | What to watch for |
| --- | --- |
| 1–4 | A second matching picture confirms a right turn in 50 m. The first different picture clears that arrow. The next match confirms a left turn in 180 m. |
| 5–6 | At 1,199 ms since the last update, the arrow has one millisecond left. At exactly 1,200 ms it disappears. |
| 7–8 | Two fresh pictures bring the arrow back. |
| 9–10 | BMW guidance takes priority immediately. Stopping it leaves Waze clear. |
| 11–12 | A fresh pair confirms a right turn in 250 m on the new route. |

This exercise uses scripted observations and existing demo images. A separate copy of the cockpit’s compiled simulator handles guidance, expiry and BMW priority. The slider replays its results without changing the route above, the selected settings, or any engine report. The [Mac receiver](BANNER_STREAM.md) processes the actual banner pixels.

Switch **Menu language** to try English and Russian at the same step. **Reset** starts the exercise over. Factory navigation and private file review hide the exercise. A link ending in `#rehearsal` cannot interrupt either mode or an open dialog.

## Compare a Waze banner with its F15 symbol

Open **Waze HUD → Waze banner recognition** below the five route buttons. Use the four buttons or arrow keys to step through a [synthetic stream](BANNER_STREAM.md). These are illustrated observations. Only the Mac code processes banner pixels.

| Selection | What the example shows |
| --- | --- |
| **1 frame** | The first observation cannot display a turn by itself. |
| **2 frames** | Two agreeing pictures produce the 100 m right turn. The black panel shows the actual PNG from the [Mac recognizer and F15 renderer](WAZE_F15.md). |
| **+1.2 s** | No fresh observation arrived by the exclusive deadline. The card clears. |
| **BMW** | Factory navigation takes priority. Waze stays blank. |

This example works offline in English and Russian. Private clip review and the cockpit's own BMW guidance mode hide it. Choosing a stage does not start a timer or change the simulated route.

## Main menu

**Menu** opens the [six BMW tiles](https://flippylolz.github.io/bmw-f15-waze-hud/#bmw). Each page shows three tiles side by side, stacked on narrow phones. The red header marks your selection. Click a tile or use the arrow keys and **Enter**. Swipe horizontally, tap the red chevron at the edge or select either page indicator to change pages. **Esc** or the red back arrow returns to the previous selection.

| Page | Left | Middle | Right |
| --- | --- | --- | --- |
| 1 | Media/Radio | [My Vehicle](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle) | ConnectedDrive |
| 2 | Communication | [Navigation](#bmw-menu-and-factory-navigation) | Notifications |

[![Second page with a demo phone, illustrated map and empty notifications](assets/bmw-second.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#bmw)

**Menu language** switches the BMW tiles, details, My Vehicle list, guidance controls and Waze examples between **English** and **Русский**. The language changes in place, keeping your selection and route. The remaining feature screens, Shortcuts and surrounding simulator controls use English. Reloading starts in English. This setting only affects the preview.

Media, phone, ConnectedDrive and notification details use sample content. The calendar and clock use the browser’s local date and time. The simulator never pairs a phone, loads messages or signs into BMW services.

## My Vehicle

1. Select **My Vehicle** in the middle of page one. Choose [Factory](https://flippylolz.github.io/bmw-f15-waze-hud/#factory) for the [eight BMW rows](MY_VEHICLE.md#factory-menu-reference). Scroll or use the arrows. **Home** shows rows 1–6 and **End** shows rows 3–8. The counter shows the selected row and the total.
2. Select **Vehicle status**, the fifth row, to see sample range, engine oil and service information. **No response** and **Failed readback** hide these readings. The other seven BMW rows show descriptions only.
3. Switch to [Demo](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle) or [Read-only](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype). Both insert six entries immediately after **Vehicle status**. **F15 features** scrolls directly to all six without opening a page. Switching back to Factory while on a proposed entry returns to Vehicle status.
4. In Demo, select **Waze HUD**. The right pane previews a turn. Press **Enter** or tap the row to see the simulated windshield. Press **Esc** or select the red chevron to return to that same row. The house icon returns to the six home tiles.

[![My Vehicle list with Vehicle status above the six features and Waze HUD selected beside the sample turn](assets/my-vehicle.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#vehicle)

| F15 feature | What opens in Demo |
| --- | --- |
| [Waze HUD](#waze-hud) | The driver view with the current demo guidance |
| [bootmod3 maps](#bootmod3) | The map slot selector |
| [Exhaust flap](#bootmod3) | Auto, Open and Closed |
| [Active Sound](#bootmod3) | The simulated sound setting |
| [Burble](#bootmod3) | The four demo burble choices |
| [Engine codes](#engine-codes) | The report screen with an explicit **Read demo codes** button |

Opening an entry only takes you to the matching view or row. It never requests a settings read, applies a change, reads faults or clears a code. The placement under My Vehicle is a design proposal. Nothing here adds entries to a physical head unit.

### Read-only prototype

Select **Read-only** below the list or [open the prototype directly](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype). Each feature opens on its own page. The simulated settings and clear controls stay in **Demo**. The language switch also translates the prototype's menu labels and buttons. Returned values and fault descriptions use English.

1. **Waze HUD** shows the last observed guidance state. Select **Play a sample turn** below the page to simulate one input. After 1.2 seconds without an update, the status changes to **No verified guidance**. Back and re-entry cannot prolong the sample. With BMW guidance active, the sample input is disabled. Start and stop BMW guidance in **Navigation**.
2. Select **bootmod3 maps**, **Exhaust flap**, **Active Sound** or **Burble**. Each opens at **Unknown**. **Refresh** requests one example reading. After two seconds, the page stops showing the expired value. The flap reading is a requested mode.
3. **Engine codes → Read engine codes** displays a separate five-code example. **Next page** cycles through four rows and one row without a second read. No pasted report is shown here. Try **No response** to see an unavailable read.
4. **Back** returns to the selected row. Favorites for these functions stay in read-only pages while browsing this list. The outer navigation, shortcuts and **Demo** switch still lead to the wider simulator. Close the page before sharing a device used for private reports.

[![A sample engine report with four visible rows, Read engine codes and Next page](assets/vehicle-codes.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#prototype)

The [implementation notes](MY_VEHICLE.md) separate the proposed entry descriptors, the parts controlled by BMW and the remaining vehicle tests. You can [record your own factory list](MY_VEHICLE.md#parked-menu-worksheet) without connecting a cable.

## Shortcuts

Select **Shortcuts** under the BMW tiles or use [the existing shortcut link](https://flippylolz.github.io/bmw-f15-waze-hud/#menu). The three tiles show the current demo turn, map slot and flap mode, and last engine report status. **What’s new** explains the shortcuts. See [the design notes](NEWER_IDRIVE.md) for ideas adapted from newer systems.

[![Three configurable shortcuts for Waze, bootmod3 and engine diagnostics](assets/menu.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#menu)

1. Select **Arrange tiles**, choose a tile and move it with the on-screen arrows or keyboard. Select **Done** or press **Enter** on the tile. The order lasts until **Reset** or reload. The six main menu tiles keep their positions.
2. Try another demo turn and open **bootmod3** or **Engine codes**. Select the map or compact turn shortcut to return to the same guidance.

The shortcuts use the built-in route. Leaving the Waze screen discards a private image or clip and its unsaved labels. An imported engine report appears on the menu only as **Local report** and **Read-only**. The tiles never show its codes, descriptions or count. The map-slot dial reflects a simulated setting, independent of engine speed. If a value is unavailable the dial hides its needle.

## BMW menu and factory navigation

- Select **Menu**, move to page two and open **Navigation**. Browsing the map or checking vehicle status keeps the active Waze demo turn.
- **Start BMW guidance** ends the Waze route. **Stop BMW guidance** leaves the turn area clear until you choose a new turn.
- Select the **Apple CarPlay** icon by the clock or open **Communication → Apple CarPlay** to return to the Waze view. While BMW guidance is active, the Waze turn buttons stay disabled.

**In the car**, press **MENU** by the controller or select the BMW icon on CarPlay Home if present. No login is needed to return to the standard interface. Depending on the iDrive version, look under **My Vehicle** or **Vehicle Info** for **Vehicle status**. Use **Navigation** to browse the BMW map. Starting BMW route guidance can end your CarPlay route. The simulator cannot switch a real display or load your BMW map data.

See [Apple’s CarPlay controls](https://support.apple.com/en-euro/guide/iphone/iph5f6b2beb5/ios), [BMW’s vehicle status directions](https://www.bmwusa.com/content/dam/bmw/common/warranty-books/2018/2018-BMW-Maintenance.pdf#page=7) and [Apple’s navigation handoff rules](https://developer.apple.com/download/files/CarPlay-Developer-Guide.pdf#page=50).

## Split screen and favorites

Press **4** to focus the exhaust flap row. Left and Right enter that row at the last or first enabled choice. A favorite checks the age of the previous result. If it has expired, the values disappear and either arrow takes you to **Refresh**. On a wide screen, select **Map** at the top of the right pane, choose **Turn arrow** and save. Use **1** to return to the windshield or **2** to compare the actual source and mask.

[![A white turn arrow beside the four simulated settings and eight numbered favorites](assets/split.png)](https://flippylolz.github.io/bmw-f15-waze-hud/)

**Options** lets you choose a layout for the two settings and diagnostics screens. At widths of 981 CSS pixels and above, **Map** uses the original demo image. **Turn arrow** redraws the known demo direction. **Compact** keeps a short link to active guidance above the page. Narrow screens automatically use that link. The map and arrow stay off the menu when a private file is open.

The demo has two distinct junctions. The right turn counts down from 450 to 250 to 50 metres. The following left turn appears separately in the pane until it becomes the current turn. These annotations come from the scripted route. The software never guesses the next turn from a picture or adds a second instruction to the windshield.

| Default key | Destination |
| --- | --- |
| 1 and 2 | Driver view and Compare |
| 3 and 4 | Map slot and exhaust flap rows |
| 5 and 6 | Active Sound and burble rows |
| 7 and 8 | Engine codes and main menu |

Choose **Options**, select a **Key** and choose a **Favorite**. Repeat to edit several keys, then choose **Save**. **Unassigned** disables a key. **Cancel** or **Esc** drops unsaved edits. The numbered buttons and keyboard shortcuts only open views. They never select a tune, read a provider, apply a setting, acknowledge a repair or clear a code. Use **Refresh** for a fresh simulated settings read. Shortcuts pause during tile arrangement, dialogs and scenario selection. **Reset** restores all eight keys, the map layout, tile order and driver view. These preferences stay in memory and leave physical iDrive keys alone.

## Waze HUD

[![Sample Waze turn on the windshield above an illustrated X5 dashboard](assets/driver.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#waze)

**Driver view** shows two sample BMW indicators to the left of the turn. The speed readout follows the illustrated needle at **60 km/h** in Moving and **0 km/h** in the other scenarios. The speed limit sign stays at **70 km/h**. The simulator supplies both independently of Waze and imported images. They remain visible when the turn clears or BMW takes priority. This illustration cannot verify the placement or visibility of factory information in a vehicle.

1. Step through **450 m**, **250 m**, **50 m**, **180 m** and **Clear**. The map shows an invented route. Switch on **Factory navigation** to end Waze guidance and discard any imported image. Turn it off again. The old turn stays cleared until you choose a fresh step or image.
2. Select **Compare** to see the 286 × 150 turn image alongside the CarPlay input. The sample BMW indicators disappear because they are outside the bitmap. Select **Driver view** to put the turn above the gauges again. On a narrow screen, the source moves below the route buttons. Switching views preserves the current frame and navigation priority.
3. Select **Open file** and **Choose PNG** to load the [included sample](assets/approach-input.png) or your own decoded **288 × 150** secondary frame. Input must be a single PNG of the right size. An iPhone screenshot or a full-width iDrive screen normally has different geometry. Resizing a screenshot would change the banner layout.
4. The compiled [frame processor](../src/f15_cockpit_frame.hpp) crops the two outer columns, applies the Waze mask and checks the compressed size. A missing, ambiguous or oversized card produces no overlay. The app cannot determine which phone app produced a file or confirm a route from those pixels alone.

## Review a clip

1. In **Waze HUD**, choose **Open file** and **Try demo clip**. Five synthetic grayscale frames exercise the same I420 converter as a local file. Use **Previous**, **Next**, the slider or the left and right arrow keys to inspect the sequence.
2. Select **Discard clip**. Open the dialog again, tick **Label frames before revealing the HUD** and choose a clip. The turn stays hidden. Look at the original image, then select **Expect turn** or **Expect clear**. Each choice advances to the first unlabeled frame. Go back to correct any choice.
3. Once every frame is labeled, select **See results**. The viewer opens the first disagreement, or frame one if all match. **Next difference** cycles through disagreements. **Save labels** exports the choices you made in the original order, one digit per line. Supply this file and the matching clip to the [route checker](ROUTE_CHECK.md).

![An eight-frame synthetic clip reviewed offline with four turns and four empty frames](assets/review.png)

**For private material**, first download the standalone page and work offline. Select **Choose I420** for an existing, authorized 288 × 150 raw secondary sequence. It must contain 1–600 complete frames, each 64,800 bytes of packed full-range BT.601 I420. The maximum is 38,880,000 bytes. A file extension or matching byte count cannot prove the format. A screen recording, MP4, H.264 access unit or head-unit backup cannot be used directly.

The viewer reads just the selected slice. Each seek clears the old canvases before the new read. Unreadable pictures and cards that exceed the encoder limit leave the turn area empty. Revisit any failed frame to complete the comparison. A newer seek, factory takeover, screen change or page exit invalidates pending reads. Losing the page, resetting the scenario or leaving Waze discards unsaved work. Browser-owned file buffers and downloads remain under browser or operating system control.

**What a match means.** The [frame converter](CLIP_ABI.md) starts fresh on each seek. The result only compares visibility against the reviewer’s choices. A wrong arrow may still count as visible. Use [independently reviewed masks](ROUTE_CHECK.md#check-the-shape-of-the-arrow-and-text) to compare shapes, [stream replay](REPLAY.md) for consecutive frames and the [CarPlay adapter](CARPLAY.md) for lifecycle and real H.264 codec tests.

## bootmod3

Select a different map, exhaust mode, Active Sound setting or burble value. Review the setting and confirm within ten seconds. The controller checks the current state again before submission and requests an independent readback afterwards. Try **Cancel**, or leave the prompt open for more than ten seconds. A late click cannot apply the setting.

- **Auto** returns the simulated flap to automatic control. **Open** and **Closed** are requests. A readback of that mode cannot prove the valve actually moved.
- Slots 1–4 in the demo have no fuel or tune recommendation. These controls select simulated slots. No calibration is downloaded or flashed.
- **Active Sound** is a separate control from exhaust noise. The burble choices reproduce the four options in the referenced menu. A real provider must declare each supported choice.

See [controller semantics](CONTROLS.md) and [iDrive actions](IDRIVE.md).

## Engine codes

Choose **Read demo codes**. The parked example includes a stored code, a pending code and a permanent code. Select **Simulate repairs complete** and **Review clear request**. The confirmation shows the original report. Cancel or confirm within twenty seconds. A confirmed simulation rereads the report and keeps the permanent code visible.

The original synthetic report is available to download during the session. This short-lived copy is for demonstration. A vehicle host must preserve the evidence durably before accepting a real clear request. Clearing faults can destroy context and cannot fix the cause. See [diagnostic evidence](VEHICLE_FEATURES.md) and [backup requirements](BACKUPS.md).

**Paste report** accepts the [supported iDriveDeck EngineCodes text](FAULTS.md). Use **Fill example** for a test. Imported reports are always read-only. A missing description stays unavailable and a partial read is labelled. **Read demo codes** replaces the import with the simulated provider’s current report. The cockpit never uploads a report or image. Keep routes, screenshots, local files and diagnostic information out of public issues.

### Compare two local reports

The comparison and report import dialog follow **Menu language** in English and Russian.

1. Choose **Paste report → Fill example → View report**, then **Use as baseline**. This keeps only the first report’s codes and status bytes in this tab’s memory.
2. Choose **Paste report → Fill second example → View report**. The example changes one status from `08` to `0C`. One code appears only in the first report and one only in the second.
3. **Forget baseline** removes the comparison and leaves the current report on screen. **Reset** removes both reports. Reading demo codes, changing scenario or leaving the page also drops the baseline.

For private use, paste two complete reports from the same vehicle and scope instead of filling the examples. The app cannot verify their source or order. It compares codes regardless of row order, including all bits of the hexadecimal status. A dash means the code is absent from that report. Absence cannot confirm a repair.

Each import accepts up to 8,192 UTF-8 bytes and 32 entries for comparison. An incomplete or rejected second import removes the previous comparison and keeps the baseline for a retry. The comparison never offers a clear action or sends report data to the recovery log.

## Test scenarios

| Scenario | What to expect |
| --- | --- |
| Parked | All 13 choices available. A successful demo clear leaves the permanent code. |
| Moving | Mode changes and clearing are disabled. |
| Limited support | Only the flap modes are offered. The diagnostic result is incomplete. |
| No response | No live state is asserted. Local report review is still available. |
| Failed readback | A simulated operation can be acknowledged but its result remains unverified. |

Use the navigation tabs or the keyboard hints. **Reset** starts a fresh session in the selected scenario. Choosing a new scenario also resets settings and reports.

## Recovery after an unexpected error

**Simulator stopped** means the session has ended. The page closes pending confirmations, ignores late image decodes and clears the working data. Use **Reload simulator** when ready. The new session starts in Parked without replaying any action.

1. Check **Last local error report**. The first unexpected failure in a session triggers one automatic save in browser storage. A later session’s failure replaces that report. A successful reload of the same build shows the saved report above the cockpit.
2. Use **Save JSON** to download a copy. To copy the text instead, choose **Copy** or use **Select all** and your device’s copy command. If the browser can’t confirm the save, do this **before reloading**. Some browsers restrict storage for local files or private tabs. Moving the HTML or switching browsers can hide an earlier report.
3. Review the report before sharing. **Delete report** removes the saved entry from this browser. Downloaded copies and clipboard contents remain under your control.

The only stored item is `f15.cockpit.recovery.v1`. Its JSON contains a schema version, build ID, UTC time, broad error category and source, screen, operation, up to eight fixed action names and a local line number when available (zero otherwise). It excludes error messages, stacks, paths, URLs, routes, images, pasted text, engine codes, personal and vehicle identifiers, and credentials. The app rejects unexpected fields and never uploads reports. Normal use and rejected input create no log.

The recovery screen handles startup exceptions, event handler failures, WebAssembly traps, uncaught script errors and unhandled promise rejections. It can’t log a failure before the script runs, a browser hang, a killed tab or a power loss.

## Implementation and verification

[The native demo provider](../tools/cockpit.cpp) uses the same [settings](../src/f15_controls.hpp), [diagnostics](../src/f15_faults.hpp) and [dispatcher](../src/f15_suite.hpp) as the event adapter. [The generator](../tools/cockpit.py) embeds a WebAssembly build, ten tested route images, an [AI-generated X5 illustration](assets/x5-silver.webp) and the component notices into the HTML. The menu artwork and sample map are drawn locally. The preview includes no photos of an actual dashboard. The module has zero host imports. Its exported memory and functions support fixed-size inputs, report parsing and menu events. There is no vehicle connection.

With [the dependencies installed](VERIFICATION.md#coverage-gate), `make cockpit` rebuilds the file and `make check-cockpit` compares it byte for byte with the current source build. `make ci` also tests the compiled module against [native output](../tests/wasm.cjs) and exercises [the actual inline script](../tests/cockpit.test.cjs) with a test DOM.
