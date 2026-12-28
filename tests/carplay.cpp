// Exercise the exact client signatures and scripted events, without a service.
// Preserve the production size query except in the encoder failure case.
#include "render.h"
namespace {
int measure(const struct chs_picture*,uint8_t*,uint32_t);
}
#define chs_f15_rle32 measure
#include "f15_carplay.hpp"
#undef chs_f15_rle32
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

struct chs { int index; };

namespace {
using namespace f15;
unsigned checks;
#define EXPECT(c) do { ++checks; if(!(c)) { std::fprintf(stderr,"carplay.cpp:%d failed: %s\n",__LINE__,#c); std::exit(1); } } while(0)

struct Image {
  enum { Pitch=311, UV=149 };
  std::vector<uint8_t> y,u,v;
  H264Pic pic;
  explicit Image(unsigned light) : y(Pitch*(H-1)+SourceW,160),
      u(UV*(H/2-1)+SourceW/2,128),v(u) {
    if (light) {
      for (unsigned row=0;row<40;row++) memset(&y[row*Pitch],0,SourceW);
      // Distinct symbol and distance strokes share a bright band.
      for (unsigned row=10;row<22;row++) {
        memset(&y[row*Pitch+30],int(light),8);
        memset(&y[row*Pitch+92],int(light),6);
        memset(&y[row*Pitch+105],int(light),5);
      }
    }
    pic={y.data(),u.data(),v.data(),SourceW,H,Pitch,UV};
  }
  Decoded sample(uint64_t ms) const {
    return {17,Feed::Secondary,ms,1,&pic,{y.size(),u.size(),v.size()}};
  }
};
const Image first(208),next(244),blank(0);

enum Fault : unsigned {
  OpenHud=1, Poll=2, Caps=4, Probe=8, Claim=16, Draw=32, Release=64, CloseHud=128,
  Start=256, Stop=512, Key=1024, OpenDecoder=2048, Decode=4096, Capacity=8192,
  CloseDecoder=16384, Logger=32768, Readback=65536, Encode=131072
};

struct Script {
  unsigned faults=0, readbacks=0;
  unsigned enqueue_at=0, queued_count=1;
  int queued_event=CHS_EV_FACTORY;
  bool current_time=true;
  Request requested=Request::Disabled;
  // Independent provider fixture. Never construct the receipt from begin().
  SecondaryReceipt actual{SecondaryStatus::Confirmed,17,0,111,Feed::Secondary,
                          Request::WazeNormal,SecondaryView::TopAlignedGuidance,
                          {288,150,286,150,0,0},true,CHS_DISPLAY_HUD};
  std::vector<f15_incident> log;
  int saved=1;
  CarPlay* recursive=nullptr;
  const CarPlay* observe_during_readback=nullptr;
  struct chs handle{};
  struct chs_caps caps{};
  struct chs_bitmap_info info{};
  std::vector<chs_event> events;
  unsigned index=0,opens=0,closes=0,polls=0,probes=0,claims=0,releases=0,sends=0;
  unsigned begins=0,ends=0,keys=0,decoder_open=0,decoder_close=0,decodes=0;
  const Image* decoded=&first;
  int answer=0,cap_answer=0,probe_answer=0,poll_answer=0,claim_answer=0,release_answer=0,decode_answer=1;
  bool no_client=false,no_screen=false,no_decoder=false;
  uint32_t colour=0;
  Script() {
    caps.size=sizeof caps;
    caps.generation=42;
    memcpy(caps.family,"bmw-f15-6wa",sizeof("bmw-f15-6wa"));
    auto& hud=caps.display[CHS_DISPLAY_HUD];
    hud.allowed=hud.installed=hud.available=1;
    hud.source=CHS_SRC_PROFILE;
    hud.transport=CHS_TRANSPORT_MOST;
    hud.height=H;
    hud.width=W;
    hud.area[CHS_AREA_GUIDANCE].owner_level=255;
    auto& area=hud.area[CHS_AREA_MAP];
    area.owner_level=255;
    area.installed=area.available=area.allowed=CHS_KIND_BITMAP;
    area.shares=1u<<CHS_AREA_GUIDANCE;
    info.supported=info.transparency=info.replaces=1;
    info.most_tx=info.slots=2;
    info.native_format=CHS_PIX_ABGR8888;
    info.source=CHS_SRC_PROFILE;
    info.max_picture_bytes=info.max_segment_bytes=MaxPacket;
    info.nominal={0,0,W,H};
  }
  void event(int kind,const char* app="carplay-video",uint8_t display=CHS_DISPLAY_HUD,
             uint8_t area=CHS_AREA_MAP,uint8_t detail=1) {
    chs_event ev{uint8_t(kind),display,area,detail,{}};
    std::snprintf(ev.app,sizeof ev.app,"%s",app);
    events.push_back(ev);
  }
  void owner() {
    auto& m=caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP];
    m.owner_level=1;
    memcpy(m.owner,"carplay-video",sizeof("carplay-video"));
  }
} s;

void fault(Fault point) {
  // A display event can arrive during an unrelated provider call on this tick.
  if (s.enqueue_at==point) {
    s.enqueue_at=0;
    for (unsigned i=0;i<s.queued_count;i++) s.event(s.queued_event);
  }
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
  if (s.faults & point) throw point;
#endif
}

bool fail_encoder=false;
int measure(const struct chs_picture* p,uint8_t* output,uint32_t cap) {
  fault(Encode);
  return fail_encoder ? 0 : chs_f15_rle32(p,output,cap);
}

int record(void* context,const f15_incident* event) {
  EXPECT(context==&s && event && event->area==F15_AREA_CARPLAY && event->version==F15_INCIDENT_ABI);
  s.log.push_back(*event);
  if (s.recursive) {
    auto* player=s.recursive;
    s.recursive=nullptr;
    EXPECT(player->step(10000,true)==Delivery::Ignored);
  }
  fault(Logger);
  return s.saved;
}

chs_t* start(const char* app,uint32_t abi) {
  EXPECT(!strcmp(app,"carplay-video") && abi==CHS_ABI);
  ++s.opens;
  fault(OpenHud);
  return s.no_client?nullptr:&s.handle;
}
void close_client(chs_t* c) { EXPECT(c==&s.handle); ++s.closes; fault(CloseHud); }
int poll(chs_t* c,chs_event* ev) {
  EXPECT(c==&s.handle && ev);
  ++s.polls;
  fault(Poll);
  if (s.index<s.events.size()) {
    *ev=s.events[s.index++];
    return 1;
  }
  return s.poll_answer;
}
int caps(chs_t* c,struct chs_caps* info) {
  EXPECT(c==&s.handle && info);
  fault(Caps);
  *info=s.caps;
  return s.cap_answer;
}
void check_area(chs_t* c,uint8_t display,uint8_t area) {
  EXPECT(c==&s.handle && display==CHS_DISPLAY_HUD && area==CHS_AREA_MAP);
}
int probe(chs_t* c,uint8_t display,uint8_t area,struct chs_bitmap_info* info) {
  check_area(c,display,area);
  ++s.probes;
  fault(Probe);
  *info=s.info;
  return s.probe_answer;
}
int claim(chs_t* c,uint8_t display,uint8_t area,uint8_t kinds,uint32_t flags) {
  check_area(c,display,area);
  EXPECT(kinds==CHS_KIND_BITMAP && flags==0);
  ++s.claims;
  fault(Claim);
  return s.claim_answer;
}
int release(chs_t* c,uint8_t display,uint8_t area) {
  check_area(c,display,area);
  ++s.releases;
  fault(Release);
  return s.release_answer;
}
int bitmap(chs_t* c,uint8_t display,uint8_t area,const struct chs_bitmap* b) {
  check_area(c,display,area);
  EXPECT(b && b->w==W && b->h==H && !b->x && !b->y && !b->flags && !b->colours && !b->slot);
  EXPECT(b->format==CHS_PIX_ARGB8888 && b->stride==W*4 && b->pixels);
  const auto* words=static_cast<const uint32_t*>(b->pixels);
  s.colour=words[10*W+29];
  EXPECT(!words[10*W+28] && s.colour && !words[10*W+37] && !words[W*80]);
  ++s.sends;
  fault(Draw);
  return s.answer;
}

