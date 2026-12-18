// Interleave the pinned public iDriveDeck fake HMI with one offline route.
// Never link this file to BMW libraries. See docs/DECK_VIEW.md.
#include "f15_deck_session.hpp"
#include "f15_vehicle_entry.hpp"
#include "f15_vehicle_dispatch.hpp"
#include "deck_route.h"
#include "fake_bmw.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

// The public header forward-declares these types. The fake PluginApp accepts
// references and never inspects them. Use real test objects for their lifetime.
namespace bmw { class Bundle {}; class IDispatcher {}; }

namespace {
typedef bmw::Delegate<bool,const bmw::Parcel&> Handler;
typedef f15::DeckView<bmw::PluginApp,bmw::BasicString<char>,bmw::Parcel,Handler> View;
typedef f15::VehicleEntry<bmw::PluginApp,bmw::BasicString<char>,bmw::Parcel,Handler> Entry;
unsigned checks;
void check(bool passed,int line) {
  ++checks;
  if (!passed) {
    std::fprintf(stderr,"iDriveDeck fake HMI check failed on line %d\n",line);
    std::exit(1);
  }
}
#define CHECK(x) check(!!(x),__LINE__)

extern "C" uint32_t report(void *ctx,f15_report *out) {
  const char sample[]="Engine: 5 codes\nA00100  status 08\nA00200  status 04\n"
                      "A00300  status 01\nA00400  status 08\nA00500  status 04\n";
  const uint32_t quality=f15_decode_deck(sample,sizeof sample-1,out);
  CHECK(quality==F15_REPORT_COMPLETE && out->imported && out->count==5);
  out->session=1;
  out->revision=++*static_cast<unsigned*>(ctx);
  const char label[]="Synthetic example";
  std::memcpy(out->rows[1].description,label,sizeof label);
  return quality;
}

extern "C" int settings(void *ctx,uint64_t now,f15_settings *out) {
  out->session=out->profile=1;
  out->sequence=++*static_cast<unsigned*>(ctx);
  out->captured_ms=now;
  out->map=F15_MAP3;
  out->flap=F15_OPEN;
  out->sound=F15_SOUND_OFF;
  out->burble=F15_BURBLE_8;
  return 1;
}

void expect(unsigned model,const char *label) {
  unsigned found=0;
  for (size_t i=0;i<fake_updates.size();++i) {
    const FakeUpdate& item=fake_updates[i];
    if (item.model==model) {
      CHECK(item.kind=='s' && item.text==label);
      ++found;
    }
  }
  CHECK(found==1);
}

void engine(bmw::PluginApp& app) {
  fake_reset();
  unsigned reads=0;
  uint64_t now=10;
  View view(app,now);
  f15_config config=f15_config_init();
  config.access=F15_READ_ENGINE;
  config.context=&reads;
  config.read_engine=report;
  CHECK(view.open(F15_ENGINE_CODES,config));
  bmw::Parcel event;
  CHECK(!fake_fire(0,23,event));
  CHECK(view.show(101));
  CHECK(!reads && fake_updates.size()==9);
  expect(80,"Read engine codes");
  for (unsigned i=0;i<4;++i) {
    expect(81+i,"");
    expect(91+i,"");
  }
  fake_updates.clear();
  CHECK(!fake_fire(0,10,event));
  CHECK(!fake_fire(0,25,event));
  CHECK(!fake_fire(0,27,event));
  CHECK(!fake_fire(0,29,event));
  CHECK(!fake_fire(101,23,event));
  CHECK(!reads && fake_updates.empty());
  ++now;
  CHECK(fake_fire(0,23,event));
  CHECK(reads==1 && fake_updates.size()==9);
  expect(80,"Engine codes found");
  expect(81,"A00100 Stored");
  expect(82,"A00200 Pending");
  expect(83,"A00300 Active");
  expect(84,"A00400 Stored");
  expect(92,"Synthetic example");
  fake_updates.clear();
  ++now;
  CHECK(fake_fire(0,29,event));
  CHECK(reads==1 && fake_updates.size()==9);
  expect(81,"A00500 Pending");
  for (unsigned i=1;i<4;++i) {
    expect(81+i,"");
    expect(91+i,"");
  }
  fake_updates.clear();
  CHECK(fake_fire(0,29,event));
  expect(81,"A00100 Stored");
  CHECK(!view.show(102));
  CHECK(!fake_fire(0,23,event) && !fake_fire(0,27,event));
  CHECK(reads==1 && fake_posts.empty());
  fake_reset(); // retire the fake dispatcher's borrowed delegates before view
}

void bootmod(bmw::PluginApp& app) {
  fake_reset();
  unsigned reads=0;
  uint64_t now=100;
  View view(app,now);
  f15_config config=f15_config_init();
  config.access=F15_READ_SETTINGS;
  config.context=&reads;
  config.read_settings=settings;
  CHECK(view.open(F15_BOOTMOD3,config));
  CHECK(view.show(100));
  CHECK(!reads && fake_updates.size()==4);
  for (unsigned model=50;model<=53;++model) expect(model,"Unknown");
  bmw::Parcel event;
  CHECK(!fake_fire(100,11,event));
  for (unsigned action=10;action<=33;++action) CHECK(!fake_fire(0,action,event));
  CHECK(!reads);
  fake_updates.clear();
  CHECK(view.refreshSettings());
  CHECK(reads==1 && fake_updates.size()==4);
  expect(50,"Map 3");
  expect(51,"Open");
  expect(52,"Off");
  expect(53,"8");
  CHECK(view.show(103));
  CHECK(view.hide() && !view.refreshSettings());
  CHECK(reads==1 && fake_posts.empty());
  fake_reset();
}
// Original host-only application owner. The fake framework does not deliver
// lifecycle callbacks automatically. Invoke them through the public base.
class F15Display : public bmw::PluginApp {
 public:
  F15Display(bmw::IDispatcher& dispatcher,bmw::RHMIInterfaceVersion version,
             const bmw::Bundle& config,const bmw::Bundle& resources,uint32_t id,uint64_t& now)
    : bmw::PluginApp(dispatcher,bmw::BasicString<char>("F15 Display"),1u,0u,
                     version,config,resources),clock(now),reads(0),menu(id),session(*this,clock) {}
  virtual bool onInit() {
    f15_config config=f15_config_init();
    config.context=&reads;
    config.access=menu==F15_ENGINE_CODES ? F15_READ_ENGINE : F15_READ_SETTINGS;
    config.read_engine=report;
    config.read_settings=settings;
    return session.onInit(menu,config);
  }
  virtual bool deactivate() { return session.deactivate(); }
  virtual bool onFinalize() { return session.onFinalize(); }
  bool refresh() { return session.refreshSettings(); }
  bool repaint() { return session.repaint(); }

