// Standalone host exerciser. Never links a vehicle interface.
#include "bench.h"
#include "f15_adapter.hpp"
#include "f15_background_hud.hpp"
#include "instruction_drawing.h"
#include "f15_private_file.h"
#include "banner_fixture.hpp"
#include "f15_card.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>
#include <limits>
#include <string>
#include "../vendor/f15/src/hudshapes.h"
using namespace f15;
static unsigned checks, verified_frames, equal_bytes, tested_images;
#define REQUIRE(c) do { ++checks; if(!(c)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c); std::exit(1); } } while(0)
using Bytes = std::vector<uint8_t>;
using Image = std::vector<uint32_t>;
void stream_tests(const Selection&,const Bytes&,const Bytes&,const Bytes&);

// Independent decoder to check channel order, run lengths, cross-row runs
// and zero alignment. Reads no size prefix and accepts exactly W*H pixels.
static bool unpack(const uint8_t* d, size_t n, Image& dest) {
  if(!n || (n&7))return false;
  size_t at=0;
  dest.assign(Pixels,0);
  unsigned x=0;
  while (x<Pixels) {
      if(at==n)return false;
      unsigned head=d[at++], run=head&127;
      if(!run || run>Pixels-x)return false;
      uint32_t v=0;
      for(unsigned j=0;j<run;j++) {
        if(j==0 || !(head&128)) {
          if(n-at<4)return false;
          v=uint32_t(d[at])<<24 | uint32_t(d[at+3])<<16 | uint32_t(d[at+2])<<8 | d[at+1];
          at+=4;
        }
        dest[x++]=v;
      }
  }
  if(n==at || n-at>8)return false;
  while(at<n) if(d[at++])return false;
  return true;
}
static Bytes read_frame(const std::string& path) {
  FILE *fp=std::fopen(path.c_str(),"rb");
  REQUIRE(fp);
  Bytes b(SourceBytes);
  REQUIRE(std::fread(b.data(),1,b.size(),fp)==b.size());
  REQUIRE(std::fgetc(fp)==EOF && !std::ferror(fp));
  REQUIRE(std::fclose(fp)==0);
  return b;
}
static void save_image(const std::string& path,const uint32_t* p) {
  FILE* f=f15_open_private(path.c_str(),0);
  REQUIRE(f);
  for(unsigned i=0;i<Pixels;i++){
    uint32_t v=p[i]; // explicit order also works on big-endian hosts
    uint8_t bgra[4]={uint8_t(v),uint8_t(v>>8),uint8_t(v>>16),uint8_t(v>>24)};
    if(std::fwrite(bgra,1,4,f)!=4){ std::fclose(f); REQUIRE(false); }
  }
  REQUIRE(std::fclose(f)==0);
}
static Frame view(const Bytes& b,uint64_t t) { return {b.data(),b.size(),Row,SourceW,H,t}; }
static unsigned compare(const uint32_t *p,const observed* actual=nullptr) {
  Bytes ours(Pixels*6,0x55), ref(Pixels*6,0x55);
  const int a=lab_encode(p,ours.data(),unsigned(ours.size()));
  const int b=lab_reference(p,ref.data(),int(ref.size()));
  REQUIRE(a>0 && b>0);
  Image dst,other;
  REQUIRE(unpack(ours.data(),a,dst));
  REQUIRE(unpack(ref.data(),b,other));
  REQUIRE(!std::memcmp(p,dst.data(),FrameBytes));
  REQUIRE(dst==other);
  ++tested_images;
  REQUIRE(a==b && !std::memcmp(ours.data(),ref.data(),a));
  ++equal_bytes;
  if(actual){
    REQUIRE(actual->uploads==1 && actual->nfragments==1);
    REQUIRE(!actual->bad_destination && !actual->bad_geometry && !actual->bad_order);
    REQUIRE(actual->image_id==1 && actual->encoding==1 && actual->switched);
    REQUIRE(actual->bytes==unsigned(a) && actual->bytes<=MaxPacket);
    REQUIRE(!std::memcmp(actual->payload,ours.data(),a));
    ++verified_frames;
  }
  // Check bounded writing. A one-byte-short buffer must fail without an overrun.
  Bytes small(a+1,0x6a);
  REQUIRE(lab_encode(p,small.data(),a-1)==-a);
  REQUIRE(small[a-1]==0x6a && small[a]==0x6a);
  return unsigned(a);
}
static uint32_t random_state=0x65ef191bu;
static uint32_t next_value() {
  random_state ^= random_state<<13;
  random_state ^= random_state>>17;
  random_state ^= random_state<<5;
  return random_state;
}
static void encoder_tests() {
  // Synthetic 286 x 150 line and ticks from the HUD Plus published test pattern.
  Image line(Pixels,0);
  auto box=[&](unsigned a,unsigned b,unsigned c,unsigned d) {
    for(unsigned y=b;y<d;y++)for(unsigned x=a;x<c;x++)line[y*W+x]=0xffffffffu;
  };
  box(0,48,8,102);box(16,58,22,92);box(274,48,286,102);box(0,72,286,76);box(139,61,147,87);
  unsigned len=compare(line.data());
  std::printf("F15 marker pattern  %u encoded bytes, %u with display envelope\n",len,len+10);
  REQUIRE(len==2408);
  compare(Image(Pixels,0).data());
  compare(Image(Pixels,0xff427ef1u).data());
  Image pattern(Pixels);
  for(unsigned r=0;r<48;r++) {
    for(unsigned i=0;i<Pixels;) {
      unsigned repeat=1+(next_value()%(r%3==0?1u:(r%3==1?7u:267u)));
      uint32_t color=next_value()&1?0xff000000|(next_value()&0xffffff):0;
      while(repeat-- && i<Pixels)pattern[i++]=color;
    }
    compare(pattern.data());
  }
  uint8_t broken[8]={0,1,2,3,4,0,0,0};
  REQUIRE(!unpack(broken,8,pattern));
  REQUIRE(!unpack(broken,7,pattern));
}
static void policy_tests(const Target& good, const Bytes& first) {
  static Session s;
  Layout plan{};
  REQUIRE(layout(good,plan) && plan.phone_w==288 && plan.phone_h==150);
  REQUIRE(plan.output_w==286 && plan.output_h==150 && !plan.x && !plan.y);
  uint64_t time=31;
  for(unsigned i=0;i<11;i++){
    Target bad=good;
    switch(i){
      case 0: bad.family="bmw-6wa";break;
      case 1: bad.family="rr-nbt";break;
      case 2: bad.family=nullptr;break;
      case 3: bad.explicitly_selected=false;break;
      case 4: bad.windshield=false;break;
      case 5: bad.bitmap=false;break;
      case 6: bad.waze_banner=false;break;
      case 7: bad.x=-1;break;
      case 8: bad.y=1;break;
      case 9: bad.width=284;break;
      default: bad.height=149;
    }
    REQUIRE(!layout(bad,plan));
    REQUIRE(s.frame(bad,view(first,time),time).why==Reason::InvalidTarget);
    ++time;
  }
  for(unsigned i=0;i<8;i++) {
    Frame v=view(first,time);
    switch(i){
      case 0: v.data=nullptr;break;
      case 1: v.pitch--;break;
      case 2: v.pitch=std::numeric_limits<size_t>::max();break;
      case 3: v.h=149;break;
      case 4: v.w=286;break;
      case 5: v.bytes=0;break;
      case 6: v.pitch=65537;v.bytes=std::numeric_limits<size_t>::max();break;
      default: v.bytes--;
    }
    REQUIRE(s.frame(good,v,time).why==Reason::InvalidFrame);
    time++;
  }
  REQUIRE(s.frame(good,view(first,200),200).action==Outcome::Present);
  REQUIRE(s.frame(good,view(first,199),200).why==Reason::OutOfOrder);
  REQUIRE(s.frame(good,view(first,200),200).action==Outcome::Hold);
  REQUIRE(s.tick(200+MaxAgeMs-1,false,false).action==Outcome::Hold);
  REQUIRE(s.tick(200+MaxAgeMs,false,false).action==Outcome::Clear);
  REQUIRE(!s.showing());
  static Session stale, replay;
  REQUIRE(stale.frame(good,view(first,201),2000).why==Reason::Stale);
  REQUIRE(s.frame(good,view(first,2002),2001).why==Reason::Stale);
  REQUIRE(replay.frame(good,view(first,2000),2000).action==Outcome::Present);
  REQUIRE(replay.frame(good,view(first,1500),1999).why==Reason::OutOfOrder);
  REQUIRE(replay.frame(good,view(first,500),2002).why==Reason::OutOfOrder && replay.showing());
  REQUIRE(replay.frame(good,view(first,500),3200).why==Reason::Timeout && !replay.showing());
  REQUIRE(replay.frame(good,view(first,3201),3201).action==Outcome::Present);
  REQUIRE(replay.tick(3200,false,false).why==Reason::Timeout);
  REQUIRE(replay.frame(good,view(first,3202),3202,false,true).why==Reason::Inactive);
  REQUIRE(s.frame(good,view(first,2200),2200).action==Outcome::Present);
  REQUIRE(s.frame(good,view(first,2201),2201,true).action==Outcome::Yield);
  REQUIRE(!s.showing() && s.frame(good,view(first,2200),2202).action==Outcome::Hold);
  REQUIRE(s.frame(good,view(first,2204),2204).action==Outcome::Present);
  REQUIRE(s.tick(2205,false,true).action==Outcome::Clear);
  REQUIRE(s.frame(good,view(first,2206),2206).action==Outcome::Present);
  REQUIRE(s.rejected().action==Outcome::Clear && !s.showing());
  // Unaligned padded pixels. Coloured sentinels must disappear on both edges.
  Bytes padded((Row+17)*H+1,0xed);
  for(unsigned y=0;y<H;y++) std::memcpy(&padded[1+(Row+17)*y],&first[Row*y],Row);
  Frame v{padded.data()+1,padded.size()-1,Row+17,SourceW,H,2400};
  REQUIRE(s.frame(good,v,2400).action==Outcome::Present);
  Image baseline(s.pixels(),s.pixels()+Pixels);
  REQUIRE(s.frame(good,view(first,2401),2401).action==Outcome::Present);
  REQUIRE(!std::memcmp(s.pixels(),baseline.data(),FrameBytes));
  Bytes black(SourceBytes,0);
  REQUIRE(s.frame(good,view(black,2402),2402).why==Reason::Ambiguous);
  Bytes fake(SourceBytes,0xb0);
  std::memset(fake.data(),0,Row*3);
  REQUIRE(s.frame(good,view(fake,2403),2403).why==Reason::Ambiguous);
  std::memset(fake.data(),0,Row*40);
  for(unsigned x=0;x<SourceW;x++){
    auto p=&fake[Row*19+4*x];p[0]=uint8_t(x);p[1]=0x70;p[2]=0xf0;p[3]=0xff;
  }
  // Lit pixels outside a bar's black bounds are map spill. They must be
  // discarded by the upstream bar mask before the centre crop.
  for(unsigned x=0;x<SourceW;x++) if(x>=23 && x<SourceW-23)std::memset(&fake[Row*19+4*x],0,4);
  REQUIRE(s.frame(good,view(fake,2500),2500).why==Reason::Missing);
  // Columns 0 and 287 are dropped before the mask runs. Exterior marks
  // must be removed even when the discarded columns are black.
  std::memset(&fake[Row*19],0,4);
  std::memset(&fake[Row*19+4*(SourceW-1)],0,4);
  REQUIRE(s.frame(good,view(fake,2501),2501).why==Reason::Missing);
  std::memset(&fake[Row*19+4],0,4);
  std::memset(&fake[Row*19+4*(SourceW-2)],0,4);
  // Add valid centre content before checking the two colour sentinels.
  for (unsigned y=5;y<17;y++) {
    std::memset(&fake[Row*y+4*28],255,8*4);
    std::memset(&fake[Row*y+4*101],255,8*4);
  }
  REQUIRE(s.frame(good,view(fake,2502),2502).action==Outcome::Present);
  REQUIRE(s.pixels()[19*W]==0 && s.pixels()[20*W-1]==0);
  REQUIRE(s.pixels()[19*W+1]==0xfff07002u);
  REQUIRE(s.pixels()[20*W-2]==(0xfff07000u|(285u&255)));
}
// An accepted card must have coherent strokes, even when the candidate
// band has the right height. Check both direct pixels and decoded planes.
static void banner_tests(const Target& target,const Bytes& first) {
  static Session session;
  uint64_t now=0;
  auto fill=[](Bytes& b,unsigned left,unsigned top,unsigned w,unsigned h,uint8_t grey) {
    for (unsigned y=top;y<top+h;y++) for (unsigned x=left;x<left+w;x++) {
      auto* p=b.data()+Row*y+x*4;
      p[0]=p[1]=p[2]=grey;
      p[3]=255;
    }
  };
  auto check=[&](const Bytes& b,Reason why) {
    Bytes yuv(PlanarBytes,128);
    for (unsigned i=0;i<SourceW*H;i++) yuv[i]=b[4*i+1];
    for (bool planar:{false,true}) {
      ++now;
      REQUIRE(session.frame(target,view(first,now),now).action==Outcome::Present);
      ++now;
      auto frame=planar ? Frame{yuv.data(),yuv.size(),SourceW,SourceW,H,now,Format::I420}
                        : view(b,now);
      auto d=session.frame(target,frame,now);
      REQUIRE(d.why==why && d.action==Outcome::Clear && !session.showing());
      REQUIRE(std::all_of(session.pixels(),session.pixels()+Pixels,[](uint32_t pixel){return pixel==0;}));
      frame.captured_ms=++now;
      REQUIRE(session.frame(target,frame,now).action==Outcome::Hold);
    }
  };

  // A single bright scanline used to pass the top fragment as a complete
  // instruction. A wider tear or a clean cut through the icon is also unsafe.
  for (auto y:{33u,45u}) {
    auto b=first;
    fill(b,0,y,SourceW,1,146);
    check(b,Reason::Ambiguous);
    fill(b,0,y,SourceW,8,146);
    check(b,Reason::Ambiguous);
    fill(b,0,y,SourceW,H-y,146);
    check(b,Reason::Missing);
  }
  auto text=first;
  fill(text,10,9,56,49,11);   // distance and street, no symbol
  check(text,Reason::Missing);
  fill(text,70,8,198,28,11);  // street alone
  check(text,Reason::Missing);
  auto symbol=first;
  fill(symbol,68,8,199,50,11);
  check(symbol,Reason::Missing);
  auto no_distance=first;
  fill(no_distance,68,8,199,28,11);
  check(no_distance,Reason::Missing);

  Bytes plain(SourceBytes,0);
  fill(plain,0,40,SourceW,H-40,160);
  auto dot=plain;
  fill(dot,250,10,4,4,230);
  check(dot,Reason::Missing);
  dot=plain;
  fill(dot,68,9,8,8,230);    // a lone mark straddling a quarter-width boundary
  check(dot,Reason::Missing);
  auto strokes=plain;
  for (auto x:{30u,114u}) {
    fill(strokes,x,6,4,7,255);
    fill(strokes,x,15,4,7,255);
  }
  check(strokes,Reason::Missing); // neither fragment reaches eight rows
  // Extend only the first fragment to exactly eight. Row 14 stays blank.
  for (auto x:{30u,114u}) fill(strokes,x,13,4,1,64);
  ++now;
  REQUIRE(session.frame(target,view(strokes,now),now).action==Outcome::Present);

  // The evidence threshold never recolours the rest of a valid banner.
  fill(strokes,143,18,1,1,38);
  ++now;
  REQUIRE(session.frame(target,view(strokes,now),now).action==Outcome::Present);
  REQUIRE(session.pixels()[18*W+142]==0xff262626u);
  auto faint=strokes;
  for (unsigned y=0;y<40;y++) for (unsigned x=0;x<SourceW;x++) {
    auto p=faint.data()+Row*y+4*x;
    if (p[0]) p[0]=p[1]=p[2]=63;
  }
  check(faint,Reason::Missing);
  // A red-only stroke can supply contrast. Alpha below 128 cannot.
  for (unsigned y=6;y<22;y++) for (unsigned x=30;x<34;x++) {
    auto* p=strokes.data()+Row*y+4*x;
    p[0]=p[1]=0;
    p[2]=64;
  }
  ++now;
  REQUIRE(session.frame(target,view(strokes,now),now).action==Outcome::Present);
  for (unsigned y=6;y<22;y++) for (unsigned x=30;x<34;x++)
    strokes[Row*y+4*x+3]=127;
  ++now;
  REQUIRE(session.frame(target,view(strokes,now),now).action==Outcome::Clear);
  std::puts("Rejected damaged bars, isolated marks and incomplete guidance in BGRA and I420.");
}

