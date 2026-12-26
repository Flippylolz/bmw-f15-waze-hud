# Check offline Waze evidence

Use the [inspector](../tools/banner_evidence.py) on an existing, authorized
file before running a replay. Choose the [pair check](#check-a-recorded-pair)
for an F15W file or the [image check](#check-a-single-image) for a P6 image.
Both checks keep the file private and leave the Mac supervisor's start count
untouched. Neither reads a companion file, connects to a car, performs OCR,
creates a log or sends guidance to a display.

## Check a recorded pair

Use an ordinary local file outside the checkout. The command prints one line
without paths, session IDs, clock readings or image content.

```sh
python3 -I -B tools/banner_evidence.py --pair < "$HOME/Private/two-samples.f15w"
```

In a verified Mac kit that includes this option, follow the verification step
below and place `--pair` after the installed script name. Older kits only
accept single images. The [pair format](WAZE_F15.md#replay-two-recorded-samples)
has a 48-byte header and two complete 1440 × 540 BGRX images, exactly
6,220,848 bytes total. Two saved P6 crops cannot substitute for this input.

| Result | Exit | How to use it |
| --- | ---: | --- |
| `PAIR_TIMING_ONLY` | 0 | The file declares all three flags and meets the replay timing limits. Independently check the original source, route, permission and handover before considering an [offline replay](WAZE_F15.md#replay-two-recorded-samples). |
| `PAIR_BLOCKED` | 1 | At least one declaration is missing or timing prevents confirmation. The inspector skips the pixel comparison. Review the original recording conditions. Never change flags or times to force a result. |
| `INVALID` | 2 | Check file size, version, reserved fields and nonzero session. Unsupported flag bits, incomplete reads and detected file changes also fail. |

For example, two fresh captures 1,500 ms apart can produce this result.

```text
PAIR_BLOCKED flags=declared first=fresh second=fresh route=advanced capture=advanced window=expired pixels=skipped evidence=unverified handover=unverified guidance=withheld
```

- `flags` lists any missing declaration of Waze guidance, visibility or permission.
  The file cannot establish who owns the display or when to yield to BMW.
- `first` and `second` check each route observation against its own capture.
  Both times must be positive, the observation must precede or equal the
  capture and its age must be **under 1,200 ms**. A deadline must fit in an
  unsigned 64-bit clock.
- In the checked-unit replay, the second route observation must come strictly
  **after the first capture**. Both `route` and `capture` must advance. Those
  two fields compare like timestamps only. They can both say `advanced`
  while the second route observation still overlaps the first capture.
  The inspector blocks these pairs even if legacy unfiltered diagnostics
  could read them. A failed age or ordering
  check blocks the shared `window`. Otherwise it stays open only if the second
  capture is **under 1,200 ms from the first route observation**. Exactly
  1,200 ms is too late, even if the second route observation is recent.
- `pixels` compares the entire visible BGR content in blocks up to 64 KiB.
  Changes in unused X bytes do not count. A static view can yield identical
  pictures. A change can occur far from the banner. Neither result proves
  independent captures or agreement on a turn.

## Check a single image

The default mode checks the structure of one existing binary PPM file.
It can tell whether a reference has the expected dimensions and
byte count. Even a blank image can pass. Its origin, contents and timing remain
unverified.

Use an authorized local copy outside the checkout. Images and companion CSVs
can contain streets, locations and timestamps. Keep them private. Redirect one
ordinary file into the tool from the repository root.

```sh
python3 -I -B tools/banner_evidence.py < "$HOME/Private/reference.ppm"
```

With the authenticated format 6 kit, first set `parent` and `active` as
shown in the [installer guide](BENCH_INSTALL.md#supervised-starts-and-recovery).
Run the installed copy from the package directory.

```sh
python3 -I -B bench_install.py verify "$parent" "$active" &&
  python3 -I -B "$parent/f15-carplay-bench/$active/banner_evidence.py" < "$HOME/Private/reference.ppm"
```

Exit **0** means the file matches one supported shape. A Dashboard-sized region
produces the following output, even if the image contains no turn.

```text
SINGLE_IMAGE_ONLY region=upper-right size=564x280 timing=unverified pair=withheld guidance=withheld
```

Exit **2** with `INVALID` means the input could not be verified. Only the shell
opens the input path. Omit `--pair` for all single images.

## Accepted images

All three formats use binary P6 with a maximum channel value of 255 and exactly
three bytes per pixel in RGB order. The plain full image accepts whitespace
between header tokens and no comments. RC7 crops need the exact recorder
comment, dimensions and LF line endings.

| Reported region | Image size | Required comment | Meaning |
| --- | --- | --- | --- |
| `full` | 1440 × 540 | None | Complete reference canvas |
| `upper-left` | 560 × 280 | `# crop 110 0 1440 540` | Region checked for the full-screen card |
| `upper-right` | 564 × 280 | `# crop 876 0 1440 540` | Region checked for the Dashboard card |

The [RC7 writer](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_daemon.cpp#L135-L165)
records the origin and full canvas size in the comment. The inspector accepts
only the reference canvas above. It rejects clipped or unlabeled crops, a
secondary display image, unknown comments, extra bytes and concatenated images.
It limits the header to 128 bytes and reads the raster in blocks of at most
64 KiB. Pipes, multiply linked files and detected changes during the read
also fail the check.

## Why one image stays one observation

[RC7 recording logic](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/waze_daemon.cpp#L456-L505)
spaces valid saves at least 1,500 ms apart. On a miss, the two regions can
come from the same observation. Filenames, predicted turns and modification
times cannot establish a second independent observation.

The [F15 replay](WAZE_F15.md#how-a-card-is-confirmed) needs two complete
observations inside its 1,200 ms window plus independent evidence of route
state, visibility and permission. The [replay command](../tools/waze_card.cpp)
has no single-image recognition mode. The inspector leaves missing pixels and
times unknown and never forwards a result to the display.

Run `python3 -I -B tests/banner_evidence.py` to check both modes with
generated images and timestamps only.
