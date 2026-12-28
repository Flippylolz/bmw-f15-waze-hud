# Review a Waze turn on a Mac

**Mac beta · offline demos on macOS 14+ · window checks on macOS 15.2+ · no ENET.** Compare a Waze card with a 286 × 150 preview at your desk. Start with **Day & night demo**. Use **Test Standard** for the measured Apple simulator window. The preview has no connection to iDrive, the instrument cluster or the windshield. Never use it to drive.

## Open the apps

Extract the **F15-Window-Review** ZIP into a local folder on your Mac. Keep the two apps together. The reviewer and synthetic window both support Apple silicon and Intel. They are local development builds with ad hoc signatures. They have no Developer ID signatures or Apple notarization. Leave macOS security controls enabled. If macOS blocks a downloaded copy, build from reviewed source using Apple's developer tools and `make -j 4 window-review`. The verified ZIP appears in `build/`. Signing happens in a temporary directory to keep synced-folder metadata out of the bundle.

## Try it in eight seconds

Open **F15 Window Review.app** and choose **Try example**. No phone, sharing permission or vehicle is needed. Look for a right turn in 100 m, a blank preview, a left turn in 100 m, then another blank. Both inputs are generated. **Stop** ends the review. The example uses the same recognition and drawing code as window sharing.

## Replay automatic day and night

Select **Day & night demo** in **F15 Window Review**. The 24-second demo draws synthetic inputs and passes them through the Standard reader. It opens no picker and needs no phone. This button starts a replay. It never sets the appearance of Waze.

| Elapsed | Look for |
| --- | --- |
| 0–3 s | Light Dashboard with a purple path and no distance. |
| 3–6 s | A white right turn in 100 m, then a left. |
| 6–9 s | The sun changes to a moon. The same turn and distance remain. |
| 9–12 s | The dark Dashboard returns. **Last seen** shows just the old direction and age. |
| 12–15 s | Another app covers the map. The appearance becomes unknown and the reminder keeps aging. |
| 15–18 s | A dark split Dashboard shows an explicit U-turn left in 120 m above the media area. |
| 18–21 s | The same 120 m turn moves to full screen. At 19.5 s the distance drops to 100 m. Each change briefly leaves a dated reminder without a distance until two fresh pictures agree. |
| 21–24 s | The map turns light. Two matching pictures confirm an ordinary left in 100 m. The preview clears at the end. |

Open **Review readings…** when it finishes. In the fixed-clock test, 95 pictures yielded 55 matches, 4 blanks including confirmation waits, 26 dated reminders and 10 map-only previews. On a busy Mac, the app may skip timer steps. It never fills gaps with copies.

**Stop** clears the demo early. The blue **Choose window…** button starts a separate sharing session.

## Test window sharing without a phone

1. Open **F15 Synthetic Window**. It draws its own generated content and cannot capture anything. Leave its blue progress bar moving.
2. In **F15 Window Review**, click **Choose window…**. In the macOS picker, choose only **F15 Synthetic Window**. Check **Window pixels** for 1440 × 540. The picture should fill this window with zero offsets.
3. Watch the **24-second loop**. Each phase lasts three seconds. Expect a full-screen right, a blank, a Dashboard left and a blank. Then a left U-turn on the dark Dashboard moves to full screen and changes into a right U-turn before another blank. All distances are 100 m. After a layout or side change, the first picture is for checking only. The blue strip keeps the window updating without changing the turn card.
4. Click **Stop** while an arrow is visible. The preview should clear immediately. Close the other app with **Close** or Escape. If the test window is missing from the picker, shows another size, or never produces a match, stop here and record the status. No ENET or iPhone is needed to investigate this step.