// Compare the software player's I420 cover geometry against an independent
// padded BGRA copy. Chroma varies in both directions, including at the edges.
static void secondary_tests(const Target& good, const Bytes& first) {
  Bytes yuv(PlanarBytes,128), full(SourceBytes,0), actual(FrameBytes+2,0xa6);
  for(unsigned y=0;y<H;y++) for(unsigned x=0;x<SourceW;x++) {
    unsigned i=y*SourceW+x;
    yuv[i]=uint8_t((x*13+y*7)&255);
    if(!(x%2) && !(y%2)) {
      unsigned j=(y/2)*(SourceW/2)+x/2;
      yuv[SourceW*H+j]=uint8_t(x+y);
      yuv[SourceW*H*5/4+j]=uint8_t(x-y);
    }
  }
  SecondaryCrop crop(yuv.data(),actual.data()+1);
  crop.toBgra();
  REQUIRE(actual.front()==0xa6 && actual.back()==0xa6);
  for(unsigned x=0;x<=W;x++) REQUIRE(crop.xmap[x]==x+1);
  for(unsigned y=0;y<=H;y++) REQUIRE(crop.ymap[y]==y);
  for(unsigned y=0;y<H;y++) for(unsigned x=0;x<SourceW;x++) {
    unsigned i=y*SourceW+x, j=(y/2)*(SourceW/2)+x/2;
    int r,g,b;
    SecondaryCrop::yuvRgb(yuv[i],yuv[SourceW*H+j]-128,yuv[SourceW*H*5/4+j]-128,r,g,b);
    full[i*4]=uint8_t(b); full[i*4+1]=uint8_t(g); full[i*4+2]=uint8_t(r); full[i*4+3]=255;
  }
  for(unsigned y=0;y<H;y++)
    REQUIRE(!std::memcmp(&actual[1+y*W*4],&full[y*Row+4],W*4));

  // Generate the same grey card in both allowed input formats.
  std::fill(yuv.begin(),yuv.end(),128);
  for(unsigned i=0;i<SourceW*H;i++) {
    yuv[i]=first[i*4+1];
    full[i*4]=full[i*4+1]=full[i*4+2]=yuv[i];
  }
  static Session a,b;
  Frame planar{yuv.data(),PlanarBytes,SourceW,SourceW,H,901,Format::I420};
  REQUIRE(a.frame(good,planar,901).action==Outcome::Present);
  REQUIRE(b.frame(good,view(full,901),901).action==Outcome::Present);
  REQUIRE(!std::memcmp(a.pixels(),b.pixels(),FrameBytes));
  for (unsigned i=0;i<4;i++) {
    Frame bad=planar;
    if (i==0) bad.bytes--;
    else if (i==1) bad.bytes++;
    else if (i==2) bad.pitch++;
    else bad.format=static_cast<Format>(77);
    REQUIRE(a.frame(good,bad,902+i).why==Reason::InvalidFrame);
  }
  std::puts("I420 software crop matched all 42,900 source pixels and the greyscale BGRA card");
}

