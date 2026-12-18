// A dedicated Mac process per local secondary stream. No files are read,
// no service is opened and no vehicle or phone connection is made here.
#include "f15_carplay_host.h"
#include "f15_mac_decoder.h"
#include "f15_player.hpp"
#include "f15_recovery_file.h"
#include <algorithm>
#include <memory>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// This display belongs to the desktop process. None of its capabilities or
// ownership events establish what a head unit or a physical HUD supports.
struct chs {
  bool factory=false;
  unsigned char pixels[f15::FrameBytes]{};
};
namespace {
using namespace f15;

enum : unsigned { Open=1, Observation, FrameData, Cancel, Factory };
enum : size_t { Header=28, Receipt=16, MaxBytes=1u<<20 };
enum : uint64_t { Tick=20, WriteBudget=120, Startup=3000 };

uint64_t time_ms() {
  timespec value{};
  if (clock_gettime(CLOCK_MONOTONIC,&value)) throw F15_STAGE_CLOCK;
  return uint64_t(value.tv_sec)*1000+uint64_t(value.tv_nsec)/1000000;
}

// A slow output owner must not suspend the input deadline indefinitely.
// A short or failed record terminates the whole channel. The owner must
// independently retire its preview on timeout, a partial record or EOF.
void output(const void* data,size_t n,uint64_t limit) {
  const auto* p=static_cast<const uint8_t*>(data);
  while (n) {
    auto now=time_ms();
    if (now>=limit) throw F15_STAGE_OUTPUT;
    pollfd ready{STDOUT_FILENO,POLLOUT,0};
    int r=poll(&ready,1,int(limit-now));
    if (r<0 && errno==EINTR) continue;
    if (r<1 || !(ready.revents&POLLOUT) || time_ms()>=limit) throw F15_STAGE_OUTPUT;
    auto sent=write(STDOUT_FILENO,p,n);
    if (sent<0 && (errno==EINTR || errno==EAGAIN)) continue;
    if (sent<=0) throw F15_STAGE_OUTPUT;
    p+=sent;
    n-=size_t(sent);
  }
}
void line(const char* s,uint64_t limit) { output(s,std::strlen(s),limit); }

struct chs display;
chs_t* open_display(const char*,uint32_t) { return &display; }
void close_display(chs_t* hud) { std::memset(hud->pixels,0,sizeof hud->pixels); }
int events(chs_t* hud,struct chs_event* e) {
  if (!hud->factory) return 0;
  e->type=CHS_EV_FACTORY;
  e->display=CHS_DISPLAY_HUD;
  e->detail=1;
  return 1;
}
int caps(chs_t*,struct chs_caps* c) {
  c->size=sizeof *c;
  c->generation=1;
  std::memcpy(c->family,"bmw-f15-6wa",sizeof "bmw-f15-6wa");
  auto& hud=c->display[CHS_DISPLAY_HUD];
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
  return CHS_OK;
}
int probe(chs_t*,uint8_t,uint8_t,struct chs_bitmap_info* p) {
  p->supported=p->transparency=p->replaces=1;
  p->most_tx=p->slots=2;
  p->native_format=CHS_PIX_ABGR8888;
  p->source=CHS_SRC_PROFILE;
  p->max_picture_bytes=p->max_segment_bytes=MaxPacket;
  p->nominal={0,0,W,H};
  return CHS_OK;
}
int claim(chs_t*,uint8_t,uint8_t,uint8_t,uint32_t) { return CHS_OK; }
int release(chs_t* hud,uint8_t,uint8_t) {
  close_display(hud);
  return CHS_OK;
}
int bitmap(chs_t* hud,uint8_t,uint8_t,const struct chs_bitmap* b) {
  // Private sink. Our adapter always produces one contiguous BGRA image.
  std::memcpy(hud->pixels,b->pixels,sizeof hud->pixels);
  return CHS_OK;
}

uint64_t be(const uint8_t* p,size_t bytes) {
  uint64_t n=0;
  for (size_t i=0;i<bytes;++i) n=(n<<8)|p[i];
  return n;
}
struct Record {
  uint8_t header[Header]{};
  uint8_t data[MaxBytes]{};
  unsigned type=0, flag=0;
  uint64_t session=0, stamp=0;
  size_t size=0;
  bool parse(uint64_t now) {
    type=header[4];
    flag=header[5];
    session=be(header+8,8);
    stamp=be(header+16,8);
    size=size_t(be(header+24,4));
    if (std::memcmp(header,"F15\1",4) || be(header+6,2)!=F15_CP_STREAM ||
        !session || stamp>now || now-stamp>=MaxAgeMs) return false;
    switch (type) {
      case Open: return size==0 && flag>=1 && flag<=4;
      case Observation: return size==Receipt && (flag==1 || flag==2);
      case FrameData: return size<=MaxBytes && flag==F15_CP_SECONDARY;
      case Cancel: case Factory: return !size && !flag;
      default: return false;
    }
  }
};

// The ordered byte stream carries observations and pictures separately.
// Reading a picture never creates a receipt or renews the route.
struct Bench {
  f15_cp_host host=F15_CP_INIT;
  f15_cp_receipt report{};
  Record in;
  uint64_t session=0, started=0, next_tick=0, now=0;
  bool h264=false, ready=false, pixels=false, ask_key=false;
  f15_incident fault{F15_INCIDENT_ABI,F15_AREA_CARPLAY,F15_STAGE_SETUP,F15_REASON_FAILURE,0};
  uint32_t requested=0;