  uint64_t& clock;
  unsigned reads;
 private:
  const uint32_t menu;
  f15::DeckSession<bmw::PluginApp,bmw::BasicString<char>,bmw::Parcel,Handler> session;
};

bool visibility(unsigned state,bool visible) {
  bmw::Parcel event(visible);
  return fake_fire(state,11,event);
}

void engineLifecycle(F15Display& display,deck_route *route) {
  fake_reset();
  bmw::PluginApp& app=display;
  bmw::Parcel empty;
  CHECK(app.onInit() && !app.onInit());
  CHECK(!fake_fire(0,23,empty) && !display.reads && fake_updates.empty());
  CHECK(!fake_fire(101,11,empty));
  CHECK(visibility(101,true) && !display.reads);
  expect(80,"Read engine codes");
  ++display.clock;
  CHECK(fake_fire(0,23,empty) && display.reads==1);
  // A read and all prior visibility events must leave navigation unopened.
  deck_counts hud=deck_step(route,display.clock,DECK_OBSERVE);
  CHECK(!hud.opens && !hud.starts && !hud.readbacks && !hud.pictures);
  hud=deck_step(route,display.clock,DECK_START); // independent route owner
  CHECK(hud.opens==1 && hud.starts==1 && !hud.pictures);
  fake_updates.clear();
  ++display.clock;
  hud=deck_step(route,display.clock,DECK_FIRST);
  CHECK(hud.pictures==1 && hud.colour==0xffd0d0d0u && fake_updates.empty());
  CHECK(fake_fire(0,29,empty));
  expect(81,"A00500 Pending");
  fake_updates.clear();
  CHECK(visibility(101,true) && display.reads==1);
  expect(81,"A00500 Pending"); // duplicate show preserves the second page
  fake_updates.clear();
  CHECK(!visibility(102,true) && !fake_fire(0,23,empty));
  CHECK(!fake_fire(0,25,empty) && !fake_fire(0,27,empty));
  CHECK(visibility(101,true) && visibility(102,false));
  CHECK(fake_fire(0,29,empty) && display.reads==1);
  CHECK(visibility(101,false) && !fake_fire(0,23,empty));
  CHECK(visibility(101,true) && app.deactivate());
  CHECK(!fake_fire(0,23,empty) && !display.repaint());
  CHECK(visibility(101,true) && app.onFinalize());
  fake_updates.clear();
  CHECK(!visibility(101,true) && !fake_fire(0,23,empty) && !fake_fire(0,29,empty));
  CHECK(!app.onInit() && !app.onFinalize() && display.reads==1);
  const deck_counts after=deck_step(route,display.clock,DECK_OBSERVE);
  CHECK(after.readbacks==hud.readbacks && after.pictures==1 && !after.releases && !after.ends);
  CHECK(fake_updates.empty() && fake_posts.empty());
  fake_reset();
}

void settingsLifecycle(F15Display& display,deck_route *route) {
  fake_reset();
  bmw::PluginApp& app=display;
  bmw::Parcel empty;
  CHECK(app.onInit() && !display.refresh());
  CHECK(visibility(100,true) && visibility(102,true) && visibility(100,false));
  CHECK(visibility(103,true) && visibility(104,true) && !display.reads);
  for (unsigned id=21;id<=33;++id) CHECK(!fake_fire(0,id,empty));
  fake_updates.clear();
  CHECK(display.refresh() && display.reads==1);
  expect(50,"Map 3");
  expect(51,"Open");
  expect(52,"Off");
  expect(53,"8");
  fake_updates.clear();
  // The settings snapshot and first card share a capture time. Hiding
  // the app must leave the shorter HUD expiry timer running independently.
  CHECK(visibility(104,false) && !display.refresh());
  const uint64_t captured=display.clock;
  display.clock=captured+1199;
  deck_counts hud=deck_step(route,display.clock,DECK_IDLE);
  CHECK(hud.pictures==1 && !hud.releases && !hud.ends);
  ++display.clock;
  hud=deck_step(route,display.clock,DECK_EXPIRE);
  CHECK(hud.releases==1 && !hud.ends && fake_updates.empty());
  ++display.clock;
  hud=deck_step(route,display.clock,DECK_NEXT);
  CHECK(hud.pictures==2 && hud.colour==0xfff4f4f4u && fake_updates.empty());
  display.clock=captured+1999;
  CHECK(visibility(104,true) && display.reads==1);
  expect(50,"Map 3"); // 1,999 ms, still current
  fake_updates.clear();
  ++display.clock;
  CHECK(display.repaint());
  for (unsigned model=50;model<=53;++model) expect(model,"Unknown");
  fake_updates.clear();
  ++display.clock;
  hud=deck_step(route,display.clock,DECK_FACTORY);
  CHECK(hud.pictures==2 && hud.releases==1 && hud.ends==1 && hud.closes==1);
  CHECK(fake_updates.empty() && display.repaint() && display.reads==1);
  expect(50,"Unknown");
  CHECK(visibility(104,false) && !display.refresh());
  CHECK(visibility(100,true) && app.onFinalize());
  fake_updates.clear();
  CHECK(!visibility(100,true) && !display.refresh() && !display.repaint());
  ++display.clock;
  const deck_counts after=deck_step(route,display.clock,DECK_LATE);
  CHECK(after.readbacks==hud.readbacks && after.pictures==2 && after.releases==1);
  CHECK(display.reads==1 && fake_updates.empty() && fake_posts.empty());
  fake_reset();
}

// The pinned fake ignores addHandlerWithMap. Check the public signatures and
// that a Parcel cannot substitute for a map. No SDK map is decoded here.
typedef bmw::Map<unsigned,bmw::Variant> VisibilityMap;
typedef bmw::Delegate<bool,const VisibilityMap&> MapHandler;
typedef f15::VehicleDispatch<bmw::PluginApp,bmw::BasicString<char>,VisibilityMap,
                             bmw::Parcel,MapHandler,Handler> Mapped;
int noExtractor(const VisibilityMap&,unsigned,bool&) {
  CHECK(false);
  return 0;
}
void mappedDeclarations(bmw::PluginApp& app) {
  fake_reset();
  uint64_t now=10;
  Mapped bridge(app,now,noExtractor);
  unsigned reads=0;
  f15_config config=f15_config_init();
  config.context=&reads;
  config.access=F15_READ_ENGINE;
  config.read_engine=report;
  CHECK(bridge.entry.onInit(6,config));
  bmw::Parcel empty;
  CHECK(!visibility(101,true) && !bridge.entry.selected());
  CHECK(!fake_fire(0,23,empty) && !fake_fire(0,29,empty));
  CHECK(!reads && fake_updates.empty() && fake_posts.empty());
  CHECK(bridge.entry.onFinalize());
  fake_reset();
}

// Each experimental entry owns a separate dispatcher. This exercises the
// public fake's delegate ABI, without assuming registration in BMW's menu.
struct EntryCase {
  unsigned feature,state,access,model;
  const char *initial,*updated;
};

void guidanceLabels(Entry& entry,uint64_t& now) {
  CHECK(!entry.guidance(f15::GuidanceActive,now));
  CHECK(!entry.guidance(f15::GuidanceActive,now+1201));
  CHECK(!entry.guidance(f15::GuidanceFactory,now+1));
  CHECK(!entry.guidance(f15::GuidanceOff,now+1));
  CHECK(entry.guidance(f15::GuidanceActive,now+1200));
  fake_updates.clear();
  now+=1199;
  CHECK(entry.repaint() && fake_updates.size()==1);
  expect(54,"Waze guidance active");
  fake_updates.clear();
  ++now; // Exclusive deadline, even when no new status arrives.
  CHECK(entry.repaint() && fake_updates.size()==1);
  expect(54,"No verified guidance");
  CHECK(entry.guidance(f15::GuidanceActive,now+100));
  CHECK(entry.guidance(f15::GuidanceFactory,0));
  fake_updates.clear();
  CHECK(entry.repaint() && fake_updates.size()==1);
  expect(54,"BMW navigation active");
  CHECK(entry.guidance(f15::GuidanceOff,0));
  fake_updates.clear();
  CHECK(entry.repaint() && fake_updates.size()==1);
  expect(54,"No verified guidance");

  // A rollback invalidates the displayed status and requires a fresh show.
  ++now;
  CHECK(entry.guidance(f15::GuidanceActive,now+100) && entry.repaint());
  --now;
  CHECK(!entry.guidance(f15::GuidanceActive,now+100));
  CHECK(!entry.selected() && !entry.repaint());
  ++now;
  fake_updates.clear();
  CHECK(visibility(105,true) && entry.selected()==1 && fake_updates.size()==1);
  expect(54,"No verified guidance");
}

void vehicleEntry(const EntryCase& test,unsigned extraAccess=0) {
  fake_reset();
  bmw::IDispatcher dispatcher;
  bmw::Bundle configuration,resources;
  bmw::RHMIInterfaceVersion version={1u};
  bmw::PluginApp app(dispatcher,bmw::BasicString<char>("F15 Display"),
                     1u,0u,version,configuration,resources);
  uint64_t now=10;
  Entry entry(app,now);
  unsigned reads=0;
  f15_config config=f15_config_init();
  config.access=test.access|extraAccess;
  config.context=&reads;
  if (config.access&F15_READ_ENGINE) config.read_engine=report;
  if (config.access&F15_READ_SETTINGS) config.read_settings=settings;
  const unsigned rows=test.access==F15_READ_ENGINE ? 9 : 1;
  bmw::Parcel empty;
  if (extraAccess) {
    CHECK(!entry.onInit(test.feature,config) && !entry.selected());
    CHECK(!visibility(test.state,true) && !fake_fire(0,23,empty) && !fake_fire(0,41,empty));
    CHECK(!reads && fake_updates.empty() && fake_posts.empty());
    fake_reset();
    return;
  }
  CHECK(entry.onInit(test.feature,config) && !entry.selected());
  CHECK(!entry.guidance(f15::GuidanceActive,now+100));
  CHECK(!entry.repaint() && !fake_fire(test.state,11,empty));
  CHECK(!fake_fire(0,23,empty) && !fake_fire(0,41,empty));
  for (unsigned state=100;state<=105;++state)
    if (state!=test.state) CHECK(!visibility(state,true));
  CHECK(!entry.selected() && !reads && fake_updates.empty());
  CHECK(visibility(test.state,true) && entry.selected()==test.feature);
  CHECK(fake_updates.size()==rows);
  expect(test.model,test.initial);
  if (test.access==F15_READ_ENGINE) {
    for (unsigned i=0;i<4;++i) {
      expect(81+i,"");
      expect(91+i,"");
    }
  }
  fake_updates.clear();
  CHECK(entry.repaint() && fake_updates.size()==rows);
  expect(test.model,test.initial);
  fake_updates.clear();
  CHECK(visibility(test.state,false) && !entry.selected());
  CHECK(!entry.guidance(f15::GuidanceFactory,0));
  CHECK(!fake_fire(0,23,empty) && !fake_fire(0,41,empty));
  CHECK(visibility(test.state,true) && entry.selected()==test.feature);
  CHECK(!reads && fake_updates.size()==rows);
  fake_updates.clear();
  CHECK(!visibility(test.state==105 ? 100 : 105,true));
  CHECK(entry.selected()==test.feature);
  for (unsigned action=10;action<=33;++action) {
    if (test.access==F15_READ_ENGINE && (action==23 || action==29)) continue;
    CHECK(!fake_fire(0,action,empty));
  }
  CHECK(!fake_fire(test.state,23,empty) && !fake_fire(test.state,29,empty));
  CHECK(!fake_fire(test.state,41,empty));
  if (test.access!=F15_READ_SETTINGS) CHECK(!fake_fire(0,41,empty));
  CHECK(!reads && fake_updates.empty());
  ++now;
  if (!test.access) {
    guidanceLabels(entry,now);
  } else {
    CHECK(!entry.guidance(f15::GuidanceActive,now+100));
    CHECK(fake_fire(0,test.access==F15_READ_ENGINE ? 23 : 41,empty));
    CHECK(reads==1 && fake_updates.size()==rows);
    expect(test.model,test.updated);
    if (test.access==F15_READ_ENGINE) {
      expect(81,"A00100 Stored");
      expect(92,"Synthetic example");
      fake_updates.clear();
      CHECK(fake_fire(0,29,empty) && fake_updates.size()==9);
      expect(81,"A00500 Pending");
      for (unsigned i=1;i<4;++i) {
        expect(81+i,"");
        expect(91+i,"");
      }
    } else {
      fake_updates.clear();
      now+=1999;
      CHECK(entry.repaint() && fake_updates.size()==1);
      expect(test.model,test.updated);
      fake_updates.clear();
      ++now;
      CHECK(entry.repaint() && fake_updates.size()==1);
      expect(test.model,test.initial);
    }
  }
  fake_updates.clear();
  CHECK(entry.deactivate() && !entry.selected() && !entry.repaint());
  CHECK(!entry.guidance(f15::GuidanceActive,now+100));
  CHECK(!fake_fire(0,23,empty) && !fake_fire(0,29,empty) && !fake_fire(0,41,empty));
  CHECK(fake_updates.empty() && visibility(test.state,true));
  CHECK(entry.selected()==test.feature && entry.onFinalize() && !entry.selected());
  fake_updates.clear();
  CHECK(!visibility(test.state,true) && !entry.repaint());
  CHECK(!fake_fire(0,23,empty) && !fake_fire(0,29,empty) && !fake_fire(0,41,empty));
  CHECK(!entry.guidance(f15::GuidanceActive,now+100));
  CHECK(reads==(test.access ? 1u : 0u) && fake_updates.empty() && fake_posts.empty());
  fake_reset();
}
} // namespace

