// Standalone demonstration host. This translation unit links to no transport.
// Native CI and the browser run the same controllers and the same providers.
#include "f15_suite.hpp"
#include "f15_cockpit_frame.hpp"
#include "f15_vehicle_entry.hpp"

namespace f15 { namespace demo {
using controls::Choice;
using controls::Snapshot;
using faults::Read;
using faults::Report;

class Text {
 public:
  Text(char* out,size_t size) : dst(out),left(size) {
    if (!out || !size) { overflow=true; left=0; }
    else *dst=0;
  }
  void put(char c) {
    if (left<=1) { overflow=true; return; }
    *dst++=c;
    *dst=0;
    --left;
  }
  void add(const char* s) { while (*s) put(*s++); }
  void number(uint64_t value) {
    if (value>9) number(value/10);
    put(char('0'+value%10));
  }
  void boolean(bool b) { add(b ? "true" : "false"); }
  void quoted(const char* s) {
    put('"');
    while (*s) {
      const auto c=static_cast<unsigned char>(*s++);
      if (c<32) {
        const char* hex="0123456789abcdef";
        add("\\u00"); put(hex[c>>4]); put(hex[c&15]);
      } else {
        if (c=='"' || c=='\\') put('\\');
        put(char(c));
      }
    }
    put('"');
  }
  bool ok() const { return !overflow; }

 private:
  char* dst;
  size_t left;
  bool overflow=false;
};

enum class Scenario { Parked, Moving, Limited, Offline, LostReadback };

// Only this provider writes simulated values, never a physical vehicle.
struct Simulated {
  Scenario scenario=Scenario::Parked;
  uint64_t session=0, seq=0, revision=0;
  bool lostMode=false, cleared=false, importing=false;
  unsigned importBytes=0, submissions=0, clears=0;
  char input[8192]={};
  char archive[6144]={};
  Snapshot values{};

  void reset(Scenario which) {
    scenario=which;
    ++session;
    seq=revision=submissions=clears=0;
    lostMode=cleared=importing=false;
    importBytes=0;
    for (char& c:input) c=0;
    for (char& c:archive) c=0;
    values=Snapshot{};
    values.session=session;
    values.parked=values.engine_off=which!=Scenario::Moving;
    values.ignition_on=true;
    values.flap=Choice::Auto;
    values.supported=controls::bit(Choice::Auto)|controls::bit(Choice::Open)|
                     controls::bit(Choice::Closed);
    if (which!=Scenario::Limited) {
      values.profile=session;
      values.map=Choice::Map1;
      values.sound=Choice::SoundOff;
      values.burble=Choice::BurbleOff;
      for (unsigned i=4;i<=13;i++) values.supported|=controls::bit(Choice(i));
    }
  }

  static bool readMode(void* ctx,uint64_t now,Snapshot& s) {
    auto& d=*static_cast<Simulated*>(ctx);
    if (d.scenario==Scenario::Offline || d.lostMode) return false;
    s=d.values;
    s.captured_ms=now;
    s.sequence=++d.seq;
    return true;
  }
  static controls::Reply submit(void* ctx,const controls::Request& r) {
    auto& d=*static_cast<Simulated*>(ctx);
    // Recheck at the point of use as a real provider must.
    auto& v=d.values;
    if (r.session!=d.session || r.sequence!=d.seq || !v.parked ||
        !v.ignition_on || !v.engine_off || !(v.supported&controls::bit(r.choice)))
      return {d.session,r.ticket,false};
    ++d.submissions;
    if (r.choice<=Choice::Closed) v.flap=r.choice;
    else if (r.choice<=Choice::Map4) v.map=r.choice;
    else if (r.choice<=Choice::SoundOn) v.sound=r.choice;
    else v.burble=r.choice;
    d.lostMode=d.scenario==Scenario::LostReadback;
    return {d.session,r.ticket,true};
  }
  static Read readReport(void* ctx,Report& report) {
    auto& d=*static_cast<Simulated*>(ctx);
    auto result=Read::Complete;
    if (d.importing) {
      result=faults::decode_deck(d.input,d.importBytes,report);
    } else {
      if (d.scenario==Scenario::Offline ||
          (d.cleared && d.scenario==Scenario::LostReadback)) return Read::Unavailable;
      if (!d.cleared) {
        report.entries[report.count++]={"P0301",faults::Kind::Stored,
          "Cylinder 1 misfire detected",8};
        report.entries[report.count++]={"P0171",faults::Kind::Pending,
          "System too lean (bank 1)",4};
      }
      if (d.scenario==Scenario::Limited) result=Read::Partial;
      else report.entries[report.count++]={"P0420",faults::Kind::Permanent,
        "Catalyst system efficiency below threshold (bank 1)",0};
    }
    report.session=d.session;
    report.revision=++d.revision;
    return result;
  }

