// Run provider or banner results through a real VehicleEntry and iDriveDeck's
// pinned test double. No BMW libraries or vehicle callbacks are linked.
#include "f15_vehicle_guidance.hpp"
#include "fake_bmw.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace bmw { class Bundle {}; class IDispatcher {}; }

namespace {
typedef bmw::Delegate<bool,const bmw::Parcel&> Handler;
typedef f15::VehicleEntry<bmw::PluginApp,bmw::BasicString<char>,bmw::Parcel,Handler> Entry;
typedef f15::VehicleGuidance<Entry> Status;

void check(bool ok,int line) {
  if (!ok) {
    std::fprintf(stderr,"Provider HMI check failed on line %d\n",line);
    std::exit(1);
  }
}
#define CHECK(x) check(!!(x),__LINE__)

extern "C" int writeSetting(void*,const f15_change*,f15_reply*) { CHECK(false); return 0; }
extern "C" int clearFault(void*,const f15_report*) { CHECK(false); return 0; }

void label(bool active) {
  CHECK(fake_updates.size()==1 && fake_posts.empty());
  const FakeUpdate& row=fake_updates[0];
  CHECK(row.model==54 && row.kind=='s');
  CHECK(row.text==(active ? "Waze guidance active" : "No verified guidance"));
  fake_updates.clear();
}

// The same registered menu entry and clock outlive each private pipe.
struct Session {
  uint64_t& now;
  Entry& entry;
  Status status;
  unsigned turns,withdrawals,terminal;
  bool active;

  Session(Entry& target,uint64_t& clock)
    : now(clock),entry(target),status(entry,now),turns(0),withdrawals(0),terminal(0),active(false) {
    show(true);
  }
  void show(bool visible) {
    bmw::Parcel event(visible);
    CHECK(fake_fire(105,11,event));
    CHECK(entry.selected()==unsigned(visible));
    active=false;
    if (visible) label(false);
    CHECK(fake_updates.empty() && fake_posts.empty());
  }
  void receive(const f15_provider_result& r) {
    CHECK(!terminal && status.accept(r));
    verify(r.display);
  }
  void receive(const f15_read_result& r) {
    CHECK(!terminal && status.accept(r));
    verify(r);
  }
  void verify(const f15_read_result& d) {
    if (d.clear && active) {
      label(false);
      active=false;
      ++withdrawals;
    }
    if (d.event==F15_READ_BITMAP && entry.selected()) {
      CHECK(d.bgra && d.expires_ms>now);
      label(true);
      active=true;
      ++turns;
      bmw::Parcel empty;
      for (unsigned id=10;id<=41;++id) CHECK(!fake_fire(0,id,empty));
    }
    if (f15_read_terminal(d.event)) terminal=d.event;
    CHECK(fake_updates.empty() && fake_posts.empty());
  }
  void close() {
    CHECK(terminal && !active && entry.disconnect());
    show(true);
    CHECK(entry.onFinalize());
    bmw::Parcel late(true);
    CHECK(!fake_fire(105,11,late) && fake_updates.empty() && fake_posts.empty());
    fake_reset();
  }
};

Session *running;
#ifndef F15_BANNER_HMI
// Drive exact timer boundaries on every platform. Only receiver replies and
// source observations are scripted. The Mac run below uses the real pipes.
struct Script {
  Session& menu;
  uint64_t& now;
  f15_provider& wire;
  f15_rx_route route;