extern "C" void deck_replay(deck_route *route) {
  bmw::IDispatcher dispatcher;
  bmw::Bundle configuration,resources;
  bmw::RHMIInterfaceVersion version={1u};
  bmw::PluginApp engineApp(dispatcher,bmw::BasicString<char>("EngineCodes"),
                           1u,0u,version,configuration,resources);
  bmw::PluginApp tuningApp(dispatcher,bmw::BasicString<char>("Bootmod3Suite"),
                           1u,0u,version,configuration,resources);
  engine(engineApp);
  bootmod(tuningApp);
  uint64_t now=10;
  F15Display diagnostics(dispatcher,version,configuration,resources,F15_ENGINE_CODES,now);
  F15Display preferences(dispatcher,version,configuration,resources,F15_BOOTMOD3,now);
  engineLifecycle(diagnostics,route);
  // The fake dispatcher uses a global handler table. Retire the first
  // app's delegates before binding a second app to the same clock.
  settingsLifecycle(preferences,route);
  std::printf("Pinned iDriveDeck fake HMI: %u checks passed.\n",checks);
  const unsigned previous=checks;
  const EntryCase entries[]={
    {1,105,0,54,"No verified guidance",0},
    {2,100,F15_READ_SETTINGS,50,"Unknown","Map 3"},
    {3,102,F15_READ_SETTINGS,51,"Unknown","Open"},
    {4,103,F15_READ_SETTINGS,52,"Unknown","Off"},
    {5,104,F15_READ_SETTINGS,53,"Unknown","8"},
    {6,101,F15_READ_ENGINE,80,"Read engine codes","Engine codes found"}
  };
  for (size_t i=0;i<sizeof entries/sizeof entries[0];++i) {
    const EntryCase& test=entries[i];
    vehicleEntry(test);
    if (test.access!=F15_READ_ENGINE) vehicleEntry(test,F15_READ_ENGINE);
    if (test.access!=F15_READ_SETTINGS) vehicleEntry(test,F15_READ_SETTINGS);
    vehicleEntry(test,F15_CHANGE_SETTINGS);
    vehicleEntry(test,F15_CLEAR_ENGINE);
  }
  std::printf("Six independent display entries: %u checks passed.\n",checks-previous);
  mappedDeclarations(engineApp);
}

