# Check one offline Waze reference image

The [inspector](../tools/banner_evidence.py) checks the structure of one existing
binary PPM file. It can tell whether a reference has the expected dimensions and
byte count. Even a blank image can pass. Its origin, contents and timing remain
unverified.

Use an authorized local copy outside the checkout. Images and companion CSVs
can contain streets, locations and timestamps. Keep them private. Redirect one
ordinary file into the tool from the repository root.

```sh
python3 -I -B tools/banner_evidence.py < "$HOME/Private/reference.ppm"
```

With the authenticated format 5 kit, first set `parent` and `active` as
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
opens the input path. The utility takes no arguments, reads no companion files,
and writes only the summary to standard output. It does no OCR and creates no
log, image, replay or network connection.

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

Run `python3 -I -B tests/banner_evidence.py` to check the inspector with
generated images only.