static void adapter_tests(const struct chs_caps& caps,const struct chs_bitmap_info& bi,
                          const Bytes& first) {
  auto good=negotiate(caps,bi,Request::WazeNormal,true);
  auto full=negotiate(caps,bi,Request::WazeFull,true);
  REQUIRE(good.state==State::Ready && full.state==State::Ready);
  REQUIRE(good.plan.phone_w==288 && full.plan.phone_w==288 && full.plan.phone_h==150);
  REQUIRE(full.plan.output_w==286 && full.plan.output_h==150 && !full.plan.x && !full.plan.y);
  // The host binds a single verified layout through normal day/night
  // refreshes, but must reject a bitmap answer from a previous generation.
  auto current=caps;
  current.generation=4;
  const uint64_t identity=(uint64_t(1)<<34)+7;
  auto target=background_target(current,bi,4,identity,Request::WazeNormal);
  REQUIRE(target.epoch==identity && target.profile==F15_BG_6WA_HUD);
  REQUIRE(target.width==286 && target.height==150 && !target.x && !target.y);
  current.generation=5;
  current.night=1;
  REQUIRE(!background_target(current,bi,4,identity,Request::WazeFull).epoch);
  REQUIRE(background_target(current,bi,5,identity,Request::WazeFull).epoch==identity);
  REQUIRE(!background_target(current,bi,5,0,Request::WazeFull).epoch);
  REQUIRE(!background_target(current,bi,0,identity,Request::WazeFull).epoch);
  REQUIRE(!background_target(current,bi,5,identity,Request::Disabled).epoch);
  auto covered=bi;
  covered.nominal_covers|=1u<<CHS_AREA_SIDE;
  REQUIRE(!background_target(current,covered,5,identity,Request::WazeFull).epoch);
  current.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].shares|=1u<<CHS_AREA_SIDE;
  REQUIRE(!background_target(current,bi,5,identity,Request::WazeFull).epoch);
  current.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].shares=1u<<CHS_AREA_GUIDANCE;
  current.display[CHS_DISPLAY_HUD].area[CHS_AREA_GUIDANCE].shares=0;
  REQUIRE(!background_target(current,bi,5,identity,Request::WazeFull).epoch);
  current=caps;
  current.generation=5;
  auto probe=bi;
  auto& hud=current.display[CHS_DISPLAY_HUD];
  auto& map=hud.area[CHS_AREA_MAP];
  auto& guide=hud.area[CHS_AREA_GUIDANCE];
  auto& side=hud.area[CHS_AREA_SIDE];
  const auto refused=[&]() {
    REQUIRE(!background_target(current,probe,5,identity,Request::WazeNormal).epoch);
  };
  for (auto flag:{&hud.installed,&hud.allowed,&hud.available,&hud.either_or,
                  &probe.supported,&probe.replaces,&probe.transparency,
                  &map.installed,&map.allowed,&map.available,
                  &guide.installed,&guide.allowed,&guide.available,
                  &side.installed,&side.allowed,&side.available,&side.shares}) {
    const auto before=*flag;
    *flag=255;
    refused();
    *flag=before;
  }
  for (auto area:{&map,&guide,&side}) {
    area->owner[0]='X';
    refused();
    area->owner[0]=0;
    area->overlays=1;
    REQUIRE(negotiate(current,probe,Request::WazeNormal,true).state==State::Occupied);
    refused();
    area->overlays=0;
  }
  side.owner_level=1;
  refused();
  side.shares=1u<<CHS_AREA_MAP;
  refused();
  side.owner_level=255;
  refused();
  side.shares=0;
  for (auto bound:{&probe.x_min,&probe.y_min,&probe.x_max,&probe.y_max}) {
    const auto before=*bound;
    *bound=(bound==&probe.x_min || bound==&probe.y_min) ? 1 : -1;
    refused();
    *bound=before;
  }
  REQUIRE(background_target(current,probe,5,identity,Request::WazeNormal).epoch==identity);
  REQUIRE(negotiate(caps,bi,Request::WazeNormal,false).state==State::Incompatible);
  REQUIRE(negotiate(caps,bi,Request::Other,true).state==State::Incompatible);
  auto off=negotiate(caps,bi,Request::Disabled,true);
  REQUIRE(off.state==State::Disabled);
  for (unsigned i=0;i<31;i++) {
    auto cap=caps;
    auto bmp=bi;
    auto& hud=cap.display[CHS_DISPLAY_HUD];
    auto& map=hud.area[CHS_AREA_MAP];
    switch (i) {
      case 0: cap.size--;break;
      case 1: std::memset(cap.family,'X',sizeof cap.family);break;
      case 2: cap.family[sizeof("bmw-f15-6wa")-1]='z';break;
      case 3: hud.source=CHS_SRC_GUESSED;break;
      case 4: hud.transport=CHS_TRANSPORT_SOMEIP;break;
      case 5: hud.available=0;break;
      case 6: hud.width=284;break;
      case 7: hud.height--;break;
      case 8: map.installed=0;break;
      case 9: map.available=0;break;
      case 10: map.allowed=0;break;
      case 11: map.shares=0;break;
      case 12: bmp.supported=0;break;
      case 13: bmp.source=CHS_SRC_MEASURED;break;
      case 14: bmp.slots=1;break;
      case 15: bmp.native_format=CHS_PIX_ARGB1555;break;
      case 16: bmp.replaces=0;break;
      case 17: bmp.transparency=0;break;
      case 18: bmp.colours=16;break;
      case 19: bmp.most_tx=3;break;
      case 20: bmp.max_picture_bytes--;break;
      case 21: bmp.max_segment_bytes--;break;
      case 22: bmp.nominal.x=1;break;
      case 23: bmp.nominal.w--;break;
      case 24: hud.installed=0;break;
      case 25: hud.allowed=0;break;
      case 26: bmp.nominal.y=1;break;
      case 27: bmp.nominal.h--;break;
      case 28: hud.factory=1;break;
      case 29: map.owner_level=1;break;
      case 30: hud.area[CHS_AREA_GUIDANCE].owner_level=0;break;
    }
    auto denied=negotiate(cap,bmp,Request::WazeNormal,true);
    cap.generation=8;
    REQUIRE(!background_target(cap,bmp,8,identity,Request::WazeNormal).epoch);
    REQUIRE(denied.state==(i<28? State::Incompatible:State::Occupied));
    REQUIRE(!denied.plan.phone_w);
    static Adapter s;
    auto f=view(first,2000+10*i);
    auto a=s.step(good,&f,f.captured_ms);
    REQUIRE(a.decision.action==Outcome::Present && a.bitmap.pixels);
    REQUIRE(a.bitmap.format==CHS_PIX_ARGB8888 && a.bitmap.stride==W*4 && !a.bitmap.flags);
    a=s.step(denied,&f,f.captured_ms+1,true);
    REQUIRE(a.decision.action==Outcome::Yield && !a.bitmap.pixels);
    REQUIRE(s.step(full,&f,f.captured_ms+2).decision.action==Outcome::Hold);
  }
  static Adapter s;
  auto f=view(first,1000);
  REQUIRE(s.step(good,&f,1000).decision.action==Outcome::Present);
  REQUIRE(s.step(off,nullptr,1001).decision.action==Outcome::Clear);
  REQUIRE(s.step(off,nullptr,1002).decision.action==Outcome::Hold);
  f.captured_ms=1010;
  REQUIRE(s.step(full,&f,1010).decision.action==Outcome::Present);
  REQUIRE(s.step(full,nullptr,2210).decision.action==Outcome::Clear);
  f.captured_ms=2300;
  REQUIRE(s.step(full,&f,2300).decision.action==Outcome::Present);
  REQUIRE(s.rejected().decision.action==Outcome::Clear);
  REQUIRE(s.rejected().decision.action==Outcome::Hold);
}

