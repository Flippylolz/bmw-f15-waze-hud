// One dedicated Mac process per local source. No files are read, no
// service is opened and no vehicle or phone connection is made here.
#include "f15_carplay_host.h"
#include "f15_card_stream.h"
#include "f15_bench_hud.hpp"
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

namespace {
using namespace f15;

enum : unsigned { Open=1, Observation, FrameData, Cancel, Factory, Preempted };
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
chs_t* open_display(const char*,uint32_t) {
  display.reset();
  return &display;
}

uint64_t be(const uint8_t* p,size_t bytes) {
  uint64_t n=0;
  for (size_t i=0;i<bytes;++i) n=(n<<8)|p[i];
  return n;
}

// Both sources have the same sink and bounded pipe I/O. Only a *complete*
// emission counts towards a healthy supervised close.
struct Pipe {
  uint64_t started=0, now=0;
  bool published=false;
  virtual void tick()=0;

  void bitmap(const uint8_t* bgra,uint64_t expires,uint64_t deadline) {
    const auto limit=std::min(deadline,expires);
    line("bitmap\n",limit);
    if (bgra) {
      uint8_t expiry[8];
      for (unsigned i=0;i<8;i++) expiry[i]=uint8_t(expires>>((7-i)*8));
      output(expiry,sizeof expiry,limit);
      output(bgra,F15_READ_BYTES,limit);
    }
    published=true;
  }

  // Sole reader of this pipe. Never use buffered reads or wait indefinitely
  // for the rest of a header or picture. A peer can stall at any byte.
  void take(uint8_t* p,size_t n,uint64_t oldest=0) {
    for (;;) {
      tick();
      if (oldest && !f15_rx_fresh(now,oldest)) throw F15_STAGE_INPUT;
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
protected:
  ~Pipe()=default;
};

// A visible banner is not a secondary stream. One caller supplies both
// the observations and their tightly packed picture via private pipes.
// Rebuild each prefix with the SDK to reject noncanonical fields, stale
// evidence and malformed geometry *before* accepting a picture body.
struct Banner final : Pipe {
  f15_card card{};
  uint64_t session=0;
  uint8_t picture[F15_CARD_PAYLOAD];

  ~Banner() { f15_card_stop(&card,F15_READ_IO_ERROR); }

  void tick() override {
    now=time_ms();
    if (now-started>=Startup) throw F15_STAGE_SOURCE;
    if (!session) return;
    const auto result=f15_card_tick(&card,now).display;
    if (f15_read_terminal(result.event)) throw F15_STAGE_CLOCK;
    if (result.event==F15_READ_EXPIRED) line("expired\n",now+WriteBudget);
  }

  void run(uint32_t units=0) {
    started=time_ms();
    line(units==F15_CARD_METRIC ? "listening metric 1\n" :
         units==F15_CARD_IMPERIAL ? "listening imperial 1\n" : "listening banner 1\n",
         started+WriteBudget);
    for (;;) {
      uint8_t p[F15_CARD_HEADER];
      take(p,sizeof p);
      if (!session) {
        session=be(p+8,8);
        const int opened=units ? f15_card_open_units(&card,session,units) : f15_card_open(&card,session);
        if (!opened) throw F15_STAGE_INPUT;
      }
      f15_rx_prefix canonical;
      if (p[5]!=1) {
        static const uint32_t events[]={F15_READ_END,F15_READ_FACTORY,F15_READ_YIELD,F15_READ_REVOKED};
        static const char* const words[]={"end\n","factory\n","yield\n","revoked\n"};
        if (p[5]<2 || p[5]>5) throw F15_STAGE_INPUT;
        const auto i=p[5]-2;
        f15_card_finish(&canonical,session,events[i]);
        if (std::memcmp(p,canonical.data,sizeof p)) throw F15_STAGE_INPUT;
        f15_card_stop(&card,events[i]);
        line(words[i],now+WriteBudget);
        return;
      }
      const f15_card_frame frame{session,be(p+16,8),be(p+24,8),uint32_t(p[6]&1),
          uint32_t((p[6]>>1)&1),uint32_t((p[6]>>2)&1),uint32_t(be(p+32,2)),
          uint32_t(be(p+34,2)),uint32_t(be(p+36,4))};
      if (!f15_card_picture(&canonical,now,&frame) || std::memcmp(p,canonical.data,sizeof p) ||
          !f15_card_advances(&card,&frame))
        throw F15_STAGE_INPUT;
      take(picture,sizeof picture,canonical.oldest_ms);
      const auto result=f15_card_push(&card,now,&frame,picture,sizeof picture).display;
      std::memset(picture,0,sizeof picture);
      if (f15_read_terminal(result.event)) throw F15_STAGE_RENDER;
      started=time_ms();
      if (result.event==F15_READ_BITMAP) bitmap(result.bgra,result.expires_ms,started+WriteBudget);
      else line("clear\n",started+WriteBudget);
    }
  }
};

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
        !session || !stamp || stamp>now || now-stamp>=MaxAgeMs) return false;
    switch (type) {
      case Open: return size==0 && flag>=1 && flag<=4;
      case Observation: return size==Receipt && (flag==1 || flag==2);
      case FrameData: return size<=MaxBytes && flag==F15_CP_SECONDARY;
      case Cancel: case Factory: case Preempted: return !size && !flag;
      default: return false;
    }
  }
};