  Script(Session& entry,f15_provider& s,uint64_t session) : menu(entry),now(entry.now),wire(s),route() {
    ++now;
    route.observed.session=session;
    route.observed.stream=F15_RX_STREAM;
    route.observed.ms=now;
    route.app=F15_RX_WAZE;
    route.guiding=1;
    send(f15_provider_open(&wire,now,&route,F15_RX_NORMAL,F15_RX_I420));
    const char plan[]="plan normal\n",ready[]="ready\n";
    reply(plan,sizeof plan-1,F15_READ_PLAN_NORMAL);
    observe();
    reply(ready,sizeof ready-1,F15_READ_READY);
  }
  void send(const f15_provider_result& r) {
    CHECK(r.output && r.length);
    menu.receive(r);
    menu.receive(f15_provider_sent(&wire,now,r.length));
  }
  f15_provider_result reply(const void *p,size_t n,unsigned event) {
    const f15_provider_result r=f15_provider_read(&wire,now,static_cast<const uint8_t*>(p),n);
    CHECK(r.display.consumed==n && r.display.event==event);
    if (event==F15_READ_BITMAP)
      CHECK(n==F15_READ_BYTES && r.display.bgra && !std::memcmp(r.display.bgra,p,n));
    menu.receive(r);
    return r;
  }
  void observe() {
    route.observed.ms=now;
    const f15_rx_screen screen={route.observed,1,F15_RX_NORMAL,1,1,1,1,288,150,286,150,0,0};
    send(f15_provider_observe(&wire,now,&route,&screen));
  }
  void beginTurn() {
    static const uint8_t input[64800]={16};
    route.observed.ms=++now;
    const f15_rx_frame frame={route.observed,F15_RX_SECONDARY,sizeof input};
    send(f15_provider_frame(&wire,now,&route,&frame,input,sizeof input));
    const uint64_t deadline=f15_provider_deadline(&wire);
    uint8_t head[15]={'b','i','t','m','a','p','\n'};
    for (unsigned i=0;i<8;++i) head[7+i]=uint8_t(deadline>>(56-8*i));
    reply(head,sizeof head,F15_READ_NONE);
  }
  void turn() {
    static const uint8_t output[F15_READ_BYTES]={208,208,208,255};
    beginTurn();
    reply(output,sizeof output,F15_READ_BITMAP);
  }
  f15_provider_result interrupt() {
    static const uint8_t first[F15_READ_BYTES]={32,64,96,255};
    static uint8_t fragment[F15_READ_BYTES/2];
    std::memset(fragment,128,sizeof fragment);
    beginTurn();
    f15_provider_result late=reply(first,sizeof first,F15_READ_BITMAP);
    // Use the verified fixture for a delayed callback. Provider spans
    // are borrowed only until the next API call.
    CHECK(!late.output && !late.length);
    late.display.bgra=first;
    beginTurn();
    const f15_provider_result partial=reply(fragment,sizeof fragment,F15_READ_NONE);
    CHECK(partial.display.bgra && !std::memcmp(partial.display.bgra,first,sizeof first));
    CHECK(menu.active && menu.turns==1 && !menu.withdrawals && now<late.display.expires_ms);
    const f15_provider_result lost=f15_provider_abort(&wire,F15_READ_EOF);
    CHECK(lost.display.clear && !lost.display.bgra && !lost.display.expires_ms);
    CHECK(!lost.wake_ms && !lost.output && !lost.length && !f15_provider_deadline(&wire));
    menu.receive(lost);
    CHECK(menu.terminal==F15_READ_EOF && !menu.active && menu.withdrawals==1);
    CHECK(menu.entry.disconnect() && !menu.entry.selected());
    return late;
  }
  void run() {
    const uint64_t expiry=now+F15_RX_MAX_AGE_MS;
    turn();
    now=expiry-1;
    observe();
    CHECK(menu.active && f15_provider_deadline(&wire)==expiry);
    ++now;
    reply(0,0,F15_READ_EXPIRED);
    CHECK(!menu.active && menu.withdrawals==1);
    turn();
    menu.show(false);
    turn();
    menu.show(true);
    reply(0,0,F15_READ_NONE);
    CHECK(!menu.active && menu.turns==2);
    turn();
    route.guiding=0;
    const f15_rx_screen screen={route.observed,1,F15_RX_NORMAL,1,1,1,1,288,150,286,150,0,0};
    menu.receive(f15_provider_observe(&wire,now,&route,&screen));
    CHECK(menu.terminal==F15_READ_REVOKED && menu.turns==3 && menu.withdrawals==2);
    CHECK(!menu.status.accept(f15_provider_abort(&wire,F15_READ_EOF)));
  }
};

void reconnect(Entry& entry,uint64_t& now) {
  static f15_provider original,fresh;
  Session previous(entry,now);
  const f15_provider_result late=Script(previous,original,17).interrupt();
  Session current(entry,now);
  Script next(current,fresh,18);
  // The retired callback would still be fresh by time alone. It must not
  // light the new session's label or resurrect either old picture.
  CHECK(now<late.display.expires_ms && !previous.status.accept(late));
  CHECK(fake_updates.empty() && fake_posts.empty());
  const f15_provider_result idle=next.reply(0,0,F15_READ_NONE);
  CHECK(!idle.display.bgra && !idle.display.expires_ms && !current.active);
  next.run();
  current.close();
}

#else
unsigned clears,local_expiry,wire_expiry;
#endif
} // namespace