// Independently scan the pinned source polygons at each row's pixel centres.
// No shape builder, box mapper, point-in-polygon test or SDK direction mapping.
static Image reference_turn(bool right,bool uturn) {
  using namespace hud::glyph;
  Image ink(100*100,0);
  const Piece* parts=uturn ? kCircularReturn : kArrowright;
  const unsigned n=uturn ? kCircularReturnN : kArrowrightN;
  for (unsigned i=0;i<n;++i) {
    const auto& g=parts[i];
    for (unsigned y=0;y<100;++y) {
      const double row=20.5+y;
      double lo=170,hi=70;
      for (unsigned j=0;j<g.n;++j) {
        const auto& a=g.p[j];
        const auto& b=g.p[(j+1)%g.n];
        if ((a[1]>row)==(b[1]>row)) continue;
        const double x=a[0]+(row-a[1])*(b[0]-a[0])/(b[1]-a[1]);
        lo=std::min(lo,x);
        hi=std::max(hi,x);
      }
      for (unsigned x=0;x<100;++x)
        if (lo<=70.5+x && 70.5+x<=hi)
          ink[y*100+(right ? x : 99-x)]=g.tone ? 0xff808080u : 0xffffffffu;
    }
  }
  return ink;
}

static bool matches_turn(const Image& preview,const Image& reference) {
  for (unsigned y=0;y<100;++y)
    if (!std::equal(reference.begin()+100*y,reference.begin()+100*(y+1),
                    preview.begin()+W*(y+20)+40)) return false;
  return true;
}