// A second independent route. The entry receives only the accepted card's
// absolute expiry. The test owns the player timer and explicit factory event.
extern "C" void deck_guidance_replay(deck_route *route) {
  const unsigned previous=checks;
  fake_reset();
  bmw::IDispatcher dispatcher;
  bmw::Bundle configuration,resources;
  bmw::RHMIInterfaceVersion version={1u};
  bmw::PluginApp app(dispatcher,bmw::BasicString<char>("Waze HUD"),
                     1u,0u,version,configuration,resources);
  uint64_t now=10;
  Entry entry(app,now);
  CHECK(entry.onInit(1,f15_config_init()) && visibility(105,true));
  expect(54,"No verified guidance");
  CHECK(deck_step(route,now,DECK_START).starts==1 && !deck_guidance_expires_ms(route,now));
  ++now;
  const deck_counts first=deck_step(route,now,DECK_FIRST);
  const uint64_t deadline=deck_guidance_expires_ms(route,now);
  CHECK(first.pictures==1 && deadline==now+1200);
  fake_updates.clear();
  CHECK(entry.guidance(f15::GuidanceActive,deadline) && entry.repaint());
  expect(54,"Waze guidance active");
  CHECK(entry.deactivate() && !entry.selected());
  const deck_counts closed=deck_step(route,now,DECK_OBSERVE);
  CHECK(closed.pictures==1 && closed.readbacks==first.readbacks && !closed.releases && !closed.ends);

  // Reopening one millisecond before expiry cannot buy another 1,200 ms.
  now=deadline-1;
  const deck_counts idle=deck_step(route,now,DECK_IDLE);
  CHECK(idle.pictures==1 && !idle.ends && !idle.releases);
  fake_updates.clear();
  CHECK(visibility(105,true));
  expect(54,"No verified guidance");
  fake_updates.clear();
  const uint64_t reopened=deck_guidance_expires_ms(route,now);
  CHECK(reopened==deadline && entry.guidance(f15::GuidanceActive,reopened) && entry.repaint());
  expect(54,"Waze guidance active");
  ++now;
  fake_updates.clear();
  CHECK(!deck_guidance_expires_ms(route,now) && entry.repaint());
  expect(54,"No verified guidance");
  const deck_counts expired=deck_step(route,now,DECK_EXPIRE);
  CHECK(expired.releases==1 && !expired.ends && !deck_guidance_expires_ms(route,now));

  ++now;
  CHECK(deck_step(route,now,DECK_NEXT).pictures==2);
  const uint64_t second=deck_guidance_expires_ms(route,now);
  fake_updates.clear();
  CHECK(second==now+1200 && entry.guidance(f15::GuidanceActive,second) && entry.repaint());
  expect(54,"Waze guidance active");
  ++now;
  const deck_counts factory=deck_step(route,now,DECK_FACTORY);
  CHECK(factory.ends==1 && factory.releases==1 && !deck_guidance_expires_ms(route,now));
  // Only the explicit factory event identifies BMW navigation. A missing
  // deadline alone also covers a blank, error or expired picture.
  fake_updates.clear();
  CHECK(entry.guidance(f15::GuidanceFactory,0) && entry.repaint());
  expect(54,"BMW navigation active");
  CHECK(entry.onFinalize());
  ++now;
  fake_updates.clear();
  const deck_counts late=deck_step(route,now,DECK_LATE);
  CHECK(late.pictures==2 && late.readbacks==factory.readbacks && !deck_guidance_expires_ms(route,now));
  CHECK(!visibility(105,true) && fake_updates.empty() && fake_posts.empty());
  fake_reset();
  std::printf("Waze guidance entry: %u checks passed.\n",checks-previous);
}
