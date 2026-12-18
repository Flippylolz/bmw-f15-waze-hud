// Strict C++98 contract test with independent, non-copyable map and parcel
// types. This fake deliberately has no state/parcel registration overload.
#include "f15_vehicle_dispatch.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
unsigned checks;
void check(bool ok,int line) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr,"Vehicle dispatch check failed on line %d\n",line);
    std::exit(1);
  }
}
#define CHECK(x) check(!!(x),__LINE__)

struct App;
enum Kind { Boolean, Number, Nested, Throwing };
struct Map {
  App& app;
  unsigned key;
  bool value;
  Kind kind;
  int result;
  Map(App& owner,unsigned field,bool shown,Kind type,int status)
    : app(owner),key(field),value(shown),kind(type),result(status) {}
 private:
  Map(const Map&);
  Map& operator=(const Map&);
};
struct Parcel {
  Parcel() {}
 private:
  Parcel(const Parcel&);
  Parcel& operator=(const Parcel&);
};
template<class T> struct Delegate {
  void *context;
  bool (*invoke)(void*,const T&);
};
typedef Delegate<Map> MapHandler;
typedef Delegate<Parcel> ActionHandler;

struct App {
  MapHandler visibility;
  ActionHandler actions[42];
  unsigned state,bindings,failAt,extractions,reads,draws;
  std::string labels[100];
  App() : visibility(),actions(),state(0),bindings(0),failAt(0),extractions(0),reads(0),draws(0) {}
  void detach() {
    visibility=MapHandler();
    for (unsigned i=0;i<42;++i) actions[i]=ActionHandler();
  }
  bool show(bool visible,Kind kind=Boolean,unsigned key=23,int result=1) {
    const Map map(*this,key,visible,kind,result);
    return visibility.invoke && visibility.invoke(visibility.context,map);
  }
  bool fire(unsigned id) {
    const Parcel parcel;
    return actions[id].invoke && actions[id].invoke(actions[id].context,parcel);
  }
  void addHandlerWithMap(unsigned screen,unsigned event,const MapHandler& handler) {
    CHECK(!bindings && event==11 && handler.invoke);
    state=screen;
    visibility=handler;
    CHECK(!show(true) && !extractions); // synchronously delivered during setup
    if (++bindings==failAt) throw 1;
  }
  void addHandler(unsigned id,const ActionHandler& handler) {
    CHECK(id==23 || id==29 || id==41);
    CHECK(!actions[id].invoke && handler.invoke);
    actions[id]=handler;
    CHECK(!fire(id) && !show(true) && !extractions);
    if (++bindings==failAt) throw 2;
  }
  void updateModel(unsigned id,const std::string& value) {
    CHECK(id<100);
    labels[id]=value;
    ++draws;
    CHECK(!show(false) && !fire(23) && !fire(41));
  }
};

int extract(const Map& map,unsigned key,bool& out) {
  ++map.app.extractions;
  CHECK(key==23);
  if (map.kind==Throwing) throw 3;
  if (map.kind==Nested) {
    CHECK(!map.app.show(false) && !map.app.fire(23) && !map.app.fire(41));
  }
  if (map.key!=key || map.kind==Number) return 0;
  out=map.value;
  return map.result;
}

extern "C" uint32_t report(void *ctx,f15_report *out) {
  const char sample[]="Engine: 5 codes\nA00100  status 08\nA00200  status 04\n"
                      "A00300  status 01\nA00400  status 08\nA00500  status 04\n";
  const uint32_t quality=f15_decode_deck(sample,sizeof sample-1,out);
  out->session=1;
  out->revision=++static_cast<App*>(ctx)->reads;
  return quality;
}
extern "C" int settings(void *ctx,uint64_t now,f15_settings *out) {
  out->session=out->profile=1;
  out->sequence=++static_cast<App*>(ctx)->reads;
  out->captured_ms=now;
  out->map=F15_MAP3;
  out->flap=F15_OPEN;
  out->sound=F15_SOUND_OFF;
  out->burble=F15_BURBLE_8;
  return 1;
}

typedef f15::VehicleDispatch<App,std::string,Map,Parcel,MapHandler,ActionHandler> Bridge;
struct Fixture {
  App app;
  uint64_t now;
  Bridge bridge;
  f15_config config;
  explicit Fixture(unsigned permission)
    : now(10),bridge(app,now,extract),config(f15_config_init()) {
    config.access=permission;
    config.context=&app;
    config.read_settings=settings;
    config.read_engine=report;
  }
  ~Fixture() { app.detach(); }
};

