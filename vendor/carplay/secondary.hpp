// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright 2026 nbtevo-carplay-advanced contributors
// hvDiv, yuvRgb and toBgra from v2.0.0-beta.16 src/hudvideo.h.
// The host wrapper fixes the software cover geometry to 288x150 -> 286x150.
// Input must be a validated, tightly packed 64800-byte full-range I420 frame.
#pragma once
#include <stdint.h>
struct SecondaryCrop {
  typedef uint32_t u32;
  typedef uint16_t u16;
  typedef uint8_t u8;
  struct { u32 w=286,h=150; } cfg;
  bool hwOn=false, cover=true, coverTop=false;
  u32 yw=288, yh=150, mapW=0, mapH=0;
  u16 xmap[287]={}, ymap[151]={};
  const u8 *yuv;
  u8 *pic;
  SecondaryCrop(const u8 *in, u8 *out) : yuv(in), pic(out) {}
inline u32 hvDiv(u32 a, u32 b) {
  if (!b)
    return 0;
  u32 q = 0, r = 0;
  for (int i = 31; i >= 0; i--) {
    r = r << 1 | (a >> i & 1);
    if (r >= b) {
      r -= b;
      q |= 1u << i;
    }
  }
  return q;
}

  static void yuvRgb(int c, int d, int e, int &r, int &g, int &b) {
    r = c + ((91881 * e) >> 16), g = c - ((22554 * d + 46802 * e) >> 16), b = c + ((116130 * d) >> 16);
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
  }
  void toBgra() {
    if (hwOn)
      return;  // the hardware read-back is already cfg.w x cfg.h BGRA in pic
    if (mapW != yw || mapH != yh) {
      u32 sw = yw, sh = yh, ox = 0, oy = 0;  // the source window: all of it, or (cover) the middle part with the picture's aspect
      if (cover && yw * cfg.h > yh * cfg.w)
        sw = hvDiv(yh * cfg.w, cfg.h), ox = (yw - sw) >> 1;
      else if (cover && yw * cfg.h < yh * cfg.w)
        sh = hvDiv(yw * cfg.h, cfg.w), oy = coverTop ? 0 : (yh - sh) >> 1;
      for (u32 x = 0; x <= cfg.w; x++)
        xmap[x] = (u16)(ox + hvDiv(x * sw, cfg.w));
      for (u32 y = 0; y <= cfg.h; y++)
        ymap[y] = (u16)(oy + hvDiv(y * sh, cfg.h));
      mapW = yw, mapH = yh;
    }
    const u8 *Y = yuv, *U = yuv + yw * yh, *V = U + (yw / 2) * (yh / 2);
    for (u32 y = 0; y < cfg.h; y++) {
      u32 y0 = ymap[y] < yh ? ymap[y] : yh - 1, y1 = ymap[y + 1] < yh ? ymap[y + 1] : yh;
      if (y1 <= y0)
        y1 = y0 + 1;
      u8 *o = pic + y * cfg.w * 4;
      for (u32 x = 0; x < cfg.w; x++, o += 4) {
        u32 x0 = xmap[x] < yw ? xmap[x] : yw - 1, x1 = xmap[x + 1] < yw ? xmap[x + 1] : yw;
        if (x1 <= x0)
          x1 = x0 + 1;
        int r, g, b;
        if (x1 - x0 == 1 && y1 - y0 == 1) {
          yuvRgb(Y[y0 * yw + x0], U[(y0 / 2) * (yw / 2) + x0 / 2] - 128, V[(y0 / 2) * (yw / 2) + x0 / 2] - 128, r, g, b);
        } else {
          u32 sr = 0, sg = 0, sb = 0, n = 0;
          for (u32 sy = y0; sy < y1; sy++)
            for (u32 sx = x0; sx < x1; sx++, n++) {
              int pr, pg, pb;
              yuvRgb(Y[sy * yw + sx], U[(sy / 2) * (yw / 2) + sx / 2] - 128, V[(sy / 2) * (yw / 2) + sx / 2] - 128, pr, pg, pb);
              sr += (u32)pr, sg += (u32)pg, sb += (u32)pb;
            }
          r = (int)hvDiv(sr + n / 2, n), g = (int)hvDiv(sg + n / 2, n), b = (int)hvDiv(sb + n / 2, n);
        }
        o[0] = (u8)b;
        o[1] = (u8)g;
        o[2] = (u8)r;
        o[3] = 255;
      }
    }
  }
};
