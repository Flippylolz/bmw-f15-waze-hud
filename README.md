# BMW X5 F15 · Waze turn cards for the 6WA HUD

[![F15 CI](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/ci.yml)

**Offline prototype.** This project tests how a Waze turn banner from a decoded iPhone CarPlay secondary display could fit the factory windshield HUD on an F15 with NBT Evo and a 6WA instrument cluster.

The simulator keeps the arrow, distance and street name as pixels, removes the surrounding map, and clears both image surfaces when the banner goes away. It runs on a computer. There is no vehicle connection, live phone integration or iDrive installer.

> **Before any vehicle work, [back up and verify the current setup](docs/BACKUPS.md).** Keep a private, dated iDrive backup, preserve the current bootmod3 map and settings separately, and save diagnostic reports before clearing faults. Test the backup locally and confirm a recovery plan before approving any changes. The offline tests require no car connection.

## What works today

**No end-to-end vehicle feature has passed a test on the target X5 yet.** “100% passing” measures the listed offline tests only. It is not a reliability guarantee.

| Function | Status | Evidence or remaining work |
| --- | --- | --- |
| Turn-card extraction, crop and PNG converter | **100% passing · offline** | All five saved outputs and 11 converter PNGs checked pixel by pixel or by hash. |
| Fixed-width encoding | **100% passing · offline** | All 55 images match the HUD Plus reference byte for byte. |
| Simulated HUD switching and clearing | **100% passing · offline** | Four cards and one clear. All 11 reply and cancellation scenarios and 25 state-change cases passed. |
| Secondary video and player callbacks | **100% passing · offline** | 103 player checks and 50 synthetic frames through a real H.264 encode/decode cycle on macOS. |
| Live Waze via CarPlay on the factory HUD | **Beta · bench only** | The decoded-frame path works in simulation. The phone session and physical windshield remain unverified. |
| Exhaust flap · Auto / On (open) / Off (closed) | **Planned** | iDriveDeck offers these requests. Physical valve movement and automatic hand-back need verification. |
| bootmod3 · current map and slots 1–4 | **Planned** | Requires a compatible CustomROM profile and configured slots. |
| bootmod3 · Active Sound and burble settings | **Planned** | Each control needs its own support and state check. |
| Read check-engine codes in iDrive | **Planned** | A separate iDriveDeck app reads engine faults. Its results need validation on this setup. |
| Clear eligible engine codes in iDrive | **Planned** | The intended flow preserves the report, asks for confirmation and rereads the remaining faults. |

[The CI gate](docs/VERIFICATION.md#coverage-gate) requires **100% line and branch coverage** of the first-party code measured by LLVM, coverage.py and Node. It also checks native and JavaScript functions. Dependencies, test harnesses and generated data are outside that metric. Passing the gate says nothing about a specific car’s compatibility.

[Vehicle feature plan and compatibility evidence](docs/VEHICLE_FEATURES.md) · [Reproduce the offline tests](docs/VERIFICATION.md)

| Synthetic CarPlay input · 288 × 150 | Simulated HUD output · 286 × 150 |
|:---:|:---:|
| ![Invented right turn in 450 m above a schematic street map](docs/assets/approach-input.png) | ![Only the arrow, distance and street remain on an unlit background](docs/assets/approach-output.png) |

**[Download the five-step preview](https://raw.githubusercontent.com/Flippylolz/bmw-f15-waze-hud/main/docs/preview.html)** and open it locally in a browser. Use the buttons or arrow keys. All ten images are embedded in the [HTML file](docs/preview.html). GitHub’s file viewer shows its source.

## Why a separate profile

[LeongKY’s F15 report](https://github.com/LeongKY/HUD-Plus/blob/v1.0.8/docs/F15-Wide-HUD-Field-Guide.md) describes two 286 × 150 image surfaces. [st1ng’s Wraith test](https://github.com/st1ng/clusterhud-service/issues/4#issuecomment-7803169005) showed how to ask the phone for 288 × 150 and preserve the middle 286 columns. We combined those observations in a separate `bmw-f15-6wa` profile and an offline adapter. The upstream `bmw-6wa` profile is unchanged.

**What the tests establish** — the crop, turn-card mask, compression, surface changes and clearing work with the included synthetic images and a simulated display. The encoder matches the HUD Plus reference byte for byte on 55 images.

**What remains open** — a real Waze secondary stream, the particular car’s display configuration and physical transport still need independent validation. The F15 report used transmission type 3. The simulated service uses type 2. A pass here cannot establish that the real windshield will show a readable card.

The [upstream refresh job](docs/UPSTREAMS.md) checks all three source projects daily. It preserves the F15 patch and license files. A clean bot PR can merge only after the [two mandatory checks](docs/VERIFICATION.md#change-scan) pass on the proposed commit. The scan covers C/C++, Python, JavaScript and GitHub Actions. A label, branch name or release tag alone never authorises a merge.

## Run locally

Use a POSIX host with GNU Make, a C99 and C++14 toolchain, zlib development files, Python 3.9+, `nm` and Git. The included sources and test inputs work offline. The tested host was macOS on Apple silicon.

```sh
make -j 4 verify
build/card bgra png < fixtures/approach.bgra > build/approach.png
```

`make verify` builds four host programs, runs the test suites, checks the preview, verifies the source patch and tests the host-only build guards. The second command writes one preview PNG. Store private samples under an ignored build directory and keep them out of commits.

Run [`make ci`](docs/VERIFICATION.md#coverage-gate) on macOS with the documented test environment for the sanitizers, H.264 replay, fault-injection tests and coverage gate.

## Project guide

| Start here | What it covers |
| --- | --- |
| [Backup checklist](docs/BACKUPS.md) | Preserve iDrive, the current tune and fault evidence, check the copies and plan recovery |
| [Vehicle feature plan](docs/VEHICLE_FEATURES.md) | Flap modes, bootmod3 controls, engine diagnostics and what would count as vehicle verification |
| [Feature guide](docs/FEATURES.md) | Every custom feature, input and output contracts, limits, controls and failure cases |
| [Verification](docs/VERIFICATION.md) | Build targets, measured results, negative tests and remaining hardware questions |
| [Upstream refreshes](docs/UPSTREAMS.md) | Daily release checks, clean-update PRs, the CarPlay beta channel and automatic merge limits |
| [Sources and notices](SOURCES.md) | Exact revisions, what came from each project, licenses and why the profiles differ |
| [Change log](CHANGELOG.md) | Changes introduced in this prototype |
| [F15 profile](vendor/clusterhud/src/profile/bmw_f15_6wa.c) · [service patch](patches/clusterhud-v0.5.17-host.patch) | Separate HUD profile and the changes to the host rendering backend |
| [Frame processor](src/f15_player.hpp) · [adapter](src/f15_adapter.hpp) · [stream](src/f15_stream.hpp) | Decoded pixels, turn-card detection, display selection and lifecycle |

This is an independent noncommercial research project. BMW, Apple and Waze have no affiliation with it. The [CarPlay source excerpts](vendor/carplay/NOTICE) carry the [PolyForm Noncommercial 1.0.0 terms](vendor/carplay/LICENSE). See [SOURCES.md](SOURCES.md) for all component notices.