bool begin(void* ctx,const SecondaryPlan& request) {
  EXPECT(ctx==&s && request.session==17 && request.stream==111 && request.dark);
  EXPECT(request.destination==CHS_DISPLAY_HUD);
  EXPECT(!strcmp(request.url,"maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no"));
  const auto& p=request.layout;
  EXPECT(p.phone_w==288 && p.phone_h==150 && p.output_w==286 && p.output_h==150 && !p.x && !p.y);
  ++s.begins;
  s.requested=request.mode;
  fault(Start);
  return !s.no_screen;
}
SecondaryReceipt readback(void* ctx,uint64_t now) {
  EXPECT(ctx==&s && s.begins==1 && !s.ends);
  ++s.readbacks;
  if (s.observe_during_readback) {
    const auto* player=s.observe_during_readback;
    s.observe_during_readback=nullptr;
    EXPECT(!player->guidance_expires_ms(now));
  }
  fault(Readback);
  auto r=s.actual;
  if (s.current_time) r.observed_ms=now;
  return r;
}
void end(void* ctx,uint64_t session) { EXPECT(ctx==&s && session==17); ++s.ends; fault(Stop); }
void key(void* ctx,uint64_t session) { EXPECT(ctx==&s && session==17); ++s.keys; fault(Key); }

void* open_decoder() { ++s.decoder_open; fault(OpenDecoder); return s.no_decoder?nullptr:&s; }
void close_decoder(void* d) { EXPECT(d==&s); ++s.decoder_close; fault(CloseDecoder); }
int decode(void* d,const unsigned char* data,unsigned n,H264Pic* p) {
  EXPECT(d==&s && data && n>=4 && n<=CarPlay::MaxUnit && p);
  ++s.decodes;
  fault(Decode);
  *p=s.decoded->pic;
  return s.decode_answer;
}
PlaneBytes readable(void* d,const H264Pic& pic) {
  EXPECT(d==&s && pic.y==s.decoded->pic.y);
  fault(Capacity);
  return s.decoded->sample(0).capacity;
}
const HudClient hud{start,close_client,poll,caps,probe,claim,release,bitmap};
const AnnexBDecoder codec{open_decoder,close_decoder,decode,readable};
using SessionPtr=std::unique_ptr<CarPlay>;
SessionPtr open(bool compressed=false,bool keys=true,f15_rescue rescue={}) {
  s=Script{};
  return SessionPtr(new CarPlay(17,Request::WazeNormal,true,hud,{&s,begin,end,keys?key:nullptr,readback},
                                compressed?&codec:nullptr,rescue));
}
Delivery push(CarPlay& player,const Image& img,uint64_t time) {
  const auto p=img.sample(time);
  return player.step(time,true,&p);
}

#ifdef F15_DECK_COMPAT
} // namespace
#include "deck_route.h"

// Keep the existing scripted display, independent receipts and real I420
// frame consumer on the C++14 side. Only this test owns the route.
struct deck_route { CarPlay& player; };

extern "C" uint64_t deck_guidance_expires_ms(const deck_route *route,uint64_t now) {
  return route->player.guidance_expires_ms(now);
}

extern "C" deck_counts deck_step(deck_route *route,uint64_t now,deck_input input) {
  CarPlay& player=route->player;
  switch (input) {
    case DECK_OBSERVE: break; // an inspection cannot start or advance a route
    case DECK_START: EXPECT(player.step(now,true)==Delivery::Ready); break;
    case DECK_FIRST: EXPECT(push(player,first,now)==Delivery::Sent); break;
    case DECK_IDLE: EXPECT(player.step(now,true)==Delivery::Waiting); break;
    case DECK_EXPIRE: EXPECT(player.step(now,true)==Delivery::Cleared); break;
    case DECK_NEXT: EXPECT(push(player,next,now)==Delivery::Sent); break;
    case DECK_FACTORY:
      s.queued_event=CHS_EV_FACTORY;
      s.enqueue_at=Readback;
      EXPECT(push(player,first,now)==Delivery::Yielded && !s.enqueue_at && s.index==s.events.size());
      break;
    case DECK_LATE: EXPECT(push(player,first,now)==Delivery::Ignored); break;
  }
  return {s.opens,s.begins,s.readbacks,s.sends,s.releases,s.ends,s.closes,s.colour};
}

int main() {
  {
    auto player=open(false,true,{&s,record});
    deck_route route{*player};
    deck_replay(&route);
  }
  EXPECT(s.opens==1 && s.begins==1 && s.closes==1 && s.ends==1);
  EXPECT(s.sends==2 && s.claims==2 && s.releases==1 && !s.keys && s.log.empty());
  std::printf("Shared clock: %u CarPlay checks passed, two cards, one expiry and one takeover.\n",checks);
  const unsigned previous=checks;
  {
    auto player=open(false,true,{&s,record});
    deck_route route{*player};
    deck_guidance_replay(&route);
  }
  EXPECT(s.opens==1 && s.begins==1 && s.closes==1 && s.ends==1);
  EXPECT(s.sends==2 && s.claims==2 && s.releases==1 && !s.keys && s.log.empty());
  std::printf("Waze status replay: %u CarPlay checks passed.\n",checks-previous);
}
#else
void negotiation() {
  s=Script{};
  for(unsigned k=0;k<4;k++) {
    auto mode=k==0?Request::Other:k==1?Request::Disabled:Request::WazeNormal;
    SessionPtr p(new CarPlay(k==2?0:17,mode,k!=3,hud,{&s,begin,end,key,readback}));
    EXPECT(p->step(1,true)==Delivery::Rejected && !s.opens);
  }
  {
    s.actual.mode=Request::WazeFull;
    SessionPtr p(new CarPlay(17,Request::WazeFull,true,hud,{&s,begin,end,key,readback}));
    s.cap_answer=CHS_E_PENDING;
    EXPECT(p->step(100,true)==Delivery::Negotiating && !s.probes);
    s.cap_answer=CHS_OK;
    s.probe_answer=CHS_E_PENDING;
    EXPECT(p->step(200,true)==Delivery::Negotiating && !s.begins);
    s.probe_answer=CHS_OK;
    EXPECT(p->step(300,true)==Delivery::Ready && s.begins==1 && !s.claims);
    EXPECT(s.requested==Request::WazeFull && s.readbacks==1);
    EXPECT(p->step(301,true)==Delivery::Waiting && s.begins==1 && !s.claims);
    EXPECT(p->step(302,false)==Delivery::Ended);
    EXPECT(p->step(303,true)==Delivery::Ignored && s.closes==1 && s.ends==1);
  }
  {
    auto p=open();
    s.no_client=true;
    EXPECT(p->step(0,true)==Delivery::Rejected && !s.closes);
  }
  {
    auto p=open();
    s.cap_answer=CHS_E_PENDING;
    EXPECT(p->step(1,true)==Delivery::Negotiating);
    EXPECT(p->step(3001,true)==Delivery::Rejected && s.closes==1 && !s.begins);
  }
  {
    auto p=open(true);
    s.no_screen=true;
    EXPECT(p->step(0,true)==Delivery::Rejected && !s.ends && s.decoder_close==1);
  }
  {
    auto p=open(true);
    s.no_decoder=true;
    EXPECT(p->step(0,true)==Delivery::Rejected && !s.begins && !s.decoder_close);
  }
  {
    auto p=open();
    EXPECT(p->step(100,true)==Delivery::Ready);
    EXPECT(p->step(99,true)==Delivery::Ended && s.ends==1);
  }
  for(unsigned i=0;i<6;i++) {
    auto p=open();
    auto& display=s.caps.display[CHS_DISPLAY_HUD];
    switch(i) {
      case 0: --s.caps.size; break;
      case 1: s.caps.family[0]='x'; break;
      case 2: display.factory=1; break;
      case 3: s.owner(); break; // an app name cannot confer ownership
      case 4: display.area[CHS_AREA_GUIDANCE].owner_level=1; break;
      case 5: --s.info.nominal.w; break;
    }
    EXPECT(p->step(1,true)==Delivery::Yielded && !s.begins && !s.claims);
    EXPECT(s.probes==(i==5?1u:0u));
  }
  {
    auto p=open();
    s.cap_answer=CHS_E_OFF;
    EXPECT(p->step(3,true)==Delivery::Rejected && !s.begins);
  }
}

