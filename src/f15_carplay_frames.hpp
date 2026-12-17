// Host-only integration at the software decoder's picture boundary.
// Use one instance per session on one thread. Never retain decoder pointers.
#pragma once
#include "f15_adapter.hpp"
#include "src/h264sw.h"
#include "render.h"

namespace f15 {
enum class Feed { Centre, Secondary };
enum class Delivery { Ignored, Waiting, Busy, Sent, Cleared, Rejected, Yielded, Ended, Negotiating, Ready };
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

// Both player front ends share exactly one consumer. A busy client holds a
// reference to our own bounded frame buffer, never a pointer into the decoder.
struct BitmapSink {
  void* context;
  int (&picture)(void*,const struct chs_bitmap&);
  void (&end)(void*);
  void (*idle)(void*);
};

class BitmapStream {
 public:
  BitmapStream(uint64_t session, const BitmapSink& callbacks)
    : id(session), io(callbacks),
      live(session!=0) {}
  BitmapStream(const BitmapStream&)=delete;
  BitmapStream& operator=(const BitmapStream&)=delete;

  bool active() const { return live; }
  bool pending() const { return queued; }
  bool showing() const { return visible; }
  // Only for the most recent step. Oversized pictures are ordinary rejects.
  bool encoding_failed() const { return encoder_error; }

  // nullptr advances the clock between decoded frames. An explicit stop
  // terminates this particular session, even while the renderer is busy.
  Delivery step(const Selection& cfg, const Decoded* in, uint64_t now, bool stop=false) {
    encoder_error=false;
    if (!live) return Delivery::Ignored;
    if (cfg.state==State::Occupied || cfg.state==State::Incompatible) {
      // The end callback can clear. The arbiter handles a transfer.
      return deliver(adapter.step(cfg,nullptr,now),0);
    }
    if (stop || cfg.state==State::Disabled || now<clock) {
      adapter.step(cfg,nullptr,now,true);
      live=false;
      unlink(true);
      return Delivery::Ended;
    }
    clock=now;
    // A genuinely new turn can replace an expired one on the same tick.
    // A duplicate, failed or blocked update must never extend the old turn.
    const bool expired=(visible && now-shown_at>=MaxAgeMs) || (queued && now-pending_at>=MaxAgeMs);
    // The host clock runs independently of the picture source. An unrelated
    // callback may retire a stale turn but can never publish or retry one.
    if (in && (in->session!=id || in->feed!=Feed::Secondary))
      return expired ? expire(cfg,now) : Delivery::Ignored;
    if (io.idle) io.idle(io.context);
    if (expired && (!in || in->status!=1 || in->captured_ms<=previous))
      return expire(cfg,now);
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
    const auto result=deliver(event,previous);
    if (expired && result==Delivery::Busy) return expire(cfg,now);
    return result;
  }

 private:
  const uint64_t id;
  const BitmapSink io;
  bool live, visible=false, touched=false, queued=false, seen=false, encoder_error=false;
  uint64_t previous=0, clock=0, pending_at=0, shown_at=0;
  Adapter adapter;
  uint8_t packed[PlanarBytes]={};
  struct chs_bitmap next{};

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
    if (touched && release) io.end(io.context);
    queued=visible=touched=false;
    memset(packed,0,sizeof packed);
    next={};
  }
  Delivery expire(const Selection& cfg,uint64_t now) {
    adapter.step(cfg,nullptr,now,true);
    unlink(true);
    return Delivery::Cleared;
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
      // A size query returns a negative byte count. Avoid negating INT_MIN.
      const int measured=chs_f15_rle32(&pic,nullptr,0);
      encoder_error=measured>=0;
      if (encoder_error || measured < -int(MaxPacket)) {
        adapter.rejected();
        unlink(true);
        return Delivery::Rejected;
      }
      next=event.bitmap;
      pending_at=captured;
      queued=true;
    }
    if (!queued) return Delivery::Waiting;
    touched=true;
    int result=io.picture(io.context,next);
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
