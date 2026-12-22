// Run the same provider result through a real VehicleEntry and iDriveDeck's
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

struct Menu {
  uint64_t now;
  Entry entry;
  Status status;
  unsigned turns,withdrawals,terminal;
  bool active;

  explicit Menu(bmw::PluginApp& app)
    : now(0),entry(app,now),status(entry,now),turns(0),withdrawals(0),terminal(0),active(false) {
    fake_reset();
    f15_config config=f15_config_init();
    config.submit=writeSetting;
    config.clear_eligible=clearFault;
    CHECK(entry.onInit(1,config));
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
    const f15_read_result& d=r.display;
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

// Drive exact timer boundaries on every platform. Only receiver replies and
// source observations are scripted. The Mac run below uses the real pipes.
struct Script {
  Menu& menu;
  uint64_t& now;
  f15_provider& wire;
  f15_rx_route route;

  Script(Menu& entry,f15_provider& s) : menu(entry),now(entry.now),wire(s),route() {
    now=100;
    route.observed.session=17;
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
  void reply(const void *p,size_t n,unsigned event) {
    const f15_provider_result r=f15_provider_read(&wire,now,static_cast<const uint8_t*>(p),n);
    CHECK(r.display.consumed==n && r.display.event==event);
    menu.receive(r);
  }
  void observe() {
    route.observed.ms=now;
    const f15_rx_screen screen={route.observed,1,F15_RX_NORMAL,1,1,1,1,288,150,286,150,0,0};
    send(f15_provider_observe(&wire,now,&route,&screen));
  }
  void turn() {
    static const uint8_t input[64800]={16},output[F15_READ_BYTES]={208,208,208,255};
    route.observed.ms=++now;
    const f15_rx_frame frame={route.observed,F15_RX_SECONDARY,sizeof input};
    send(f15_provider_frame(&wire,now,&route,&frame,input,sizeof input));
    const uint64_t deadline=f15_provider_deadline(&wire);
    uint8_t head[15]={'b','i','t','m','a','p','\n'};
    for (unsigned i=0;i<8;++i) head[7+i]=uint8_t(deadline>>(56-8*i));
    reply(head,sizeof head,F15_READ_NONE);
    reply(output,sizeof output,F15_READ_BITMAP);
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

Menu *running;
} // namespace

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

int main(int argc,char **argv) {
  bmw::IDispatcher dispatcher;
  bmw::Bundle config,resources;
  bmw::RHMIInterfaceVersion version={1u};
  bmw::PluginApp app(dispatcher,bmw::BasicString<char>("Waze HUD"),1u,0u,version,config,resources);
  Menu menu(app);
  if (argc==1) {
    static f15_provider wire;
    Script(menu,wire).run();
  } else {
    running=&menu;
    CHECK(f15_receiver_test(argc,argv)==0);
    running=0;
    const unsigned expected=!std::strcmp(argv[1],"factory") ? F15_READ_FACTORY :
                            !std::strcmp(argv[1],"yield") ? F15_READ_YIELD : F15_READ_END;
    CHECK(menu.terminal==expected && menu.turns==2 && menu.withdrawals==2);
  }
  menu.close();
  return 0;
}