static Image turn_pixels(const f15_provider_result& result,uint64_t now) {
  const auto& d=result.display;
  REQUIRE(d.event==F15_READ_BITMAP && d.bgra && now<d.expires_ms && !d.clear);
  REQUIRE(result.wake_ms==d.expires_ms && !result.output && !result.length);
  Image preview(Pixels);
  for (unsigned i=0;i<Pixels;++i) {
    const auto* p=d.bgra+4*i;
    preview[i]=p[0] | (uint32_t(p[1])<<8) | (uint32_t(p[2])<<16) | (uint32_t(p[3])<<24);
  }
  return preview;
}

// Present only a newly confirmed, unexpired card on our simulated display.
// Check the source glyph before submission and the encoded pixels afterward.
static unsigned present_turn(const f15_provider_result& result,uint64_t now,const Image& reference) {
  const auto preview=turn_pixels(result,now);
  REQUIRE(matches_turn(preview,reference));
  struct chs_bitmap bitmap{};
  bitmap.format=CHS_PIX_ARGB8888;
  bitmap.w=W;
  bitmap.h=H;
  bitmap.stride=W*4;
  bitmap.pixels=preview.data();
  observed got{};
  REQUIRE(lab_submit(CHS_DISPLAY_HUD,CHS_AREA_MAP,&bitmap,&got)==CHS_OK);
  return compare(preview.data(),&got);
}

static void visible_turns() {
  static f15_card card;
  uint64_t session=510;
  unsigned largest=0;
  for (bool split:{false,true}) for (bool right:{true,false}) {
    f15card_test::Banner sample(right,split);
    REQUIRE(f15_card_open(&card,++session));
    f15_card_frame f{session,4000,4001,1,1,1,1440,540,5760};
    auto first=f15_card_push(&card,4002,&f,sample.data(),sample.size());
    REQUIRE(first.display.event==F15_READ_NONE && !first.display.bgra);
    f.route_ms+=100;
    f.captured_ms+=100;
    auto second=f15_card_push(&card,4102,&f,sample.data(),sample.size());
    REQUIRE(second.display.event==F15_READ_BITMAP && second.display.bgra && second.display.expires_ms==5300);
    largest=std::max(largest,present_turn(second,4102,reference_turn(right,false)));
    const auto stop=right ? f15_card_tick(&card,5300) : f15_card_stop(&card,F15_READ_FACTORY);
    REQUIRE(stop.display.event==(right ? F15_READ_EXPIRED : F15_READ_FACTORY));
    REQUIRE(stop.display.clear && lab_withdraw());
    if(right) REQUIRE(f15_card_stop(&card,F15_READ_END).display.clear);
  }
  std::printf("Four recognized Waze cards passed the simulated F15 display, up to %u of %u bytes.\n",
              largest,unsigned(MaxPacket));
}

// The fake display has independent reserved regions. No bitmap capability
// or view of a CarPlay window can certify their physical equivalents.
static f15_hud_protection simulated_factory(uint64_t now) {
  return {7,91,now,{{0,0,20,12},{-8,0,0,5},{22,0,26,4}},
          F15_BMW_VISIBLE,F15_BMW_VISIBLE,{{1,286,150},{2,286,150}}};
}

struct SubmittedCue {
  f15_background_watch watch;
  f15_background_ticket issued;
};

