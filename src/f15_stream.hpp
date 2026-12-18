// Feed the original player callbacks with explicit little-endian BGRA bytes.
#pragma once
#include "f15_carplay_frames.hpp"
#include "player_io.hpp"

namespace f15 {
class PlayerStream final : private BitmapStream {
 public:
  PlayerStream(uint64_t session, const pip::HvIo& callbacks)
    : BitmapStream(callbacks.picture && callbacks.idle && callbacks.end ? session : 0,
                   {this, picture, end, idle}), io(callbacks) {}
  using BitmapStream::active;
  using BitmapStream::pending;
  using BitmapStream::showing;
  using BitmapStream::step;
  using BitmapStream::encoding_failed;
  using BitmapStream::expired;

 private:
  const pip::HvIo io;
  uint8_t pixels[FrameBytes]={};

  static void idle(void* ctx) { static_cast<PlayerStream*>(ctx)->io.idle(); }
  static void end(void* ctx) { static_cast<PlayerStream*>(ctx)->io.end(); }
  static int picture(void* ctx,const struct chs_bitmap& bitmap) {
    auto& player=*static_cast<PlayerStream*>(ctx);
    const auto* words=static_cast<const uint32_t*>(bitmap.pixels);
    for (unsigned i=0;i<Pixels;i++) {
      const auto v=words[i];
      player.pixels[4*i]=uint8_t(v);
      player.pixels[4*i+1]=uint8_t(v>>8);
      player.pixels[4*i+2]=uint8_t(v>>16);
      player.pixels[4*i+3]=uint8_t(v>>24);
    }
    const int result=player.io.picture(player.pixels,W,H,0,0);
    memset(player.pixels,0,sizeof player.pixels);
    return result;
  }
};
}  // namespace f15
