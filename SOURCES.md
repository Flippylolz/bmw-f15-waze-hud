# Sources, attribution and scope

This independent repository combines observations from several projects. It includes a small, reviewable host build so the tests can run offline. The Wraith test package, device drivers, installers, firmware and captured vehicle data are excluded.

## Source revisions included

| Upstream | Revision | Included material | Terms supplied upstream |
| --- | --- | --- | --- |
| [st1ng/clusterhud-service](https://github.com/st1ng/clusterhud-service/tree/8612291355d261c68046d39f2ff68f2c89c2790c) | `v0.5.17` | Selected profiles, backend, renderer, public structures, test harness and fake link with the [local patch](patches/clusterhud-v0.5.17-host.patch) applied | [MIT](vendor/clusterhud/LICENSE) |
| [LeongKY/HUD-Plus](https://github.com/LeongKY/HUD-Plus/tree/0942d2ad5787daa278d60866c8defa640c8a78e6) | `v1.1.0` | Three headers and [the reference encoder excerpt](vendor/hudplus/src/reference.c), used only for tests | [MIT](vendor/hudplus/LICENSE) · [Notice](vendor/hudplus/NOTICE) |
| [st1ng/nbtevo-carplay-advanced](https://github.com/st1ng/nbtevo-carplay-advanced/tree/094338778e2d0bcee9fd284a1f85e08f4aaf34d6) | `v2.0.0-beta.19` | Software colour conversion, cover mapping, Waze mask and two player interfaces | [PolyForm Noncommercial 1.0.0](vendor/carplay/LICENSE) · [Notice](vendor/carplay/NOTICE) |
| [sukhk527/F15-X5-CarPlay-Plus](https://github.com/sukhk527/F15-X5-CarPlay-Plus/tree/62ffe77f1c44b0669f6fb11582586ff6560a8575) | `v1.1.0-beta.7` | Maneuver geometry and drawing primitives | [PolyForm Noncommercial 1.0.0](vendor/f15/LICENSE) · [Notice](vendor/f15/NOTICE) · [Mapbox ISC notice](vendor/f15/src/hudglyphs.h) |
| [ftojke/BMW-iDrive6-CarPlay-HUD](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/tree/c803d18c03e77c09e36f431811e6d553e2958c1e) | `v0.9.2-rc7` | Banner recognition with a [row offset fix](patches/ftojke-rc7-row-offset.patch), glyph templates, direction and distance definitions | [PolyForm Noncommercial 1.0.0](vendor/ftojke/LICENSE) · [Notice](vendor/ftojke/NOTICE) |
| [rsms/inter](https://github.com/rsms/inter/tree/e3a3d4c57d5ecc01453a575621882a384c1995a3) | `v4.1` | Copyright and license text for Inter, the typeface used to generate the recognition templates | [SIL Open Font License 1.1](vendor/ftojke/FONT-LICENSE) |

Required Notice: Copyright 2026 nbtevo-carplay-advanced contributors

Required Notice: Copyright (c) 2026 ftojke - BMW-iDrive6-CarPlay-HUD (https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD)

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

The component licenses and notices are retained in their respective directories. The CarPlay excerpts have noncommercial terms. There is no single license grant covering all original work in this repository. The upstream notices describe their larger distributions. Components mentioned there may be outside this subset.

[`vendor/origins.json`](vendor/origins.json) records the source commit IDs, Git blob IDs, local additions and extract hashes. Each range gives the first and last upstream line, inclusive, and the first line in the local wrapper. `make audit` checks the pinned local files and the patch round trip without contacting GitHub. It does not retrieve the original projects or verify their signatures.

The [three automatic refresh channels](docs/UPSTREAMS.md) cover clusterhud, HUD Plus and CarPlay Advanced. They update this table and the inventory together. The drawing, recognition and Inter imports below require manual review. The inventory uses local paths as keys. Its `sources` entries identify upstream paths or repositories that differ from the parent entry.

The [HUD Plus 1.1.0 update](https://github.com/LeongKY/HUD-Plus/compare/v1.0.9...v1.1.0) preserves the three headers, encoder excerpt and MIT license byte for byte. Its [new attribution](vendor/hudplus/NOTICE) covers G30 trial components under PolyForm Noncommercial 1.0.0. This repository excludes those components.

The [clusterhud 0.5.21 review](docs/UPSTREAMS.md#display-service-review) found conflicts with the F15 host patch. That release and its [new contributor notice](https://github.com/st1ng/clusterhud-service/blob/a6d981583e57cee558a0fb5e39ec9899650bedac/NOTICE) were reviewed separately. The source and Mac kit still use the 0.5.17 files and their original MIT license.

### Drawing and recognition sources

The only local edit to the reader converts the row number to `size_t` before multiplying by the row width. The audit reverses the [one-line patch](patches/ftojke-rc7-row-offset.patch) in a temporary directory, verifies the original Git blob and reapplies the patch. The recognition rules and notice files are unchanged.

The [shape code](vendor/f15/src/hudshapes.h) uses [generated maneuver and lane drawings](vendor/f15/src/hudglyphs.h). These retain Mapbox's copyright and permission notice from mapbox-navigation-ios v0.40.0. The [F15 notice](vendor/f15/NOTICE) describes how the drawings were generated.

The [banner reader](vendor/ftojke/src/waze_banner.hpp) uses [direction and distance definitions](vendor/ftojke/src/kombi_defs.hpp) and [16 × 16 glyph templates](vendor/ftojke/src/waze_font_data.hpp). The [upstream notice](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/src/most/NOTICE) is preserved as [NOTICE](vendor/ftojke/NOTICE). This subset excludes the vehicle client and transport.

The template header identifies `Inter-Bold.otf` as its input. The [upstream generator](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD/blob/c803d18c03e77c09e36f431811e6d553e2958c1e/tools/gen_waze_templates.py) does not identify a precise font revision. The Inter pin records the [license text](https://github.com/rsms/inter/blob/e3a3d4c57d5ecc01453a575621882a384c1995a3/LICENSE.txt) shipped with the templates. No font file is included.

### Initial extracts and additions

- The unmodified [clusterhud ownership policy](vendor/clusterhud/src/svc/arbiter.c) and [input declarations](vendor/clusterhud/src/svc/arbiter.h) are part of the clusterhud revision listed above. The [Mac test display](src/f15_bench_hud.hpp) supplies local claims and the F15 surface data. [Independent policy tests](tests/arbiter_compat.c) model ownership events. The package includes the MIT license. The program opens no service connection.

- The [HUD Plus pixel packer and encoder](https://github.com/LeongKY/HUD-Plus/blob/cc92d8056082a1caf7ed0d6ff03faed25cff5be3/src/bitmap.c#L109-L240) are a comparison point for the [new encoder](vendor/clusterhud/src/render/f15_6wa.c). The test reconstructs the [published marker](https://github.com/LeongKY/HUD-Plus/blob/cc92d8056082a1caf7ed0d6ff03faed25cff5be3/src/hudplus.c#L3658-L3677).
- [`secondary.hpp`](vendor/carplay/secondary.hpp) wraps the [division helper](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L44-L57) and [software colour and crop methods](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L640-L690). [`bar_crop.hpp`](vendor/carplay/bar_crop.hpp) wraps the [three Waze masking methods](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L706-L743). The wrapper fixes the input and output geometry. The lab tests a decoded frame after the point where a phone stream would have been received.
- [`H264Pic`](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/h264sw.h#L7-L15) comes from an [unchanged header](vendor/carplay/src/h264sw.h). [`player_io.hpp`](vendor/carplay/player_io.hpp) wraps the [`HvIo` callback declarations](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L366-L381). The local [consumer](src/f15_stream.hpp) models the decoded-picture boundary in [the upstream player](https://github.com/st1ng/nbtevo-carplay-advanced/blob/be41194b9c37528fece43731f709b28ddc2d90f8/src/hudvideo.h#L871-L945). The Apple VideoToolbox test generates its own compressed samples. No upstream receiver, binary codec or phone session is included.
- The [F15-specific selection and adapter](src/f15_adapter.hpp), [session policy and packed crop](src/f15_player.hpp), [family profile](vendor/clusterhud/src/profile/bmw_f15_6wa.c), reply checks, independent encoder, converter, fixtures, lab, preview and documentation were developed here. The service patch also registers the opt-in family and extends the profile test list. [Feature guide](docs/FEATURES.md)

## Why these choices

### F15 evidence

[LeongKY’s wide-HUD field guide](https://github.com/LeongKY/HUD-Plus/blob/v1.0.8/docs/F15-Wide-HUD-Field-Guide.md) describes a real F15 with two 286 × 150 junction surfaces, frame 3, a separate distance bar and a 2,418-byte marker test. Its successful parked demonstration used transmission type 3. Its later live instrument display reused the same visible image slot. Those observations support the proposed geometry. They do not establish Waze operation on another F15.

[LeongKY’s merged F15 change](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/326) describes an independent [6WA F15 guidance layout](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/blob/d5abb7094c1b168982da9db64632d0d36b8ee5d1/milestone-7/src/cluster/hud6wa_profile.hpp#L105-L127) for Android Auto. We use its geometry as reference data. Our sample text remains in the CarPlay image, bypassing native font and text layout assumptions.

The released [generic 6WA profile](https://github.com/st1ng/clusterhud-service/blob/v0.5.17/src/profile/bmw_6wa.c#L43-L74) describes different drawing buffers and lacks this HUD bitmap area. [st1ng also explains](https://github.com/st1ng/clusterhud-service/issues/6#issuecomment-7715767484) why an image-size reply alone is insufficient to identify a visible HUD. That is why the lab requires an explicit family choice.

### Wraith evidence

[The first Wraith build description](https://github.com/st1ng/clusterhud-service/issues/4#issuecomment-7776560406) reports a different family, `rr-nbt`, with whole images on alternating surfaces, a dimensionless format and transmission type 2. [The follow-up](https://github.com/st1ng/clusterhud-service/issues/4#issuecomment-7803169005) corrects the player geometry to a 288 × 150 source and a centred 286 × 150 output at (0, 0). Both normal and full HUD modes use the same rectangle.

The second issue attachment was inspected as data. Its archive SHA-256 was `cf3ce475f4d9570ca1d654633e48431b24ed9375c6b6d40386c75885affc8bdc`. Its player sources showed the special layout in `src/cpm.cpp`, centre-cover selection in `src/pipplayer.cpp` and even-width handling in `src/hudvideo.h`. The bundled clusterhud service was compiled. No Wraith service source or executable was copied from that package. This repository implements the geometry independently on top of tagged source files.

[The Wraith tester’s follow-up](https://github.com/st1ng/clusterhud-service/issues/4#issuecomment-7811260243) reports a visible CarPlay map and readable Waze banner, alongside display artefacts. A Rolls-Royce Wraith result cannot confirm BMW F15 compatibility. The local profile adopts the two-surface strategy, keeps the F15 guidance layout separate, rejects partial updates and waits for a matching simulated bitmap reply. The 24,576-byte limit and 1,200 ms deadlines are local test policies. Hardware limits and timing remain open.

### Other work reviewed

[Hauteknits’ F15 notes](https://github.com/Hauteknits/BMW-iDrive6-CarPlay-HUD/blob/d04aaa4d78ced944ed0b40117de3a3e63947f638/f15/NOTES.md) document a separate experiment in F-series guidance.

The [iDriveDeck prerelease installer-v0.7.20](https://github.com/inotbarnacle/iDriveDeck/tree/ce31e123ec4a20b44a8579f2da3d5a0af8463de1) defines the application, action and text-model numbers used by our [menu adapter](docs/IDRIVE.md). Its [EngineCodes output](https://github.com/inotbarnacle/iDriveDeck/blob/ce31e123ec4a20b44a8579f2da3d5a0af8463de1/source/native/src/workers/engine_codes_worker.c#L127-L147) defines the read-only text import. The controllers, adapter, [C interface](docs/NATIVE_HOST.md), parser and browser simulator were implemented here. Neither project supplies a runtime dependency. Our [My Vehicle XML](docs/MY_VEHICLE.md), [route generator](tools/menu_descriptors.py), display callbacks and synthetic dispatcher tests were authored here. The optional [profile comparison](docs/MENU_PROFILE.md) uses the two published N18032I digests as factual reference data. We distribute no iDriveDeck source, manifests, executables or proprietary framework files. Changes to these reference contracts need separate review and are outside the three vendored release channels.

## Mapbox drawing notice for binary packages

Copyright (c) 2014-2020, Mapbox
Permission to use, copy, modify, and/or distribute this software for any purpose with or without fee is hereby granted,
provided that the above copyright notice and this permission notice appear in all copies.
THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR
CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT,
NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