// Independent simulated subscriptions share an expected picture, never a
// ticket. Recheck the selected profile before every push and final take.
static f15_provider_result subscribe_turn(f15_background& feed, uint32_t source,
        const struct chs_caps& caps, const struct chs_bitmap_info& bi, unsigned step,
        unsigned direction, unsigned metres, uint64_t start, bool centered=false,
        SubmittedCue *submitted=nullptr) {
  static uint8_t card[F15_INSTRUCTION_HEIGHT*F15_INSTRUCTION_WIDTH];
  const uint64_t binding=27+source+unsigned(centered), layout=91;
  f15_background_watch w{};
  w.display.destination=7;
  w.display.step=step;
  w.binding=binding;
  w.source=source;
  w.app=F15_RX_WAZE;
  w.units=F15_CARD_METRIC;
  f15_background_report sample{};
  sample.kind=source;
  sample.binding=binding;
  sample.step=step;
  sample.direction=direction;
  sample.distance_m=metres;
  if (source==F15_BG_INSTRUCTION) {
    w.width=F15_INSTRUCTION_WIDTH;
    w.height=F15_INSTRUCTION_HEIGHT;
    w.dark=1;
    sample.luma=card;
    sample.stride=w.width;
    sample.size=f15_instruction_size(sample.stride);
    REQUIRE(sample.size==sizeof card);
  }
  if (step==1) REQUIRE(f15_background_open(&feed,start,1,1,7,binding,layout,source));
  for (unsigned i=0;i<2;++i) {
    const uint64_t time=start+i*300;
    sample.owner={1,1,time,time+2,1,1,F15_MANEUVER_AVAILABLE};
    sample.observed_ms=time+1;
    sample.revision=step*2+i;
    if (centered) instruction_black(card,w.width,direction,metres,42,97,35);
    else if (sample.luma) instruction_draw(card,w.width,direction,metres);
    w.display.owner={1,1,time+3,time+4,1,1,F15_MANEUVER_AVAILABLE};
    w.target=background_target(caps,bi,4,layout,Request::WazeNormal);
    w.bmw=simulated_factory(time+4);
    const auto pushed=f15_background_push(&feed,time+4,&w,&sample);
    REQUIRE(!pushed.display.bgra && pushed.display.clear==1-i);
    REQUIRE(bool(f15_background_pending(&feed).revision)==bool(i));
  }
  const auto pending=f15_background_pending(&feed);
  w.display.owner.route_ms=start+320;
  w.display.owner.priority_ms=start+321;
  w.target=background_target(caps,bi,4,layout,Request::WazeNormal);
  w.bmw=simulated_factory(start+321);
  const auto taken=f15_background_take(&feed,start+321,&w,pending);
  REQUIRE(taken.display.event==F15_READ_BITMAP && taken.display.bgra && taken.wake_ms==start+1500);
  REQUIRE(!f15_background_pending(&feed).revision);
  if (submitted) *submitted={w,pending};
  return taken;
}

// Test the handoff all the way through the simulated acknowledgement.
// An upload must never turn a stale BMW observation into permission.
static void delayed_visibility(struct chs_caps caps,const struct chs_bitmap_info& bi) {
  static f15_background feed;
  unsigned accepted=0, withdrawn=0;
  caps.generation=4;
  for (auto source:{F15_BG_MANEUVER,F15_BG_INSTRUCTION})
    for (auto stage:{LAB_UPLOAD,LAB_SURFACE,LAB_VISIBLE,LAB_REPLACEMENT})
      for (int remap:{0,1})
        for (unsigned scenario=0;scenario<28;scenario++) {
          REQUIRE(lab_new_link()==0);
          SubmittedCue submitted{};
          const uint64_t start=6000;
          const auto result=subscribe_turn(feed,source,caps,bi,1,F15_MANEUVER_RIGHT,
                                          40,start,source==F15_BG_INSTRUCTION,&submitted);
          auto pixels=turn_pixels(result,start+321);
          int rc=lab_stage_picture(pixels.data(),stage,remap);
          if (rc) std::fprintf(stderr,"stage %d, remap %d failed at %d\n",stage,remap,rc);
          REQUIRE(!rc);
          const uint64_t now=scenario==10 ? result.wake_ms : start+521;
          auto& w=submitted.watch;
          w.display.owner.route_ms=now-1;
          w.display.owner.priority_ms=now;
          auto refreshed=caps;
          auto bitmap=bi;
          uint64_t epoch=91;
          w.bmw=simulated_factory(now);
          auto& pictures=w.bmw.pictures;
          switch (scenario) {
            case 0: break; // sign present
            case 1: w.bmw.signs=F15_BMW_SIGNS_RESERVED; break; // legitimate absence
            case 2: w.bmw.speed=0; break;
            case 3: w.bmw.signs=0; break;
            case 4: w.bmw.regions.signs.left=19; break;
            case 5: w.bmw.regions.speed.left--; break; // changed, still disjoint
            case 6: w.bmw.observed_ms--; break;
            case 7: w.display.owner.priority=F15_MANEUVER_WARNING; break;
            case 8: w.display.owner.priority=F15_MANEUVER_BMW; break;
            case 9: REQUIRE(f15_background_stop(&feed,F15_READ_END).display.clear); break;
            case 10: break; // deadline measured from the input, never from submission
            case 11: w.display.step++; break;
            case 12: ++epoch; break;
            case 13: ++refreshed.generation; break;
            case 14: refreshed.display[CHS_DISPLAY_HUD].area[CHS_AREA_GUIDANCE].overlays=1; break;
            case 15: ++bitmap.nominal.x; break;
            // Keep the nominal target valid. Either individual picture
            // can disappear, change size or lose its original identity.
            case 16: pictures[0].width=pictures[0].height=0; break;
            case 17: pictures[1].width=pictures[1].height=0; break;
            case 18: --pictures[0].width; break;
            case 19: ++pictures[0].height; break;
            case 20: ++pictures[1].width; break;
            case 21: --pictures[1].height; break;
            case 22: pictures[0].identity=0; break;
            case 23: pictures[1].identity=0; break;
            case 24: pictures[1].identity=pictures[0].identity; break;
            case 25: pictures[0].identity=3; break;
            case 26: pictures[1].identity=3; break;
            case 27: std::swap(pictures[0],pictures[1]); break;
          }
          w.target=background_target(refreshed,bitmap,4,epoch,Request::WazeNormal);
          const auto deadline=f15_background_recheck(&feed,now,&w,submitted.issued);
          const bool keep=deadline && deadline==result.wake_ms;
          REQUIRE(deadline==(scenario<2 ? result.wake_ms : 0));
          rc=lab_finish_picture(stage,keep);
          if (rc) std::fprintf(stderr,"finish %d, remap %d, scenario %u failed at %d\n",
                               stage,remap,scenario,rc);
          REQUIRE(!rc);
          if (keep) ++accepted;
          else ++withdrawn;
          REQUIRE(f15_background_stop(&feed,F15_READ_END).display.clear);
        }
  // Two sources × four stages × two mappings for each of 28 cases.
  REQUIRE(accepted==32 && withdrawn==416);
  std::printf("Delayed BMW display checks. %u controls, %u withdrawals. Guidance area only.\n",
              accepted,withdrawn);
  std::printf("No display writes after denial in %u cases through late replies and close.\n",
              withdrawn);
}

