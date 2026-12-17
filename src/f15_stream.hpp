// Host-only integration at the software decoder's picture boundary.
// Use one instance per session on one thread. Never retain decoder pointers.
#pragma once
#include "f15_adapter.hpp"
#include "player_io.hpp"
#include "src/h264sw.h"
#include "render.h"

namespace f15 {
enum class Feed { Centre, Secondary };
enum class Delivery { Ignored, Waiting, Busy, Sent, Cleared, Rejected, Yielded, Ended };
struct PlaneBytes { size_t y, u, v; };

// The caller tags each decoded frame before it enters the serial consumer.
// Capacity refers to each separate allocation, starting at its plane pointer.
struct Decoded {
  uint64_t session;
  Feed feed;
  uint64_t captured_ms;
  int status;  // 1 picture, 0 decoder needs data, -1 error
  const H264Pic* picture;
  PlaneBytes capacity;
};

class PlayerStream {
 public:
  PlayerStream(uint64_t session, const pip::HvIo& callbacks)
    : id(session), io(callbacks),
      live(session && io.picture && io.idle && io.end) {}
  PlayerStream(const PlayerStream&)=delete;
  PlayerStream& operator=(const PlayerStream&)=delete;

  bool active() const { return live; }
  bool pending() const { return queued; }
  bool showing() const { return visible; }

  // nullptr advances the clock between decoded frames. An explicit stop
  // terminates this particular session, even while the renderer is busy.
  Delivery step(const Selection& cfg, const Decoded* in, uint64_t now, bool stop=false) {
    if (!live) return Delivery::Ignored;
    if (cfg.state==State::Occupied || cfg.state==State::Incompatible) {
      // The upstream end callback also clears. Never call it after losing
      // ownership. The simulated arbiter is responsible for the hand-off.
      return deliver(adapter.step(cfg,nullptr,now),0);
    }
    if (stop || cfg.state==State::Disabled || now<clock) {
      adapter.step(cfg,nullptr,now,true);
      live=false;
      unlink(true);
      return Delivery::Ended;
    }
    if (in && (in->session!=id || in->feed!=Feed::Secondary)) return Delivery::Ignored;
    clock=now;
    io.idle();
    // An unaccepted newer picture must never prolong an older visible card.
    if ((visible && now-shown_at>=MaxAgeMs) || (queued && now-pending_at>=MaxAgeMs)) {
      adapter.step(cfg,nullptr,now,true);
      unlink(true);
      return Delivery::Cleared;
    }
    if (!in || in->status==0)
      return deliver(adapter.step(cfg,nullptr,now),0);
    if (in->status!=1) return fail(cfg,now);
    if (seen && in->captured_ms<=previous)
      return deliver(adapter.step(cfg,nullptr,now),0);
    if (in->captured_ms>now || now-in->captured_ms>=MaxAgeMs || !copy(*in))
      return fail(cfg,now);
    previous=in->captured_ms;
    seen=true;
    Frame f{packed,PlanarBytes,SourceW,SourceW,H,previous,Format::I420};
    auto event=adapter.step(cfg,&f,now);
    return deliver(event,previous);
  }

 private:
  const uint64_t id;
  const pip::HvIo io;
  bool live, visible=false, touched=false, queued=false, seen=false;
  uint64_t previous=0, clock=0, pending_at=0, shown_at=0;
  Adapter adapter;
  uint8_t packed[PlanarBytes]={};
  uint8_t pixels[FrameBytes]={};

  static bool enough(const uint8_t* addr,int stride,unsigned cols,unsigned rows,size_t bytes) {
    return addr && stride>=int(cols) && stride<=65536 && bytes>=cols &&
           size_t(stride)<=(bytes-cols)/(rows-1);
  }
  bool copy(const Decoded& src) {
    if (!src.picture) return false;
    const auto& p=*src.picture;
    if (p.w!=int(SourceW) || p.h!=int(H) ||
        !enough(p.y,p.ys,SourceW,H,src.capacity.y) ||
        !enough(p.u,p.uvs,SourceW/2,H/2,src.capacity.u) ||
        !enough(p.v,p.uvs,SourceW/2,H/2,src.capacity.v)) return false;
    for (unsigned y=0;y<H;y++)
      memcpy(packed+y*SourceW,p.y+y*size_t(p.ys),SourceW);
    for (unsigned y=0;y<H/2;y++) {
      memcpy(packed+SourceW*H+y*(SourceW/2),p.u+y*size_t(p.uvs),SourceW/2);
      memcpy(packed+SourceW*H*5/4+y*(SourceW/2),p.v+y*size_t(p.uvs),SourceW/2);
    }
    return true;
  }
  void unlink(bool release) {
    if (touched && release) io.end();
    queued=visible=touched=false;
    memset(packed,0,sizeof packed);
    memset(pixels,0,sizeof pixels);
  }
  Delivery fail(const Selection& cfg,uint64_t now) {
    adapter.step(cfg,nullptr,now,true);
    unlink(true);
    return Delivery::Rejected;
  }
  Delivery deliver(const Action& event,uint64_t captured) {
    if (event.decision.action==Outcome::Clear) {
      unlink(true);
      return Delivery::Cleared;
    }
    if (event.decision.action==Outcome::Yield) {
      live=false;
      unlink(false);
      return Delivery::Yielded;
    }
    if (event.decision.action==Outcome::Present) {
      const auto* words=static_cast<const uint32_t*>(event.bitmap.pixels);
      struct chs_picture pic{};
      pic.argb=words; pic.w=W; pic.h=H;
      const int bytes=-chs_f15_rle32(&pic,nullptr,0);
      if (bytes<=0 || bytes>int(MaxPacket)) {
        adapter.rejected();
        unlink(true);
        return Delivery::Rejected;
      }
      for (unsigned i=0;i<Pixels;i++) {
        const auto v=words[i];
        pixels[4*i]=uint8_t(v);
        pixels[4*i+1]=uint8_t(v>>8);
        pixels[4*i+2]=uint8_t(v>>16);
        pixels[4*i+3]=uint8_t(v>>24);
      }
      pending_at=captured;
      queued=true;
    }
    if (!queued) return Delivery::Waiting;
    touched=true;
    int result=io.picture(pixels,W,H,0,0);
    if (result==0) return Delivery::Busy;
    queued=false;
    if (result!=1) {
      adapter.rejected();
      unlink(true);
      return Delivery::Rejected;
    }
    visible=true;
    shown_at=pending_at;
    return Delivery::Sent;
  }
};
}  // namespace f15
