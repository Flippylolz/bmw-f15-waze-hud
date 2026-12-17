// Standalone check against the pinned public iDriveDeck fake HMI only.
// Never link this file to BMW libraries. See docs/DECK_VIEW.md.
#include "f15_deck_session.hpp"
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
             const bmw::Bundle& config,const bmw::Bundle& resources,uint32_t id)
    : bmw::PluginApp(dispatcher,bmw::BasicString<char>("F15 Display"),1u,0u,
                     version,config,resources),clock(10),reads(0),menu(id),session(*this,clock) {}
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

  uint64_t clock;
  unsigned reads;
 private:
  const uint32_t menu;
  f15::DeckSession<bmw::PluginApp,bmw::BasicString<char>,bmw::Parcel,Handler> session;
};

bool visibility(unsigned state,bool visible) {
  bmw::Parcel event(visible);
  return fake_fire(state,11,event);
}

void engineLifecycle(F15Display& display) {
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
  fake_updates.clear();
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
  CHECK(fake_updates.empty() && fake_posts.empty());
  fake_reset();
}

void settingsLifecycle(F15Display& display) {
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
  display.clock+=2000;
  CHECK(display.repaint());
  for (unsigned model=50;model<=53;++model) expect(model,"Unknown");
  CHECK(visibility(104,false) && !display.refresh());
  CHECK(visibility(100,true) && app.onFinalize());
  fake_updates.clear();
  CHECK(!visibility(100,true) && !display.refresh() && !display.repaint());
  CHECK(display.reads==1 && fake_updates.empty() && fake_posts.empty());
  fake_reset();
}
} // namespace

int main() {
  bmw::IDispatcher dispatcher;
  bmw::Bundle configuration,resources;
  bmw::RHMIInterfaceVersion version={1u};
  bmw::PluginApp engineApp(dispatcher,bmw::BasicString<char>("EngineCodes"),
                           1u,0u,version,configuration,resources);
  bmw::PluginApp tuningApp(dispatcher,bmw::BasicString<char>("Bootmod3Suite"),
                           1u,0u,version,configuration,resources);
  engine(engineApp);
  bootmod(tuningApp);
  F15Display diagnostics(dispatcher,version,configuration,resources,F15_ENGINE_CODES);
  F15Display preferences(dispatcher,version,configuration,resources,F15_BOOTMOD3);
  engineLifecycle(diagnostics);
  settingsLifecycle(preferences);
  std::printf("Pinned iDriveDeck fake HMI: %u checks passed.\n",checks);
}
