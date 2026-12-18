// Included by cockpit.cpp after the demo data and its bounded JSON writer.
// Test the actual read-only entry callbacks in the browser. The richer controls
// simulator is separate and none of its write or report-import paths are bound.
#ifndef F15_COCKPIT_MENU_HPP
#define F15_COCKPIT_MENU_HPP
namespace f15 { namespace demo {

inline const char* menuRoutes(char* out,size_t size) {
  Text json(out,size);
  json.put('[');
  for (const auto& route:f15_vehicle_routes) {
    if (route.feature!=1) json.put(',');
    json.add("{\"feature\":"); json.number(route.feature);
    json.add(",\"key\":"); json.quoted(route.key);
    json.add(",\"app\":"); json.number(route.app);
    json.add(",\"state\":"); json.number(route.state);
    json.add(",\"model\":"); json.number(route.model);
    json.add(",\"weight\":"); json.number(route.weight);
    json.add(",\"title\":["); json.quoted(route.english);
    json.put(','); json.quoted(route.russian);
    json.add("]}");
  }
  json.put(']');
  return json.ok() ? out : nullptr;
}

struct MenuScreen {
  struct Input {
    bool visible;
    bool readBool(bool& out) const { out=visible; return true; }
  };
  struct Handler {
    void *context;
    bool (*call)(void *,const Input&);
  };
  using Label=const char*;
  using Sink=void (*)(Text&,unsigned,Label);
  uint64_t clock=0;
  uint64_t sequence=0;
  uint64_t expiry=0;
  unsigned reads=0;
  VehicleEntry<MenuScreen,Label,Input,Handler> entry;
  Handler show{},actions[42]{};
  Text *output=nullptr;
  Sink writer;

  static void model(Text& json,unsigned id,Label label) {
    json.add(",\""); json.number(id); json.add("\":"); json.quoted(label);
  }
  explicit MenuScreen(Sink sink=model) : entry(*this,clock),writer(sink) {}
  void updateModel(unsigned id,Label label) { writer(*output,id,label); }
  void addHandler(unsigned,unsigned,const Handler& handler) { show=handler; }
  void addHandler(unsigned action,const Handler& handler) { actions[action]=handler; }

  static int refresh(void *ctx,uint64_t now,f15_settings *out) {
    auto& screen=*static_cast<MenuScreen*>(ctx);
    ++screen.reads;
    const auto& demo=app().data;
    if (demo.scenario==Scenario::Offline || demo.lostMode) return 0;
    const auto& v=demo.values;
    out->session=v.session;
    out->profile=v.profile;
    out->sequence=++screen.sequence;
    out->captured_ms=now;
    out->supported=v.supported;
    out->flap=unsigned(v.flap);
    out->map=unsigned(v.map);
    out->sound=unsigned(v.sound);
    out->burble=unsigned(v.burble);
    return 1;
  }
  static uint32_t report(void *ctx,f15_report *out) {
    auto& screen=*static_cast<MenuScreen*>(ctx);
    ++screen.reads;
    // Dedicated two-page fixture. Never consume a user's pasted report.
    if (app().data.scenario==Scenario::Offline) return F15_REPORT_UNAVAILABLE;
    out->session=1;
    out->revision=++screen.sequence;
    out->count=5;
    for (unsigned i=0;i<out->count;++i) {
      auto& row=out->rows[i];
      row=f15_fault{"A00100","Sample fault",F15_DTC_STORED,8};
      row.code[3]=char('1'+i);
    }
    return F15_REPORT_COMPLETE;
  }

  void bind(const f15_vehicle_route& route) {
    f15_config config=f15_config_init();
    config.context=this;
    if (route.app==F15_BOOTMOD3) {
      config.access=F15_READ_SETTINGS;
      config.read_settings=refresh;
    } else if (route.app==F15_ENGINE_CODES) {
      config.access=F15_READ_ENGINE;
      config.read_engine=report;
    }
    entry.onInit(route.feature,config);
  }
  bool begin() {
    reads=0;
    expiry=0;
    return show.call(show.context,{true});
  }
  bool fire(const f15_vehicle_route& route,unsigned action) {
    if (action==11) {
      if (!route.app) {
        // A single, dated synthetic turn. Redrawing never extends its lifetime.
        const unsigned mode=app().demoGuidance();
        const auto deadline=mode==GuidanceActive ? app().demoDeadline() : 0;
        expiry=entry.guidance(mode,deadline) ? deadline : 0;
      }
      return entry.repaint();
    }
    if (action>=42 || !actions[action].call) return false;
    if (action==41) expiry=clock+controls::FreshMs;
    return actions[action].call(actions[action].context,{false});
  }
};

class VehicleMenu {
 public:
  VehicleMenu() {
    for (const auto& route:f15_vehicle_routes) pages[route.feature-1].bind(route);
  }
  void disconnect() {
    for (auto& page:pages) page.entry.disconnect();
    current=nullptr;
  }
  // 10 simulates opening the selected descriptor, 11 a repaint and 0 Back.
  // Only 23, 29 and 41 can reach application actions on a visible page.
  const char* dispatch(uint32_t feature,uint32_t action,uint32_t now) {
    const auto *route=f15_vehicle_find(feature);
    if (!route) return nullptr;
    auto& page=pages[feature-1];
    page.clock=now;
    if (action==10) {
      if (current) current->entry.deactivate();
      current=nullptr;
      // Do not publish the initial Waze model until the demo state is known.
      Text initial(buffer,sizeof buffer);
      page.output=&initial;
      const bool ready=page.begin();
      page.output=nullptr;
      if (!ready) return nullptr;
      current=&page;
      action=11;
    }
    if (current!=&page) return nullptr;
    if (!action) {
      page.entry.deactivate();
      current=nullptr;
      return "{}";
    }
    Text json(buffer,sizeof buffer);
    json.add("{\"feature\":"); json.number(feature);
    page.output=&json;
    const bool ok=page.fire(*route,action);
    page.output=nullptr;
    json.add(",\"reads\":"); json.number(page.reads);
    json.add(",\"remaining\":"); json.number(page.expiry>page.clock ? page.expiry-page.clock : 0);
    json.put('}');
    return ok ? buffer : nullptr;
  }

 private:
  MenuScreen pages[6];
  MenuScreen *current=nullptr;
  // At most nine fixed, short ASCII demo labels and two unsigned integers.
  char buffer[2048]{};
};

inline VehicleMenu& vehicleMenu() {
  static VehicleMenu menu;
  return menu;
}

}} // namespace f15::demo
#endif