// Exercise every admitted direction and whole-metre label through the same
// fake display. No foreground window, real route or physical connection.
static void independent_turns(struct chs_caps caps,const struct chs_bitmap_info& bi) {
  // Verify the stride contract from the C++ display client too. A decoder
  // may include row padding, but an invalid size cannot describe a plane.
  REQUIRE(!f15_instruction_size(F15_INSTRUCTION_WIDTH-1));
  REQUIRE(!f15_instruction_size(F15_INSTRUCTION_MAX_STRIDE+1));
  REQUIRE(f15_instruction_size(F15_INSTRUCTION_MAX_STRIDE)==
          size_t(F15_INSTRUCTION_MAX_STRIDE)*F15_INSTRUCTION_HEIGHT);
  // Keep the low-level producer as a byte oracle for the paired path.
  static f15_maneuver_session route;
  static f15_owner monitor;
  static f15_background explicit_feed, checked_card, centered_card;
  caps.generation=4;
  f15_owner_ticket ticket{};
  uint64_t now=6000;
  REQUIRE(f15_owner_open(&monitor,now,1,1,7));
  REQUIRE(f15_maneuver_open(&route,now,1,1));
  unsigned largest=0,count=0;
  for (unsigned direction:{F15_MANEUVER_LEFT,F15_MANEUVER_RIGHT,
                           F15_MANEUVER_UTURN_LEFT,F15_MANEUVER_UTURN_RIGHT}) {
    const bool right=direction==F15_MANEUVER_RIGHT || direction==F15_MANEUVER_UTURN_RIGHT;
    const bool uturn=direction==F15_MANEUVER_UTURN_LEFT || direction==F15_MANEUVER_UTURN_RIGHT;
    const auto reference=reference_turn(right,uturn);
    for (unsigned m=1500;m>0;--m) {
      f15_maneuver_sample report={{1,1,now,now+2,1,1,F15_MANEUVER_AVAILABLE},
                                  now+1,count+1,direction,m};
      const auto first=f15_maneuver_push(&route,now+3,&report);
      REQUIRE(!first.display.bgra && first.display.event==(count ? F15_READ_CLEAR : F15_READ_NONE));
      REQUIRE(bool(first.display.clear)==bool(count));
      f15_display_status status={{1,1,now+3,now+4,1,1,F15_MANEUVER_AVAILABLE},7,count+1};
      const auto initial=f15_owner_push(&monitor,now+4,&report,&status,&ticket);
      REQUIRE(initial.display.clear && !initial.display.bgra && !ticket.display.route_ms);
      REQUIRE(initial.wake_ms==now+1200 && !ticket.session && !ticket.generation);
      if (count) REQUIRE(lab_withdraw());
      report.status.route_ms+=300;
      report.observed_ms+=300;
      report.status.priority_ms+=300;
      const auto second=f15_maneuver_push(&route,now+303,&report);
      REQUIRE(second.display.expires_ms==now+1500);
      REQUIRE(std::to_string(m)==route.card.digits);
      status.owner.route_ms=now+303;
      status.owner.priority_ms=now+304;
      const auto queued=f15_owner_push(&monitor,now+304,&report,&status,&ticket);
      REQUIRE(queued.wake_ms==now+1500 && !queued.display.bgra && ticket.display.route_ms==now+300);
      REQUIRE(ticket.session==1 && ticket.generation==1 && ticket.display.destination==7);
      // Separate final ownership observation after the simulated queue.
      status.owner.route_ms=now+320;
      status.owner.priority_ms=now+321;
      const auto view=f15_owner_take(&monitor,now+321,&status,ticket);
      REQUIRE(view.display.bgra && view.display.bgra!=second.display.bgra);
      REQUIRE(!std::memcmp(view.display.bgra,second.display.bgra,F15_READ_BYTES));
      const auto live=subscribe_turn(explicit_feed,F15_BG_MANEUVER,caps,bi,count+1,direction,m,now);
      const auto checked=subscribe_turn(checked_card,F15_BG_INSTRUCTION,caps,bi,count+1,direction,m,now);
      const auto centered=subscribe_turn(centered_card,F15_BG_INSTRUCTION,caps,bi,count+1,direction,m,now,true);
      REQUIRE(!std::memcmp(view.display.bgra,live.display.bgra,F15_READ_BYTES));
      REQUIRE(!std::memcmp(view.display.bgra,checked.display.bgra,F15_READ_BYTES));
      REQUIRE(!std::memcmp(view.display.bgra,centered.display.bgra,F15_READ_BYTES));
      largest=std::max(largest,present_turn(centered,now+321,reference));
      ++count;
      now+=500;
    }
  }
  const uint64_t due=now-500+1500;
  f15_maneuver_status status={1,1,due,due,1,1,F15_MANEUVER_AVAILABLE};
  // The consumer clears even when no further source callback is made.
  f15_display_status owner={status,7,count};
  for (auto feed:{&explicit_feed,&checked_card,&centered_card}) {
    f15_background_watch w{};
    w.display=owner;
    w.source=feed==&explicit_feed ? F15_BG_MANEUVER : F15_BG_INSTRUCTION;
    w.binding=27+w.source+unsigned(feed==&centered_card);
    w.app=F15_RX_WAZE;
    w.units=F15_CARD_METRIC;
    if (w.source==F15_BG_INSTRUCTION) {
      w.width=F15_INSTRUCTION_WIDTH;
      w.height=F15_INSTRUCTION_HEIGHT;
      w.dark=1;
    }
    w.target=background_target(caps,bi,4,91,Request::WazeNormal);
    w.bmw=simulated_factory(due);
    const auto retired=f15_background_tick(feed,due,&w);
    REQUIRE(retired.display.event==F15_READ_EXPIRED && retired.display.clear);
    w.display.owner.priority_ms=due+1;
    w.bmw=simulated_factory(due+1);
    w.display.owner.priority=F15_MANEUVER_WARNING;
    REQUIRE(f15_background_tick(feed,due+1,&w).display.event==F15_READ_YIELD);
  }
  const auto expired=f15_owner_tick(&monitor,due,&owner);
  REQUIRE(expired.display.event==F15_READ_EXPIRED && expired.display.clear && lab_withdraw());
  REQUIRE(f15_maneuver_tick(&route,due,&status).display.event==F15_READ_EXPIRED);
  status.priority=F15_MANEUVER_WARNING;
  owner.owner=status;
  REQUIRE(f15_owner_tick(&monitor,due+1,&owner).display.event==F15_READ_YIELD);
  REQUIRE(f15_owner_take(&monitor,due+1,&owner,ticket).display.event==F15_READ_CLOSED);
  const auto handback=f15_maneuver_tick(&route,due+1,&status);
  REQUIRE(handback.display.event==F15_READ_YIELD && handback.display.clear && !handback.display.bgra);
  REQUIRE(count==6000);
  std::printf("%u generated ordinary turns and U-turns matched explicit reports, both card layouts, source artwork and the simulated display, up to %u of %u bytes.\n",
              count,largest,unsigned(MaxPacket));
}

