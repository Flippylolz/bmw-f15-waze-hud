# Waze banner recognition on the F15 bench

**Offline beta for ordinary left and right turns.** The Mac reads a [continuous sequence](BANNER_STREAM.md) or an offline pair of Waze pictures. After two matching observations it draws a 286 × 150 preview. The [cockpit](cockpit.html) includes a generated example under **Waze HUD → Waze banner recognition**. It works offline in English and Russian. The browser shows the result of the native test. It does no banner recognition itself.

The center display and secondary display are separate inputs. This path expects a visible Waze guidance banner in a **1440 × 540** center picture. The existing [secondary provider](PROVIDER.md) accepts a confirmed secondary navigation stream. Never resize one to stand in for the other. Neither path captures a screen, negotiates with a phone, starts iDrive or sends data to the car.

## Try it on a Mac

From the source checkout, run the following to make a local PNG without a transfer, car or external service.

```sh
make -j 4 build/f15-card
build/f15-card --self-test
build/f15-card --demo > build/waze-turn.png
```

The example shows a **right turn in 100 m**. The self-test makes two synthetic observations, requires a blank after the first, checks the symbol and number after the second and verifies withdrawal on handback. The [format 4 or 5 installer](BENCH_INSTALL.md) repeats that check before approving a candidate. Use the installer’s supervised command for an installed replay.

## How a card is confirmed

