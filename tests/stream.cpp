// Video player integration with the upstream decoder and callback structures.
// Nothing in this test opens a phone, vehicle or network connection.
#include "f15_stream.hpp"
#include "bench.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {
using namespace f15;
using Bytes=std::vector<uint8_t>;
unsigned checks=0;
#define EXPECT(c) do { ++checks; if(!(c)) { std::fprintf(stderr,"stream.cpp:%d failed: %s\n",__LINE__,#c); std::exit(1); } } while(0)

struct Input {
  // The pitches deliberately differ from the visible widths.
  enum { YS=311, UVS=157 };
  Bytes y,u,v;
  H264Pic p;
  Input(const Bytes& pixels) : y(YS*(H-1)+SourceW,0xa8), u(UVS*(H/2-1)+SourceW/2,128), v(u) {
    for(unsigned row=0; row<H; row++)
      for(unsigned col=0; col<SourceW; col++)
        y[row*YS+col]=pixels[(row*SourceW+col)*4+1];
    p={y.data(),u.data(),v.data(),SourceW,H,YS,UVS};
  }
  Decoded frame(uint64_t ms) const {
    return {17, Feed::Secondary,ms,1,&p,{y.size(),u.size(),v.size()}};
  }
};

struct Log {
  unsigned pictures=0,idles=0,ends=0,submissions=0;
  int answer=1;
  bool use_backend=false;
  Bytes last;
} sink;

int picture(const unsigned char* pixels,unsigned w,unsigned h,int x,int y) {
  EXPECT(pixels && w==W && h==H && !x && !y);
  sink.pictures++;
  sink.last.assign(pixels,pixels+FrameBytes);
  if (sink.answer==1 && sink.use_backend) {
    std::vector<uint32_t> words(Pixels);
    for (unsigned j=0;j<Pixels;j++) {
      auto p=&pixels[j*4];
      words[j]=uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
    }
    observed o{};
    EXPECT(lab_present(words.data(),W,H,0,0,&o)==0);
    EXPECT(o.uploads==1 && o.switched && !o.bad_order && !o.bad_geometry && !o.bad_destination);
    EXPECT(o.surface==21+(sink.submissions%2));
    ++sink.submissions;
  }
  return sink.answer;
}
void idle() { ++sink.idles; }
void end() {
  if (sink.use_backend && sink.submissions) EXPECT(lab_withdraw());
  ++sink.ends;
}
pip::HvIo io() {
  pip::HvIo result{};
  result.picture=picture; result.idle=idle; result.end=end;
  return result;
}
}  // namespace

