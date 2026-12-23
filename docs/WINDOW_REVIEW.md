# Review a Waze turn on a Mac

**Mac beta · macOS 14 or later · no ENET.** F15 Window Review looks for an ordinary left or right turn and its distance in a single window you select. It draws a candidate on a 286 × 150 windshield preview on your Mac. Never use this tool for driving. It has no connection to iDrive, the instrument cluster or the windshield.

## Open the apps

Extract the **F15-Window-Review** ZIP into a local folder on your Mac. Keep the two apps together. The reviewer and synthetic window both support Apple silicon and Intel. They are local development builds with ad hoc signatures. They have no Developer ID signatures or Apple notarization. Leave macOS security controls enabled. If macOS blocks a downloaded copy, build from reviewed source using Apple's developer tools and `make -j 4 window-review`. The verified ZIP appears in `build/`. Signing happens in a temporary directory to keep synced-folder metadata out of the bundle.

## Try it in eight seconds

Open **F15 Window Review.app** and choose **Try example**. No phone, sharing permission or vehicle is needed. Look for a right turn in 100 m, a blank preview, a left turn in 100 m, then another blank. Both inputs are generated. **Stop** ends the review. The example uses the same recognition and drawing code as window sharing.

## Test window sharing without a phone

1. Open **F15 Synthetic Window**. It draws its own generated content and cannot capture anything. Leave its blue progress bar moving.
2. In **F15 Window Review**, click **Choose window…**. In the macOS picker, choose only **F15 Synthetic Window**. Check **Window pixels** for 1440 × 540. The picture should fill this window with zero offsets.
3. Watch one complete 12-second loop. Expect a full-screen right turn at 100 m, a blank, a Dashboard left turn at 100 m, and a blank. Each phase lasts three seconds. The blue strip is a test animation. It keeps the window updating without changing the turn card.
4. Click **Stop** while an arrow is visible. The preview should clear immediately. Close the other app with **Close** or Escape. If the test window is missing from the picker, shows another size, or never produces a match, stop here and record the status. No ENET or iPhone is needed to investigate this step.

**Pictures checked** counts pictures with advancing display times. **Full-screen matches** and **Dashboard matches** count confirmed pictures, including fresh updates during one turn. **Expiries** counts gaps that time out waiting or confirmed pictures. A fresh blank clears the cue without an expiry. The totals remain visible after Stop until the next session. They say nothing about driving accuracy.

## Check an actual CarPlay layout

1. At your desk, use an iPhone connected to your Mac and [Apple's CarPlay Simulator instructions](https://developer.apple.com/documentation/carplay/testing-your-app-in-carplay-simulator). Depending on the tools available, launch it through Device Hub or [Additional Tools for Xcode](https://developer.apple.com/download/all/?q=additional%20tools%20for%20xcode). The iPhone, Apple tools and Waze are separate. If Waze is unavailable or the simulator cannot show an original-size 1440 × 540 image, record that limitation and stop.
2. Use a disposable test route. Keep the Waze card visible. Avoid personal addresses, messages and account information. Use only a window you have permission to share.
3. Click **Choose window…** and select only the CarPlay Simulator window in the [macOS picker](https://developer.apple.com/documentation/screencapturekit/sccontentsharingpicker). If you select another window by mistake, use **Stop** immediately.
4. Check **Window pixels**. An exact 1440 × 540 window starts automatically. If there are borders, enter the left and top offsets of the 1440 × 540 image in **physical pixels** from the window's top-left corner. For example, a 1440 × 600 window with only a 60-pixel toolbar above the image uses Left 0 and Top 60. Choose **Apply area**. The blue sketch shows the selected rectangle. No measurement is inferred from the contents.
5. Check full screen and Dashboard separately. A usable match requires two fresh pictures with the same layout, direction, digits and units. One picture, a duplicate timestamp or a paused display cannot sustain a turn. Inactivity can therefore leave the preview blank on a static screen. Compare the candidate with the actual card. End the review with **Stop** or close the window.

The app never scales a picture to fit. A cropped or scaled simulator image may be unreadable even if the outer window is large. The selected window must fit within 4096 × 2160 pixels. Changing its size or display scale can end the session. Re-select at native resolution. Editing an offset clears the candidate until you apply the area and fresh samples arrive.

## Record the result without private data

| Check | Expected behavior |
| --- | --- |
| Ordinary left and right in each layout | Either the matching arrow and exact distance or a blank. A wrong turn or number is a failure. |
| Roundabout, lane guidance, hidden or clipped card | No ordinary turn should appear. Treat any match as a false positive. |
| No matching updates for 1.2 seconds | The candidate expires, measured from the picture's original display time. |
| Stop, hide, minimize, loss of access, or sleep | The display clears. Restart explicitly to continue. |
| Stop while a turn is visible and select again | Old callbacks must never restore the turn. |

Keep only the Waze and iOS versions, light or dark appearance, layout, pixel dimensions, offsets, expected turn, expected distance, observed result and whether it cleared. If sharing fails, the status and the four totals are useful. No screenshot, destination, coordinates, VIN, backup or passwords are needed.

## Boundaries and evidence

Window sharing uses ScreenCaptureKit for one user-selected window. The app asks for video only and excludes its own window. It processes frames in memory, clears its input buffer and displays only a locally generated drawing. There is no capture file, audio, analytics upload, network listener, clipboard export or vehicle output. The review does not determine the identity of the selected app or whether BMW guidance has priority.

The reader compares original [display timestamps](https://developer.apple.com/documentation/screencapturekit/scstreamframeinfo/displaytime). A timer checks expiry every 50 ms while the Mac event loop runs. A stalled desktop can delay repainting. This is a local visual test. A picture alone cannot authorize an active route, a display handoff or a vehicle install. The separate banner provider requires independent route and priority observations.

The test suite uses real Apple video buffer objects with generated pixels, a substitute picker and an offscreen app window. It does not open your windows or validate an iPhone session. [Upstream draft #108](https://github.com/st1ng/nbtevo-carplay-advanced/pull/108) reports simulator examples with Waze 5.30 and a different reader. Those results do not validate this build or an F15. Only ordinary left and right turns are candidates here.