void between_turns() {
  // Two seconds after the last visible turn the decoder delivers a valid,
  // blank map. Releasing the HUD does not mean the decoder has stalled.
  auto p=open();
  EXPECT(p->step(1,true)==Delivery::Ready);
  EXPECT(push(*p,first,10)==Delivery::Sent);
  EXPECT(push(*p,blank,2010)==Delivery::Cleared);
  EXPECT(s.releases==1 && s.sends==1 && s.keys==0);
  // More than three keyframe intervals without a turn is normal. Continue
  // monitoring the active stream, but never claim space for a blank.
  for (uint64_t t=4010;t<=20010;t+=2000)
    EXPECT(push(*p,blank,t)==Delivery::Waiting && s.keys==0 && s.claims==1);
  EXPECT(push(*p,next,20011)==Delivery::Sent && s.claims==2 && s.sends==2);
  // A true gap expires the card. A duplicate cannot postpone recovery.
  EXPECT(p->step(21211,true)==Delivery::Cleared && s.releases==2);
  const auto late=blank.sample(20011);
  EXPECT(p->step(22011,true,&late)==Delivery::Waiting && s.keys==1);
  EXPECT(!s.ends && s.log.empty());
  EXPECT(p->step(22012,false)==Delivery::Ended && s.ends==1);
}

// Exercise the same delayed pictures on both public input paths. The
// scripted decoder supplies the specified picture only when actually called.
Delivery arrive(CarPlay& p,bool compressed,const Image& img,uint64_t capture,uint64_t now,int status=1) {
  if (compressed) {
    const uint8_t bytes[]={0,0,1,0x65};
    s.decoded=&img;
    s.decode_answer=status;
    return p.unit(now,true,{17,111,capture,bytes,sizeof bytes});
  }
  auto frame=img.sample(capture);
  frame.status=status;
  return p.step(now,true,&frame);
}

void guidance_deadlines() {
  for (bool encoded:{false,true}) {
    auto p=open(encoded);
    EXPECT(!p->guidance_expires_ms(1));
    EXPECT(p->step(1,true)==Delivery::Ready && !p->guidance_expires_ms(1));
    s.answer=CHS_E_BUSY;
    EXPECT(arrive(*p,encoded,first,20,60)==Delivery::Busy && !p->guidance_expires_ms(60));
    s.answer=CHS_OK;
    EXPECT(p->step(80,true)==Delivery::Sent);
    EXPECT(!p->guidance_expires_ms(79)); // older than the last dispatch
    EXPECT(p->guidance_expires_ms(80)==1220); // 1,200 ms from capture
    s.observe_during_readback=p.get();
    EXPECT(p->step(81,true)==Delivery::Waiting && !s.observe_during_readback);
    EXPECT(p->guidance_expires_ms(81)==1220);

    // A pending replacement cannot renew the accepted card.
    s.answer=CHS_E_BUSY;
    EXPECT(arrive(*p,encoded,next,100,140)==Delivery::Busy && p->guidance_expires_ms(140)==1220);
    s.answer=CHS_OK;
    EXPECT(p->step(160,true)==Delivery::Sent && p->guidance_expires_ms(160)==1300);
    const unsigned reads=s.readbacks,polls=s.polls,sends=s.sends;
    EXPECT(p->guidance_expires_ms(1299)==1300 && !p->guidance_expires_ms(1300));
    EXPECT(reads==s.readbacks && polls==s.polls && sends==s.sends && !s.releases && !s.ends);
    EXPECT(p->step(1300,true)==Delivery::Cleared && !p->guidance_expires_ms(1300));
    EXPECT(arrive(*p,encoded,first,1301,1302)==Delivery::Sent);
    EXPECT(arrive(*p,encoded,blank,1303,1304)==Delivery::Cleared && !p->guidance_expires_ms(1304));
    EXPECT(arrive(*p,encoded,next,1305,1306)==Delivery::Sent);
    EXPECT(arrive(*p,encoded,first,1307,1308,-1)==Delivery::Rejected);
    EXPECT(p->active() && !p->guidance_expires_ms(1308));
  }
  for (unsigned cause=0;cause<3;++cause) {
    auto p=open();
    EXPECT(p->step(10,true)==Delivery::Ready);
    EXPECT(push(*p,first,20)==Delivery::Sent && p->guidance_expires_ms(20)==1220);
    if (cause==0) EXPECT(p->step(21,false)==Delivery::Ended);
    if (cause==1) {
      s.event(CHS_EV_FACTORY);
      EXPECT(p->step(21,true)==Delivery::Yielded);
    }
    if (cause==2) {
      s.actual.status=SecondaryStatus::Missing;
      EXPECT(p->step(21,true)==Delivery::Rejected);
    }
    EXPECT(!p->active() && !p->guidance_expires_ms(21));
  }
  // The maximum representable deadline is valid. The very next capture
  // would wrap that deadline to zero and must never advertise guidance.
  auto p=open();
  const uint64_t last=UINT64_MAX-MaxAgeMs;
  EXPECT(p->step(last-1,true)==Delivery::Ready);
  EXPECT(push(*p,first,last)==Delivery::Sent && p->guidance_expires_ms(last)==UINT64_MAX);
  EXPECT(push(*p,next,last+1)==Delivery::Sent && !p->guidance_expires_ms(last+1));
}

void delayed_pictures() {
  for (bool compressed:{false,true}) {
    auto p=open(compressed);
    EXPECT(p->step(1,true)==Delivery::Ready);
    EXPECT(arrive(*p,compressed,first,20,60)==Delivery::Sent);
    EXPECT(arrive(*p,compressed,blank,60,100)==Delivery::Cleared);
    // A turn captured before the blank or at the same time cannot return.
    EXPECT(arrive(*p,compressed,first,59,101)==Delivery::Waiting);
    EXPECT(arrive(*p,compressed,first,60,102)==Delivery::Waiting);
    EXPECT(s.releases==1 && s.sends==1 && s.decodes==(compressed?2u:0u));
    // A newer turn is valid even if it was captured by the withdrawal tick.
    EXPECT(arrive(*p,compressed,next,100,140)==Delivery::Sent);
    EXPECT(s.sends==2 && s.colour==0xfff4f4f4u);

    // The old card has expired, but this fresh blank still carries its own
    // timestamp. At 25 fps with one second of lag there is no decoder stall.
    EXPECT(arrive(*p,compressed,blank,500,1500)==Delivery::Cleared);
    for (uint64_t t=540;t<=1500;t+=40)
      EXPECT(arrive(*p,compressed,blank,t,t+1000)==Delivery::Waiting);
    EXPECT(!s.keys && s.releases==2 && s.sends==2 && s.decodes==(compressed?29u:0u));
    EXPECT(arrive(*p,compressed,next,1540,2540)==Delivery::Sent);
    EXPECT(p->step(2739,true)==Delivery::Waiting);
    EXPECT(p->step(2740,true)==Delivery::Cleared && s.releases==3);
  }
}