**Pictures checked** counts pictures with advancing display times. **Full-screen cards** and **Dashboard cards** count pictures still confirmed at the preview check, including fresh updates during one instruction. A match that expired during processing cannot add to those totals. **Map shapes** counts repeated path geometry even while there is an amber reminder. **Expiries** counts gaps that time out waiting or confirmed pictures. A fresh blank clears the live cue without an expiry. These five counters do not measure navigation accuracy.

## Test Standard with automatic day and night

Apple's **Standard**, **Standard Instrument Cluster** and **Standard Navigation** presets can show an 800 × 480 CarPlay display on the Mac. The experimental reader supports the measured 760 × 708 point main window at 2×, or **1520 × 1416 window pixels**. Its CarPlay area is 1480 × 888 pixels beginning at (20, 124). The simulator controls must be visible. A second cluster window and the small Navigation panel have different layouts.

1. Connect the iPhone to your Mac and follow [Apple’s CarPlay Simulator instructions](https://developer.apple.com/documentation/carplay/testing-your-app-in-carplay-simulator). Leave appearance automatic. Use a disposable route. Select **Choose window…** and share only the main simulator window. Keep the two auxiliary windows out of the selection.
2. Choose the units set in Waze, **m / km** or **ft / yd / mi**. No group is preselected. A cropped “mi” can look identical to “m”. Check the phone independently. The wrong choice can admit the wrong unit. Select **Test Standard**. The chosen group is fixed until Stop. A conflicting unit erases the live drawing and any reminder. The reader sets the region automatically and starts a 30-second countdown. If the choice is missing, verify the main window, simulator preset, toolbar and zoom. **Manual area…** is only for an original 1440 × 540 image.
3. Spend five seconds each on **Dashboard → Waze → Dashboard → app grid → Waze**. Leave the final view up for the remaining five seconds. Keep the same window and size. Note the actual Waze card at each change, including when the Dashboard shows only Search. Do not copy any street or destination.
4. Repeat in light and dark conditions when convenient. Leave your automatic settings in place. Compare the turn and distance with the actual Waze card. The 30-second test ends on its own. **Stop** ends it early.

### Read the results

After a Standard, 1440 × 540 or generated review stops, choose **Review readings…** to see a separate, historical table. Rows split when the reading or appearance changes and at five-second boundaries. Elapsed times refer to sampled pictures. No observation is implied in a gap. **Start notices** counts macOS stream-start frame notifications received during this review. A successful stream can report zero. **Last picture** gives the elapsed time at the last accepted sample. **Longest gap** measures the greatest spacing between successive checked sample timestamps. It excludes time before the first and after the last sample. **Max lag** is the longest time from the original picture timestamp to the review check in that group. It cannot measure phone or windshield latency. **Checking**, **Units differ** and **Late frame** count toward blank. Each in-session picture with an advancing timestamp counts once. An input already 1,200 ms old at the reader is marked **Late frame** and cannot contribute a turn or a unit conflict. Its lag is included. Duplicate and backwards timestamps add no observation. A late picture does not by itself mean a stale cue was shown. **Reminder** has no distance. A group never contains an address or window title.

Use **Previous**, **Next** and **Back to review**. The table keeps at most 240 groups in memory. An overflow message gives the count included only in totals. **Clear**, a new test, hiding or minimizing the reviewer, a session or sleep notification, and closing the window discard the table. The 1440 × 540 profile applies the same scoring to explicit cards in the selected area. It leaves the map appearance column blank and never supplies inferred map turns or reminders. It records unit conflicts as blanks, with the number in the footer. Confirming a new crop starts a new table. The two built-in examples and the signed companion are identified as generated.

Choose **Compare with Waze** after a test. Use an independent observation from the same time interval. Mark a whole row only when you can account for **every** frame in it. The totals count frames, so ten repeats of a single turn count as ten frames. Switching to **View timing** and changing pages preserve the choices. Change a choice to **Unrated** to undo it.

| What you saw at the time | Choose |
| --- | --- |
| The Waze card agreed with the recorded symbol, side, value, unit and any displayed following arrow | Correct cue |
| A displayed instruction was wrong or invented | Wrong cue |
| A previously valid cue stayed live after a known change, end or loss of authority | Stale cue |
| No live cue was due, for example on the first observation, after a switch or with no eligible card | Expected blank |
| An eligible stable card was present long enough for confirmation, but no live cue appeared | Missed cue |
| The group spans a change, the card was hidden with no independent reference or you cannot verify the interval | Unrated |

Reminders, map outlines and checking states have no live cue. They can count as an expected blank or a miss. Unlisted frames remain unrated. These are your observations, separate from the automatic match count. They never influence recognition. No choices leave the Mac or persist across tests.

### What the preview means

| Display | Evidence |
| --- | --- |
| White arrow with a distance | Two advancing observations in the same layout agree on side, turn type, digits and units. The Standard reader accepts ordinary turns and explicit left or right U-turns. It checks two full-screen card positions and the regular and compact Dashboard widgets. Moving between widget positions requires a new pair. A second ordinary turn requires two matching full-screen observations. The widget never supplies a second turn. |
| Purple path and cyan dot | Two pictures show a matching short lateral bend that continues forward near the position marker. This experimental drawing shows the shape only. The reader never turns the ETA, trip duration, path length or zoom into a maneuver distance. |
| Amber **Last seen** or **Last map** | The picture has changed or the live match expired. A Mac-only reminder shows its age. The distance, follow-up turn and live preview buffer have cleared. Map shapes cannot renew the time on a full-screen turn. |
| **Turn cleared** | The Standard window shows controls consistent with an idle map. The preview has dropped the previous arrow, distance, follow-up turn, map and reminders. The results table counts **Idle layout** as blank. |
| Blank preview | No usable match, a conflict or an ended session. An explicit stop, lost stream, clock failure, window resize or session timeout removes all reminders. |

### Switching apps and stopping Waze

When another app covers Waze, the reviewer drops the live distance. An amber reminder shows the age of an earlier observation. It never goes to a vehicle. Only two new matching observations can restore a live card.

On the measured Standard display, the reviewer checks small groups of pixels for two ways that Waze can return to an idle map.

- In full screen, look for the Home and Search controls together on the right. When the controller highlights one icon, its shape and surrounding ring must both match. The other icon must still be visible in its ordinary color.
- On the split Dashboard, look for the blue Search symbol together with the lower position marker that appears when the ETA strip is gone. Search alone can appear during guidance. A destination suggestion can move the marker and delay the clear.

The first fresh match clears the preview and all reminders, even if part of an old turn card is still visible. The additional pixels stay in the borrowed window buffer. Only the decision to withhold the picture leaves the check. No words or places are read by this check.

These are visual clues. A similar screen can clear a valid reminder, and a different layout or a fully hidden map can conceal cancellation. If no map is visible, the Mac cannot tell whether the route ended. **Stop** in the reviewer immediately ends sharing and clears the preview. It leaves the past-readings table available. Choose **Clear** to discard that table.

To check cancellation while parked, confirm a turn on the map, then use **Stop in Waze** while the reader is still running. Look for **Turn cleared** on the first recognized idle map and **Idle layout** in the readings. Switch to another app, return to Waze, open the app grid and return to the idle Dashboard. Check every row from the first idle match onward. No arrow, distance or reminder should return. Check an app switch without ending the route separately.

In the 27 December 2026 daylight test with a connected iPhone, the first idle match was 6.801 seconds into the review. All 139 samples from that point onward stayed clear. The reader did not time the Stop tap, so the delay from tap to clear remains unknown. The dark-mode test of this sequence used generated inputs.

For a separate metadata check, use **Standard Navigation** and the simulator's **Navigation** panel. A preset change can reconnect the phone. Resume guidance and verify the Waze card before judging the panel. See [Apple's CarPlay guide](https://developer.apple.com/download/files/CarPlay-Developer-Guide.pdf).

### Card changes and overlap

During a switch, two matching pictures can still contain the same old card. The Standard reader checks for another turn outline in either card region at normal and lower contrast. Either check can withdraw a cue. At native size the reader also checks for a competing full-size distance row. Some shifted labels, clipped yards and partial labels beside a turn-like shape can suppress a cue. Unrelated large distance labels can cause blanks too. None of these checks supplies a new instruction.

On the measured Standard Dashboard, the card can move up 75 window pixels as the lower tile grows. The reader checks two fixed symbol areas and copies a distance row only for a unique matching position. It rejects competing symbols, including some partially visible outlines in the area that the two positions do not share. The map marker helps confirm the layout. It cannot supply an arrow. A light, translucent card can leave a faint edge after the last digit. Only a short, smooth fade from solid ink into clear space is allowed. The Standard reader also checks for partially erased digit strokes. Unit suffixes retain their stricter checks.

If the view is moving, partially covered, cancelled or uncertain, count a displayed old instruction as stale. A complete loss of a character can create a different, perfectly legible distance. A clean-looking result or a small number of blanks does not prove that the correct maneuver was chosen. Always compare independently with Waze while parked.

### Experimental checks for partially hidden distances

The Standard simulator reader now checks the strokes and enclosed spaces in the distance digits. For example, a damaged slashed zero once changed **270 m** to **276 m**. The surviving loop was at the top, where a six should be open. The reader now withholds that card. These checks can discard an uncertain reading but cannot fill in a missing digit. They also withhold some genuine distances.

Further tests found that a partly erased eight can look like a six or nine in two consecutive pictures. The reader now examines both the outer curve and the position of the surviving loop. When comparing with Waze, record a blank separately from a wrong number, even if the arrow is right.

This experiment applies to the Mac Standard profile only. The [generated checks](VERIFICATION.md#partially-covered-distances) include both light and dark cards. Keep the phone-tested package separate until the new reader has its own live comparison. The native 1440 × 540 profile is unchanged.

### Automatic appearance

The reader checks the brightness of the map separately from the contrast of the card. A black card can sit on a light map. The sun and moon indicate **Light map** and **Dark map**. **Day / night** means there is too little evidence to label the map. No switch, location permission, time zone or phone setting change is needed. Waze documents its [automatic dark-mode options](https://support.google.com/waze/answer/13772684?hl=en).

Standard tests cover light → dark → light, muted marker colors, inverted card text, both arrow directions, a shifted card and missing outlines. The native 1440 × 540 tests vary color within a session. In that profile the full-screen card needs light text on a dark background. Only the Dashboard supports both contrast directions.

### Stationary iPhone check

On 26 December 2026 a connected iPhone ran Waze in the main Standard Instrument Cluster window. An explicit **left U-turn in 120 m** appeared on both the full screen and the split Dashboard. Changing the simulator's night signal exercised light and dark views with Waze left on automatic. The check included Dashboard → Waze → Dashboard → app grid → Waze. The app grid supplied no fresh distance. On return, a fresh pair was required.

The [reader from PR #25](https://github.com/Flippylolz/bmw-f15-waze-hud/tree/6fe0055c4c26daa8b5dbde38c66071c6bc44c99a) produced the following results in four complete 30-second runs. The reviewer ZIP matched the tested ZIP byte for byte. The later digit checks have separate [generated results](VERIFICATION.md#partially-covered-distances).

| What the reviewer showed | Observations |
| --- | ---: |
| Dashboard matching the reference turn | 408 |
| Full screen matching the reference turn | 187 |
| Aged reminder with no distance | 114 |
| Waiting for confirmation | 6 |
| Blank | 2 |
| **Total** | **717** |

During one continuous Dashboard segment the reference matched for 30 light, 77 dark and 31 light observations in sequence. A separate manual Stop cleared the preview and history. Restarting required fresh confirmation. This tested the Mac reviewer’s Stop control. See the [later phone check](https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/docs/WAZE_SESSION.md#what-stop-clears) for Stop inside Waze. Physical cable loss still needs a live test.

The 595 matches repeat one stationary instruction. The totals include screen switches and there was no independent route reference for every sample. They cannot establish an accuracy rate. Earlier diagnostics on the compact widget scored 522 of 525 observations in each of two trials. Those trials are separate from the table. Five supplied cards and one map-only example also passed replay. Those images informed the reader design.

The test did not establish accuracy on a moving route, a natural sunset, a new iPhone layout, the native BMW feed or the windshield. When the card is hidden, the reviewer has no independent source of current maneuvers. An amber reminder has no live distance. An older card that remains visible during a transition can still be mistaken for a current one.

### If the test stops early

**No window received** means the reviewer stopped waiting for macOS to finish opening a stream. The window request has a two-minute limit. This also protects against a late callback after the picker is gone. Check for **Sharing one window** and the unit choice to confirm the selection reached the reviewer. Highlighting a window alone may leave the request pending. No new picker opens automatically. The 30-second test starts separately after you confirm the area or choose **Test Standard**.

For the measured Standard preset, **Updates paused** means macOS [suspended updates](https://developer.apple.com/documentation/screencapturekit/scframestatus/suspended) on the selected stream. Bring the main simulator window into view. The reviewer clears all arrows and reminders immediately and waits up to eight seconds for that same stream. A pause can happen during unit selection too. Only a fresh picture timestamped after the pause can resume the review. Repeated notices, delayed pictures and future timestamps cannot extend the wait. Two fresh, agreeing pictures are required after a pause. The 30-second test never gains extra time.

A blank display, a stopped or inactive stream, a changed selection, a video effect, a stream error or a pause timeout ends the review even when the route continues on the phone. Keep the status, elapsed time, last confirmed observation and the counters. Select the window again to start a new review. No screen-wide recording permission is needed.

## Check an actual CarPlay layout

The steps below apply to the native 1440 × 540 profile. For the measured 800 × 480 preset, use [Test Standard](#test-standard-with-automatic-day-and-night).

1. At your desk, use an iPhone connected to your Mac and [Apple's CarPlay Simulator instructions](https://developer.apple.com/documentation/carplay/testing-your-app-in-carplay-simulator). Depending on the tools available, launch it through Device Hub or [Additional Tools for Xcode](https://developer.apple.com/download/all/?q=additional%20tools%20for%20xcode). The iPhone, Apple tools and Waze are separate. If Waze is unavailable or the simulator cannot show an original-size 1440 × 540 image, record that limitation and stop.
2. Use a disposable test route. Keep the Waze card visible. Avoid personal addresses, messages and account information. Use only a window you have permission to share.
3. Click **Choose window…** and select only the CarPlay Simulator window in the [macOS picker](https://developer.apple.com/documentation/screencapturekit/sccontentsharingpicker). If you select another window by mistake, use **Stop** immediately.
4. Check **Window pixels**. Confirm **m / km** or **ft / yd / mi** from the Waze settings, then choose **Use these units**. An exact 1440 × 540 window starts after confirmation. The matching synthetic companion uses its known metric setting automatically. If there are borders, enter the left and top offsets of the 1440 × 540 image in **physical pixels** from the window's top-left corner. For example, a 1440 × 600 window with only a 60-pixel toolbar above the image uses Left 0 and Top 60. Choose **Apply area**. The blue sketch shows the selected rectangle. No measurement is inferred from the contents.
5. Check full screen and Dashboard separately. A usable match requires two fresh pictures with the same layout, direction, digits and units. One picture, a duplicate timestamp or a paused display cannot sustain a turn. Inactivity can therefore leave the preview blank on a static screen. Compare the candidate with the actual card. An Apple simulator review ends 30 seconds after accepting the area, including any interrupted intervals. **Stop** ends it early. Select **Review readings…** before closing the reviewer to compare the results.

The app never scales a picture to fit. A cropped or scaled simulator image may be unreadable even if the outer window is large. The selected window must fit within 4096 × 2160 pixels. Changing its size or display scale can end the session. Re-select at native resolution. Editing an offset clears the candidate until you apply the area and fresh samples arrive.

## Record the result without private data

| Check | Expected behavior |
| --- | --- |
| Ordinary left and right in each layout | In native mode, either the matching arrow and exact distance or a blank. A wrong turn or number is a failure. |
| Roundabout, lane guidance, hidden or clipped card | No fresh ordinary turn should appear. An explicitly dated Mac reminder has no distance. |
| No matching updates for 1.2 seconds | The live candidate expires, measured from the picture’s original display time. Standard mode can show an amber reminder. |
| Stop, hide, minimize, loss of access, or sleep | The display clears. Restart explicitly to continue. |
| Stop while a turn is visible and select again | Old callbacks must never restore the turn. |

Keep only the Waze and iOS versions, light or dark appearance, layout, pixel dimensions, offsets, expected turn, expected distance, observed result and whether it cleared. If sharing fails, note the status, approximate elapsed time and five counters. No screenshot, destination, coordinates, VIN, backup or passwords are needed.

### When a test stops early

Read the heading and, if available, **Review readings…**. [ScreenCaptureKit's stop callback](https://developer.apple.com/documentation/screencapturekit/scstreamdelegate/stream(_:didstopwitherror:)) can distinguish a user stop, a system stop, loss of a source and a connection error. Only [known error categories](https://developer.apple.com/documentation/screencapturekit/scstreamerror/code) are displayed. An unknown error stays generic. In the native 1440 × 540 profile a blank or suspended [frame](https://developer.apple.com/documentation/screencapturekit/scframestatus) ends sharing. An idle one leaves the expiry timer running.

Hiding or minimizing this reviewer and macOS sleep or inactive-session notifications erase readings. A short heading identifies the event on return. No error description or window name is saved. An early stop requires a new selection. The old session cannot continue.

## Boundaries and evidence

Window sharing uses ScreenCaptureKit for one user-selected window. The app asks for video only and excludes its own window. It processes frames in memory, clears its input buffer and displays only a locally generated drawing. There is no capture file, audio, analytics upload, network listener, clipboard export or vehicle output. Before starting a stream the reviewer requires exactly one window in [the filter’s included windows](https://developer.apple.com/documentation/screencapturekit/sccontentfilter/includedwindows) and verifies the owning process. Only Apple’s signed CarPlay Simulator or the ad hoc signed synthetic companion matching this kit is eligible. A missing owner, mixed selection or another program is refused. This check is why sharing requires macOS 15.2 or later. A valid simulator process can also own auxiliary windows. Select only the main one. It cannot identify the app running inside CarPlay or determine whether BMW guidance has priority.

The reader compares original [display timestamps](https://developer.apple.com/documentation/screencapturekit/scstreamframeinfo/displaytime). A timer checks expiry every 50 ms while the Mac event loop runs. A stalled desktop can delay repainting. This is a local visual test. A picture alone cannot authorize an active route, a display handoff or a vehicle install. The separate banner provider requires independent route and priority observations.

The test suite uses real Apple video buffer objects with generated pixels, a substitute picker and an offscreen app window. It does not open your windows or validate an iPhone session. [Upstream draft #108](https://github.com/st1ng/nbtevo-carplay-advanced/pull/108) reports simulator examples with Waze 5.30 and a different reader. Those results do not validate this build or an F15. Both profiles can recognize ordinary left and right cards and standalone U-turns. Neither profile supplies independent route authority. A unit mismatch clears the candidate immediately. A completely obscured part of a symbol can still look valid within the chosen group. Never infer the unit group from a damaged label.
