// Deterministic system-call failures, including a stalled output owner.
// The normal integration suite uses actual pipes and the unmodified library.
#include "f15_carplay_host.h"
#include "f15_card_stream.h"
#include "f15_recovery_file.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <poll.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {
int clock_error, read_wait, write_wait, input_poll, output_poll, setup_error;
uint64_t ms, clock_increment;
bool refuse_open, refuse_save;
f15_rx_prefix synthetic{};
f15_incident logged;
int simulated_clock(clockid_t id,timespec* t) {
  assert(id==CLOCK_MONOTONIC);
  if (clock_error==2) throw 0;
  t->tv_sec=time_t(ms/1000);
  t->tv_nsec=long(ms%1000)*1000000;
  ms+=clock_increment;
  return clock_error;
}
int simulated_poll(pollfd* p,nfds_t count,int timeout) {
  assert(count==1 && timeout>=0 && timeout<=120);
  int& option=p->fd==STDIN_FILENO ? input_poll : output_poll;
  const auto status=option;
  option=0;
  p->revents=p->events;
  if (status==1) { errno=EINTR; return -1; }
  if (status==2) { errno=EIO; return -1; }
  if (status==3) p->revents=POLLERR;
  if (status==4) return 0;
  if (status==5) ms+=timeout;
  return 1;
}
ssize_t simulate_io(int& option,size_t n) {
  const int status=option;
  option=0;
  if (status==1) { errno=EINTR; return -1; }
  if (status==2) { errno=EAGAIN; return -1; }
  if (status==3) { errno=EIO; return -1; }
  if (status==4) return 0;
  return ssize_t(std::min<size_t>(n,3));
}
ssize_t simulated_read(int fd,void* dest,size_t n) {
  assert(fd==STDIN_FILENO);
  std::memset(dest,0,n);
  if (synthetic.size) {
    if (n==F15_CARD_HEADER) std::memcpy(dest,synthetic.data,n);
    else assert(n==F15_CARD_PAYLOAD);
    return ssize_t(n);
  }
  return simulate_io(read_wait,n);
}
ssize_t simulated_write(int fd,const void*,size_t n) {
  assert(fd==STDOUT_FILENO);
  return simulate_io(write_wait,n);
}
int simulated_stat(int,struct stat* st) {
  st->st_mode=setup_error==2 ? S_IFREG : S_IFIFO;
  return setup_error==1 ? -1 : 0;
}
int simulated_flags(int,int how,...) { return setup_error==(how==F_GETFL ? 3 : 4) ? -1 : 0; }
int simulated_save(void*,const f15_incident* log) {
  logged=*log;
  return !refuse_save;
}
int simulated_open(f15_cp_host* s,const f15_cp_config* c) {
  return refuse_open ? 0 : f15_cp_open(s,c);
}
f15_provider_result simulated_render_failure(f15_card* card,uint64_t now,const f15_card_frame* frame,
                                             const uint8_t*,size_t len) {
  assert(now==ms && frame->captured_ms==ms && len==F15_CARD_PAYLOAD);
  return f15_card_stop(card,F15_READ_IO_ERROR);
}
}
#define clock_gettime simulated_clock
#define poll simulated_poll
#define read simulated_read
#define write simulated_write
#define fstat simulated_stat
#define fcntl simulated_flags
#define f15_rescue_file simulated_save
#define f15_cp_open simulated_open
#define f15_card_push simulated_render_failure
#define main receiver_entry
#include "../tools/receiver.cpp"
#undef main
#undef f15_card_push
#undef f15_cp_open
#undef f15_rescue_file
#undef fcntl
#undef fstat
#undef write
#undef read
#undef poll
#undef clock_gettime