void delayed_reopen() {
  enum Scenario { Timer, Dropped, Factory, Changed };
  for (bool encoded:{false,true}) for (auto scenario:{Timer,Dropped,Factory,Changed}) {
    auto p=open(encoded);
    EXPECT(p->step(1,true)==Delivery::Ready);
    EXPECT(arrive(*p,encoded,first,20,60)==Delivery::Sent);
    s.event(CHS_EV_OWNED);
    s.owner();
    EXPECT(arrive(*p,encoded,blank,60,100)==Delivery::Cleared);
    EXPECT(s.releases==1 && s.closes==1 && !s.ends);
    s.caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].owner_level=255;

    // The owner released its client while the provider kept running.
    // Neither a timer nor a discarded callback consumed the next turn.
    int& pending=encoded?s.probe_answer:s.cap_answer;
    pending=CHS_E_PENDING;
    EXPECT(p->step(110,true)==Delivery::Negotiating);
    EXPECT(arrive(*p,encoded,first,60,111)==Delivery::Negotiating);
    if (encoded) {
      EXPECT(p->unit(112,true,{17,110,100,nullptr,0})==Delivery::Negotiating);
    } else {
      const Decoded foreign{77,Feed::Secondary,100,1,nullptr,{}};
      EXPECT(p->step(112,true,&foreign)==Delivery::Negotiating);
      EXPECT(arrive(*p,false,next,100,113,0)==Delivery::Negotiating);
    }
    if (scenario==Dropped) EXPECT(arrive(*p,encoded,next,100,120)==Delivery::Negotiating);
    else EXPECT(p->step(120,true)==Delivery::Negotiating);
    EXPECT(s.sends==1 && s.claims==1 && s.opens==2 && s.begins==1);
    EXPECT(s.decodes==(encoded?2u:0u) && !s.keys);
    pending=CHS_OK;
    if (scenario==Factory) s.event(CHS_EV_FACTORY);
    if (scenario==Changed) ++s.caps.generation;
    const auto d=arrive(*p,encoded,next,100,140);
    if (scenario==Factory || scenario==Changed) {
      EXPECT(d==Delivery::Yielded && s.ends==1 && s.closes==2);
      EXPECT(s.decodes==(encoded?2u:0u) && s.sends==1 && s.releases==1 && s.claims==1);
      continue;
    }
    if (scenario==Dropped) {
      EXPECT(d==Delivery::Waiting && s.sends==1 && s.decodes==(encoded?2u:0u));
      EXPECT(arrive(*p,encoded,next,120,141)==Delivery::Waiting && s.claims==1);
      EXPECT(arrive(*p,encoded,next,121,142)==Delivery::Sent);
    } else EXPECT(d==Delivery::Sent);
    EXPECT(s.sends==2 && s.claims==2 && s.begins==1 && s.colour==0xfff4f4f4u);
  }
}

void withdrawal_barriers() {
  for (bool compressed:{false,true}) for (unsigned cause=0;cause<3;cause++) {
    auto p=open(compressed);
    EXPECT(p->step(1,true)==Delivery::Ready);
    EXPECT(arrive(*p,compressed,first,20,20)==Delivery::Sent);
    const uint64_t at=cause==2?1180:1220;
    if (cause==0) EXPECT(p->step(at,true)==Delivery::Cleared);
    if (cause==1) {
      s.answer=CHS_E_BUSY;
      EXPECT(arrive(*p,compressed,next,100,at)==Delivery::Cleared);
      s.answer=CHS_OK;
    }
    if (cause==2) EXPECT(arrive(*p,compressed,next,100,at,-1)==Delivery::Rejected);
    const unsigned decoded=s.decodes, calls=s.sends;
    EXPECT(s.releases==1 && calls==(cause==1?2u:1u));
    // The source is still within its own freshness window. A timeout,
    // blocked replacement at expiry or decode error invalidates it anyway.
    EXPECT(arrive(*p,compressed,next,250,at+1)==Delivery::Waiting);
    EXPECT(arrive(*p,compressed,next,at,at+2)==Delivery::Waiting);
    EXPECT(s.sends==calls && s.releases==1 && s.decodes==decoded);
    EXPECT(arrive(*p,compressed,next,at+1,at+3)==Delivery::Sent && s.sends==calls+1);
  }
}

void discarded_callbacks() {
  for (bool compressed:{false,true}) {
    auto p=open(compressed);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.answer=CHS_E_BUSY;
    EXPECT(arrive(*p,compressed,first,2,2)==Delivery::Busy);
    s.answer=CHS_OK;
    EXPECT(arrive(*p,compressed,next,3,3,0)==Delivery::Waiting);
    EXPECT(arrive(*p,compressed,next,3,22,0)==Delivery::Waiting && s.sends==1);
    EXPECT(p->step(23,true)==Delivery::Sent && s.sends==2);
    // A complete unit was already consumed. A decoded no-picture message
    // can still be followed by the actual picture for that timestamp.
    if (compressed) {
      EXPECT(arrive(*p,true,next,3,24)==Delivery::Waiting && s.decodes==2);
      EXPECT(arrive(*p,true,next,4,25)==Delivery::Sent);
    } else EXPECT(arrive(*p,false,next,3,24)==Delivery::Sent);
    EXPECT(s.colour==0xfff4f4f4u);
  }
  for (bool compressed:{false,true}) for (unsigned kind=0;kind<3;kind++) {
    auto p=open(compressed);
    EXPECT(p->step(1,true)==Delivery::Ready);
    auto discard=[&](uint64_t now) {
      // Wrong session, wrong screen or a duplicate. None may read storage.
      const uint64_t id=kind==0?77:17, timestamp=kind==2?2:1000000;
      if (compressed)
        return p->unit(now,true,{id,kind==1?110u:111u,timestamp,nullptr,0});
      const Decoded frame{id,kind==1?Feed::Centre:Feed::Secondary,timestamp,1,nullptr,{}};
      return p->step(now,true,&frame);
    };
    s.answer=CHS_E_BUSY;
    EXPECT(arrive(*p,compressed,first,2,2)==Delivery::Busy);
    s.answer=CHS_OK;
    EXPECT(discard(22)==Delivery::Waiting && s.sends==1);
    EXPECT(p->step(23,true)==Delivery::Sent && s.sends==2);
    s.answer=CHS_E_BUSY;
    EXPECT(arrive(*p,compressed,next,100,100)==Delivery::Busy);
    s.answer=CHS_OK;
    EXPECT(discard(1202)==Delivery::Cleared && s.releases==1 && s.sends==3);
    EXPECT(discard(2100)==Delivery::Waiting && s.keys==1);
    EXPECT(s.decodes==(compressed?2u:0u) && s.sends==3 && !s.ends);
  }
}

void lifecycle() {
  {
    auto p=open();
    EXPECT(p->step(10,true)==Delivery::Ready);
    auto in=first.sample(11);
    in.feed=Feed::Centre;
    EXPECT(p->step(11,true,&in)==Delivery::Waiting && !s.sends);
    in.feed=Feed::Secondary;
    in.session=91;
    EXPECT(p->step(12,true,&in)==Delivery::Waiting && !s.sends);
    in=first.sample(10);
    EXPECT(p->step(13,true,&in)==Delivery::Waiting && !s.sends);
    EXPECT(push(*p,first,30)==Delivery::Sent && s.claims==1 && s.colour==0xffd0d0d0u);
    s.event(CHS_EV_OWNED);
    s.owner();
    EXPECT(push(*p,next,40)==Delivery::Sent && s.sends==2 && s.claims==1 && s.colour==0xfff4f4f4u);
    s.event(CHS_EV_RESUMED);
    EXPECT(push(*p,blank,50)==Delivery::Cleared && s.releases==1 && s.closes==1 && !s.ends);
    s.cap_answer=CHS_E_PENDING;
    EXPECT(p->step(51,true)==Delivery::Negotiating);
    s.cap_answer=CHS_OK;
    s.caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].owner_level=255;
    EXPECT(push(*p,next,70)==Delivery::Sent && s.opens==2 && s.begins==1);
    EXPECT(p->step(1270,true)==Delivery::Cleared && s.releases==2);
    EXPECT(p->step(1271,true)==Delivery::Waiting && s.releases==2);
  }
  EXPECT(s.ends==1 && s.closes==2);
  {
    auto p=open();
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.claim_answer=CHS_E_PENDING;
    EXPECT(push(*p,first,2)==Delivery::Busy && !s.sends);
    s.claim_answer=CHS_OK;
    EXPECT(push(*p,next,4)==Delivery::Busy && s.claims==1);
    s.answer=CHS_E_BUSY;
    EXPECT(p->step(22,true)==Delivery::Busy && s.sends==1 && s.colour==0xfff4f4f4u);
    s.event(CHS_EV_BITMAP_FREE);
    s.answer=CHS_OK;
    EXPECT(p->step(23,true)==Delivery::Sent && s.sends==2 && s.claims==2);
    s.answer=CHS_E_PENDING;
    EXPECT(push(*p,first,1202)==Delivery::Busy);
    EXPECT(p->step(1204,true)==Delivery::Cleared && s.releases==1);
    EXPECT(p->step(1205,true)==Delivery::Waiting);
  }
  for(unsigned i=0;i<4;i++) {
    auto p=open();
    EXPECT(p->step(10,true)==Delivery::Ready);
    if (i==0) s.claim_answer=CHS_E_NOT_ALLOWED;
    if (i==1) s.answer=CHS_E_TOO_BIG;
    if (i<2) EXPECT(push(*p,first,20)==Delivery::Rejected);
    else {
      EXPECT(push(*p,first,20)==Delivery::Sent);
      if (i==2) s.release_answer=CHS_E_NOSVC;
      if (i==3) s.probe_answer=CHS_E_PENDING;
      EXPECT(push(*p,blank,30)==Delivery::Rejected);
    }
    EXPECT(s.ends==1 && s.closes==1 && p->step(50,true)==Delivery::Ignored);
  }
}

