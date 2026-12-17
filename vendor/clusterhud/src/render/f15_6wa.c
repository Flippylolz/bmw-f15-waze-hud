/* Independent F15 fixed-width ABGR encoder for the offline profile.
 * The 0x81 encoder starts new packets each row and adds dimensions.
 * The F15 test image instead scans through row boundaries and emits a
 * terminator even when already aligned. No target transport is supplied.
 */
#include "render.h"
#if defined(CHS_F15_LAB)
#if !defined(CHS_HOST) || defined(__QNXNTO__) || defined(__QNX__)
#error The F15 test encoder requires the isolated host simulator.
#endif
struct f15_writer { uint8_t *dst; uint32_t cap, used; };
static void append_byte(struct f15_writer *out, uint8_t b)
{
  if (out->used < out->cap) out->dst[out->used] = b;
  ++out->used;
}
static void append_pixel(struct f15_writer *out, uint32_t v)
{
  append_byte(out, (uint8_t)(v >> 24));
  append_byte(out, (uint8_t)v);
  append_byte(out, (uint8_t)(v >> 8));
  append_byte(out, (uint8_t)(v >> 16));
}

int chs_f15_rle32(const struct chs_picture *p, uint8_t *dst, uint32_t cap)
{
  enum { WIDTH = 286, HEIGHT = 150, COUNT = WIDTH * HEIGHT };
  struct f15_writer out = {dst, cap, 0};
  uint32_t i = 0;
  const uint32_t *a;
  if (!p || !p->argb || (!dst && cap) || p->x || p->y || p->w != WIDTH || p->h != HEIGHT ||
      (p->stride && p->stride != WIDTH * 4u) || ((uintptr_t)p->argb & 3u)) return 0;
  a = p->argb;
  /* Input is a tightly packed 286 x 150 crop. The source pitch was resolved
     on the player side. A literal stops immediately before the next pair. */
  while (i < COUNT) {
    uint32_t start = i++, stop = start + 127u;
    if (stop > COUNT) stop = COUNT;
    if (i < stop && a[start] == a[i]) {
      do { ++i; } while (i < stop && a[i] == a[start]);
      append_byte(&out, (uint8_t)(0x80u | (i - start)));
      append_pixel(&out, a[start]);
    } else {
      while (i < stop && !(i + 1u < COUNT && a[i] == a[i+1])) ++i;
      append_byte(&out, (uint8_t)(i - start));
      while (start < i) append_pixel(&out, a[start++]);
    }
  }
  do { append_byte(&out, 0); } while (out.used & 7u);
  return out.used <= cap ? (int)out.used : -(int)out.used;
}
#endif
