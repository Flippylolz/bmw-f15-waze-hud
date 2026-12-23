# Review a Waze turn on a Mac

**Mac beta · macOS 14 or later · no ENET.** F15 Window Review looks for an ordinary left or right turn and its distance in a single window you select. It draws a candidate on a 286 × 150 windshield preview on your Mac. Never use this tool for driving. It has no connection to iDrive, the instrument cluster or the windshield.

## Open the apps

Extract the **F15-Window-Review** ZIP into a local folder on your Mac. Keep the two apps together. The reviewer and synthetic window both support Apple silicon and Intel. They are local development builds with ad hoc signatures. They have no Developer ID signatures or Apple notarization. Leave macOS security controls enabled. If macOS blocks a downloaded copy, build from reviewed source using Apple's developer tools and `make -j 4 window-review`. The verified ZIP appears in `build/`. Signing happens in a temporary directory to keep synced-folder metadata out of the bundle.

## Try it in eight seconds

Open **F15 Window Review.app** and choose **Try example**. No phone, sharing permission or vehicle is needed. Look for a right turn in 100 m, a blank preview, a left turn in 100 m, then another blank. Both inputs are generated. **Stop** ends the review. The example uses the same recognition and drawing code as window sharing.

## Replay automatic day and night

Select **Day & night demo** in **F15 Window Review**. The 18-second demo draws synthetic inputs and passes them through the Standard reader. It opens no picker and needs no phone. This button starts a replay. It never sets the appearance of Waze.

| Elapsed | Look for |
| --- | --- |
| 0–3 s | Light Dashboard with a purple path and no distance. |
| 3–6 s | A white right turn in 100 m, then a left. |
| 6–9 s | The sun changes to a moon. The same turn and distance remain. |
| 9–12 s | The dark Dashboard returns. **Last seen** shows just the old direction and age. |
| 12–15 s | Another app covers the map. The appearance becomes unknown and the reminder keeps aging. |
| 15–18 s | The map turns light. Two matching pictures confirm a new left turn in 100 m. The preview clears at the end. |

**Stop** clears the demo early. The blue **Choose window…** button starts a separate sharing session.

## Test window sharing without a phone

1. Open **F15 Synthetic Window**. It draws its own generated content and cannot capture anything. Leave its blue progress bar moving.
2. In **F15 Window Review**, click **Choose window…**. In the macOS picker, choose only **F15 Synthetic Window**. Check **Window pixels** for 1440 × 540. The picture should fill this window with zero offsets.
3. Watch one complete 12-second loop. Expect a full-screen right turn at 100 m, a blank, a Dashboard left turn at 100 m, and a blank. Each phase lasts three seconds. The blue strip is a test animation. It keeps the window updating without changing the turn card.
4. Click **Stop** while an arrow is visible. The preview should clear immediately. Close the other app with **Close** or Escape. If the test window is missing from the picker, shows another size, or never produces a match, stop here and record the status. No ENET or iPhone is needed to investigate this step.

**Pictures checked** counts pictures with advancing display times. **Full-screen matches** and **Dashboard matches** count confirmed pictures, including fresh updates during one turn. **Expiries** counts gaps that time out waiting or confirmed pictures. A fresh blank clears the cue without an expiry. The totals remain visible after Stop until the next session. They say nothing about driving accuracy.

## Test Standard with automatic day and night

Apple's **Standard** and **Standard Instrument Cluster** presets can show an 800 × 480 CarPlay display on the Mac. The experimental reader supports the measured 760 × 708 point main window at 2×, or **1520 × 1416 window pixels**. Its CarPlay area is 1480 × 888 pixels beginning at (20, 124). The simulator controls must be visible. A second cluster window and the small Navigation panel have different layouts.

1. With the Mac stationary, open a disposable Waze route. Select **Choose window…** and share only the main simulator window.
2. Select **Test Standard**. This option requires the measured window size and Apple's simulator identifier in the picker metadata. A different zoom, simulator build or macOS version can hide the option. Standard sets the area for you. **Manual area…** is for a separate, original 1440 × 540 image. Check that the **Standard test** countdown starts.
3. Leave the split Dashboard visible for five seconds, open full-screen Waze for five seconds, then return to Dashboard. Try another app, then Waze again. Keep the same window and size throughout the test.
4. Repeat in light and dark conditions when convenient. Leave your automatic settings in place. Compare the turn and distance with the actual Waze card. The 30-second test ends on its own. **Stop** ends it early.

### What the preview means

| Display | Evidence |
| --- | --- |
| White arrow with a distance | Two fresh full-screen pictures agree on the turn, digits and units. The reader checks both card positions, including when controls move the card down. A second turn appears only after two readings agree on it. |
| Purple path and cyan dot | Two pictures show a matching short lateral bend that continues forward near the position marker. This experimental drawing shows the shape only. The reader never turns the ETA, trip duration, path length or zoom into a maneuver distance. |
| Amber **Last seen** or **Last map** | The picture has changed or the live match expired. A Mac-only reminder shows its age. The distance, follow-up turn and live preview buffer have cleared. Map shapes cannot renew the time on a full-screen turn. |
| Blank preview | No usable match, a conflict or an ended session. An explicit stop, lost stream, clock failure, window resize or session timeout removes all reminders. |

