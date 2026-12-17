# Inspect one decoded clip frame

The [native C interface](../src/f15_cockpit_frame.h) and the cockpit WebAssembly module accept one decoded [replay frame](REPLAY.md) at a time. Both use the same F15 session, crop, banner test and 24,576-byte packet limit as the offline player. They have no file or vehicle access. Each picture starts a fresh session so a seek cannot inherit the last arrow. This comparison checks image content only. Use replay to examine timing, withdrawals and the final blackout.

Keep private inputs local. Before reading, require **1–600** whole frames of **64,800 bytes** each, up to 38,880,000 bytes. Native callers can use `f15_clip_frames(bytes)`, which returns zero for an invalid length. Browser callers should validate the original file size as a safe integer before converting any argument to 32 bits. Read only the chosen frame at zero-based index `i` and byte offset `i * 64800`. Confirm the read length. There is no header or content signature.

The input is top-down, tightly packed 288 × 150 full-range BT.601 I420. The first 43,200 bytes are Y, then 10,800 bytes of U and 10,800 bytes of V. One chroma sample covers each two-by-two luma block.

| Native C | WebAssembly | Contract |
| --- | --- | --- |
| `cockpit_clip_input()` | `clipInput()` | Discards any previous clip or PNG. Write one frame into the returned buffer. |
| `cockpit_process_clip_frame(size)` | `processClipFrame(size)` | Pass the exact byte count once. Returns the status below and erases the I420 input. |
| `cockpit_clip_source()` | `clipSource()` | Borrowed 288 × 150 RGBA, 172,800 bytes. Includes both outer columns. |
| `cockpit_clip_hud()` | `clipHud()` | Borrowed 286 × 150 RGBA, 171,600 bytes. Unlit pixels are transparent black. |
| `cockpit_drop_frame()` | `dropFrame()` | Erases both modes and invalidates borrowed buffers. Safe to repeat. |

| Status | Source | HUD | Meaning |
| --- | --- | --- | --- |
| 0 | Absent | Absent | Invalid size, missing fresh input or processing failure |
| 1 | Present | Present | A card passed the banner and packet checks |
| 2 | Present | Absent | No usable banner, including ambiguous pictures |
| 3 | Absent | Absent | Encoded card exceeds the packet budget |

Absent pointers are zero. Clear the previous HUD for every result other than 1. Never paint a buffer at address zero. Use one synchronous caller per module. Copy any returned pictures before another input, conversion or drop. Finish each operation with `dropFrame()` in a `finally` block. On exit, reset or factory takeover, invalidate pending reads, drop the working buffers and clear any caller-owned images and file references. The module cannot erase browser-owned copies. A visible result alone cannot confirm correct guidance. [Compare independent expected masks](ROUTE_CHECK.md) to check arrow and text placement.