void engine() {
  Fixture f(F15_READ_ENGINE);
  App& app=f.app;
  Bridge::Entry& entry=f.bridge.entry;
  CHECK(entry.onInit(6,f.config) && !entry.onInit(6,f.config));
  CHECK(app.state==101 && app.bindings==3);
  CHECK(!app.fire(23) && !app.fire(29));
  CHECK(!app.show(true,Boolean,4) && !app.show(true,Number));
  CHECK(!entry.selected() && !app.reads && !app.draws);
  CHECK(app.show(true,Nested) && entry.selected()==6);
  CHECK(app.extractions==3 && !app.reads && app.draws==9);
  for (unsigned i=0;i<42;++i)
    if (i!=23 && i!=29) CHECK(!app.fire(i));
  CHECK(app.fire(23) && app.reads==1 && app.labels[81]=="A00100 Stored");
  CHECK(app.fire(29) && app.reads==1 && app.labels[81]=="A00500 Pending");
  CHECK(app.extractions==3 && app.show(true,Nested));
  CHECK(app.extractions==4 && app.reads==1 && app.labels[81]=="A00500 Pending");
  // Invalid return codes fail even if the extractor has written true.
  const int rejected[]={0,-1,2};
  for (unsigned i=0;i<3;++i) {
    CHECK(!app.show(true,Boolean,23,rejected[i]) && !entry.selected());
    CHECK(!app.fire(23) && !app.fire(29) && app.reads==1);
    CHECK(app.show(true) && app.labels[81].empty());
  }
  CHECK(app.show(false) && !entry.selected() && !app.fire(23));
  CHECK(app.show(true) && entry.deactivate() && !app.fire(23));
  CHECK(entry.onFinalize());
  const unsigned calls=app.extractions;
  CHECK(!app.show(true,Throwing) && !app.fire(23) && !app.fire(29));
  CHECK(app.extractions==calls && app.reads==1);
}

void remainingEntries() {
  const unsigned states[]={105,100,102,103,104};
  const char *labels[]={"No verified guidance","Map 3","Open","Off","8"};
  for (unsigned i=0;i<5;++i) {
    Fixture f(i ? F15_READ_SETTINGS : 0);
    App& app=f.app;
    CHECK(f.bridge.entry.onInit(i+1,f.config));
    CHECK(app.state==states[i] && app.bindings==(i ? 2u : 1u));
    CHECK(!app.fire(41) && app.show(true) && !app.reads && app.draws==1);
    CHECK(!app.fire(23) && !app.fire(29));
    CHECK(app.fire(41)==(i!=0));
    CHECK(app.reads==(i ? 1u : 0u) && app.extractions==1);
    CHECK(app.labels[i ? 49+i : 54]==labels[i]);
    CHECK(f.bridge.entry.guidance(f15::GuidanceActive,f.now+100)==(i==0));
    if (!i) {
      CHECK(f.bridge.entry.repaint() && app.labels[54]=="Waze guidance active");
      f.now+=100;
      CHECK(f.bridge.entry.repaint() && app.labels[54]=="No verified guidance");
    }
    CHECK(app.show(false) && !app.fire(41) && f.bridge.entry.onFinalize());
  }
}

void failures() {
  bool shown=false;
  CHECK(!Bridge::Event().readBool(shown));
  for (unsigned fail=0;fail<=3;++fail) {
    Fixture f(F15_READ_ENGINE);
    App& app=f.app;
    app.failAt=fail;
    Bridge::Entry& entry=f.bridge.entry;
    if (fail) {
      CHECK(!entry.onInit(6,f.config) && app.bindings==fail);
    } else {
      CHECK(entry.onInit(6,f.config) && app.show(true));
      CHECK(!app.show(true,Throwing) && app.extractions==2);
    }
    f15_incident event;
    uint32_t saved=1;
    CHECK(entry.incident(event,saved) && !saved);
    CHECK(event.stage==(fail ? F15_STAGE_SETUP : F15_STAGE_DISPATCH));
    CHECK(event.reason==F15_REASON_EXCEPTION && !entry.selected());
    CHECK(!entry.onInit(6,f.config) && !entry.onFinalize());
    CHECK(!app.show(true) && !app.fire(23) && !app.fire(29));
    CHECK(app.extractions==(fail ? 0u : 2u) && !app.reads);
  }
}
} // namespace

int main() {
  engine();
  remainingEntries();
  failures();
  std::printf("Typed visibility bridge: %u checks passed.\n",checks);
}
