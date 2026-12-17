/* SPDX-License-Identifier: MIT
 * Extract of LeongKY/HUD-Plus v1.0.8 src/bitmap.c.
 * Only the original pixel packer and bmp_rle32, with their globals.
 * Used as a second encoder for comparison in tests. */
#include "bitmap.h"
int g_bmp_fmt; /* BMPF_*: the pixel format inside the RLE packets */

static int put(u8 *out, int cap, int at, u32 argb)
{
    u32 a = argb >> 24, r = (argb >> 16) & 0xFF, g = (argb >> 8) & 0xFF, bl = argb & 0xFF, v;
    int f = g_bmp_fmt;
    if (f >= BMPF_ARGB4444 && f <= BMPF_ARGB1555_LE) { /* 16-bit pixels (NBT_RLE16, the Continental clusters) */
        if (at + 2 > cap)
            return -1;
        if (f <= BMPF_ARGB4444_LE)
            v = (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | bl >> 4;
        else if (f <= BMPF_RGB565_LE)
            v = a ? ((r >> 3) << 11 | (g >> 2) << 5 | bl >> 3) : 0;
        else
            v = (a >= 0x80 ? 0x8000u : 0) | (r >> 3) << 10 | (g >> 3) << 5 | bl >> 3;
        if (f == BMPF_ARGB4444 || f == BMPF_RGB565 || f == BMPF_ARGB1555) {
            out[at] = (u8)(v >> 8);
            out[at + 1] = (u8)v;
        } else {
            out[at] = (u8)v;
            out[at + 1] = (u8)(v >> 8);
        }
        return at + 2;
    }
    if (f == BMPF_FJ555) { /* Fujitsu GDC (Jasmine/Jade) 16 bpp: R[15:11] G[10:6] B[4:0], bit 5 unused, big-endian */
        if (at + 2 > cap)
            return -1;
        v = a ? ((r >> 3) << 11 | (g >> 3) << 6 | bl >> 3) : 0;
        out[at] = (u8)(v >> 8);
        out[at + 1] = (u8)v;
        return at + 2;
    }
    if (f == BMPF_RGB555) { /* the F80 6WA (Jade, rle_2): 0RRRRRGG GGGBBBBB big-endian, bit 15 not alpha (2026-12-02) */
        if (at + 2 > cap)
            return -1;
        v = a ? ((r >> 3) << 10 | (g >> 3) << 5 | bl >> 3) : 0;
        out[at] = (u8)(v >> 8);
        out[at + 1] = (u8)v;
        return at + 2;
    }
    if (f == BMPF_BGR24) { /* TGA 24-bit: B G R */
        if (at + 3 > cap)
            return -1;
        out[at] = (u8)bl; out[at + 1] = (u8)g; out[at + 2] = (u8)r;
        return at + 3;
    }
    if (at + 4 > cap)
        return -1;
    if (f == BMPF_ARGB32) {
        out[at] = (u8)a; out[at + 1] = (u8)r; out[at + 2] = (u8)g; out[at + 3] = (u8)bl;
    } else if (f == BMPF_RGBA32) {
        out[at] = (u8)r; out[at + 1] = (u8)g; out[at + 2] = (u8)bl; out[at + 3] = (u8)a;
    } else if (f == BMPF_BGRA32) {
        out[at] = (u8)bl; out[at + 1] = (u8)g; out[at + 2] = (u8)r; out[at + 3] = (u8)a;
    } else { /* A B G R (NBT_RLE32, the Bosch clusters) */
        out[at] = (u8)a; out[at + 1] = (u8)bl; out[at + 2] = (u8)g; out[at + 3] = (u8)r;
    }
    return at + 4;
}

int g_bmp_tga;
int g_bmp_rowsplit;
int g_bmp_flaginv;
int g_bmp_litonly;
int g_bmp_rowpad; /* 2, 4 or 8: zeros after each row to a multiple of that many bytes (0: none) */ /* 1: literals only, no runs */ /* 1: bit 7 marks literals, clear marks runs (the 6WA's own icons, 000025A8) */
int g_bmp_raw; /* 1: no packets, the pixels one after another (type 03 = uncompressed? 250 x 116 x 2 = 58000 fits
                  the 60000-byte stream the NBT declares for C05) */

int bmp_rle32(const struct bmp *b, u8 *out, int cap)
{
    int total = b->w * b->h, i = 0, at = 0, col = 0;
    if (g_bmp_raw) {
        for (i = 0; i < total; i++)
            if ((at = put(out, cap, at, b->px[i])) < 0)
                return -1;
        return at;
    }
    while (i < total) {
        int run = 1, mx = g_bmp_tga ? 128 : 127;
        if (g_bmp_rowsplit && b->w > 0) { /* no packet across a row end */
            int left = b->w - col;
            if (mx > left)
                mx = left;
        }
        while (i + run < total && run < mx && b->px[i + run] == b->px[i])
            run++;
        if (run >= 2 && !g_bmp_litonly) {
            if (at + 1 > cap)
                return -1;
            out[at++] = (u8)((g_bmp_flaginv ? 0 : 0x80) | (run - g_bmp_tga));
            if ((at = put(out, cap, at, b->px[i])) < 0)
                return -1;
            i += run;
            for (col += run; b->w > 0 && col >= b->w;)
                col -= b->w;
            if (g_bmp_rowpad > 1 && col == 0)
                while (at & (g_bmp_rowpad - 1)) {
                    if (at + 1 > cap)
                        return -1;
                    out[at++] = 0;
                }
        } else { /* literals up to the next run of 2 */
            int lit = 0, j;
            while (i + lit < total && lit < mx &&
                   (g_bmp_litonly || !(i + lit + 1 < total && b->px[i + lit + 1] == b->px[i + lit])))
                lit++;
            if (!lit)
                lit = 1;
            if (at + 1 > cap)
                return -1;
            out[at++] = (u8)((g_bmp_flaginv ? 0x80 : 0) | (lit - g_bmp_tga));
            for (j = 0; j < lit; j++)
                if ((at = put(out, cap, at, b->px[i + j])) < 0)
                    return -1;
            i += lit;
            for (col += lit; b->w > 0 && col >= b->w;)
                col -= b->w;
            if (g_bmp_rowpad > 1 && col == 0)
                while (at & (g_bmp_rowpad - 1)) {
                    if (at + 1 > cap)
                        return -1;
                    out[at++] = 0;
                }
        }
    }
    do { /* zeros to a multiple of 8, at least one */
        if (at + 1 > cap)
            return -1;
        out[at++] = 0;
    } while (at & 7);
    return at;
}
