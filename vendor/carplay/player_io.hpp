// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright 2026 nbtevo-carplay-advanced contributors
// Only the upstream player callback declarations. No I/O implementation.
#pragma once
#include <stdint.h>
namespace pip {
using u8 = uint8_t;
using u32 = uint32_t;
struct HvIo {
  bool (*put)(const char *text, u32 n);  // the batch beside the command file, then renamed into place
  bool (*pending)();                     // the command file still there (not taken yet)
  bool (*done)();                        // the plugin's done mark after its last batch
  void (*clearDone)();
  void (*dump)(const u8 *bgra, u32 n);  // optional: the picture read back (/dev/shmem/hudvideo.bgra), the 1st and every 100th
  // sender 1 (clusterhud): the BGRA picture to the service; 1 taken, 0 busy (the last one still going out: try a newer one later),
  // -1 refused (logged by the callee). idle: every turn (the session's heartbeat); end: release at the end. All three or none.
  int (*picture)(const u8 *bgra, u32 w, u32 h, int x, int y);
  void (*idle)();
  void (*end)();
  // optional: ask for a keyframe (/dev/shmem/cppip.needkey; the alt-screen probe's URL watch sends forceKeyFrame). After a damaged
  // picture OpenH264 gives nothing until the next keyframe, and the iPhone sends one only when asked (car, 2026-12-09: the HUD map
  // froze after five decode errors)
  void (*needKey)();
};
}  // namespace pip
