// Standalone check against the pinned public iDriveDeck fake HMI only.
// Never link this file to BMW libraries. See docs/DECK_VIEW.md.
#include "f15_deck_view.hpp"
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
  std::printf("Pinned iDriveDeck fake HMI: %u checks passed.\n",checks);
}
