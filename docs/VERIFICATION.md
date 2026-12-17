# Build and verification

Run the following from the repository root on a POSIX host. The checked-in fixtures are synthetic. Nothing in these commands talks to an iPhone or car.

## Build targets

GNU Make, Git, `nm`, Python 3.9 or later, a GNU C99 compiler, C++14 and zlib headers and library are required for the full check. No Python packages or downloads are required. The fixture drawing tool uses macOS frameworks and is optional. Verification here used Apple clang 21 on arm64 macOS. Other toolchains have not been independently verified.

```sh
# Normal build, all checks and the checked-in HTML
make -j 4 verify

# Separate build with AddressSanitizer and UndefinedBehaviorSanitizer
make -j 4 D=build-memory SAN=1 verify
```

Use a fresh `D=build-NAME` when changing compilers or flags. Use letters, digits and underscores for NAME. Make does not track changes to command-line options in existing object files.

| Target | Result |
| --- | --- |
| `make` | Build the host profile tests, simulated MOST tests, F15 lab and card converter. |
| `make card` | Build the [single-frame converter](FEATURES.md#2-convert-one-decoded-frame). |
| `make test` or `make check` | Check linked imports and input hashes. Run suites in a temporary directory, compare all five output hashes and verify converter output. |
| `make audit` | Reverse the host patch in a disposable copy, verify upstream Git blob IDs and local SHA-256 values, then reapply the patch and compare every byte. |
| `make guard` | Check the profile rejects a QNX target macro and the adapter rejects a build without the host flag. |
| `make check-preview` | Run tests, check all embedded pixels and verify the HTML, metadata and README thumbnails. |
| `make preview` | Run tests and regenerate `docs/preview.html` and the two PNG files in `docs/assets/` from the fixed fixture list. |
| `make verify` | Run the audit, host guards, tests and preview verification. |

After testing, `build/frames/` contains five 286 × 150 raw BGRA files and `sequence.json` with the measured image sizes and surface sequence. With a custom build directory, use that directory in place of `build`. The test binary uses private temporary preference files. Run it through Make to create and isolate that state.

## Test results for the initial prototype

| Check | Result | What it establishes |
| --- | --- | --- |
| [Profile suite](../vendor/clusterhud/tests/profile/test_profiles.c) | Passed | The new family can be explicitly selected. The existing families still resolve. |
| [Simulated MOST backend](../vendor/clusterhud/tests/most/test_most.c) | 1,087 checks, 0 failures | The upstream regression suite runs with the actual rendering functions and fake link. |
| [F15-specific lab](../tests/lab.cpp) | 1,367 assertions, 0 failures | Crop, card policy, negotiation, unsupported targets, bitmap rendering, queue behaviour and clearing. Counts include per-row and per-column checks. |
| Software I420 cover | All 42,900 positions matched | The software player’s colour conversion at each intended source position matches the 286-column crop. A separate greyscale card produces the same BGRA and planar result. |
| [Encoder comparison](../vendor/hudplus/src/reference.c) | 55 of 55 byte-identical | One marker, two solid images, 48 deterministic stress images and four turn cards match HUD Plus. An independent decoder recovers every source pixel. |
| Reference marker | 2,408 compressed bytes plus 10 envelope bytes | The total of 2,418 matches the published test length. This is a reconstructed pattern. The original captured payload was unavailable for a byte comparison. |
| Simulated card sequence | 21 → 22 → 21 → 22 → clear | All four uploads match the checked encoder. Each full image precedes its visibility change. Both image slots clear. |
| [Reply tests](../tests/bench.c) | 10 scenarios passed | A timely delayed result works. Wrong surface, nonzero status, wrong segment, incomplete result, late result, silence, refusal, wrong sender and cancellation prevent promotion. |
| Corrupt or unsupported input | Passed | Truncation, invalid dimensions, extreme pitch, stale frames, ambiguous bars, wrong capabilities and excess compressed size are rejected. The encoder checks a one-byte-short output buffer with sentinels. |
| [Converter checks](../tests/card_checks.py) | 11 PNGs and raw outputs verified | The suite verifies the file structure, checksums and RGB data, plus valid, invalid and over-budget inputs. |
| Source and isolation checks | Passed | 47 pinned upstream files, five additions or wrapped extracts, two build guard checks and an import screen across four binaries. |
| Standalone page | 10 embedded images verified | Both README images match the first pair. Every step has the test suite’s measured size and surface. |

The lab uses st1ng’s fake MOST link. The fallback link constructor aborts. The Makefile has no vehicle or network driver. The runner screens the four executables for selected networking and process-creation imports with `nm`. The import screen only covers the symbols on its list. The QNX guard is a host compiler test and makes no statement about a real SDK.

## Reproducing fixtures

[`inputs.sha256`](../fixtures/inputs.sha256) identifies the five inputs. [`expected.sha256`](../fixtures/expected.sha256) identifies the five post-mask output buffers. The preview generator verifies those outputs before writing its embedded images. All examples are drawn in [`tools/fixtures.c`](../tools/fixtures.c) with schematic roads and invented turns.

To inspect locally redrawn fixtures on macOS, use a separate directory. This leaves the committed originals untouched.

```sh
mkdir -p build-redraw/fixtures
cc -std=c99 -O2 tools/fixtures.c -framework CoreGraphics -framework CoreText \
  -framework CoreFoundation -o build-redraw/draw
(cd build-redraw && ./draw)
(cd build-redraw/fixtures && shasum -a 256 -c ../../fixtures/inputs.sha256)
```

Rasterisation can differ across OS or font versions. For an intentional fixture change, review both input and output visually before updating the two manifests, measured values in the documentation and generated preview. Avoid replacing a manifest merely to silence a regression.

## Remaining questions

1. **Vehicle identity and hardware.** An F15 body, an NBT Evo version screen and a cluster photograph do not establish the fitted display’s complete capabilities. A returned image size alone cannot establish that the junction layer is visible. The [F15 and Wraith evidence](../SOURCES.md) comes from individual configurations.
2. **CarPlay integration.** The adapter starts after decoding. A live session would have to provide the actual secondary stream, the selected app and route lifecycle. A real, consented, de-identified sample is needed to evaluate different Waze and iOS versions, dark maps, overlapping notifications and banner timings.
3. **Transport and ownership.** The host path tests type 2 and a synthetic reply shape. The published F15 demonstration used type 3. An independent bench would need to validate transport, real acknowledgements, stale or duplicate replies, queue behaviour, factory navigation priority and hand-back. A repeated reply for the same surface cannot be uniquely identified by its slot and segment alone.
4. **Visibility.** Simulated acceptance does not prove correct placement, contrast, refresh rate, flicker, preserved vehicle warnings or recovery after interruption. Real-world validation remains outside this repository. Do not rely on the prototype for navigation.

## Reporting results publicly

A useful issue includes the commit ID, compiler, host OS, test command, failing assertion and a minimal synthetic example. For independent observations, distinguish a display photo, a capability report and a simulation. Keep VINs, credentials, private routes, coordinates, personal images, raw logs, captures and device identifiers out of the public issue and Git history.