  ~Bench() { f15_cp_close(&host); }

  static int begin(void* ctx,const f15_cp_plan* request) {
    static_cast<Bench*>(ctx)->requested=request->mode;
    return 1;
  }
  static void end(void*,uint64_t) {}
  static void key(void* ctx,uint64_t) { static_cast<Bench*>(ctx)->ask_key=true; }
  static int observed(void* ctx,uint64_t,f15_cp_receipt* out) {
    const auto& s=*static_cast<Bench*>(ctx);
    if (!s.report.session) return F15_CP_PENDING;
    *out=s.report;
    return F15_CP_CONFIRMED;
  }
  void result(uint32_t state) {
    const auto deadline=time_ms()+WriteBudget;
    if (state==F15_CP_REJECTED) {
      uint32_t saved=0;
      f15_cp_incident(&host,&fault,&saved);
      throw fault;
    }
    if (state==F15_CP_READY) {
      ready=true;
      line("ready\n",deadline);
    } else if (state==F15_CP_CLEARED) {
      line("clear\n",deadline);
    } else if (state==F15_CP_SENT) {
      // The decoder can take time. Neither timestamp may be extended by
      // decoding, a blocked consumer, or the arrival of another message.
      auto expires=std::min(report.observed_ms,in.stamp)+MaxAgeMs;
      auto limit=std::min(deadline,expires);
      line("bitmap\n",limit);
      if (pixels) {
        uint8_t expiry[8];
        for (unsigned i=0;i<8;i++) expiry[i]=uint8_t(expires>>((7-i)*8));
        output(expiry,sizeof expiry,limit);
        output(display.pixels,FrameBytes,limit);
      }
    }
    if (ask_key) {
      ask_key=false;
      line("keyframe\n",deadline);
    }
  }
  void start() {
    session=in.session;
    h264=in.flag>2;
    auto c=h264 ? f15_mac_config_init() : f15_cp_config_init();
    c.mode=h264 ? in.flag-2 : in.flag;
    c.session=session;
    c.selected=1;
    c.hud={open_display,close_display,events,caps,probe,claim,release,bitmap};
    c.context=this;
    c.begin=begin;
    c.end=end;
    c.readback=observed;
    if (h264) c.keyframe=key;
    if (!f15_cp_open(&host,&c)) throw F15_STAGE_SETUP;
    result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,nullptr));
    line(requested==F15_CP_WAZE_NORMAL ? "plan normal\n" : "plan full\n",now+WriteBudget);
    next_tick=now+Tick;
  }
  void observation() {
    const auto* p=in.data;
    const f15_cp_layout geometry{uint32_t(be(p+4,2)),uint32_t(be(p+6,2)),
        uint32_t(be(p+8,2)),uint32_t(be(p+10,2)),int16_t(be(p+12,2)),int16_t(be(p+14,2))};
    report={session,in.stamp,F15_CP_STREAM,in.flag,p[2],p[3],p[0],p[1],geometry};
    result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,nullptr));
  }
  void frame() {
    if (h264) {
      const f15_cp_packet packet{session,in.stamp,F15_CP_STREAM,in.flag,in.data,in.size};
      result(f15_cp_unit(&host,now,F15_CP_WAZE_ACTIVE,&packet));
    } else {
      constexpr size_t y=SourceW*H, uv=y/4;
      const f15_cp_frame picture{session,in.stamp,F15_CP_STREAM,in.flag,1,
          {in.data,in.data+y,in.data+y+uv,SourceW,H,SourceW,SourceW/2,y,uv,uv}};
      result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,&picture));
    }
  }

  void tick() {
    now=time_ms();
    if (!session) {
      if (now-started>=Startup) throw F15_STAGE_SOURCE;
    } else if (now>=next_tick || (ready && now-report.observed_ms>=MaxAgeMs)) {
      result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,nullptr));
      next_tick=now+Tick;
    }
  }
  // Sole reader of this pipe. Never use buffered reads or wait indefinitely
  // for the rest of a header or picture. A peer can stall at any byte.
  void take(uint8_t* p,size_t n,bool body=false) {
    for (;;) {
      tick();
      if (body && now-in.stamp>=MaxAgeMs) throw F15_STAGE_INPUT;
      if (!n) return;
      pollfd input{STDIN_FILENO,POLLIN,0};
      int r=poll(&input,1,int(Tick));
      if (!r || (r<0 && errno==EINTR)) continue;
      if (r<0 || !(input.revents&(POLLIN|POLLHUP))) throw F15_STAGE_INPUT;
      auto got=read(STDIN_FILENO,p,n);
      if (got<0 && (errno==EINTR || errno==EAGAIN)) continue;
      if (got<=0) throw F15_STAGE_INPUT;
      p+=got;
      n-=size_t(got);
    }
  }

  void run(bool want_pixels) {
    started=time_ms();
    pixels=want_pixels;
    take(in.header,Header);
    if (!in.parse(now) || in.type!=Open) throw F15_STAGE_INPUT;
    start();
    for (;;) {
      take(in.header,Header);
      if (!in.parse(now) || in.session!=session || in.type==Open) throw F15_STAGE_INPUT;
      if (in.type==FrameData && in.size && (!ready || (!h264 && in.size!=PlanarBytes)))
        throw F15_STAGE_INPUT;
      take(in.data,in.size,true);
      if (in.type==Observation) observation();
      else if (in.type==FrameData && in.size) frame();
      else {
        display.factory=in.type==Factory;
        auto event=display.factory ? F15_CP_WAZE_ACTIVE : F15_CP_INACTIVE;
        result(f15_cp_step(&host,now,event,nullptr));
        line(display.factory ? "factory\n" : "end\n",now+WriteBudget);
        return;
      }
    }
  }
};

