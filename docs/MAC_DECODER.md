# H.264 on the Mac bench

The receiver can decode a live sequence of complete Annex B access units supplied by a compatible application. Its [VideoToolbox adapter](../src/f15_mac_decoder.cpp) runs on macOS and delivers I420 planes to the [CarPlay host](CARPLAY_HOST.md). An application still has to establish a permitted phone session, confirm the active route and provide the secondary stream. Decoding a picture establishes none of those facts.

## Connect a C or C++ host

Include [f15_mac_decoder.h](../src/f15_mac_decoder.h) and link the host library with `-framework VideoToolbox -framework CoreVideo -framework CoreMedia -framework CoreFoundation`. Start with `f15_cp_config config = f15_mac_config_init();` and supply the session, mode, selection, source and HUD callbacks. To add the decoder to an existing configuration before opening, set `config.decoder = f15_mac_decoder()`. The factory ignores the provider context. Each open creates a separate decoder with about 1.1 MiB of local storage plus the system codec's allocations. The packaged build targets macOS 14 and later.

Use one serialized owner. Supply one complete access unit per `f15_cp_unit` call, **without** an outer length field. Keep the original capture time. The owner must keep sending timer ticks between pictures. This decoder is synchronous and runtime can vary with system load. Check the actual clock and display ownership before publishing a result.

## Accepted stream

| Field | Requirement |
| --- | --- |
| Access unit | 1 MiB maximum. Three- and four-byte Annex B start codes are allowed. Up to 192 NAL units. No network or file access by the decoder. |
| First picture and recovery | One SPS followed by one PPS, both at most 1,024 bytes, then an IDR picture. A leading access unit delimiter and leading supplemental information are optional. A new parameter pair starts a new decoder session on an IDR. |
| Source format | Progressive 8-bit 4:2:0, Baseline, Main or a subset of High profile with default scaling. Exactly 18 × 10 macroblocks with 10 bottom rows cropped, producing 288 × 150 pixels. Full-range video and ITU-R BT.601 matrix declarations must be present in the format description from the parameter sets. |
| Pictures | Reference IDR I-slices and subsequent reference P-slices in order. The first slice starts at macroblock zero. Additional slices must progress within the same picture. No B-frames, gaps, slice groups or field order offsets. |
| Sequence | Consecutive frame numbers with wraparound. Picture order count type 2 or type 0 with a fixed step of one or two established by the first P-picture after an IDR. |
| Output | Full-range bi-planar NV12 with a confirmed BT.601 matrix is copied while locked. The returned Y, U and V planes contain 43,200, 10,800 and 10,800 bytes with row strides 288, 144 and 144. Pointers remain valid until the next decode or close. |

The parser checks a narrow subset of [H.264 syntax](https://www.itu.int/rec/T-REC-H.264/en) before passing compressed slices to the system decoder. It builds the format with [Core Media parameter sets](https://developer.apple.com/documentation/coremedia/cmvideoformatdescriptioncreatefromh264parametersets%28allocator%3Aparametersetcount%3Aparametersetpointers%3Aparametersetsizes%3Analunitheaderlength%3Aformatdescriptionout%3A%29) and requests [synchronous decoding](https://developer.apple.com/documentation/videotoolbox/vtdecompressionsessiondecodeframe%28_%3Asamplebuffer%3Aflags%3Ainfoflagsout%3Aoutputhandler%3A%29).

## Failure and restart

The callback returns 1 for a picture. An invalid unit or system decoder failure returns −1, leaves the output argument untouched and discards the codec state. Recovery requires fresh parameter sets and an IDR. The host can request a keyframe through its own callback. A missing, repeated, late, interrupted or dropped decoder callback cannot publish a card.

The application supplying the data is responsible for intact access-unit boundaries, ordering and content integrity. The parser cannot detect every damaged slice or any error concealment that the operating system does not report. If the source loses bytes, stop submitting that stream and restart with a fresh session. The format and timing of a real F15 phone session remain unverified.

## Test locally

Run `make build/mac_decoder && build/mac_decoder` on a Mac with VideoToolbox available. The [test](../tests/mac_decoder.cpp) encodes synthetic guidance and blank frames in memory, checks their decoded luminance and chroma, and injects API failures. Separate parser tests cover malformed headers, counter wraparound, missing or reordered frames and maximum input size.

For the receiver's pipe tests, `build/mac_decoder --emit` writes two synthetic access units to standard output. The first shows a turn and the second clears it. Each is prefixed by a four-byte big-endian byte count. These lengths belong to the test stream. Remove them before calling `f15_cp_unit` directly.