int main(int argc,char** argv){
  if(argc!=3){std::fprintf(stderr,"supply the fixture and result directories via tests/run.py\n");return 2;}
  std::string input=argv[1],out=argv[2];
  lab_caps cap{};
  struct chs_caps caps{};
  struct chs_bitmap_info bi{};
  REQUIRE(!lab_open(&cap,&caps,&bi));
  REQUIRE(cap.selected && !cap.cluster_bitmap && cap.slot_count==2);
  auto config=negotiate(caps,bi,Request::WazeNormal,true);
  REQUIRE(config.state==State::Ready && cap.transport==2);
  Target t=config.target;
  std::printf("%s   %u x %u   HUD only, synthetic endpoint\n",t.family,t.width,t.height);
  auto first=read_frame(input+"/approach.bgra");
  policy_tests(t,first);
  banner_tests(t,first);
  secondary_tests(t,first);
  adapter_tests(caps,bi,first);
  encoder_tests();
  static Adapter session;
  const char* names[]={"approach","near","turn","next","empty"};
  uint64_t now=5000;
  for(unsigned i=0;i<5;i++){
    auto b=read_frame(input+"/"+names[i]+".bgra");
    const Bytes unchanged=b;
    auto frame=view(b,now);
    auto action=session.step(config,&frame,now);
    auto d=action.decision;
    REQUIRE(action.display==CHS_DISPLAY_HUD && action.area==CHS_AREA_MAP);
    REQUIRE(b==unchanged);
    if(i<4) {
      REQUIRE(d.action==Outcome::Present);
      observed o{};
      REQUIRE(lab_submit(action.display,action.area,&action.bitmap,&o)==0);
      REQUIRE(o.type==cap.transport);
      REQUIRE(o.surface==21+(i%2));
      unsigned n=compare(session.pixels(),&o);
      std::printf("%-10s  %5u bytes   surface %u   round trip OK\n",names[i],n,o.surface);
      for(unsigned j=W*66;j<Pixels;j++)if(session.pixels()[j])REQUIRE(false);
    }else{
      REQUIRE(d.action==Outcome::Clear && !action.bitmap.pixels);
      REQUIRE(lab_withdraw());
      for(unsigned j=0;j<Pixels;j++)if(session.pixels()[j])REQUIRE(false);
      std::puts("empty       both image areas cleared");
    }
    save_image(out+"/"+names[i]+".bgra",session.pixels());
    now+=450;
  }
  visible_turns();
  independent_turns(caps,bi);
  stream_tests(config,first,read_frame(input+"/near.bgra"),read_frame(input+"/empty.bgra"));
  REQUIRE(lab_negative_cases()==0);
  for(unsigned scenario=0;scenario<56;scenario++) {
    int code=lab_race_case(scenario);
    if(code) std::fprintf(stderr,"state change %u failed at %d\n",scenario,code);
    REQUIRE(code==0);
  }
  lab_close();
  delayed_visibility(caps,bi);
  for(unsigned scenario=0;scenario<120;scenario++) {
    REQUIRE(lab_new_link()==0);
    int code=lab_mapping_conflict(scenario);
    if(code) std::fprintf(stderr,"mapping conflict %u failed at %d\n",scenario,code);
    REQUIRE(code==0);
  }
  std::puts("120 conflicts with learned bar, text and buffer handles blocked at five stages");
  REQUIRE(lab_saved_mappings()==0);
  std::puts("Saved mappings. 19 conflicting layouts blocked without writes, 6 disjoint remaps passed");
  for(unsigned scenario=0;scenario<13;scenario++) {
    REQUIRE(lab_new_link()==0);
    int code=lab_ack_case(scenario);
    lab_close();
    if(code) std::fprintf(stderr,"reply scenario %u failed at %d\n",scenario,code);
    REQUIRE(code==0);
  }
  for(unsigned scenario=0;scenario<12;scenario++) {
    REQUIRE(lab_new_link()==0);
    int code=lab_guard_case(scenario);
    lab_close();
    if(code) std::fprintf(stderr,"delayed display scenario %u failed at %d\n",scenario,code);
    REQUIRE(code==0);
  }
  for(unsigned scenario=0;scenario<18;scenario++) {
    REQUIRE(lab_new_link()==0);
    int code=lab_identity_case(scenario);
    lab_close();
    if(code) std::fprintf(stderr,"reply identity scenario %u failed at %d\n",scenario,code);
    REQUIRE(code==0);
  }
  for(unsigned scenario=0;scenario<14;scenario++) {
    REQUIRE(lab_new_link()==0);
    int code=lab_disconnect_case(scenario);
    lab_close();
    if(code) std::fprintf(stderr,"disconnect scenario %u failed at %d\n",scenario,code);
    REQUIRE(code==0);
  }
  REQUIRE(lab_close_pending()==0);
  std::puts("13 replies, 12 delayed displays, 18 identity, 56 state, 14 link and 1 close check passed");
  REQUIRE(lab_rr_nbt()==0);
  std::printf("Cross-check: %u/%u images pixel-identical, %u byte-identical to reference\n",tested_images,tested_images,equal_bytes);
  std::printf("F15 lab: %u checks, 0 failed. %u images captured at the fake link.\n",checks,verified_frames);
  return 0;
}
