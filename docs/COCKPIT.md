# Try the F15 cockpit

**[Open the cockpit on GitHub Pages](https://flippylolz.github.io/bmw-f15-waze-hud/)** in a modern browser with JavaScript and WebAssembly enabled. Pick a turn, then choose **Compare** or switch to **bootmod3** or **Engine codes**. The windshield, dashboard and center display are illustrations. Their size, position, gauge readings and menus do not establish how a specific vehicle will look.

For offline use, select **Save offline** in the header and open `BMW-F15-Cockpit.html` in your browser. You can also save [the standalone HTML](https://flippylolz.github.io/bmw-f15-waze-hud/cockpit.html) or open [docs/cockpit.html](cockpit.html) from a repository download. The file includes the simulator, images, layout and licenses. No installation or local server is required. If a phone's file viewer only shows a blank preview, open the file in a browser that runs local HTML.

The hosted page offers a fresh copy. It never includes your current settings, image, report or recovery log in the download. Opening the site or requesting the file contacts GitHub Pages. There are no analytics or external runtime dependencies. The local file hides the web links and shows **Offline simulator**.

The page starts in **Parked**. You can try every feature without an account, a cable or a running vehicle. This is a desktop and mobile demonstration of the menu logic. Every setting and clear request goes to an in-memory simulator. Closing or resetting the page discards the simulation state. A separate local error report can survive a reload if the simulator stops unexpectedly.

## Main menu

Select **Menu** or use the [direct menu link](https://flippylolz.github.io/bmw-f15-waze-hud/#menu). Three live tiles show the current demo turn, map slot and flap mode, and the last engine report status. On a phone the tiles stack vertically. **What’s new** explains the shortcuts. The artwork is original. See [the design notes](NEWER_IDRIVE.md) for what carries over from newer BMW systems.

[![F15-style main menu with Waze, a map-slot gauge and an engine diagnostics tile](assets/menu.png)](https://flippylolz.github.io/bmw-f15-waze-hud/#menu)

1. Select a tile or use the arrow keys to move the red highlight and **Enter** to open it. Use the red back chevron or **Esc** to return to the same tile. If a dialog is open, close it first.
2. Select **Arrange tiles**, select a tile, then move it with the on-screen arrows or keyboard. Select **Done** or press **Enter** on the tile. The order lasts until **Reset** or reload. Rearranging tiles never submits a request.
3. Try another demo turn and open **bootmod3** or **Engine codes**. Select the map or compact turn shortcut to return to the same guidance.

The menu uses the built-in route. Leaving the Waze screen discards a private image or clip and its unsaved labels. An imported engine report appears on the menu only as **Local report** and **Read-only**. The tiles never show its codes, descriptions or count. The map-slot dial reflects a simulated setting, independent of engine speed. If a value is unavailable the dial hides its needle.

## BMW menu and factory navigation

Select **Menu → BMW menu** or [open the BMW menu demo](https://flippylolz.github.io/bmw-f15-waze-hud/#bmw). Use the arrows and **Enter** to choose a tile. The red back arrow or **Esc** returns to the preceding menu.

- **My Vehicle** opens **Vehicle status**. The range and service figures are invented. The **No response** and **Failed readback** scenarios hide them.
- **Navigation** opens an illustrated BMW map. Browsing the map or status keeps the active Waze demo turn. **Start BMW guidance** ends it. **Stop BMW guidance** leaves the windshield clear until you choose a new turn.
- **Apple CarPlay** returns to the Waze view. While BMW guidance is active, the Waze turn buttons remain disabled. Leaving the private image or clip review clears it before showing the menu.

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

1. Step through **450 m**, **250 m**, **50 m**, **180 m** and **Clear**. The map shows an invented route. The windshield keeps just the turn card. Switch on **Factory navigation** to end Waze guidance and discard any imported image. Turn it off again. The old turn stays cleared until you choose a fresh step or image.
2. Select **Compare** to separate the simulated windshield from the CarPlay input. Select **Driver view** to put the turn above the gauges again. On a narrow screen, the source moves below the route buttons. Switching views preserves the current frame and navigation priority.
3. Select **Open file** and **Choose PNG** to load the [included sample](assets/approach-input.png) or your own decoded **288 × 150** secondary frame. Input must be a single PNG of the right size. An iPhone screenshot or a full-width iDrive screen normally has different geometry. Resizing a screenshot would change the banner layout.
4. The compiled [frame processor](../src/f15_cockpit_frame.hpp) crops the two outer columns, applies the Waze mask and checks the compressed size. A missing, ambiguous or oversized card produces no overlay. The app cannot determine which phone app produced a file or confirm a route from those pixels alone.

## Review a clip

1. In **Waze HUD**, choose **Open file** and **Try demo clip**. Five synthetic grayscale frames exercise the same I420 converter as a local file. Use **Previous**, **Next**, the slider or the left and right arrow keys to inspect the sequence.
2. Select **Discard clip**. Open the dialog again, tick **Label frames before revealing the HUD** and choose a clip. The windshield stays hidden. Look at the original image, then select **Expect turn** or **Expect clear**. Each choice advances to the first unlabeled frame. Go back to correct any choice.
3. Once every frame is labeled, select **See results**. The viewer opens the first disagreement, or frame one if all match. **Next difference** cycles through disagreements. **Save labels** exports the choices you made in the original order, one digit per line. Supply this file and the matching clip to the [route checker](ROUTE_CHECK.md).

![An eight-frame synthetic clip reviewed offline with four turns and four empty frames](assets/review.png)

**For private material**, first download the standalone page and work offline. Select **Choose I420** for an existing, authorized 288 × 150 raw secondary sequence. It must contain 1–600 complete frames, each 64,800 bytes of packed full-range BT.601 I420. The maximum is 38,880,000 bytes. A file extension or matching byte count cannot prove the format. A screen recording, MP4, H.264 access unit or head-unit backup cannot be used directly.

The viewer reads just the selected slice. Each seek clears the old canvases before the new read. Unreadable pictures and cards that exceed the encoder limit leave the HUD empty. Revisit any failed frame to complete the comparison. A newer seek, factory takeover, screen change or page exit invalidates pending reads. Losing the page, resetting the scenario or leaving Waze discards unsaved work. Browser-owned file buffers and downloads remain under browser or operating system control.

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

[The native demo provider](../tools/cockpit.cpp) uses the same [settings](../src/f15_controls.hpp), [diagnostics](../src/f15_faults.hpp) and [dispatcher](../src/f15_suite.hpp) as the event adapter. [The generator](../tools/cockpit.py) embeds a WebAssembly build, ten tested images and the component notices into the HTML. The module has zero host imports. Its exported memory and functions support fixed-size inputs, report parsing and menu events. There is no vehicle connection.

With [the dependencies installed](VERIFICATION.md#coverage-gate), `make cockpit` rebuilds the file and `make check-cockpit` compares it byte for byte with the current source build. `make ci` also tests the compiled module against [native output](../tests/wasm.cjs) and exercises [the actual inline script](../tests/cockpit.test.cjs) with a test DOM.