// Optional second-screen agreement. Keep only the normalized output of a
// complete secondary card, never a decoder pointer or a centre-screen map.
// A fresh screen and route observation must intervene between pictures.
// This proves pixel agreement only. Permission and priority remain external.
struct PicturePair {
  uint64_t latest=0, until=0;
  uint8_t expected[FrameBytes]{};

  ~PicturePair() { discard(); }

  bool discard() {
    const bool had=until!=0;
    until=0;
    std::memset(expected,0,sizeof expected);
    return had;
  }

  uint32_t observe(uint64_t now,uint64_t observed,uint64_t captured,const uint8_t* pixels) {
    if (captured<=latest) return F15_CP_WAITING;
    const bool renewed=observed>latest && observed<=captured;
    latest=captured;
    if (!pixels || !renewed || captured>now || !f15_rx_fresh(now,observed) ||
        observed>UINT64_MAX-MaxAgeMs) {
      discard();
      return F15_CP_CLEARED;
    }
    const bool agrees=now<until && !std::memcmp(expected,pixels,sizeof expected);
    std::memcpy(expected,pixels,sizeof expected);
    until=observed+MaxAgeMs;
    return agrees ? F15_CP_SENT : F15_CP_CLEARED;
  }
};

// The ordered byte stream carries observations and pictures separately.
// Reading a picture never creates a receipt or renews the route.
struct Bench final : Pipe {
  f15_cp_host host=F15_CP_INIT;
  std::unique_ptr<PicturePair> pair;
  f15_cp_receipt report{};
  Record in;
  uint64_t session=0, next_tick=0;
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
  void result(uint32_t state,bool from_frame=false) {
    const auto deadline=time_ms()+WriteBudget;
    if (state==F15_CP_REJECTED) {
      uint32_t saved=0;
      f15_cp_incident(&host,&fault,&saved);
      throw fault;
    }
    if (pair) {
      if (from_frame) {
        const auto first_expires=pair->until;
        state=pair->observe(time_ms(),report.observed_ms,in.stamp,
                            state==F15_CP_SENT ? display.pixels : nullptr);
        // A preemption during the comparison can outlive the first sample.
        // In that case the new picture may only seed a later pair.
        if (state==F15_CP_SENT && time_ms()>=first_expires) state=F15_CP_CLEARED;
      } else if (state==F15_CP_SENT) {
        // A retry or a timer has no new capture time to compare.
        throw F15_STAGE_RENDER;
      } else if (state==F15_CP_CLEARED && !pair->discard()) {
        state=F15_CP_WAITING;
      }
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
      static_assert(size_t(FrameBytes)==F15_READ_BYTES,"inconsistent sink size");
      bitmap(pixels ? display.pixels : nullptr,expires,deadline);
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
    c.hud={open_display,chs::close,chs::poll,chs::caps,chs::probe,chs::claim,chs::release,chs::bitmap};
    c.context=this;
    c.begin=begin;
    c.end=end;
    c.readback=observed;
    if (h264) c.keyframe=key;
    if (!f15_cp_open(&host,&c)) throw F15_STAGE_SETUP;
    result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,nullptr));
    // The output budget starts when the reply is ready. Initializing a cold
    // host must never extend the original observation's freshness deadline.
    line(requested==F15_CP_WAZE_NORMAL ? "plan normal\n" : "plan full\n",
         std::min(time_ms()+WriteBudget,in.stamp+MaxAgeMs));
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
      result(f15_cp_unit(&host,now,F15_CP_WAZE_ACTIVE,&packet),true);
    } else {
      constexpr size_t y=SourceW*H, uv=y/4;
      const f15_cp_frame picture{session,in.stamp,F15_CP_STREAM,in.flag,1,
          {in.data,in.data+y,in.data+y+uv,SourceW,H,SourceW,SourceW/2,y,uv,uv}};
      result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,&picture),true);
    }
  }

  void tick() override {
    now=time_ms();
    if (pair && pair->until && now>=pair->until) {
      pair->discard();
      line("clear\n",now+WriteBudget);
    }
    if (!session) {
      if (now-started>=Startup) throw F15_STAGE_SOURCE;
    } else if (now>=next_tick || (ready && now-report.observed_ms>=MaxAgeMs)) {
      result(f15_cp_step(&host,now,F15_CP_WAZE_ACTIVE,nullptr));
      next_tick=now+Tick;
    }
  }
  void finish() {
    const char* reply="end\n";
    const bool competing=in.type==Factory || in.type==Preempted;
    if (competing) {
      display.takeover(in.type==Factory);
      reply=in.type==Factory ? "factory\n" : "yield\n";
    }
    auto route=competing ? F15_CP_WAZE_ACTIVE : F15_CP_INACTIVE;
    result(f15_cp_step(&host,now,route,nullptr));
    // Decoder shutdown can block before the reply exists. Hand back
    // ownership first. Bound the write by both the normal output budget
    // and the original terminal event, even after a slow shutdown.
    line(reply,std::min(time_ms()+WriteBudget,in.stamp+MaxAgeMs));
  }

  void run(bool want_pixels,bool announce) {
    started=time_ms();
    pixels=want_pixels;
    if (announce) line(pair ? "listening paired 1\n" : "listening 1\n",started+WriteBudget);
    take(in.header,Header);
    if (!in.parse(now) || in.type!=Open) throw F15_STAGE_INPUT;
    start();
    for (;;) {
      take(in.header,Header);
      if (!in.parse(now) || in.session!=session || in.type==Open) throw F15_STAGE_INPUT;
      if (in.type==FrameData && in.size && (!ready || (!h264 && in.size!=PlanarBytes)))
        throw F15_STAGE_INPUT;
      take(in.data,in.size,in.stamp);
      if (in.type==Observation) observation();
      else if (in.type==FrameData && in.size) frame();
      else {
        finish();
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
  const bool supervised=argc==4 && !std::strcmp(argv[3],"--supervised");
  const uint32_t units=argc>=3 && !std::strcmp(argv[1],"--banner-metric") ? F15_CARD_METRIC :
                       argc>=3 && !std::strcmp(argv[1],"--banner-imperial") ? F15_CARD_IMPERIAL : 0;
  const bool banner=argc>=3 && (units || !std::strcmp(argv[1],"--banner"));
  const bool paired=argc>=3 && !std::strcmp(argv[1],"--paired");
  if ((argc!=2 && ((argc!=3 && !supervised) || std::strcmp(argv[2],"--announce"))) ||
      (!banner && !paired && std::strcmp(argv[1],"--stream") && std::strcmp(argv[1],"--pixels"))) {
    std::fputs("Usage: f15-receiver --version | (--stream | --pixels) [--announce] | (--banner[-metric|-imperial] | --paired) --announce\n",stderr);
    return 2;
  }
  f15_incident incident{F15_INCIDENT_ABI,F15_AREA_CARPLAY,F15_STAGE_SETUP,F15_REASON_FAILURE,0};
  try {
    std::signal(SIGPIPE,SIG_IGN);
    private_pipe(STDIN_FILENO);
    private_pipe(STDOUT_FILENO);
    if (banner) {
      std::unique_ptr<Banner> owner(new Banner);
      owner->run(units);
      return supervised && !owner->published ? 3 : 0;
    }
    std::unique_ptr<Bench> bench(new Bench);
    if (paired) bench->pair.reset(new PicturePair);
    bench->run(paired || !std::strcmp(argv[1],"--pixels"),argc>=3);
    // A valid no-picture handback is neutral for the managed launch
    // counter. Keep both the original pipe protocol and old CLI exit codes.
    return supervised && !bench->published ? 3 : 0;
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
