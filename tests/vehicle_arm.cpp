// Freestanding ARM caller with synthetic map, action and text callbacks.
#include "f15_vehicle_dispatch.hpp"

#if __cplusplus != 199711L || defined(__EXCEPTIONS) || defined(__GXX_RTTI)
#error "Compile this caller as C++98 without exceptions or RTTI."
#endif

namespace vehicle_arm {
struct Text {
  const char *value;
  explicit Text(const char *s) : value(s) {}
};
struct Map { bool visible; };
struct Parcel {};
template<class T> struct Delegate {
  void *context;
  bool (*invoke)(void *,const T&);
  bool send(const T& event) const { return invoke && invoke(context,event); }
};
typedef Delegate<Parcel> Handler;
struct Dispatcher {
  Delegate<Map> focus;
  Handler actions[42];
  unsigned state,draws,reads,model;
  const char *expected;
  bool matched;
  void addHandler(unsigned id,const Handler& handler) {
    if (id<42) actions[id]=handler;
  }
  void addHandlerWithMap(unsigned page,unsigned event,const Delegate<Map>& handler) {
    if (event==11) { state=page; focus=handler; }
  }
  void updateModel(unsigned id,const Text& text) {
    if (draws++) return; // Engine codes also has eight detail models.
    const char *a=expected,*b=text.value;
    while (*a && *a==*b) { ++a; ++b; }
    matched=id==model && *a==*b;
  }
  bool hiddenAction() const {
    return actions[23].send(Parcel()) || actions[29].send(Parcel()) || actions[41].send(Parcel());
  }
};
typedef f15::VehicleDispatch<Dispatcher,Text,Map,Parcel,Delegate<Map>,Handler> Bridge;

typedef char check_target[sizeof(void*)==4 && sizeof(size_t)==4 ? 1 : -1];
typedef char check_handler[sizeof(Handler)==8 && offsetof(Handler,invoke)==4 ? 1 : -1];
typedef char check_config[F15_HOST_ABI==2 && sizeof(f15_config)==48 ? 1 : -1];
typedef char check_storage[offsetof(f15_host,storage)==8 && sizeof(f15_host)==16392 ? 1 : -1];

int extract(const Map& event,unsigned key,bool& out) {
  out=event.visible;
  return key==23;
}
extern "C" int arm_settings(void *ctx,uint64_t now,f15_settings *out) {
  out->sequence=++static_cast<Dispatcher*>(ctx)->reads;
  out->session=out->profile=1;
  out->captured_ms=now;
  out->map=F15_MAP3;
  out->flap=F15_OPEN;
  out->sound=F15_SOUND_OFF;
  out->burble=F15_BURBLE_8;
  return 1;
}
extern "C" uint32_t arm_report(void *ctx,f15_report *out) {
  out->revision=++static_cast<Dispatcher*>(ctx)->reads;
  out->session=1;
  out->count=0;
  return F15_REPORT_COMPLETE;
}

bool check(unsigned feature,unsigned state,unsigned model,const char *label) {
  Dispatcher app=Dispatcher();
  uint64_t now=10;
  Bridge bridge(app,now,extract);
  Bridge::Entry& entry=bridge.entry;
  const bool waze=feature==1,engine=feature==6;
  const unsigned rows=engine ? 9 : 1;
  f15_config config=f15_config_init();
  config.context=&app;
  config.access=waze ? 0 : engine ? F15_READ_ENGINE : F15_READ_SETTINGS;
  config.read_engine=arm_report;
  config.read_settings=arm_settings;
  const Map show={true},back={false};
  app.model=model;
  app.expected=waze ? "No verified guidance" : engine ? "Read engine codes" : "Unknown";
  if (!entry.onInit(feature,config) || app.state!=state || app.hiddenAction() ||
      app.draws || !app.focus.send(show) || entry.selected()!=feature || app.reads ||
      !app.matched || app.draws!=rows) return false;
  app.draws=0;
  app.expected=label;
  ++now;
  if (waze) {
    if (!entry.guidance(f15::GuidanceActive,now+100) || !entry.repaint()) return false;
  } else if (!app.actions[engine ? 23 : 41].send(Parcel())) return false;
  if (!app.matched || app.draws!=rows || !app.focus.send(back) || entry.selected() ||
      app.hiddenAction() || entry.repaint() || !entry.onFinalize() || app.focus.send(show) ||
      app.hiddenAction() || app.reads!=(waze ? 0u : 1u)) return false;
  app=Dispatcher(); // retire borrowed handlers before the bridge goes away
  return true;
}
}

namespace f15 {
template class VehicleEntry<vehicle_arm::Bridge,vehicle_arm::Text,
                            vehicle_arm::Bridge::Event,vehicle_arm::Bridge::Handler>;
}

extern "C" int f15_vehicle_arm_check(void) {
  using vehicle_arm::check;
  return check(1,105,54,"Waze guidance active") && check(2,100,50,"Map 3") &&
         check(3,102,51,"Open") && check(4,103,52,"Off") && check(5,104,53,"8") &&
         check(6,101,80,"No engine codes reported");
}