namespace {
template<typename F>
void fails(F action,int stage) {
  try {
    action();
    assert(false);
  } catch (decltype(F15_STAGE_INPUT) fault) {
    assert(fault==stage);
  }
}
void boundaries() {
  std::unique_ptr<Bench> s(new Bench);
  auto put=[] { line("record\n",ms+60); };
  auto get=[&] { s->take(s->in.header,Header); };
  for (auto v:{1,2}) {
    read_wait=write_wait=v;
    get();
    put();
  }
  input_poll=output_poll=1;
  get();
  put();
  input_poll=4;
  get();
  for (auto v:{2,3}) {
    input_poll=output_poll=v;
    fails(get,F15_STAGE_INPUT);
    fails(put,F15_STAGE_OUTPUT);
  }
  for (auto v:{3,4}) {
    read_wait=write_wait=v;
    fails(get,F15_STAGE_INPUT);
    fails(put,F15_STAGE_OUTPUT);
  }
  output_poll=4;
  fails(put,F15_STAGE_OUTPUT);
  output_poll=5;
  fails(put,F15_STAGE_OUTPUT);
  fails([]{ line("overdue\n",ms); },F15_STAGE_OUTPUT);
  ms=Startup;
  fails(get,F15_STAGE_SOURCE);
  refuse_open=true;
  s->in.session=1;
  s->in.flag=1;
  fails([&]{ s->start(); },F15_STAGE_SETUP);
  refuse_open=false;
  Bench::key(s.get(),1);
  s->result(F15_CP_WAITING);
  assert(!s->ask_key);
  s->now=ms=0;
  s->start();
  s->report={1,0,F15_CP_STREAM,F15_CP_WAZE_NORMAL,1,CHS_DISPLAY_HUD,F15_CP_SECONDARY,
             F15_CP_TOP_ALIGNED,{288,150,286,150,0,0}};
  s->result(f15_cp_step(&s->host,0,F15_CP_WAZE_ACTIVE,nullptr));
  assert(s->ready);
  ms=MaxAgeMs-1;
  s->tick();
  assert(s->next_tick>MaxAgeMs);
  // An old image must not be sent even after a successful decode.
  s->in.stamp=0;
  ++ms;
  fails([&]{ s->result(F15_CP_SENT); },F15_STAGE_OUTPUT);
  // Expire the report between regular ticks. A fresh observation must
  // never reopen an expired route.
  try {
    s->tick();
    assert(false);
  } catch (const f15_incident& failure) {
    assert(failure.stage==F15_STAGE_SOURCE && failure.reason==F15_REASON_UNVERIFIED);
  }
  std::unique_ptr<Bench> incomplete(new Bench);
  incomplete->in.stamp=1;
  ++ms;
  fails([&]{incomplete->take(incomplete->in.data,1,incomplete->in.stamp);},F15_STAGE_INPUT);
  ms=0;
}

void banner_failures() {
  // An exception reported by the reader is a rendering fault. It may
  // never qualify a managed start, even with a well-formed prefix.
  std::unique_ptr<Banner> owner(new Banner);
  ms=1234;
  const f15_card_frame frame{8,ms,ms,1,1,1,1440,540,5760};
  assert(f15_card_picture(&synthetic,ms,&frame));
  fails([&]{owner->run();},F15_STAGE_RENDER);
  assert(!owner->published);
  synthetic={};
  // Roll back the clock within an active session. Refuse to treat the
  // disappearance of its previous deadline as a successful handback.
  assert(f15_card_open(&owner->card,8));
  ++ms;
  owner->tick();
  --ms;
  fails([&]{owner->tick();},F15_STAGE_CLOCK);
  assert(!owner->published);
  ms=0;
}

void initial_plan() {
  // Simulate descheduling between consuming Open and preparing the reply.
  // A slow but fresh route can start. At the exact expiry it cannot.
  for (const uint64_t delay:{uint64_t(WriteBudget+1),uint64_t(MaxAgeMs)}) {
    std::unique_ptr<Bench> s(new Bench);
    s->now=s->in.stamp=1;
    s->in.flag=1;
    s->in.session=8;
    ms=s->now+delay;
    if (delay<MaxAgeMs) s->start();
    else fails([&]{ s->start(); },F15_STAGE_OUTPUT);
  }
  ms=0;
}

void delayed_handback() {
  // Time held by decoder teardown or descheduling is not time spent
  // writing the reply. Never accept a reply past the original event.
  for (const auto kind:{Cancel,Factory,Preempted}) {
    for (const uint64_t delay:{uint64_t(WriteBudget+1),uint64_t(MaxAgeMs-1),uint64_t(MaxAgeMs)}) {
      for (const bool blocked:{false,true}) {
        std::unique_ptr<Bench> s(new Bench);
        s->now=ms=s->in.stamp=1;
        s->in.flag=1;
        s->in.session=8;
        s->start();
        const uint8_t view[Receipt]={1,1,1,1,1,32,0,150,1,30,0,150,0,0,0,0};
        std::memcpy(s->in.data,view,Receipt);
        s->observation();
        assert(s->ready);
        s->in.type=kind;
        s->in.flag=0;
        s->now=s->in.stamp=++ms;
        ms+=delay;
        if (blocked) output_poll=5;
        if (blocked || delay>=MaxAgeMs) fails([&]{ s->finish(); },F15_STAGE_OUTPUT);
        else s->finish();
        const uint64_t elapsed=blocked ? std::min(delay+WriteBudget,uint64_t(MaxAgeMs)) : delay;
        assert(ms==s->in.stamp+elapsed && !s->published);
        output_poll=0;
      }
    }
  }
  ms=0;
}

void interrupted_picture() {
  // Force a write failure after a successful conversion. A decoder success
  // cannot make a partially delivered preview valid.
  std::unique_ptr<Bench> s(new Bench);
  auto& r=s->in;
  const uint8_t open[Header]={'F','1','5',1,Open,1,0,111,0,0,0,0,0,0,0,9};
  std::memcpy(r.header,open,Header);
  assert(!r.parse(ms));
  r.header[23]=1;
  s->now=ms=1;
  assert(r.parse(ms));
  s->start();
  const uint8_t view[Receipt]={1,1,1,1,1,32,0,150,1,30,0,150,0,0,0,0};
  std::memcpy(r.data,view,Receipt);
  s->observation();
  assert(s->ready);
  s->pixels=true;
  r.stamp=s->now=++ms;
  std::memset(r.data,160,SourceW*H);
  std::memset(r.data,0,SourceW*40);
  std::memset(r.data+SourceW*H,128,SourceW*H/2);
  for (int y=10;y<22;++y) {
    std::memset(r.data+y*SourceW+30,208,8);
    std::memset(r.data+y*SourceW+92,208,6);
    std::memset(r.data+y*SourceW+105,208,5);
  }
  write_wait=3;
  fails([&]{ s->frame(); },F15_STAGE_OUTPUT);
  // Exercise cleanup even when a test host catches its sink failure.
  r.stamp=s->now=++ms;
  std::memset(r.data,160,SourceW*H);
  s->frame();
  for (auto v:display.pixels) assert(v==0);
}

void exact_pairs() {
  std::unique_ptr<PicturePair> proof(new PicturePair);
  static uint8_t sample[FrameBytes];
  sample[0]=255;
  assert(proof->observe(3,1,2,sample)==F15_CP_CLEARED);
  assert(proof->observe(4,3,2,sample)==F15_CP_WAITING);
  assert(proof->observe(5,1,4,sample)==F15_CP_CLEARED); // stale receipt
  assert(proof->observe(7,7,6,sample)==F15_CP_CLEARED); // captured before the observation
  assert(proof->observe(9,8,9,sample)==F15_CP_CLEARED);
  assert(proof->observe(10,10,11,sample)==F15_CP_CLEARED); // future picture
  assert(proof->observe(1212,12,13,sample)==F15_CP_CLEARED); // stale after decode
  assert(!proof->until);
  assert(proof->observe(1220,1218,1219,sample)==F15_CP_CLEARED);
  assert(proof->observe(2418,2416,2417,sample)==F15_CP_CLEARED); // previous just expired
  assert(proof->observe(2421,2419,2420,sample)==F15_CP_SENT);
  sample[FrameBytes-1]^=1;
  assert(proof->observe(2424,2422,2423,sample)==F15_CP_CLEARED);
  assert(proof->observe(2427,2425,2426,sample)==F15_CP_SENT);
  assert(proof->observe(2430,2428,2429,nullptr)==F15_CP_CLEARED);
  assert(proof->observe(2433,2431,2432,sample)==F15_CP_CLEARED);
  assert(proof->observe(UINT64_MAX,UINT64_MAX-1,UINT64_MAX,sample)==F15_CP_CLEARED);
  for(auto pixel:proof->expected) assert(!pixel);

  std::unique_ptr<Bench> s(new Bench);
  s->pair=std::move(proof);
  fails([&]{ s->result(F15_CP_SENT); },F15_STAGE_RENDER);
  s->result(F15_CP_CLEARED);
  s->pair->until=25;
  s->result(F15_CP_CLEARED);
  assert(!s->pair->until);
  s->pair->until=1500;
  s->started=ms=1499;
  s->tick();
  assert(s->pair->until==1500);
  ms=1500;
  s->tick();
  assert(!s->pair->until);
  s->pair->latest=0;
  s->report.observed_ms=1500;
  s->in.stamp=1501;
  ms=1501;
  s->result(F15_CP_SENT,true);
  assert(s->pair->until==2700 && !s->published);
  // Receive at 2698, start comparing at 2699, finish on the old boundary.
  s->report.observed_ms=2697;
  s->in.stamp=2698;
  ms=2698;
  clock_increment=1;
  s->result(F15_CP_SENT,true);
  clock_increment=0;
  assert(s->pair->until==3897 && !s->published);
  ms=0;
}

void check_ownership() {
  // The actual command uses an in-memory policy with no transport.
  struct chs& c=display;
  for (const bool factory:{false,true}) {
    c.reset();
    assert(c.result.owner[c.HUD][c.MAP].level==255);
    auto* p=&c;
    chs::claim(p,c.HUD,c.MAP,CHS_KIND_BITMAP,0);
    assert(!c.result.owner[c.HUD][c.MAP].session);
    static uint32_t src[Pixels];
    src[13]=0xffffffffu;
    struct chs_bitmap b{};
    b.pixels=src;
    assert(chs::bitmap(p,c.HUD,c.MAP,&b)==CHS_OK);
    assert(c.pending.type==CHS_EV_OWNED && c.result.owner[c.HUD][c.MAP].session==c.Preview);
    assert(c.pixels[52]==255);
    c.takeover(factory);
    assert(c.pending.type==(factory ? CHS_EV_FACTORY : CHS_EV_PREEMPTED));
    auto who=c.result.owner[c.HUD][c.MAP];
    assert(who.session==0 && who.why==(factory ? ARB_WHY_FACTORY : ARB_WHY_COVERED));
    if (!factory) assert(c.result.owner[c.HUD][c.GUIDE].session==c.Other);
    // A picture arriving after the priority decision must stay invisible.
    assert(chs::bitmap(p,c.HUD,c.MAP,&b)==CHS_E_NOT_ALLOWED);
    for (auto v:c.pixels) assert(!v);
    chs::close(p);
    assert(!c.result.owner[c.HUD][c.MAP].session);
    if (factory) assert(c.result.owner[c.HUD][c.MAP].why==ARB_WHY_FACTORY);
    else assert(c.result.owner[c.HUD][c.GUIDE].session==c.Other);
  }
}
}

int main() {
  boundaries();
  banner_failures();
  initial_plan();
  delayed_handback();
  interrupted_picture();
  exact_pairs();
  check_ownership();
  char app[]="f15-receiver", option[]="--stream", other[]="--invalid";
  char *args[]={app,option,nullptr};
  assert(receiver_entry(1,args)==2);
  args[1]=other;
  assert(receiver_entry(2,args)==2);
  args[1]=option;
  for (auto e:{1,2,3,4}) {
    setup_error=e;
    assert(receiver_entry(2,args)==1 && logged.stage==F15_STAGE_SETUP);
  }
  setup_error=0;
  clock_error=1;
  assert(receiver_entry(2,args)==1 && logged.stage==F15_STAGE_CLOCK);
  clock_error=2;
  refuse_save=true;
  assert(receiver_entry(2,args)==1 && logged.reason==F15_REASON_EXCEPTION);
  std::puts("Receiver faults: bounded I/O, deadline, flags, clock and recovery failures passed.");
}