void stream_tests(const f15::Selection& cfg,const std::vector<uint8_t>& first,
                  const std::vector<uint8_t>& near,const std::vector<uint8_t>& empty) {
  Input a(first),b(near),blank(empty);
  auto open=[] {
    sink=Log{};
    return std::unique_ptr<PlayerStream>(new PlayerStream(17,io()));
  };
  auto s=open();
  auto push=[&](const Input& v,uint64_t time) {
    auto f=v.frame(time);
    return s->step(cfg,&f,time);
  };
  EXPECT(s->active() && !s->pending());
  auto other=a.frame(50);
  other.feed=Feed::Centre;
  EXPECT(s->step(cfg,&other,50)==Delivery::Ignored);
  other.feed=Feed::Secondary; other.session=12;
  EXPECT(s->step(cfg,&other,55)==Delivery::Ignored);
  EXPECT(!sink.idles && !sink.pictures && !sink.ends);

  // The decoder may reuse its storage immediately after the callback.
  sink.answer=0;
  EXPECT(push(a,100)==Delivery::Busy && s->pending() && !s->showing());
  auto first_card=sink.last;
  std::fill(a.y.begin(),a.y.end(),0);
  EXPECT(s->step(cfg,nullptr,115)==Delivery::Busy && sink.last==first_card);
  EXPECT(push(b,125)==Delivery::Busy && sink.last!=first_card);
  auto newest=sink.last;
  sink.answer=1;
  EXPECT(s->step(cfg,nullptr,175)==Delivery::Sent && sink.last==newest);
  EXPECT(s->showing() && !s->pending());
  EXPECT(push(blank,190)==Delivery::Cleared && !s->showing() && sink.ends==1);
  EXPECT(push(blank,200)==Delivery::Waiting && sink.ends==1);
  EXPECT(s->step(cfg,nullptr,210,true)==Delivery::Ended && !s->active() && sink.ends==1);
  EXPECT(push(b,230)==Delivery::Ignored);
  Input new_a(first);

  // A repeated callback cannot deliver a pending card. A real timer can.
  s=open();
  sink.answer=0;
  EXPECT(push(new_a,100)==Delivery::Busy);
  sink.answer=1;
  auto dupe=new_a.frame(100);
  dupe.picture=nullptr;
  EXPECT(s->step(cfg,&dupe,120)==Delivery::Waiting && sink.pictures==1);
  dupe.captured_ms=99;
  EXPECT(s->step(cfg,&dupe,121)==Delivery::Waiting && s->pending());
  auto buffering=b.frame(121);
  buffering.status=0;
  buffering.picture=nullptr;
  EXPECT(s->step(cfg,&buffering,121)==Delivery::Waiting && sink.pictures==1);
  EXPECT(s->step(cfg,nullptr,122)==Delivery::Sent && sink.pictures==2);
  auto delivered=b.frame(121);
  EXPECT(s->step(cfg,&delivered,123)==Delivery::Sent && sink.last==newest);

  // A valid no-turn picture sets the boundary at capture time. The next
  // genuine turn can already be in the decoder queue when it arrives.
  auto gap=blank.frame(150);
  EXPECT(s->step(cfg,&gap,1150)==Delivery::Cleared && !s->expired());
  auto following=b.frame(190);
  EXPECT(s->step(cfg,&following,1190)==Delivery::Sent && sink.pictures==4);
  EXPECT(s->step(cfg,nullptr,1390)==Delivery::Cleared && s->expired());
  EXPECT(s->step(cfg,nullptr,1391)==Delivery::Waiting && !s->expired());

  // Rejection drops *all* older work, including a queued item that the
  // renderer rejected during a later retry. No delayed input can revive it.
  for (int attempt=0;attempt<2;attempt++) {
    s=open();
    sink.answer=attempt==0?-1:0;
    auto rejected=new_a.frame(100);
    if (attempt==0) EXPECT(s->step(cfg,&rejected,350)==Delivery::Rejected);
    else {
      EXPECT(s->step(cfg,&rejected,110)==Delivery::Busy);
      sink.answer=-1;
      EXPECT(s->step(cfg,nullptr,350)==Delivery::Rejected);
    }
    const unsigned calls=sink.pictures;
    sink.answer=1;
    EXPECT(sink.ends==1 && !s->pending() && !s->showing());
    for (auto captured:{349u,350u}) {
      auto late=b.frame(captured);
      EXPECT(s->step(cfg,&late,351)==Delivery::Waiting && sink.pictures==calls);
    }
    EXPECT(push(b,352)==Delivery::Sent && sink.pictures==calls+1);
  }

  // A busy source can deliver only unrelated or superseded video for a
  // while. Host time still advances even when no new frame can be used.
  for (auto feed:{Feed::Centre,Feed::Secondary}) {
    for (int accepted=0;accepted<2;accepted++) {
      s=open();
      sink.answer=accepted;
      EXPECT(push(new_a,100)==(accepted ? Delivery::Sent : Delivery::Busy));
      other=new_a.frame(1000000);
      other.feed=feed;
      if (feed==Feed::Secondary) other.session=123;
      // Neither this timestamp nor this borrowed picture may be consumed.
      other.picture=nullptr;
      EXPECT(s->step(cfg,&other,1299)==Delivery::Ignored);
      EXPECT(s->showing()==bool(accepted) && s->pending()!=bool(accepted));
      EXPECT(s->step(cfg,&other,1300)==Delivery::Cleared);
      EXPECT(!s->showing() && !s->pending() && sink.pictures==1 && sink.ends==1);
      EXPECT(s->step(cfg,&other,1301)==Delivery::Ignored && sink.ends==1);
      auto late=b.frame(1299);
      EXPECT(s->step(cfg,&late,1302)==Delivery::Waiting && sink.pictures==1);
      sink.answer=1;
      EXPECT(push(b,1303)==Delivery::Sent && sink.last==newest);
      EXPECT(s->step(cfg,&other,1304)==Delivery::Ignored);
      EXPECT(s->step(cfg,nullptr,1303)==Delivery::Ended && !s->active() && sink.ends==2);
    }
  }

  // Newer unaccepted frames must never keep the old visible arrow alive.
  s=open();
  EXPECT(push(new_a,1000)==Delivery::Sent);
  sink.answer=0;
  EXPECT(push(b,2110)==Delivery::Busy);
  EXPECT(s->step(cfg,nullptr,2199)==Delivery::Busy);
  EXPECT(s->step(cfg,nullptr,2200)==Delivery::Cleared);
  EXPECT(sink.ends==1 && !s->showing() && !s->pending());
  sink.answer=1;
  EXPECT(s->step(cfg,nullptr,2340)==Delivery::Waiting);
  EXPECT(push(b,2350)==Delivery::Sent);
  auto old=new_a.frame(2300);
  EXPECT(s->step(cfg,&old,2351)==Delivery::Waiting && sink.last==newest);
  auto no_data=new_a.frame(2400);
  no_data.picture=nullptr; no_data.status=0;
  EXPECT(s->step(cfg,&no_data,2400)==Delivery::Waiting && s->showing());
  no_data.status=-1;
  EXPECT(s->step(cfg,&no_data,2410)==Delivery::Rejected && !s->showing());
  EXPECT(sink.ends==2);
  sink.answer=-1;
  EXPECT(push(b,2450)==Delivery::Rejected && !s->pending());
  EXPECT(sink.ends==3);
  EXPECT(s->step(cfg,nullptr,2490)==Delivery::Waiting);

  // Once another display owner takes over, never invoke end() or picture().
  s=open();
  sink.answer=0;
  EXPECT(push(b,100)==Delivery::Busy);
  auto occupied=cfg;
  occupied.state=State::Occupied;
  EXPECT(s->step(occupied,nullptr,120,true)==Delivery::Yielded && !s->pending());
  EXPECT(!s->active() && !sink.ends && sink.pictures==1 && sink.idles==1);
  // Factory takeover still wins if a foreign picture coincides with expiry.
  s=open();
  EXPECT(push(b,100)==Delivery::Sent);
  other=b.frame(1300);
  other.feed=Feed::Centre;
  EXPECT(s->step(occupied,&other,1300)==Delivery::Yielded);
  EXPECT(!s->active() && !s->showing() && !sink.ends && sink.pictures==1 && sink.idles==1);
  s=open();
  auto incompatible=cfg;
  incompatible.state=State::Incompatible;
  EXPECT(s->step(incompatible,nullptr,122)==Delivery::Yielded && !sink.idles);
  EXPECT(push(b,125)==Delivery::Ignored);
  s=open();
  EXPECT(push(b,10)==Delivery::Sent);
  EXPECT(s->step(cfg,nullptr,9)==Delivery::Ended && sink.ends==1);
  s=open();
  EXPECT(push(b,100)==Delivery::Sent);
  auto disabled=cfg;
  disabled.state=State::Disabled;
  EXPECT(s->step(disabled,nullptr,150)==Delivery::Ended && sink.ends==1);
  for(unsigned i=0;i<4;i++) {
    auto bad=io();
    if(i==1) bad.picture=nullptr;
    if(i==2) bad.idle=nullptr;
    if(i==3) bad.end=nullptr;
    s.reset(new PlayerStream(i==0?0:17,bad));
    EXPECT(!s->active() && push(b,160)==Delivery::Ignored);
  }

  for(unsigned i=0;i<16;i++) {
    s=open();
    auto invalid=b.frame(3000);
    auto p=b.p;
    invalid.picture=&p;
    switch(i) {
      case 0: p.y=nullptr; break;
      case 1: p.u=nullptr; break;
      case 2: p.v=nullptr; break;
      case 3: invalid.capacity.y--; break;
      case 4: invalid.capacity.u--; break;
      case 5: invalid.capacity.v--; break;
      case 6: p.w=286; break;
      case 7: p.h=149; break;
      case 8: p.ys=-1; break;
      case 9: p.uvs=143; break;
      case 10: p.uvs=65537; break;
      case 11: invalid.picture=nullptr; break;
      case 12: invalid.captured_ms=3001; break;
      case 13: invalid.captured_ms=1800; break;
      case 14: invalid.status=2; break;
      case 15: invalid.capacity.v=1; break;
    }
    EXPECT(s->step(cfg,&invalid,3000)==Delivery::Rejected);
    EXPECT(!sink.pictures && !s->pending() && !s->showing());
  }
  s=open();
  sink.answer=0;
  EXPECT(push(b,3000)==Delivery::Busy);
  EXPECT(s->step(cfg,nullptr,4200)==Delivery::Cleared);
  EXPECT(!s->pending() && !s->showing() && sink.ends==1);
  // A dense but otherwise plausible banner cannot fit in one picture.
  s=open();
  Input large(first);
  for(unsigned row=0; row<88; ++row)
    for(unsigned col=0; col<SourceW; ++col)
      large.y[row*Input::YS+col]=(row && col>=60 && col<222)?uint8_t(col):0;
  EXPECT(push(large,4700)==Delivery::Rejected && !s->pending());
  EXPECT(!sink.pictures && !sink.ends);
  // Exercise the real simulated display through the player's callback.
  s=open();
  sink.use_backend=true;
  EXPECT(push(new_a,5000)==Delivery::Sent && sink.last==first_card);
  EXPECT(push(b,5400)==Delivery::Sent && sink.last==newest);
  EXPECT(s->step(cfg,nullptr,5520,true)==Delivery::Ended);
  EXPECT(sink.ends==1 && sink.submissions==2);
  std::printf("Player bridge: %u checks, 0 failed. Two decoded callbacks reached the fake HUD.\n",checks);
}