#ifdef F15_BANNER_HMI
// Only the synthetic banner driver's translation unit redirects its calls
// here. Forward each actual result before returning it to the pixel checks.
int f15_banner_test(int,char**);
extern "C" f15_read_result f15_deck_banner_next(f15_read_state *reader,uint64_t now,
                                                const uint8_t *bytes,size_t size) {
  CHECK(running);
  const f15_read_result r=f15_read_next(reader,now,bytes,size);
  running->now=now;
  running->receive(r);
  if (r.event==F15_READ_CLEAR) ++clears;
  if (r.event==F15_READ_EXPIRED) {
    if (size) ++wire_expiry;
    else ++local_expiry;
  }
  return r;
}
#else
// The synthetic C99 pipe driver keeps ownership of both endpoints. Its
// test-only callback forwards every result synchronously, including writes.
extern "C" int f15_receiver_test(int,char**);
extern "C" void f15_test_hmi(const f15_provider_result *result,uint64_t now) {
  CHECK(running && result);
  // The final turn must have disappeared before the receiver acknowledges
  // shutdown, even if its last display card would still be fresh.
  if (f15_read_terminal(result->display.event))
    CHECK(!running->active && running->withdrawals==2);
  running->now=now;
  running->receive(*result);
}
#endif

int main(int argc,char **argv) {
  bmw::IDispatcher dispatcher;
  bmw::Bundle metadata,resources;
  bmw::RHMIInterfaceVersion version={1u};
  bmw::PluginApp app(dispatcher,bmw::BasicString<char>("Waze HUD"),1u,0u,version,metadata,resources);
  uint64_t now=100;
  Entry entry(app,now);
  fake_reset();
  f15_config config=f15_config_init();
  config.submit=writeSetting;
  config.clear_eligible=clearFault;
  CHECK(entry.onInit(1,config));
#ifdef F15_BANNER_HMI
  Session menu(entry,now);
  running=&menu;
  CHECK(f15_banner_test(argc,argv)==0);
  running=0;
  CHECK(clears==6 && local_expiry==1 && wire_expiry==1);
  CHECK(menu.terminal==F15_READ_FACTORY && menu.turns==5 && menu.withdrawals==5);
  menu.close();
#else
  if (argc==1) {
    reconnect(entry,now);
    std::puts("Waze status cleared on mid-picture EOF and resumed on a fresh route.");
  } else {
    Session menu(entry,now);
    running=&menu;
    CHECK(f15_receiver_test(argc,argv)==0);
    running=0;
    const unsigned expected=!std::strcmp(argv[1],"factory") ? F15_READ_FACTORY :
                            !std::strcmp(argv[1],"yield") ? F15_READ_YIELD : F15_READ_END;
    CHECK(menu.terminal==expected && menu.turns==2 && menu.withdrawals==2);
    menu.close();
  }
#endif
  return 0;
}