A route cancellation can look identical to switching apps when only window pixels are available. An amber arrow cannot establish that Waze is still guiding. Press **Stop** when the route ends. The reviewer never sends these reminders to a vehicle.

### Automatic appearance

The reader checks the brightness of the map separately from the contrast of the card. A black card can sit on a light map. The sun and moon indicate **Light map** and **Dark map**. **Day / night** means there is too little evidence to label the map. No switch, location permission, time zone or phone setting change is needed. Waze documents its [automatic dark-mode options](https://support.google.com/waze/answer/13772684?hl=en).

Generated tests cover light → dark → light, muted marker colors, inverted card text, both arrow directions, a shifted card and missing outlines. The native 1440 × 540 tests also change the colors in both layouts within a session. Live night appearance and continuous background navigation remain unverified.

### If the test stops early

Keep the status message and the four counters. The reviewer distinguishes a blank display, suspended updates, a stopped or inactive stream, a changed selection, a video effect and a stream error. These events end the review even when the route continues on the phone. Start a fresh selection when the window is visible again. No screen-wide recording permission is needed for this test.

## Check an actual CarPlay layout

The steps below apply to the native 1440 × 540 profile. For the measured 800 × 480 preset, use [Test Standard](#test-standard-with-automatic-day-and-night).

1. At your desk, use an iPhone connected to your Mac and [Apple's CarPlay Simulator instructions](https://developer.apple.com/documentation/carplay/testing-your-app-in-carplay-simulator). Depending on the tools available, launch it through Device Hub or [Additional Tools for Xcode](https://developer.apple.com/download/all/?q=additional%20tools%20for%20xcode). The iPhone, Apple tools and Waze are separate. If Waze is unavailable or the simulator cannot show an original-size 1440 × 540 image, record that limitation and stop.
2. Use a disposable test route. Keep the Waze card visible. Avoid personal addresses, messages and account information. Use only a window you have permission to share.
3. Click **Choose window…** and select only the CarPlay Simulator window in the [macOS picker](https://developer.apple.com/documentation/screencapturekit/sccontentsharingpicker). If you select another window by mistake, use **Stop** immediately.
4. Check **Window pixels**. An exact 1440 × 540 window starts automatically. If there are borders, enter the left and top offsets of the 1440 × 540 image in **physical pixels** from the window's top-left corner. For example, a 1440 × 600 window with only a 60-pixel toolbar above the image uses Left 0 and Top 60. Choose **Apply area**. The blue sketch shows the selected rectangle. No measurement is inferred from the contents.
5. Check full screen and Dashboard separately. A usable match requires two fresh pictures with the same layout, direction, digits and units. One picture, a duplicate timestamp or a paused display cannot sustain a turn. Inactivity can therefore leave the preview blank on a static screen. Compare the candidate with the actual card. End the review with **Stop** or close the window.

The app never scales a picture to fit. A cropped or scaled simulator image may be unreadable even if the outer window is large. The selected window must fit within 4096 × 2160 pixels. Changing its size or display scale can end the session. Re-select at native resolution. Editing an offset clears the candidate until you apply the area and fresh samples arrive.

## Record the result without private data

| Check | Expected behavior |
| --- | --- |
| Ordinary left and right in each layout | In native mode, either the matching arrow and exact distance or a blank. A wrong turn or number is a failure. |
| Roundabout, lane guidance, hidden or clipped card | No fresh ordinary turn should appear. An explicitly dated Mac reminder has no distance. |
| No matching updates for 1.2 seconds | The live candidate expires, measured from the picture’s original display time. Standard mode can show an amber reminder. |
| Stop, hide, minimize, loss of access, or sleep | The display clears. Restart explicitly to continue. |
| Stop while a turn is visible and select again | Old callbacks must never restore the turn. |

Keep only the Waze and iOS versions, light or dark appearance, layout, pixel dimensions, offsets, expected turn, expected distance, observed result and whether it cleared. If sharing fails, the status and the four totals are useful. No screenshot, destination, coordinates, VIN, backup or passwords are needed.

## Boundaries and evidence

Window sharing uses ScreenCaptureKit for one user-selected window. The app asks for video only and excludes its own window. It processes frames in memory, clears its input buffer and displays only a locally generated drawing. There is no capture file, audio, analytics upload, network listener, clipboard export or vehicle output. The Standard option checks the simulator identifier reported by the picker. It cannot identify the app running inside CarPlay or determine whether BMW guidance has priority.

The reader compares original [display timestamps](https://developer.apple.com/documentation/screencapturekit/scstreamframeinfo/displaytime). A timer checks expiry every 50 ms while the Mac event loop runs. A stalled desktop can delay repainting. This is a local visual test. A picture alone cannot authorize an active route, a display handoff or a vehicle install. The separate banner provider requires independent route and priority observations.

The test suite uses real Apple video buffer objects with generated pixels, a substitute picker and an offscreen app window. It does not open your windows or validate an iPhone session. [Upstream draft #108](https://github.com/st1ng/nbtevo-carplay-advanced/pull/108) reports simulator examples with Waze 5.30 and a different reader. Those results do not validate this build or an F15. Only ordinary left and right turns are candidates here.
