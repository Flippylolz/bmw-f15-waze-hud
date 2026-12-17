// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright 2026 nbtevo-carplay-advanced contributors
// Original barBlack, barRowBlack and barCrop methods from v2.0.0-beta.16
// src/hudvideo.h. Small local wrapper excludes all platform and network I/O.
#pragma once
#include <stdint.h>
struct WazeBar {
  typedef uint32_t u32;
  typedef uint8_t u8;
  struct { u32 w, h; bool bar; } cfg;
  u8 *pic;
  static bool barBlack(const u8 *o) { return o[0] < 28 && o[1] < 28 && o[2] < 28; }
  u32 barRowBlack(u32 y) const {
    u32 n = 0;
    for (u32 x = 0; x < cfg.w; x++)
      n += barBlack(pic + (y * cfg.w + x) * 4);
    return n;
  }
  void barCrop() {
    if (!cfg.bar)
      return;
    u32 w = cfg.w, h = cfg.h, r0 = h, r1 = h;
    for (u32 y = 0; y < h / 4; y++)  // the bar starts near the top: a row at least 60 % black
      if (barRowBlack(y) * 5 >= w * 3) {
        r0 = y;
        break;
      }
    if (r0 < h) {
      r1 = r0;
      while (r1 < h * 3 / 5 && barRowBlack(r1) * 5 >= w * 2)  // its rows: at least 40 % black (white arrow and text in between)
        r1++;
      if ((r1 - r0) * 8 < h)  // shorter than an eighth of the picture: not the bar
        r0 = r1 = h;
    }
    for (u32 y = 0; y < h; y++) {
      u8 *row = pic + y * w * 4;
      u32 a = 0, b = 0;
      if (y >= r0 && y < r1) {
        while (a < w && !barBlack(row + a * 4))
          a++;
        b = w;
        while (b > a && !barBlack(row + (b - 1) * 4))
          b--;
      }
      for (u32 x = 0; x < w; x++)
        if (x < a || x >= b || barBlack(row + x * 4))  // outside the bar, and the bar's black itself (no light in the HUD anyway)
          row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = row[x * 4 + 3] = 0;
    }
  }
};