int count_picture(void*,const struct chs_bitmap&) { ++s.sends; return 1; }
void count_release(void*) { ++s.releases; }

void deadline() {
  s=Script{};
  auto cfg=negotiate(s.caps,s.info,Request::WazeNormal,true);
  std::unique_ptr<BitmapStream> stream(new BitmapStream(17,{nullptr,count_picture,count_release,nullptr}));
  auto input=first.sample(100);
  EXPECT(stream->step(cfg,&input,100)==Delivery::Sent);
  EXPECT(stream->step(cfg,&input,1300)==Delivery::Cleared && s.releases==1);
  input=first.sample(UINT64_MAX-MaxAgeMs+2);
  EXPECT(stream->step(cfg,&input,input.captured_ms)==Delivery::Sent);
  EXPECT(!stream->shown_until_ms()); // a wrapping sum would expose 1

  for(unsigned i=0;i<3;i++) {
    auto p=open();
    EXPECT(p->step(10,true)==Delivery::Ready);
    EXPECT(push(*p,first,30)==Delivery::Sent);
    auto fresh=next.sample(1230);
    if (i==1) fresh.status=0;
    if (i==2) s.answer=CHS_E_BUSY;
    auto d=p->step(1230,true,&fresh);
    if (i==0) EXPECT(d==Delivery::Sent && s.sends==2 && !s.releases && s.colour==0xfff4f4f4u);
    else EXPECT(d==Delivery::Cleared && s.releases==1);
  }
}

void priority() {
  for (auto event:{CHS_EV_OWNED,CHS_EV_RESUMED}) {
    auto p=open();
    EXPECT(p->step(0,true)==Delivery::Ready);
    EXPECT(push(*p,first,1)==Delivery::Sent);
    s.event(event,"carplay-video",CHS_DISPLAY_HUD,CHS_AREA_MAP,CHS_EVD_OVERLAY|CHS_OVL_SHOWN_OVER);
    s.owner();
    EXPECT(p->step(21,true)==Delivery::Yielded);
    EXPECT(s.ends==1 && s.closes==1 && !s.releases && s.sends==1);
  }
  {
    auto p=open();
    EXPECT(p->step(0,true)==Delivery::Ready);
    s.caps.features=CHS_FEAT_OVERLAY;
    EXPECT(push(*p,first,1)==Delivery::Yielded && !s.claims && !s.sends);
  }
  for(unsigned i=0;i<12;i++) {
    auto p=open();
    EXPECT(p->step(0,true)==Delivery::Ready);
    s.answer=CHS_E_BUSY;
    EXPECT(push(*p,first,1)==Delivery::Busy);
    switch(i) {
      case 0: s.event(CHS_EV_FACTORY,"bmw",CHS_DISPLAY_HUD,CHS_AREA_GUIDANCE); break;
      case 1: s.event(CHS_EV_PREEMPTED,"other-app"); break;
      case 2: s.event(CHS_EV_RESTARTED,"",0,0); break;
      case 3: s.event(CHS_EV_CAPS_CHANGED,"",0,0); break;
      case 4: ++s.caps.generation; break;
      case 5: s.event(CHS_EV_OWNED,"other-app"); break;
      case 6: s.event(CHS_EV_OWNED); s.owner(); s.caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].owner[0]='x'; break;
      case 7: s.caps.display[CHS_DISPLAY_HUD].factory=1; break;
      case 8: s.event(CHS_EV_REFUSED,"claim",0xff,0xff); break;
      case 9: s.poll_answer=CHS_E_NOSVC; break;
      case 10: for(unsigned k=0;k<32;k++) s.event(CHS_EV_NONE); break;
      case 11: s.cap_answer=CHS_E_ABI; break;
    }
    EXPECT(p->step(21,true)==(i<8?Delivery::Yielded:Delivery::Rejected));
    EXPECT(s.ends==1 && s.closes==1 && !s.releases && s.sends==1);
  }
  {
    auto p=open();
    s.event(CHS_EV_OWNED);
    EXPECT(p->step(0,true)==Delivery::Yielded && !s.begins);
  }
  {
    auto p=open();
    EXPECT(p->step(10,true)==Delivery::Ready);
    s.event(CHS_EV_PREEMPTED,"other",CHS_DISPLAY_HUD,CHS_AREA_SIDE);
    s.event(CHS_EV_FACTORY,"bmw",CHS_DISPLAY_CLUSTER);
    s.event(CHS_EV_FACTORY,"bmw",CHS_DISPLAY_HUD,CHS_AREA_MAP,0);
    EXPECT(push(*p,first,20)==Delivery::Sent);
    s.event(CHS_EV_OWNED);
    EXPECT(push(*p,next,30)==Delivery::Sent);
  }
}

