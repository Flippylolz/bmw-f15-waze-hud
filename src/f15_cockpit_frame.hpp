// Isolated single-picture conversion for the browser. The browser has already
// decoded a fixed-size PNG to RGBA. No image or metadata leaves this module.
#pragma once
#include "f15_player.hpp"
#include "render.h"

namespace f15 { namespace demo {
class LocalFrame {
 public:
  static bool fits(unsigned length) {
    return length>0 && length<=MaxPacket;
  }
  uint8_t* input() { return bytes; }
  void drop() {
    // All persistent source pixels and the returned image occupy this buffer.
    for (auto& b:bytes) b=0;
    session=Session{};
  }
  const uint8_t* process(size_t size) {
    if (size!=SourceBytes) { drop(); return nullptr; }
    for (size_t i=0;i<SourceBytes;i+=4) {
      auto red=bytes[i];
      bytes[i]=bytes[i+2];
      bytes[i+2]=red;
    }
    const Target t{"bmw-f15-6wa",true,true,true,true,0,0,W,H};
    const Frame f{bytes,SourceBytes,Row,SourceW,H,1,Format::BGRA};
    // Every file starts an independent single-frame session.
    session=Session{};
    if (session.frame(t,f,1).action!=Outcome::Present) { drop(); return nullptr; }
    chs_picture p{};
    p.w=W; p.h=H; p.argb=session.pixels();
    const auto packet=unsigned(-chs_f15_rle32(&p,nullptr,0));
    if (!fits(packet)) { drop(); return nullptr; }
    for (size_t i=0;i<Pixels;i++) {
      const auto pixel=p.argb[i];
      bytes[4*i]=uint8_t(pixel>>16);
      bytes[4*i+1]=uint8_t(pixel>>8);
      bytes[4*i+2]=uint8_t(pixel);
      bytes[4*i+3]=uint8_t(pixel>>24);
    }
    for (size_t i=FrameBytes;i<SourceBytes;i++) bytes[i]=0;
    session=Session{};
    return bytes;
  }

 private:
  uint8_t bytes[SourceBytes]={};
  Session session;
};
}}  // namespace f15::demo
