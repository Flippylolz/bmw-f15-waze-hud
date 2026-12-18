// One independent, read-only My Vehicle root. This is a portable dispatcher
// adapter for the proposed XML, not an installed app or a connector assignment.
#ifndef F15_VEHICLE_ENTRY_HPP
#define F15_VEHICLE_ENTRY_HPP
#include "f15_host.h"
#include "f15_vehicle_routes.h"

namespace f15 {

enum Guidance { GuidanceOff, GuidanceActive, GuidanceFactory };
enum { GuidanceLifetimeMs=1200 };

// The owner supplies a serialized event loop and a monotonic millisecond clock.
// Use one dispatcher per instance. Detach handlers before destruction, including
// after partial registration. No event starts navigation or changes the car.
template<class App,class Text,class Parcel,class Handler>
class VehicleEntry {
 public:
  VehicleEntry(App& app,uint64_t& clock)
    : owner(app),now(clock),host(),route(0),rescue(),last(),saved(0),
      source(GuidanceOff),deadline(0),started(false),busy(false),visible(false) {}
  ~VehicleEntry() { f15_host_close(&host); }

  bool onInit(uint32_t feature,const f15_config& config) {
    if (started) return false;
    started=true;
    Guard lock(busy);
    const f15_vehicle_route *item=f15_vehicle_find(feature);
    if (!item || config.abi!=F15_HOST_ABI || config.size!=sizeof config) return false;
    const uint32_t allowed=item->app==F15_ENGINE_CODES ? F15_READ_ENGINE :
                           item->app==F15_BOOTMOD3 ? F15_READ_SETTINGS : 0;
    if (config.access && config.access!=allowed) return false;
    f15_config input=f15_config_init();
    input.rescue=rescue=config.rescue;
    input.context=config.context;
    input.access=config.access;
    if (input.access==F15_READ_SETTINGS) input.read_settings=config.read_settings;
    if (input.access==F15_READ_ENGINE) input.read_engine=config.read_engine;
    // A fresh host with our own validated configuration. Never retain writers.
    f15_host_open(&host,&input);
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    try {
#endif
      Handler focus={this,&VehicleEntry::visibility};
      owner.addHandler(item->state,11u,focus);
      if (input.read_settings) {
        Handler refresh={this,&VehicleEntry::refresh};
        owner.addHandler(41u,refresh);
      }
      if (input.read_engine) {
        Handler read={this,&VehicleEntry::read};
        Handler page={this,&VehicleEntry::next};
        owner.addHandler(23u,read);
        owner.addHandler(29u,page);
      }
      route=item;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      fault(F15_STAGE_SETUP);
    }
#endif
    return route!=0;
  }

  uint32_t selected() const { return visible ? route->feature : 0; }
  bool deactivate() {
    if (!route || busy) return false;
    hide();
    return true;
  }
  bool disconnect() {
    if (!deactivate()) return false;
    return f15_host_disconnect(&host)!=0;
  }
  bool onFinalize() {
    if (!route || busy) return false;
    stop();
    return true;
  }
  bool repaint() { return dispatch(Paint,0); }

  // The guidance owner supplies an independently verified status only. An
  // active status carries its original absolute expiry, never a renewed lease.
  bool guidance(uint32_t status,uint64_t expires_ms) {
    return dispatch(Navigation,0,status,expires_ms);
  }
  bool incident(f15_incident& out,uint32_t& persisted) {
    if (busy) return false;
    if (route) return f15_host_incident(&host,&out,&persisted)!=0;
    if (!last.version) return false;
    out=last;
    persisted=saved;
    return true;
  }

 private:
  VehicleEntry(const VehicleEntry&);
  VehicleEntry& operator=(const VehicleEntry&);
  struct Guard {
    bool& active;
    explicit Guard(bool& flag) : active(flag) { active=true; }
    ~Guard() { active=false; }
  };
  enum Request { Visibility, Paint, Navigation, Refresh, Read, Next };
  App& owner;
  const uint64_t& now;
  f15_host host;
  const f15_vehicle_route *route;
  f15_rescue rescue;
  f15_incident last;
  uint32_t saved,source;
  uint64_t deadline;
  bool started,busy,visible;

  static bool visibility(void *p,const Parcel& event) {
    return static_cast<VehicleEntry*>(p)->dispatch(Visibility,&event);
  }
  static bool refresh(void *p,const Parcel&) {
    return static_cast<VehicleEntry*>(p)->dispatch(Refresh,0);
  }
  static bool read(void *p,const Parcel&) {
    return static_cast<VehicleEntry*>(p)->dispatch(Read,0);
  }
  static bool next(void *p,const Parcel&) {
    return static_cast<VehicleEntry*>(p)->dispatch(Next,0);
  }
  static void put(void *context,uint32_t model,const char *label) {
    static_cast<App*>(context)->updateModel(model,Text(label));
  }

  bool dispatch(Request request,const Parcel *event,uint32_t status=0,uint64_t expires=0) {
    if (!route || busy) return false;
    Guard lock(busy);
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    uint32_t stage=F15_STAGE_DISPATCH;
    try {
#endif
      if (request==Visibility) {
        bool show=false;
        const bool valid=event->readBool(show);
        if (!valid || !show) {
          hide();
          return valid;
        }
      } else if (!visible) return false;

      const uint64_t stamp=now;
      const int valid=request==Visibility && route->app
        ? f15_host_show_readonly(&host,route->app,route->state,stamp)
        : f15_host_tick(&host,stamp);
      if (!valid) {
        hide();
        return false;
      }
      visible=true;
      if (request==Navigation) return setGuidance(status,stamp,expires);
      if (!route->app) {
        if (stamp>=deadline && source==GuidanceActive) source=GuidanceOff;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
        stage=F15_STAGE_RENDER;
#endif
        owner.updateModel(route->model,Text(source==GuidanceActive ? "Waze guidance active" :
            source==GuidanceFactory ? "BMW navigation active" : "No verified guidance"));
        return true;
      }
      bool ok=true;
      if (request==Refresh) ok=f15_host_prompt(&host,F15_REFRESH,0,stamp)!=0;
      if (request==Read || request==Next)
        ok=f15_host_action(&host,route->app,route->state,request==Read ? 23u : 29u,stamp,0)!=0;
      if (ok) ok=f15_host_render(&host,&owner,put)!=0;
      // The C host records and isolates provider and model exceptions itself.
      if (!ok && f15_host_incident(&host,&last,&saved) && last.reason==F15_REASON_EXCEPTION)
        stop();
      return ok;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      fault(stage);
      return false;
    }
#endif
  }

  bool setGuidance(uint32_t status,uint64_t stamp,uint64_t expires) {
    if (route->app) return false;
    source=GuidanceOff;
    deadline=0;
    if (status==GuidanceActive) {
      if (expires<=stamp || expires-stamp>GuidanceLifetimeMs) return false;
    } else if (status>GuidanceFactory || expires) return false;
    source=status;
    deadline=expires;
    return true;
  }
  void hide() {
    visible=false;
    source=GuidanceOff;
    deadline=0;
    f15_host_back(&host);
  }
  void stop() {
    visible=false;
    route=0;
    f15_host_incident(&host,&last,&saved);
    f15_host_close(&host);
    rescue=f15_rescue();
  }
  void fault(uint32_t stage) {
    const f15_rescue sink=rescue;
    stop();
    const f15_incident event={F15_INCIDENT_ABI,F15_AREA_IDRIVE,stage,F15_REASON_EXCEPTION,0};
    last=event;
    saved=f15_rescue_save(sink,&event);
  }
};

} // namespace f15
#endif