void compressed() {
  const uint8_t short_idr[]={0,0,1,0x65};
  const uint8_t long_idr[]={0,0,0,1,0x65};
  AccessUnit au{17,111,12,short_idr,sizeof short_idr};
  {
    auto p=open(true);
    EXPECT(p->unit(2,true,au)==Delivery::Ready);
    auto wrong=au;
    wrong.session=16;
    EXPECT(p->unit(3,true,wrong)==Delivery::Waiting);
    wrong=au; wrong.stream=110;
    EXPECT(p->unit(4,true,wrong)==Delivery::Waiting);
    wrong=au; wrong.captured_ms=2;
    EXPECT(p->unit(5,true,wrong)==Delivery::Waiting && !s.decodes);
    s.decode_answer=0;
    EXPECT(p->unit(12,true,au)==Delivery::Waiting && s.decodes==1);
    s.decode_answer=1;
    EXPECT(p->unit(13,true,au)==Delivery::Waiting && s.decodes==1 && !s.sends);
    au.captured_ms=13;
    EXPECT(p->unit(13,true,au)==Delivery::Sent && s.sends==1);
    EXPECT(p->unit(14,true,au)==Delivery::Waiting && s.decodes==2);
    s.decode_answer=-1;
    EXPECT(p->unit(15,true,{17,111,15,long_idr,sizeof long_idr})==Delivery::Rejected);
    EXPECT(s.keys==1 && s.releases==1);
    s.decode_answer=1;
    EXPECT(p->unit(16,true,{17,111,16,long_idr,sizeof long_idr})==Delivery::Sent);
    s.decode_answer=-1;
    EXPECT(p->unit(17,true,{17,111,17,short_idr,4})==Delivery::Rejected && s.keys==1);
    EXPECT(p->step(2015,true)==Delivery::Waiting && s.keys==1);
    EXPECT(p->step(2016,true)==Delivery::Waiting && s.keys==2);
    EXPECT(p->step(4016,true)==Delivery::Waiting && s.keys==3);
    EXPECT(p->step(6016,true)==Delivery::Waiting && s.keys==4);
    EXPECT(p->step(8016,true)==Delivery::Rejected && s.ends==1 && s.decoder_close==1);
  }
  {
    auto p=open(true,false);
    EXPECT(p->step(1,true)==Delivery::Ready);
    uint8_t bad[]={0,0,0,0,1};
    for(unsigned i=0;i<9;i++) {
      auto t=uint64_t(2+i*1300);
      AccessUnit v{17,111,t,bad,5};
      memset(bad,0,sizeof bad);
      switch(i) {
        case 0: v.data=nullptr; break;
        case 1: v.bytes=3; break;
        case 2: v.bytes=CarPlay::MaxUnit+1; break;
        case 3: bad[0]=1; break;
        case 4: bad[1]=1; break;
        case 5: bad[2]=2; break;
        case 6: v.bytes=4; break;
        case 7: ++v.captured_ms; break;
        case 8: v.captured_ms-=1200; break;
      }
      EXPECT(p->unit(t,true,v)==Delivery::Rejected);
    }
    EXPECT(p->unit(12002,true,{17,111,12002,bad,5})==Delivery::Rejected);
    EXPECT(!s.decodes && !s.sends && !s.keys);
  }
  {
    auto p=open();
    EXPECT(p->step(1,true)==Delivery::Ready);
    EXPECT(p->unit(12,true,au)==Delivery::Rejected && s.ends==1);
  }
  {
    auto p=open(true);
    EXPECT(p->step(1,true)==Delivery::Ready);
    EXPECT(push(*p,first,2)==Delivery::Rejected && !s.decodes && s.decoder_close==1);
  }
}
const f15_rescue recorder{&s,record};

void incident(const CarPlay& p,unsigned stage,unsigned reason,uint64_t time,bool stored=true) {
  const auto& e=p.last_incident();
  EXPECT(e.version==F15_INCIDENT_ABI && e.area==F15_AREA_CARPLAY);
  EXPECT(e.tick_ms==time && e.stage==stage && e.reason==reason);
  EXPECT(p.incident_saved()==stored);
  if (!s.log.empty()) {
    const auto& written=s.log.back();
    EXPECT(written.stage==e.stage && written.reason==e.reason && written.tick_ms==e.tick_ms);
  }
}

void idle_handoff() {
  // Before any picture, neither a confirmed plan nor a pending reply can
  // hide a takeover that arrived while reading back the screen.
  for (auto status:{SecondaryStatus::Confirmed,SecondaryStatus::Pending}) {
    auto p=open(false,true,recorder);
    s.actual.status=status;
    s.enqueue_at=Readback;
    EXPECT(p->step(1,true)==Delivery::Yielded && s.readbacks==1);
    EXPECT(p->step(2,true)==Delivery::Ignored && s.ends==1 && s.closes==1);
    EXPECT(!s.claims && !s.sends && !s.releases && !s.keys && s.log.empty());
  }
  for (auto at:{2u,1u+CarPlay::KeyMs}) {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.enqueue_at=Readback;
    EXPECT(p->step(at,true)==Delivery::Yielded && !s.keys && s.log.empty());
    EXPECT(s.ends==1 && s.closes==1 && p->step(at+1,true)==Delivery::Ignored);
  }
  {
    // One empty poll at setup and at most 32 polls during the next drain.
    auto p=open(false,true,recorder);
    s.enqueue_at=Readback;
    s.queued_event=CHS_EV_NONE;
    s.queued_count=40;
    EXPECT(p->step(1,true)==Delivery::Rejected && s.polls==33 && s.index==32);
    EXPECT(s.ends==1 && s.closes==1 && !s.keys && s.log.size()==1);
    incident(*p,F15_STAGE_DISPLAY,F15_REASON_FAILURE,1);
  }
  // With no picture there may be no display callback to detect the event.
  for (auto at:{2u,1u+CarPlay::KeyMs}) {
    auto p=open(true,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.enqueue_at=Decode;
    s.decode_answer=0;
    const uint8_t bytes[]={0,0,1,0x65};
    EXPECT(p->unit(at,true,{17,111,at,bytes,sizeof bytes})==Delivery::Yielded);
    EXPECT(s.decodes==1 && !s.keys && !s.sends && !s.releases && s.log.empty());
    EXPECT(s.ends==1 && s.decoder_close==1 && s.closes==1);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    // The error reporter runs after decode and before keyframe recovery.
    s.enqueue_at=Logger;
    auto bad=first.sample(2);
    bad.status=-1;
    EXPECT(p->step(2,true,&bad)==Delivery::Yielded && !s.keys);
    EXPECT(s.log.size()==1 && s.ends==1 && s.closes==1);
    incident(*p,F15_STAGE_DECODE,F15_REASON_FAILURE,2);
  }
  {
    // Releasing a visible card can close the known owner's client. Wait
    // for a fresh connection before requesting decoder recovery.
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready && push(*p,first,10)==Delivery::Sent);
    s.event(CHS_EV_OWNED);
    s.owner();
    auto bad=next.sample(11);
    bad.status=-1;
    EXPECT(p->step(11,true,&bad)==Delivery::Rejected && !s.keys);
    EXPECT(s.releases==1 && s.closes==1 && !s.ends);
    s.caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].owner_level=255;
    EXPECT(p->step(10+CarPlay::KeyMs,true)==Delivery::Waiting && s.keys==1);
    EXPECT(s.opens==2 && !s.ends && s.log.size()==1);
  }
}

void handoff() {
  // The initial event poll has already returned an empty queue. A takeover
  // before the first claim or between claim and draw wins on the same tick.
  for (auto point:{Readback,Decode,Capacity,Encode,Claim}) {
    auto p=open(true,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.enqueue_at=point;
    const uint8_t bytes[]={0,0,1,0x65};
    EXPECT(p->unit(2,true,{17,111,2,bytes,sizeof bytes})==Delivery::Yielded);
    EXPECT(!s.enqueue_at && s.claims==unsigned(point==Claim) && !s.sends && !s.releases);
    EXPECT(p->step(3,true)==Delivery::Ignored && s.log.empty() && !s.keys);
    p.reset();
    EXPECT(s.ends==1 && s.decoder_close==1 && s.closes==1);
  }
  for (auto delay:{1u,unsigned(CarPlay::RetryMs)}) {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.answer=CHS_E_BUSY;
    EXPECT(push(*p,first,10)==Delivery::Busy);
    s.answer=CHS_OK;
    s.enqueue_at=Readback;
    s.queued_event=CHS_EV_PREEMPTED;
    EXPECT(p->step(10+delay,true)==Delivery::Yielded);
    EXPECT(p->step(100,true)==Delivery::Ignored && s.sends==1 && s.claims==1);
    EXPECT(!s.releases && s.closes==1 && s.ends==1 && s.log.empty());
  }
  {
    auto p=open();
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.answer=CHS_E_BUSY;
    EXPECT(push(*p,first,10)==Delivery::Busy);
    s.answer=CHS_OK;
    s.enqueue_at=Readback;
    s.queued_event=CHS_EV_BITMAP_FREE;
    EXPECT(p->step(11,true)==Delivery::Sent && s.sends==2 && s.claims==1);
  }
  // Withdrawing a visible turn also needs a fresh check. A blocked
  // replacement can fall back to an expiry withdrawal on the same tick.
  for (unsigned i=0;i<3;i++) {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready && push(*p,first,10)==Delivery::Sent);
    s.enqueue_at=i==2?Draw:Readback;
    s.answer=CHS_E_BUSY;
    const auto at=10+CarPlay::KeyMs;
    auto d=i==0?push(*p,blank,11):i==1?p->step(at,true):push(*p,next,at);
    EXPECT(d==Delivery::Yielded && !s.enqueue_at && !s.releases && !s.keys);
    EXPECT(s.sends==(i==2?2u:1u) && s.closes==1 && s.ends==1 && s.log.empty());
    EXPECT(p->step(at+1,true)==Delivery::Ignored);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.enqueue_at=Claim;
    s.queued_event=CHS_EV_REFUSED;
    EXPECT(push(*p,first,10)==Delivery::Rejected && s.log.size()==1);
    incident(*p,F15_STAGE_DISPLAY,F15_REASON_FAILURE,10);
    EXPECT(s.claims==1 && !s.sends && !s.releases && s.closes==1 && s.ends==1);
  }
  {
    // A real acknowledgment of our just-accepted claim is allowed.
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.enqueue_at=Claim;
    s.queued_event=CHS_EV_OWNED;
    EXPECT(push(*p,first,10)==Delivery::Sent && s.index==1);
    s.owner();
    EXPECT(push(*p,blank,11)==Delivery::Cleared && s.releases==1 && s.closes==1);
    EXPECT(!s.ends && s.log.empty());
  }
}

