// Offline CarPlay turn-card adapter. See SOURCES.md for third-party terms.
#pragma once
#if !defined(CHS_F15_LAB) || !defined(CHS_HOST) || defined(__QNXNTO__) || defined(__QNX__)
#error This adapter is for the isolated F15 host test only.
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "bar_crop.hpp"
#include "secondary.hpp"

namespace f15 {
enum : unsigned { SourceW = 288, W = 286, H = 150, Row = SourceW*4,
                  SourceBytes = Row*H, PlanarBytes = SourceW*H*3/2, Pixels = W*H, FrameBytes = Pixels*4,
                  MaxAgeMs = 1200, MaxPacket = 24576 };
struct Target {
  const char *family;
  bool explicitly_selected;
  bool windshield;
  bool bitmap;
  bool waze_banner;
  int x, y;
  unsigned width, height;
};
struct Layout { unsigned phone_w, phone_h, output_w, output_h; int x, y; };
// Stop on the first mismatch, also checking the exact terminator. This
// works on both the native and the freestanding browser build.
inline bool matchesFamily(const char* family) {
  constexpr char expected[]="bmw-f15-6wa";
  for (size_t i=0;i<sizeof expected;i++) if (family[i]!=expected[i]) return false;
  return true;
}
inline bool layout(const Target& t, Layout& plan) {
  plan = {};
  if (!t.family || !matchesFamily(t.family) ||
      !t.explicitly_selected || !t.windshield || !t.bitmap || !t.waze_banner ||
      t.x || t.y || t.width != W || t.height != H) return false;
  plan = {SourceW, H, W, H, 0, 0};
  return true;
}
enum class Format { BGRA, I420 };
struct Frame {
  const uint8_t* data;
  size_t bytes;
  size_t pitch;
  unsigned w, h;
  uint64_t captured_ms;  // simulated monotonic time only
  Format format = Format::BGRA;
};
enum class Outcome { Present, Clear, Hold, Yield };
enum class Reason { Ready, InvalidTarget, InvalidFrame, Stale, OutOfOrder, Missing,
                    Ambiguous, Inactive, Factory, Timeout, Waiting, Dropped };
struct Decision { Outcome action; Reason why; };
// The caller owns a Session on the heap or in static storage (large pixel buffers).
class Session {
 public:
  Decision tick(uint64_t now, bool synthetic_factory, bool cancelled) {
    if (synthetic_factory) return relinquish(now);
    if (cancelled) return reset(now, Reason::Inactive);
    if (visible && (now < last_ms || now - last_ms >= MaxAgeMs))
      return reset(now, Reason::Timeout);
    return {Outcome::Hold, Reason::Waiting};
  }
  Decision frame(const Target& t, const Frame& in, uint64_t now,
                 bool synthetic_factory=false, bool cancelled=false) {
    if (synthetic_factory) return relinquish(now);
    if (cancelled) return reset(now, Reason::Inactive);
    Layout plan;
    if (!layout(t, plan)) return reset(now, Reason::InvalidTarget);
    // Check bounds before arithmetic, even when a caller supplies a bogus pitch.
    if (!in.data || in.w != SourceW || in.h != H)
      return reset(now, Reason::InvalidFrame);
    if (in.format == Format::BGRA) {
      if (in.pitch < Row || in.bytes < Row || in.pitch > (in.bytes-Row)/(H-1) ||
          in.pitch > 65536) return reset(now, Reason::InvalidFrame);
    } else if (in.format != Format::I420 || in.bytes != PlanarBytes || in.pitch != SourceW) {
      return reset(now, Reason::InvalidFrame);
    }
    if (in.captured_ms > now) return reset(now, Reason::Stale);
    // A very old duplicate must not erase a newer, still-fresh turn.
    if (have_clock && in.captured_ms <= watermark) {
      if (visible && now >= last_ms && now-last_ms >= MaxAgeMs)
        return reset(now, Reason::Timeout);
      return {Outcome::Hold, Reason::OutOfOrder};
    }
    if (now-in.captured_ms >= MaxAgeMs) return reset(now, Reason::Stale);
    watermark = in.captured_ms;
    have_clock = true;
    // The Wraith software path crops before it masks the banner. With 288
    // input columns, the cover box uses exactly columns 1 through 286.
    if (in.format == Format::I420) {
      SecondaryCrop crop(in.data,scratch);
      crop.toBgra();
    } else {
      for (unsigned y=0;y<H;y++)
        memcpy(scratch+y*W*4,in.data+y*in.pitch+4,W*4);
    }
    WazeBar bar{{W,H,true},scratch};
    // An entirely dark map can look like a black top bar. Require a distinct
    // bottom edge above the algorithm's truncation row. This is a conservative
    // lab heuristic, not evidence that a phone is running Waze or a route.
    unsigned start=0;
    while(start<H/4 && bar.barRowBlack(start)*5<W*3) ++start;
    if (start==H/4) return discard(Reason::Missing);
    unsigned end=start;
    while (end<H*3/5 && bar.barRowBlack(end)*5>=W*2) ++end;
    if (end==H*3/5 || (end-start)*8<H) return discard(Reason::Ambiguous);
    // A bright tear may be mistaken for the bottom of the bar. If a
    // second bar starts below it, do not show a clipped first fragment.
    for (unsigned y=end+1;y<H*3/5;y++)
      if (bar.barRowBlack(y)*5>=W*3) return discard(Reason::Ambiguous);
    bar.barCrop(); // actual CarPlay Advanced beta.16 method, unmodified
    if (!normalize(start,end)) return discard(Reason::Missing);
    last_ms = in.captured_ms;
    visible = true;
    return {Outcome::Present, Reason::Ready};
  }
  Decision rejected() { return discard(Reason::Dropped); }
  const uint32_t* pixels() const { return output; }
  bool showing() const { return visible; }
 private:
  // All channels are copied explicitly, so a padded input or an unaligned span
  // can never become an unaligned uint32_t load. Transparent pixels are zero.
  bool normalize(unsigned start,unsigned end) {
    // The test layout has a left symbol beside the distance, above the
    // street. Require sustained detail on both sides, without interpreting
    // any text or drawing a replacement for a missing instruction.
    const unsigned limit=start+(end-start)*2/3;
    unsigned run=0, edge=0;
    bool paired=false;
    for(unsigned y=0;y<H;y++) {
      unsigned symbol=0, text=0;
      for(unsigned x=0;x<W;x++) {
        const uint8_t *p=scratch+(y*W+x)*4;
        uint32_t v=0;
        if(p[3]>=128) {
          v=0xff000000u | (uint32_t(p[2])<<16) | (uint32_t(p[1])<<8) | p[0];
          if (p[0]>=64 || p[1]>=64 || p[2]>=64) {
            // Separate the regions so one small patch cannot count twice.
            if (x<W/4) ++symbol;
            if (x>=W/3) ++text;
            // A stroke in the icon's core hitting the bottom edge is
            // consistent with a severed arrow, even without a second bar.
            if (y+1==end && x<W/5) ++edge;
          }
        }
        output[y*W+x]=v;
      }
      if (y<limit && symbol>=4 && text>=4) {
        if (++run>=8) paired=true;
      } else run=0;
    }
    return paired && edge<4;
  }
  Decision relinquish(uint64_t now) {
    reset(now, Reason::Factory);
    // When the car owns the area even a clear could erase its instructions.
    return {Outcome::Yield, Reason::Factory};
  }
  Decision reset(uint64_t now,Reason why) {
    if (!have_clock || now>watermark) watermark=now;
    have_clock=true;
    return discard(why);
  }
  Decision discard(Reason why) {
    bool was=visible;
    visible=false;
    memset(output,0,sizeof output);
    return {was?Outcome::Clear:Outcome::Hold,why};
  }
  uint64_t last_ms=0,watermark=0;
  bool visible=false,have_clock=false;
  uint8_t scratch[FrameBytes]={};
  uint32_t output[Pixels]={};
};
} // namespace f15