void private_pipe(int fd) {
  struct stat st{};
  if (fstat(fd,&st) || !S_ISFIFO(st.st_mode)) throw F15_STAGE_SETUP;
  int flags=fcntl(fd,F_GETFL);
  if (flags<0 || fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) throw F15_STAGE_SETUP;
}
}  // namespace

int main(int argc,char** argv) {
  if (argc==2 && !std::strcmp(argv[1],"--version")) {
    std::puts("f15-receiver 1 " F15_BUILD_ID " macOS bench");
    return 0;
  }
  if (argc!=2 || (std::strcmp(argv[1],"--stream") && std::strcmp(argv[1],"--pixels"))) {
    std::fputs("Usage: f15-receiver --version | --stream | --pixels\n",stderr);
    return 2;
  }
  f15_incident incident{F15_INCIDENT_ABI,F15_AREA_CARPLAY,F15_STAGE_SETUP,F15_REASON_FAILURE,0};
  try {
    std::signal(SIGPIPE,SIG_IGN);
    private_pipe(STDIN_FILENO);
    private_pipe(STDOUT_FILENO);
    std::unique_ptr<Bench> bench(new Bench);
    bench->run(!std::strcmp(argv[1],"--pixels"));
    return 0;
  } catch (const f15_incident& failure) {
    incident=failure;
  } catch (decltype(F15_STAGE_INPUT) stage) {
    incident.stage=stage;
  } catch (...) {
    incident.reason=F15_REASON_EXCEPTION;
  }
  int saved=f15_rescue_file(nullptr,&incident);
  std::fprintf(stderr,"Receiver stopped. %s\n",saved ?
    "Saved .f15-recovery/last-incident.json" : "Recovery log unavailable.");
  return 1;
}