  bool clearSupported() const {
    return scenario==Scenario::Parked || scenario==Scenario::LostReadback;
  }
  static bool conditions(void* ctx,faults::Conditions& out) {
    const auto& d=*static_cast<Simulated*>(ctx);
    out={d.session,d.values.parked,d.values.ignition_on,d.values.engine_off,
         d.scenario!=Scenario::Limited};
    return true;
  }
  // This volatile archive is only for the synthetic provider. Vehicle hosts
  // must preserve durable evidence before accepting the archive callback.
  static bool preserve(void* ctx,const Report& r) {
    auto& d=*static_cast<Simulated*>(ctx);
    Text t(d.archive,sizeof d.archive);
    t.add("F15 simulated engine report\nSample ");
    t.number(r.revision);
    t.add("\n");
    for (unsigned i=0;i<r.count;i++) {
      const auto& e=r.entries[i];
      t.add(e.code); t.put(' '); t.add(faults::text(e)); t.add("  ");
      t.add(e.description); t.put('\n');
    }
    return t.ok();
  }
  static bool clear(void* ctx,const Report& r) {
    auto& d=*static_cast<Simulated*>(ctx);
    if (r.session!=d.session || r.revision!=d.revision || r.imported ||
        !d.clearSupported() || !d.archive[0]) return false;
    d.cleared=true;
    ++d.clears;
    return true;
  }
};

class Cockpit {
 public:
  Simulated data{};
  vehicle::Suite suite;
  Cockpit() : suite({&data,Simulated::readMode,Simulated::submit},
                    {&data,Simulated::readReport,Simulated::conditions,
                     Simulated::preserve,Simulated::clear}) {
    reset(Scenario::Parked,0);
  }
  const char* step(unsigned op,uint32_t value,uint32_t now) {
    if (op==9 && value<=unsigned(Scenario::LostReadback)) {
      reset(Scenario(value),now);
    } else if (op==10) {
      for (char& c:data.archive) c=0;
      data.importing=true;
      data.importBytes=value;
      suite.act(5,0,now);
      for (char& c:data.input) c=0;
    } else if (op==11 || op==12) {
      suite.leave();
      // Starting BMW navigation ends the demo trip. A handback alone
      // is never a new CarPlay manoeuvre.
      if (op==11 && !factory && value<=4) {
        frame=value;
        turnExpiry=uint64_t(now)+GuidanceLifetimeMs;
      }
      if (op==12) {
        factory=value!=0;
        if (factory) frame=4;
      }
    } else {
      if (op==5) data.importing=false;
      suite.act(op,value,now);
    }
    return render(json,sizeof json);
  }
  const char* render(char* out,size_t size) const {
    static const char* const names[]={"Unavailable","Ready","Unsupported","Missing",
      "Locked","Pending","Accepted","Verified","Failed","Stale","Cancelled","Unchanged"};
    static const char* const states[]={"Idle","Ready","Empty","Partial","Unsupported",
      "Unavailable","Failed","Ineligible","Unsafe","RepairRequired","ArchiveFailed",
      "Confirm","Cancelled","Stale","ClearFailed","Unverified","Remaining","Verified"};
    const auto& modes=suite.settings();
    const auto& engine=suite.engine();
    const auto& s=modes.snapshot();
    const auto& r=engine.report();
    Text t(out,size);
    t.add("{\"scenario\":"); t.number(unsigned(data.scenario));
    t.add(",\"flap\":"); t.number(unsigned(s.flap));
    t.add(",\"map\":"); t.number(unsigned(s.map));
    t.add(",\"sound\":"); t.number(unsigned(s.sound));
    t.add(",\"burble\":"); t.number(unsigned(s.burble));
    t.add(",\"allowed\":"); t.number(suite.available());
    t.add(",\"control\":"); t.quoted(names[unsigned(modes.status())]);
    t.add(",\"pending\":"); t.number(modes.ticket() ? unsigned(modes.choice()) : 0);
    t.add(",\"ticket\":"); t.number(modes.ticket());
    t.add(",\"fault\":"); t.quoted(states[unsigned(engine.state())]);
    t.add(",\"quality\":"); t.quoted(faults::text(engine.quality()));
    t.add(",\"faultTicket\":"); t.number(engine.ticket());
    t.add(",\"canClear\":"); t.boolean(data.clearSupported() && suite.eligible());
    t.add(",\"imported\":"); t.boolean(data.importing);
    t.add(",\"entries\":[");
    for (unsigned i=0;i<r.count;i++) {
      const auto& e=r.entries[i];
      if (i) t.put(',');
      t.add("{\"code\":"); t.quoted(e.code);
      t.add(",\"kind\":"); t.quoted(faults::text(e));
      t.add(",\"description\":"); t.quoted(e.description);
      t.add(",\"status\":"); t.number(e.status);
      t.put('}');
    }
    t.add("],\"archive\":"); t.quoted(data.archive);
    t.add(",\"frame\":"); t.number(frame);
    t.add(",\"factory\":"); t.boolean(factory);
    t.put('}');
    return t.ok() ? out : nullptr;
  }
  uint32_t demoGuidance() const {
    return factory ? GuidanceFactory : frame==4 ? GuidanceOff : GuidanceActive;
  }
  uint64_t demoDeadline() const { return turnExpiry; }