1. A local owner supplies a nonzero session identifier, the time Waze guidance was observed, the original capture time, and independent confirmation of guidance, visibility and permission to present. The image alone proves none of these. Stop on lost permission or factory navigation.
2. The [pinned ftojke reader](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_banner.hpp) reads the visible full-screen or dashboard banner. The [local filter](../src/f15_read_banner.hpp) requires an ordinary left or right, a distance glyph score of at least 0.80, a consistent number and unit, and independent evidence of the turn shape. Simultaneous conflicting cards are rejected. The score measures glyph similarity. It is not a probability.
3. Two consecutive captures must agree on layout, turn, number and units. A change immediately withdraws the old card. The next matching sample can confirm the new one. Blank or uncertain readings clear the display. This deliberately trades availability for fewer false instructions.
4. The [F15 drawing code](../src/f15_v6f1.hpp) uses [sukhk527’s beta.7 shapes](https://github.com/sukhk527/F15-X5-CarPlay-Plus/blob/62ffe77f1c44b0669f6fb11582586ff6560a8575/src/hudshapes.h). It places the symbol inside the V6F1 box from (40, 20) to (140, 120), exclusive at the far edges. Our [distance lettering](../src/f15_card_distance.hpp) occupies the right side. The canvas is a local approximation. Physical cluster and windshield placement are unverified.
5. The picture expires 1,200 ms after its oldest required observation. Repeating the route time never extends it. Ending a session, losing access or yielding to BMW clears the image. No lane selection, road name, speed, arrival, straight, slight turn, U-turn or roundabout guidance is published. Additional upstream glyphs are tested separately.

## Use the local SDK

The [C99 header](../src/f15_card.h) also works from C++98. Link the Mac kit’s `libf15_carplay.a` with the C++ runtime. A [small caller](../tests/card_caller.c) demonstrates the installed interface. Use one heap or static `f15_card` per serial owner.

- Call `f15_card_open` with a new session. Use one monotonic clock in milliseconds. Supply a current route observation on or before each capture. Capture times must strictly increase. Do not refresh a timestamp on receipt.
- Call `f15_card_push` with the original B, G, R, unused bytes in row order. The stride can be 5,760 through 65,536 bytes including padding. Pass exactly stride × 540 bytes. The SDK borrows them only for the duration of this call. The upstream parser may inspect street and lane pixels in memory. The wrapper retains no source picture, lane detail or street text.
- Apply `display.clear` first. Only `F15_READ_BITMAP` supplies new pixels. Copy the borrowed surface before another call. Check `display.expires_ms` **again after processing** and before display. Schedule `f15_card_tick` by `wake_ms` even during a stall. Erase independently on expiry. Forward each result to the same [My Vehicle status adapter](../src/f15_vehicle_guidance.hpp) used by the secondary provider. No outbound stream bytes are generated.
- Call `f15_card_stop` on route end, BMW priority, competing guidance, EOF, I/O failure or revocation. A terminal event retires the session. Discard its pending input. Start fresh for a new route. Do not combine sources on one active presentation.

The library does not establish that the caller or evidence is trustworthy. Use only a reviewed local source with authorization to process the pictures. Hold any original captures and backup data outside the repository. Never attach them to a public issue.

## Replay two recorded samples

Use the verified format 4 or 5 tools in the extracted kit. The [installer guide](BENCH_INSTALL.md) defines the private parent and reviewed active manifest digest. An input should already have been produced by a trusted local owner with the required evidence. Never fabricate missing observations for a real route.

```sh
umask 077
python3 -I -B bench_check.py --run "$parent" "$active" --card < two-samples.f15w > local-turn.png
```

Use a new private destination. Check the exit status before opening the file. A successful empty result means **show nothing**. An error also invalidates any partial output. Never reuse an earlier PNG as a current instruction. The input is a fixed 48-byte big-endian header followed by two tightly packed 3,110,400-byte BGRX frames, then EOF. Total size is 6,220,848 bytes.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | 4 bytes | ASCII `F15W` |
| 4 | uint8 | Version 1 |
| 5 | uint8 | Exactly 7, with bits 0, 1 and 2 confirming active Waze, visible guidance and permission for both samples |
| 6 | uint16 | Reserved zero |
| 8 | uint64 | Nonzero session |
| 16, 24 | uint64 each | First route observation and capture times in ms |
| 32, 40 | uint64 each | Second route observation and capture times in ms |

The offline tool uses the recorded capture time as the replay clock. It does not measure live latency. The [fixture generator and CLI tests](../tests/waze_cli.py) show the binary layout using generated pictures only. The supervisor allows 30 seconds for a pair.

The supervised secondary receiver, banner stream and card replay share one startup count. A clean non-match leaves it unchanged. A confirmed output followed by a clean close clears earlier failures in any mode. A truncated pair counts as a failure even if no incident file is saved. Three failed or unfinished starts block further supervised runs. See [installer recovery](BENCH_INSTALL.md#supervised-starts-and-recovery) before retrying.

## Simulated display check

The [F15 test harness](../tests/lab.cpp) passes all four left and right examples through the simulated HUD. The largest encoded picture measured 9,184 bytes against a 24,576-byte limit. The bytes matched the independent HUD Plus reference and the decoder recovered every pixel. The test withdrew both simulated surfaces on deadline expiry and BMW handback. No physical display was addressed.

## Check Dashboard positions and damaged labels

The reader checks the full-screen card and all four [Dashboard positions in RC7](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_banner.hpp#L1863-L1889). A misplaced reading can clip a card before the correct position comes up. At least one position must pass the score, arrow and distance checks together. Every readable position must agree, including layout, direction, arrival, exit number, unit, digits and distance. Multiple positions in a single picture still count as **one observation**.

An earlier reader could turn a damaged **100 m** into **10 m** when the last zero was partly covered. The new check counts separate visible characters in the distance line and rejects unusually large gaps. It inspects the full Dashboard arrow area for an extra stem or part of another arrow during transitions. This can leave a legible turn blank, for example when letters touch.

Run `make check-banner-positions` for the [extended synthetic experiment](../tests/banner_positions.cpp). The normal CI tests include [focused examples](../tests/read_banner.cpp) and [two-picture CLI checks](../tests/waze_cli.py). The extended run on an Apple silicon Mac gave the following results.

| Generated cases | Outcome |
| --- | --- |
| 1,458 pairs with position changes, soft edges, light and dark cards or noise | 1,117 exact 100 m bitmaps and 341 blanks. The first-match reader showed 647 of the same pairs. |
| 192 clean Dashboard labels across four positions | All 144 examples of 1 m, 10 m and 100 m were exact. Of 48 examples of 1,000 m, 12 were exact and 36 stayed blank. |
| 2,592 examples with a stripe splitting a zero | All withheld. |
| 1,080 overlapping or transitioning arrows | All withheld. |
| 11,648 stripe placements across arrow and text regions | 2,496 exact and 9,152 blank. Some stripes cross empty space. |

These are variations of a small number of synthetic shapes. Counts do not predict real-world recognition. They do not establish support for other languages, unit glyphs or screen sizes. A blank is preferable to a guessed turn.

## Limits of the evidence

The [offline transfer check](PREFLIGHT.md) compares saved settings and menu structure. Those files cannot identify the live Waze image dimensions, display ownership, latency or physical cluster variant. In particular, 900 × 540, 800 × 480, 750 × 480 and 711 × 480 are candidate geometries only. The reader rejects all four directly.

To reproduce the separate synthetic comparison, run the following from the source checkout.

```sh
make build/banner_geometry
build/banner_geometry --experiment
```

The [experiment](../tests/banner_geometry.cpp) varies side, layout, interpolation, transform and candidate size. On a Mac, restoring the 128 transformed pictures to native size gave 42 correct results, 36 wrong and 50 blanks with the parser and score filter alone. With the additional checks there were 42 correct, zero wrong and 86 blanks. These are synthetic regressions on a small set of shapes. They cannot establish accuracy on real roads. Automatic resizing remains disabled.

The [P6 inspector](BANNER_EVIDENCE.md) can check single file dimensions privately. Next evidence should come from a permitted native-size source with known layout, monotonic timing, independent route state and safe handback. Validate on a separate bench before any vehicle work. A private development transfer does not prove that the head unit can be recovered. The Mac guard has no authority over iDrive boot.

See [source pins and licenses](../SOURCES.md) for noncommercial terms, required notices and separate artwork and typeface credits.
