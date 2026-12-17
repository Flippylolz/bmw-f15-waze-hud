// Fixed-size decoded inputs for the offline browser. No files or transport.
#pragma once
#include "f15_cockpit_frame.h"
#include "f15_player.hpp"
#include "render.h"

namespace f15 { namespace demo {
static_assert(unsigned(F15_CLIP_BYTES)==PlanarBytes &&
              unsigned(F15_SOURCE_RGBA_BYTES)==SourceBytes &&
              unsigned(F15_HUD_RGBA_BYTES)==FrameBytes,"cockpit frame dimensions");

class LocalFrame {
 public:
  static bool fits(unsigned length) {
    return length>0 && length<=MaxPacket;
  }
  static uint32_t packetStatus(int query) {
    if (query>=0) return F15_CLIP_INVALID;
    return fits(0u-unsigned(query)) ? F15_CLIP_VISIBLE : F15_CLIP_OVERSIZE;
  }
  static uint32_t hiddenStatus(Reason reason) {
    return reason==Reason::Missing || reason==Reason::Ambiguous ? F15_CLIP_CLEAR : F15_CLIP_INVALID;
  }
  uint8_t* input() { drop(); return bytes; }
  uint8_t* clipInput() {
    drop();
    phase=Phase::Reading;
    return raw;
  }
  const uint8_t* clipSource() const {
    return phase==Phase::Visible || phase==Phase::Clear ? preview : nullptr;
  }
  const uint8_t* clipHud() const { return phase==Phase::Visible ? bytes : nullptr; }
  void drop() {
    erase(raw);
    erase(preview);
    erase(bytes);
    session=Session{};
    phase=Phase::Empty;
  }
  const uint8_t* process(size_t size) {
    if (phase!=Phase::Empty || size!=SourceBytes) { drop(); return nullptr; }
    for (size_t i=0;i<SourceBytes;i+=4) {
      auto red=bytes[i];
      bytes[i]=bytes[i+2];
      bytes[i+2]=red;
    }
    const Frame f{bytes,SourceBytes,Row,SourceW,H,1,Format::BGRA};
    if (render(f)!=F15_CLIP_VISIBLE) { drop(); return nullptr; }
    return bytes;
  }
  uint32_t processClip(size_t size) {
    if (phase!=Phase::Reading || size!=PlanarBytes) { drop(); return F15_CLIP_INVALID; }
    const Frame f{raw,PlanarBytes,SourceW,SourceW,H,1,Format::I420};
    const uint32_t status=render(f);
    if (status!=F15_CLIP_VISIBLE && status!=F15_CLIP_CLEAR) { drop(); return status; }
    // Preserve both uncropped columns for comparison with the masked HUD.
    const auto* u=raw+SourceW*H;
    const auto* v=u+SourceW*H/4;
    for (unsigned y=0;y<H;y++) for (unsigned x=0;x<SourceW;x++) {
      const auto i=y*SourceW+x, j=(y/2)*(SourceW/2)+x/2;
      int r,g,b;
      SecondaryCrop::yuvRgb(raw[i],u[j]-128,v[j]-128,r,g,b);
      preview[4*i]=uint8_t(r);
      preview[4*i+1]=uint8_t(g);
      preview[4*i+2]=uint8_t(b);
      preview[4*i+3]=255;
    }
    erase(raw);
    phase=status==F15_CLIP_VISIBLE ? Phase::Visible : Phase::Clear;
    return status;
  }

 private:
  enum class Phase { Empty, Reading, Visible, Clear };
  Phase phase=Phase::Empty;
  uint8_t raw[PlanarBytes]={}, preview[SourceBytes]={}, bytes[SourceBytes]={};
  Session session;

  template<size_t N> static void erase(uint8_t (&storage)[N]) {
    for (volatile uint8_t& b:storage) b=0;
  }
  uint32_t render(const Frame& f) {
    // Every seek or PNG starts from an empty session. Discard its internal
    // crop and pixels immediately, including when a card is suppressed.
    const Target t{"bmw-f15-6wa",true,true,true,true,0,0,W,H};
    const Decision decision=session.frame(t,f,1);
    uint32_t status;
    if (decision.action==Outcome::Present) {
      chs_picture p{};
      p.w=W; p.h=H; p.argb=session.pixels();
      status=packetStatus(chs_f15_rle32(&p,nullptr,0));
      if (status==F15_CLIP_VISIBLE) {
        for (size_t i=0;i<Pixels;i++) {
          const auto pixel=p.argb[i];
          bytes[4*i]=uint8_t(pixel>>16);
          bytes[4*i+1]=uint8_t(pixel>>8);
          bytes[4*i+2]=uint8_t(pixel);
          bytes[4*i+3]=uint8_t(pixel>>24);
        }
        for (size_t i=FrameBytes;i<SourceBytes;i++) bytes[i]=0;
      }
    } else {
      status=hiddenStatus(decision.why);
    }
    session=Session{};
    return status;
  }
};
}}  // namespace f15::demo