 private:
  char json[32768]={};
  unsigned frame=0;
  uint64_t turnExpiry=0;
  bool factory=false;
  void reset(Scenario scenario,uint32_t now) {
    suite.disconnect();
    data.reset(scenario);
    suite.act(1,0,now);
    turnExpiry=uint64_t(now)+GuidanceLifetimeMs;
    frame=0;
    factory=false;
  }
};

inline Cockpit& app() {
  static Cockpit instance;
  return instance;
}
}} // namespace f15::demo

#include "cockpit_menu.hpp"

static f15::demo::LocalFrame local_frame;

// WebAssembly has no filesystem or host imports. Access only a fixed-size
// text area and the response for this event. Pointers stay inside the module.
#if defined(__wasm__)
#define PUBLIC_NAME(name) __attribute__((export_name(name)))
#else
#define PUBLIC_NAME(name)
#endif
extern "C" PUBLIC_NAME("clipInput") uint8_t* cockpit_clip_input() {
  return local_frame.clipInput();
}
extern "C" PUBLIC_NAME("processClipFrame") uint32_t cockpit_process_clip_frame(uint32_t size) {
  return local_frame.processClip(size);
}
extern "C" PUBLIC_NAME("clipSource") const uint8_t* cockpit_clip_source() {
  return local_frame.clipSource();
}
extern "C" PUBLIC_NAME("clipHud") const uint8_t* cockpit_clip_hud() {
  return local_frame.clipHud();
}
extern "C" PUBLIC_NAME("frameInput") uint8_t* cockpit_frame_input() {
  return local_frame.input();
}
extern "C" PUBLIC_NAME("processFrame") const uint8_t* cockpit_process_frame(uint32_t size) {
  return local_frame.process(size);
}
extern "C" PUBLIC_NAME("dropFrame") void cockpit_drop_frame() {
  local_frame.drop();
}
extern "C" PUBLIC_NAME("input") char* cockpit_input() {
  return f15::demo::app().data.input;
}
extern "C" PUBLIC_NAME("send") const char* cockpit_send(uint32_t op,uint32_t value,uint32_t now) {
  if (op==9 && value<=unsigned(f15::demo::Scenario::LostReadback))
    f15::demo::vehicleMenu().disconnect();
  return f15::demo::app().step(op,value,now);
}
extern "C" PUBLIC_NAME("vehicleRoutes") const char* cockpit_vehicle_routes() {
  static char routes[2048];
  return f15::demo::menuRoutes(routes,sizeof routes);
}
extern "C" PUBLIC_NAME("vehicleEvent") const char* cockpit_vehicle_event(uint32_t feature,uint32_t action,uint32_t now) {
  return f15::demo::vehicleMenu().dispatch(feature,action,now);
}