void receipts() {
  const uint8_t bytes[]={0,0,1,0x65};
  const AccessUnit au{17,111,12,bytes,sizeof bytes};
  {
    // Older bindings without a receipt callback cannot open a route.
    s=Script{};
    SessionPtr p(new CarPlay(17,Request::WazeNormal,true,hud,{&s,begin,end,key},nullptr,recorder));
    EXPECT(p->step(1,true)==Delivery::Rejected);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_UNVERIFIED,1);
    EXPECT(!s.opens && !s.begins && !s.ends);
  }
  for(unsigned i=0;i<20;i++) {
    auto p=open(true,true,recorder);
    auto& r=s.actual;
    switch(i) {
      case 0: r={}; break;
      case 1: r.session=16; break;
      case 2: r.stream=110; break;
      case 3: r.feed=Feed::Centre; break;
      case 4: r.mode=Request::WazeFull; break;
      case 5: r.view=SecondaryView::MapOnly; break;
      case 6: r.view=SecondaryView::InstructionCard; break;
      case 7: r.dark=false; break;
      case 8: r.layout={248,116,248,116,0,0}; break;
      case 9: r.layout.phone_w=284; break;
      case 10: r.layout.phone_h=148; break;
      case 11: r.layout.output_w=284; break;
      case 12: r.layout.output_h=116; break;
      case 13: r.layout.x=-158; break;
      case 14: r.layout.y=-1; break;
      case 15: r.layout.x=1; break;
      case 16: s.current_time=false; r.observed_ms=11; break;
      case 17: s.current_time=false; r.observed_ms=13; break;
      case 18: r.destination=CHS_DISPLAY_CLUSTER; break;
      case 19: r.layout.phone_w=286; break;
    }
    EXPECT(p->unit(12,true,au)==Delivery::Rejected && s.requested==Request::WazeNormal);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_UNVERIFIED,12);
    EXPECT(p->unit(13,true,au)==Delivery::Ignored);
    p.reset();
    EXPECT(s.begins==1 && s.readbacks==1 && s.ends==1 && s.decoder_close==1 && s.closes==1);
    EXPECT(!s.decodes && !s.claims && !s.sends && !s.releases && !s.keys && s.log.size()==1);
  }
  {
    // Negotiation can take several ticks. The establishing call never
    // consumes the supplied frame and a pre-confirmation sample stays old.
    auto p=open(true,true,recorder);
    s.actual.status=SecondaryStatus::Pending;
    EXPECT(p->step(4,true)==Delivery::Negotiating);
    EXPECT(p->unit(12,true,au)==Delivery::Negotiating && !s.decodes && !s.sends);
    s.actual.status=SecondaryStatus::Confirmed;
    s.current_time=false;
    s.actual.observed_ms=14;
    EXPECT(p->unit(15,true,au)==Delivery::Ready && !s.decodes);
    EXPECT(p->unit(16,true,au)==Delivery::Waiting && !s.decodes);
    EXPECT(p->unit(17,true,{17,111,17,bytes,sizeof bytes})==Delivery::Sent);
    EXPECT(s.decodes==1 && s.begins==1 && s.readbacks==5 && s.log.empty());
    s.actual.observed_ms=13;
    EXPECT(p->step(18,true)==Delivery::Rejected);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_UNVERIFIED,18);
    EXPECT(!s.releases && s.sends==1 && s.ends==1);
  }
  {
    auto p=open(false,true,recorder);
    s.actual.status=SecondaryStatus::Pending;
    EXPECT(push(*p,first,30)==Delivery::Negotiating);
    EXPECT(p->step(3029,true)==Delivery::Negotiating && !s.keys);
    EXPECT(p->step(3030,true)==Delivery::Rejected);
    incident(*p,F15_STAGE_SETUP,F15_REASON_TIMEOUT,3030);
    EXPECT(s.begins==1 && s.ends==1 && s.readbacks==2 && !s.sends);
  }
  {
    auto p=open(false,true,recorder);
    s.actual.status=SecondaryStatus::Pending;
    EXPECT(p->step(30,true)==Delivery::Negotiating);
    EXPECT(p->step(31,false)==Delivery::Ended && s.ends==1 && s.log.empty());
  }
  {
    auto p=open(false,true,recorder);
    s.current_time=false;
    s.actual.observed_ms=100;
    EXPECT(p->step(100,true)==Delivery::Ready);
    EXPECT(push(*p,first,1299)==Delivery::Sent);
    EXPECT(push(*p,next,1300)==Delivery::Rejected);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_UNVERIFIED,1300);
    EXPECT(s.sends==1 && !s.releases && s.ends==1);
  }
  for(unsigned i=0;i<3;i++) {
    auto p=open(false,true,recorder);
    EXPECT(p->step(10,true)==Delivery::Ready);
    s.answer=CHS_E_BUSY;
    EXPECT(push(*p,first,30)==Delivery::Busy);
    s.answer=CHS_OK;
    s.event(CHS_EV_BITMAP_FREE);
    if (!i) s.actual.status=SecondaryStatus::Pending;
    if (i==1) s.actual.status=SecondaryStatus::Missing;
    if (i==2) s.actual.layout.phone_w=248;
    EXPECT(p->step(31,true)==Delivery::Rejected);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_UNVERIFIED,31);
    EXPECT(s.sends==1 && s.claims==1 && !s.releases && s.ends==1 && s.closes==1);
  }
}

