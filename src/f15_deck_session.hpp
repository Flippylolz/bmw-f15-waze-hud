// Single-use C++98 owner for the offline ID6 visibility and action contract.
// The dispatcher must release its borrowed handlers before this object dies.
#ifndef F15_DECK_SESSION_HPP
#define F15_DECK_SESSION_HPP
#include "f15_deck_view.hpp"

namespace f15 {

template<class App,class Text,class Parcel,class Handler>
class DeckSession {
 public:
  DeckSession(App& app,uint64_t& clock)
    : owner(app),view(app,clock),routes(),rescue(),last(),saved(0),current(0),
      started(false),running(false),busy(false) {}

  bool onInit(uint32_t id,const f15_config& config) {
    if (started) return false;
    started=true;
    Guard lock(busy);
    f15_config input;
    if (!view.prepare(id,config,input)) return false;
    rescue=input.rescue;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    try {
#endif
      if (id==F15_ENGINE_CODES) {
        bind(0,101,11);
        bind(1,102,11); // visibility of the unsupported page disables reads
        if (input.read_engine) {
          bind(2,0,23);
          bind(3,0,29);
        }
      } else {
        bind(0,100,11);
        bind(1,102,11);
        bind(2,103,11);
        bind(3,104,11);
      }
      view.app=id;
      running=true;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      fault(F15_STAGE_SETUP);
    }
#endif
    return running;
  }

  // A return to this app requires a fresh visibility event. Settings reads
  // are always manual. No action is synthesized by focus changes or timers.
  bool deactivate() {
    if (!available()) return false;
    Guard lock(busy);
    return hide();
  }
  bool refreshSettings() {
    if (!available() || !current) return false;
    Guard lock(busy);
    return checked(view.refreshSettings());
  }
  bool repaint() {
    if (!available() || !current) return false;
    Guard lock(busy);
    return checked(redraw());
  }
  bool onFinalize() {
    if (!available()) return false;
    stop();
    return true;
  }
  bool incident(f15_incident& out,uint32_t& persisted) {
    if (busy) return false;
    if (running) return view.incident(out,persisted);
    if (!last.version) return false;
    out=last;
    persisted=saved;
    return true;
  }

 private:
  DeckSession(const DeckSession&);
  DeckSession& operator=(const DeckSession&);
  struct Guard {
    bool& active;
    explicit Guard(bool& flag) : active(flag) { active=true; }
    ~Guard() { active=false; }
  };
  struct Route {
    DeckSession *session;
    unsigned state,action;
  };
  App& owner;
  DeckView<App,Text,Parcel,Handler> view;
  Route routes[4];
  f15_rescue rescue;
  f15_incident last;
  uint32_t saved,current;
  bool started,running,busy;

  bool available() const { return running && !busy; }
  void bind(unsigned index,unsigned state,unsigned action) {
    Route& route=routes[index];
    route.session=this;
    route.state=state;
    route.action=action;
    Handler handler={&route,&DeckSession::dispatch};
    if (state) owner.addHandler(state,action,handler);
    else owner.addHandler(action,handler);
  }
  static bool dispatch(void *context,const Parcel& event) {
    const Route& route=*static_cast<Route*>(context);
    DeckSession& app=*route.session;
    if (!app.available()) return false;
    Guard lock(app.busy);
    bool ok=false;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    try {
#endif
      if (route.state) ok=app.visibility(route.state,event);
      else ok=app.current==101 && app.view.engine(route.action);
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      app.fault(F15_STAGE_DISPATCH);
    }
#endif
    return app.checked(ok);
  }
  bool visibility(unsigned state,const Parcel& event) {
    bool visible=false;
    if (!event.readBool(visible)) {
      hide();
      return false;
    }
    // A delayed hide for a different page must not hide the new one. Repeated
    // show events repaint the same page without resetting its row offset.
    if (!visible) {
      if (state==current) return hide();
      return true;
    }
    if (current==state) return redraw();
    current=0;
    if (!view.show(state)) return false;
    current=state;
    return true;
  }
  bool redraw() { return view.tick() && view.repaint(); }
  bool hide() {
    current=0;
    return view.hide();
  }
  bool checked(bool ok) {
    if (!ok) {
      // Clock reversal disconnects the C host. Require a fresh show event.
      if (!view.hasPage()) current=0;
      // A provider or display exception was already saved by the C host.
      if (view.incident(last,saved) && last.reason==F15_REASON_EXCEPTION) stop();
    }
    return ok;
  }
  void stop() {
    running=false;
    current=0;
    view.incident(last,saved);
    view.retire();
    rescue=f15_rescue();
  }
  void fault(uint32_t stage) {
    const f15_rescue sink=rescue;
    stop();
    // Registration and malformed callback exceptions occur outside a timed
    // host dispatch. Their incident has no trusted elapsed time.
    const f15_incident event={F15_INCIDENT_ABI,F15_AREA_IDRIVE,stage,F15_REASON_EXCEPTION,0};
    last=event;
    saved=f15_rescue_save(sink,&event);
  }
};

} // namespace f15
#endif
