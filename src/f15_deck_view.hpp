// C++98 display adapter for the regular ID6 EngineCodes and Bootmod3 Suite
// pages. Glue only. No plugin factory, framework implementation or vehicle I/O.
#ifndef F15_DECK_VIEW_HPP
#define F15_DECK_VIEW_HPP
#include "f15_host.h"

namespace f15 {

template<class App,class Text,class Parcel,class Handler> class DeckSession;

// The owner supplies the actual HMI, class types and a monotonic millisecond
// clock sample updated on its serial event loop. They must outlive the view.
template<class App,class Text,class Parcel,class Handler>
class DeckView {
 public:
  DeckView(App& hmi,uint64_t& clock)
    : owner(hmi),now(clock),host(),app(0),setup(),saved(0),binding(false) {}
  ~DeckView() { retire(); }

  // Bind once to a dedicated HMI instance. Its dispatcher must release all
  // handlers before this object is destroyed, even on a failed registration.
  bool open(uint32_t id,const f15_config& config) {
    f15_config input;
    if (!prepare(id,config,input)) return false;
    if (input.read_engine) {
      binding=true;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
      try {
#endif
        Handler read={this,&DeckView::readEngine};
        Handler page={this,&DeckView::nextPage};
        owner.addHandler(23u,read);
        owner.addHandler(29u,page);
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
      } catch (...) {
        f15_host_close(&host);
        const f15_incident event={F15_INCIDENT_ABI,F15_AREA_IDRIVE,
                                  F15_STAGE_SETUP,F15_REASON_EXCEPTION,0};
        setup=event;
        saved=f15_rescue_save(input.rescue,&event);
      }
#endif
      binding=false;
      if (setup.version) return false;
    }
    app=id;
    return true;
  }

 private:
  // A session registers its own guarded delegates. Both paths use the same
  // permission checks, provider allowlist and C host.
  friend class DeckSession<App,Text,Parcel,Handler>;
  void retire() {
    app=0;
    f15_host_close(&host);
  }
  bool hasPage() {
    f15_status status;
    return f15_host_view(&host,&status) && status.app;
  }
  bool prepare(uint32_t id,const f15_config& config,f15_config& input) {
    if (binding || setup.version) return false;
    if (id!=F15_ENGINE_CODES && id!=F15_BOOTMOD3) return false;
    const unsigned allowed=id==F15_ENGINE_CODES ? F15_READ_ENGINE : F15_READ_SETTINGS;
    if (config.abi!=F15_HOST_ABI || config.size!=sizeof config || (config.access&~allowed))
      return false;
    // Do not retain providers for another app or any operation that can write.
    input=f15_config_init();
    input.rescue=config.rescue;
    input.context=config.context;
    input.access=config.access;
    if (input.access==F15_READ_ENGINE) input.read_engine=config.read_engine;
    if (input.access==F15_READ_SETTINGS) input.read_settings=config.read_settings;
    return f15_host_open(&host,&input)!=0;
  }

 public:
  // Native HMI navigation is separate from application actions. Synchronise
  // a known visible screen and populate its models without initiating a read.
  bool show(uint32_t state) {
    if (!app) return false;
    if (app==F15_ENGINE_CODES ? state!=101 :
        (state!=100 && (state<102 || state>104))) {
      hide();
      return false;
    }
    return f15_host_action(&host,app,0,10,now,0) && repaint();
  }
  bool hide() { return app && f15_host_back(&host); }
  bool disconnect() { return app && f15_host_disconnect(&host); }
  bool tick() { return app && f15_host_tick(&host,now); }

  // Separate explicit owner request. None of the native map, flap, sound or
  // burble actions is a settings refresh and no such action is registered.
  bool refreshSettings() {
    return app==F15_BOOTMOD3 && f15_host_prompt(&host,F15_REFRESH,0,now) && repaint();
  }
  bool repaint() {
    Frame frame;
    frame.hmi=&owner;
    if (!f15_host_view(&host,&frame.status) || !frame.status.app) return false;
    return f15_host_render(&host,&frame,put)!=0;
  }
  bool incident(f15_incident& out,uint32_t& persisted) {
    if (binding) return false;
    if (!setup.version) return f15_host_incident(&host,&out,&persisted)!=0;
    out=setup;
    persisted=saved;
    return true;
  }

 private:
  DeckView(const DeckView&);
  DeckView& operator=(const DeckView&);
  App& owner;
  const uint64_t& now;
  f15_host host;
  uint32_t app;
  f15_incident setup;
  uint32_t saved;
  bool binding;

  static bool readEngine(void *ctx,const Parcel&) {
    return static_cast<DeckView*>(ctx)->engine(23);
  }
  static bool nextPage(void *ctx,const Parcel&) {
    return static_cast<DeckView*>(ctx)->engine(29);
  }
  bool engine(uint32_t action) {
    return app==F15_ENGINE_CODES && f15_host_action(&host,F15_ENGINE_CODES,101,action,now,0) && repaint();
  }

  struct Frame {
    App *hmi;
    f15_status status;
  };
  static const char *label(uint32_t choice) {
    switch (choice) {
      case F15_AUTO: return "Auto";
      case F15_OPEN: return "Open";
      case F15_CLOSED: return "Closed";
      case F15_SOUND_OFF: case F15_BURBLE_OFF: return "Off";
      case F15_SOUND_ON: return "On";
      case F15_BURBLE_4: return "4";
      case F15_BURBLE_8: return "8";
      case F15_BURBLE_12: return "12";
      default: return "Unknown";
    }
  }
  static void put(void *context,uint32_t model,const char *text) {
    Frame& frame=*static_cast<Frame*>(context);
    frame.hmi->updateModel(model,Text(text));
    if (model==50) {
      // The C host renders the current map. Use the same validated snapshot
      // for all three secondary text models without enabling their controls.
      frame.hmi->updateModel(51u,Text(label(frame.status.flap)));
      frame.hmi->updateModel(52u,Text(label(frame.status.sound)));
      frame.hmi->updateModel(53u,Text(label(frame.status.burble)));
    }
  }
};

} // namespace f15
#endif