void explicit_failures() {
  EXPECT(!f15_rescue_save(recorder,nullptr));
  {
    auto p=open();
    EXPECT(!p->last_incident().version && !p->incident_saved());
    s.no_client=true;
    EXPECT(p->step(42,true)==Delivery::Rejected && s.log.empty());
    incident(*p,F15_STAGE_SETUP,F15_REASON_FAILURE,42,false);
  }
  {
    auto p=open(false,true,recorder);
    s.cap_answer=CHS_E_PENDING;
    EXPECT(p->step(5,true)==Delivery::Negotiating && s.log.empty());
    EXPECT(p->step(3005,true)==Delivery::Rejected && s.log.size()==1);
    incident(*p,F15_STAGE_SETUP,F15_REASON_TIMEOUT,3005);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(9,true)==Delivery::Ready);
    EXPECT(p->step(8,true)==Delivery::Ended);
    incident(*p,F15_STAGE_CLOCK,F15_REASON_INVALID,9);
  }
  for(unsigned i=0;i<4;i++) {
    auto p=open(true,true,recorder);
    if (i==0) s.no_screen=true;
    if (i==1) s.no_decoder=true;
    if (i==2) s.event(CHS_EV_REFUSED,"refused");
    if (i==3) s.probe_answer=CHS_E_OFF;
    EXPECT(p->step(8,true)==Delivery::Rejected && s.log.size()==1);
    incident(*p,i==0?F15_STAGE_SOURCE:i==1?F15_STAGE_DECODE:F15_STAGE_DISPLAY,F15_REASON_FAILURE,8);
    EXPECT(!s.ends && s.closes==1);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.claim_answer=CHS_E_PENDING;
    EXPECT(push(*p,first,30)==Delivery::Busy);
    EXPECT(push(*p,blank,31)==Delivery::Cleared && !s.releases && s.log.empty());
    EXPECT(p->step(40,false)==Delivery::Ended && s.log.empty());
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.answer=CHS_E_BUSY;
    EXPECT(push(*p,first,30)==Delivery::Busy);
    EXPECT(p->step(31,true)==Delivery::Busy && s.log.empty());
    s.answer=CHS_E_OFF;
    EXPECT(p->step(50,true)==Delivery::Rejected && s.log.size()==1);
    incident(*p,F15_STAGE_DISPLAY,F15_REASON_FAILURE,50);
    EXPECT(p->step(51,true)==Delivery::Ignored && s.sends==2 && !s.releases);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready && push(*p,first,20)==Delivery::Sent);
    s.event(CHS_EV_FACTORY,"factory");
    EXPECT(p->step(30,true)==Delivery::Yielded && s.log.empty());
    EXPECT(!s.releases && !p->last_incident().version);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready && push(*p,first,5)==Delivery::Sent);
    fail_encoder=true;
    EXPECT(push(*p,next,10)==Delivery::Rejected && s.log.size()==1);
    fail_encoder=false;
    EXPECT(push(*p,next,11)==Delivery::Ignored && s.sends==1 && !s.releases);
    incident(*p,F15_STAGE_ENCODE,F15_REASON_FAILURE,10);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(5,true)==Delivery::Ready);
    auto in=first.sample(6);
    in.status=-1;
    s.recursive=p.get();
    s.saved=2; // The sink explicitly declined to confirm persistence.
    EXPECT(p->step(6,true,&in)==Delivery::Rejected && !s.recursive && s.keys==1);
    incident(*p,F15_STAGE_DECODE,F15_REASON_FAILURE,6,false);
    EXPECT(push(*p,next,7)==Delivery::Sent && s.sends==1);
    s.saved=1;
    auto wrong=next.sample(9);
    wrong.capacity.y=1;
    EXPECT(p->step(9,true,&wrong)==Delivery::Rejected);
    incident(*p,F15_STAGE_INPUT,F15_REASON_INVALID,9);
    EXPECT(p->step(10,false)==Delivery::Ended && s.log.size()==2);
  }
  {
    auto p=open(true,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    for(unsigned n=1;n<=3;n++)
      EXPECT(p->step(1+n*CarPlay::KeyMs,true)==Delivery::Waiting && s.keys==n && s.log.empty());
    EXPECT(p->step(8001,true)==Delivery::Rejected && s.keys==3 && s.log.size()==1);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_TIMEOUT,8001);
  }
}

#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
void exceptions() {
  const uint8_t payload[]={0,0,1,0x65};
  const AccessUnit unit{17,111,12,payload,sizeof payload};
  {
    auto p=open(true,true,recorder);
    s.faults=Readback;
    EXPECT(p->step(9,true)==Delivery::Rejected);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_EXCEPTION,9);
    EXPECT(p->step(10,true)==Delivery::Ignored && s.readbacks==1 && s.log.size()==1);
    EXPECT(s.begins==1 && s.ends==1 && s.closes==1 && s.decoder_close==1 && !s.claims);
  }
  for(auto f:{OpenHud,Poll,Caps,Probe,OpenDecoder,Start}) {
    auto p=open(true,true,recorder);
    s.faults=f;
    EXPECT(p->step(9,true)==Delivery::Rejected);
    const unsigned where=f==OpenHud?F15_STAGE_SETUP:f==OpenDecoder?F15_STAGE_DECODE:
                         f==Start?F15_STAGE_SOURCE:F15_STAGE_DISPLAY;
    incident(*p,where,F15_REASON_EXCEPTION,9);
    EXPECT(p->step(10,true)==Delivery::Ignored && s.opens==1 && s.log.size()==1);
    p.reset();
    EXPECT(s.closes==(f==OpenHud?0u:1u) && s.ends==(f==Start?1u:0u));
    EXPECT(s.decoder_close==(f==Start?1u:0u) && !s.claims && !s.sends);
  }
  for(auto f:{Decode,Capacity,Claim,Draw}) {
    auto p=open(true,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.faults=f;
    EXPECT(p->unit(12,true,unit)==Delivery::Rejected);
    EXPECT(p->unit(13,true,unit)==Delivery::Ignored);
    const bool display=f==Draw || f==Claim;
    incident(*p,display?F15_STAGE_DISPLAY:F15_STAGE_DECODE,F15_REASON_EXCEPTION,12);
    p.reset();
    EXPECT(s.decodes==1 && !s.keys && !s.releases && s.claims==unsigned(display));
    EXPECT(s.sends==unsigned(f==Draw) && s.closes==1 && s.ends==1 && s.decoder_close==1);
  }
  for(auto f:{Release,CloseHud}) {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready && push(*p,first,6)==Delivery::Sent);
    s.event(CHS_EV_OWNED);
    s.owner();
    s.faults=f;
    EXPECT(push(*p,blank,8)==Delivery::Rejected);
    incident(*p,f==Release?F15_STAGE_DISPLAY:F15_STAGE_SHUTDOWN,F15_REASON_EXCEPTION,8);
    EXPECT(push(*p,next,10)==Delivery::Ignored);
    p.reset();
    EXPECT(s.releases==1 && s.sends==1 && s.closes==1 && s.ends==1 && s.log.size()==1);
  }
  {
    auto p=open(false,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.faults=Key;
    EXPECT(p->step(2001,true)==Delivery::Rejected && s.keys==1);
    incident(*p,F15_STAGE_SOURCE,F15_REASON_EXCEPTION,2001);
    EXPECT(p->step(4001,true)==Delivery::Ignored && s.keys==1);
  }
  {
    auto p=open(true,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.faults=Draw|Stop|CloseDecoder|CloseHud|Logger;
    EXPECT(p->unit(12,true,unit)==Delivery::Rejected);
    EXPECT(s.log.size()==4 && s.sends==1 && !s.releases);
    for(unsigned i=0;i<3;i++)
      EXPECT(s.log[i].stage==F15_STAGE_SHUTDOWN && s.log[i].reason==F15_REASON_EXCEPTION);
    // A one-record sink must still see the initial failure after cleanup.
    incident(*p,F15_STAGE_DISPLAY,F15_REASON_EXCEPTION,12,false);
    p.reset();
    EXPECT(s.closes==1 && s.decoder_close==1 && s.ends==1 && s.log.size()==4);
  }
  {
    auto p=open(true,true,recorder);
    EXPECT(p->step(1,true)==Delivery::Ready);
    s.faults=Stop|CloseDecoder|CloseHud;
    EXPECT(p->step(7,false)==Delivery::Rejected);
    incident(*p,F15_STAGE_SHUTDOWN,F15_REASON_EXCEPTION,7);
    EXPECT(s.log.size()==3 && s.closes==1 && s.decoder_close==1 && s.ends==1);
  }
  {
    auto p=open(true,true,recorder);
    EXPECT(p->step(5,true)==Delivery::Ready);
    s.faults=Stop|CloseDecoder|CloseHud|Logger;
    // Leaving scope without a cancellation must also release each handle.
  }
  EXPECT(s.log.size()==3 && s.closes==1 && s.decoder_close==1 && s.ends==1);
}
#endif
} // namespace

int main() {
  negotiation();
  between_turns();
  guidance_deadlines();
  delayed_pictures();
  delayed_reopen();
  withdrawal_barriers();
  discarded_callbacks();
  lifecycle();
  deadline();
  priority();
  handoff();
  idle_handoff();
  compressed();
  receipts();
  explicit_failures();
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
  exceptions();
#endif
  std::printf("CarPlay session: %u checks, 0 failed. Secondary selection and HUD arbitration tested.\n",checks);
}
#endif
