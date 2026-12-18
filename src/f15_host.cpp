// C ABI for the serial, provider-backed ID6 host. No platform I/O or globals.
#include "f15_host.h"
#include "f15_idrive_host.hpp"
#include <stddef.h>

namespace {
namespace tuning=f15::controls;
namespace engine=f15::faults;
namespace menu=f15::idrive;

static_assert(F15_REPORT_MAX==engine::Capacity, "C report capacity changed");
static_assert(F15_BOOTMOD3==unsigned(menu::App::Bootmod3Suite) &&
              F15_ENGINE_CODES==unsigned(menu::App::EngineCodes), "C menu IDs changed");
static_assert(F15_CANCEL_CLEAR==unsigned(menu::Prompt::CancelClear)+1 &&
              F15_BURBLE_12==unsigned(tuning::Choice::Burble12) &&
              F15_POSITION_CLOSED==unsigned(tuning::Position::Closed) &&
              F15_CONTROL_UNCHANGED==unsigned(tuning::Status::Unchanged) &&
              F15_ENGINE_VERIFIED==unsigned(engine::State::Verified), "C event mapping changed");

template <size_t N>
void copyText(char (&dst)[N], const char (&src)[N]) {
  // Destinations start zeroed. Leave a missing terminator visible to validation.
  for (size_t i=0;i<N;++i) {
    dst[i]=src[i];
    if (!src[i]) break;
  }
}

void wipe(unsigned char *bytes, size_t count) {
  volatile unsigned char *p=bytes;
  for (size_t i=0;i<count;++i) p[i]=0;
}

// C fields use zero for an unknown kind and failed read. A zero-filled
// provider result must never imply an eligible fault or a complete report.
uint32_t exportQuality(engine::Read q) {
  return q==engine::Read::Failed ? 0u : unsigned(q)+1;
}
void exportReport(f15_report& out, const engine::Report& r) {
  out=f15_report{};
  out.session=r.session;
  out.revision=r.revision;
  out.count=r.count;
  out.imported=r.imported;
  for (unsigned i=0;i<r.count;++i) {
    auto& dst=out.rows[i];
    const auto& src=r.entries[i];
    copyText(dst.code,src.code);
    copyText(dst.description,src.description);
    dst.kind=src.kind==engine::Kind::Unknown ? 0u : unsigned(src.kind)+1;
    dst.status=src.status;
  }
}

struct Instance {
  f15_config api;
  bool busy=false, timed=false, verifying=false;
  uint64_t first=0, last=0;
  uint32_t stage=F15_STAGE_DISPATCH, readQuality=0;
  f15_incident incident{};
  uint32_t saved=0;
  f15_report buffer{};
  f15::vehicle::IDriveHost ui;

  static void* operator new(size_t, f15_host *storage) noexcept {
    return storage->storage.bytes;
  }
  explicit Instance(const f15_config& c)
    : api(c), ui({this,c.read_settings ? settings : nullptr,c.submit ? change : nullptr},
                 {this,c.read_engine ? read : nullptr,c.conditions ? safety : nullptr,
                  c.archive ? save : nullptr,c.clear_eligible ? clear : nullptr},
                 {bool(c.access&F15_READ_SETTINGS),bool(c.access&F15_CHANGE_SETTINGS),
                  bool(c.access&F15_READ_ENGINE),bool(c.access&F15_CLEAR_ENGINE)}) {}

  static bool settings(void *ctx,uint64_t now,tuning::Snapshot& out) {
    auto& self=*static_cast<Instance*>(ctx);
    self.stage=F15_STAGE_READ_SETTINGS;
    const auto& f=self.api;
    f15_settings s{};
    if (f.read_settings(f.context,now,&s)!=1 || (s.parked|s.ignition_on|s.engine_off)>1 ||
        (s.flap|s.map|s.sound|s.burble|s.position)>UINT8_MAX) return false;
    // The existing controller checks freshness, group membership and capability
    // bits. Reject wider numeric fields here before a cast could truncate them.
    out.session=s.session;
    out.sequence=s.sequence;
    out.captured_ms=s.captured_ms;
    out.profile=s.profile;
    out.parked=s.parked!=0;
    out.ignition_on=s.ignition_on!=0;
    out.engine_off=s.engine_off!=0;
    out.supported=s.supported;
    out.flap=tuning::Choice(s.flap);
    out.map=tuning::Choice(s.map);
    out.sound=tuning::Choice(s.sound);
    out.burble=tuning::Choice(s.burble);
    out.position=tuning::Position(s.position);
    return true;
  }
  static tuning::Reply change(void *ctx,const tuning::Request& r) {
    auto& self=*static_cast<Instance*>(ctx);
    self.stage=F15_STAGE_SUBMIT;
    const auto& f=self.api;
    const f15_change command={r.session,r.sequence,r.ticket,unsigned(r.choice)};
    f15_reply reply{};
    const int ok=f.submit(f.context,&command,&reply);
    self.verifying=ok==1 && reply.accepted==1;
    return {reply.session,reply.ticket,self.verifying};
  }
  static engine::Read read(void *ctx,engine::Report& out) {
    auto& self=*static_cast<Instance*>(ctx);
    self.stage=F15_STAGE_READ_ENGINE;
    auto& r=self.buffer;
    r=f15_report{};
    const uint32_t quality=self.api.read_engine(self.api.context,&r);
    self.readQuality=quality;
    if (!quality || quality>F15_REPORT_UNAVAILABLE) return engine::Read::Failed;
    if (quality>=F15_REPORT_UNSUPPORTED) return engine::Read(quality-1);
    if (r.count>F15_REPORT_MAX || r.imported>1) return engine::Read::Failed;
    out.session=r.session;
    out.revision=r.revision;
    out.count=r.count;
    out.imported=r.imported!=0;
    for (unsigned i=0;i<r.count;++i) {
      auto& dst=out.entries[i];
      const auto& src=r.rows[i];
      if (src.kind>F15_DTC_PERMANENT) return engine::Read::Failed;
      dst.kind=src.kind ? engine::Kind(src.kind-1) : engine::Kind::Unknown;
      dst.status=src.status;
      copyText(dst.code,src.code);
      copyText(dst.description,src.description);
    }
    // The diagnostic controller validates all codes, statuses and UTF-8 before
    // making any row available to the menu or archive.
    return engine::Read(quality-1);
  }
  static bool safety(void *ctx,engine::Conditions& out) {
    auto& self=*static_cast<Instance*>(ctx);
    self.stage=F15_STAGE_CONDITIONS;
    const auto& f=self.api;
    f15_conditions c{};
    if (f.conditions(f.context,&c)!=1 ||
        (c.parked|c.ignition_on|c.engine_off|c.clear_supported)>1) return false;
    out={c.session,c.parked!=0,c.ignition_on!=0,c.engine_off!=0,c.clear_supported!=0};
    return true;
  }
  static bool save(void *ctx,const engine::Report& report) {
    auto& self=*static_cast<Instance*>(ctx);
    self.stage=F15_STAGE_ARCHIVE;
    exportReport(self.buffer,report);
    return self.api.archive(self.api.context,&self.buffer)==1;
  }
  static bool clear(void *ctx,const engine::Report& report) {
    auto& self=*static_cast<Instance*>(ctx);
    self.stage=F15_STAGE_CLEAR;
    exportReport(self.buffer,report);
    return self.api.clear_eligible(self.api.context,&self.buffer)==1;
  }
  f15_incident describe(uint32_t source,uint32_t reason) const {
    return {F15_INCIDENT_ABI,F15_AREA_IDRIVE,source,reason,last-first};
  }
  void record(f15_rescue sink,f15_incident event) {
    incident=event;
    saved=f15_rescue_save(sink,&event);
  }
  void failure(uint32_t source,uint32_t reason) {
    record(api.rescue,describe(source,reason));
  }
  // Inspect the controller's final outcome once per event. A later successful
  // readback must not hide an earlier rejected clear. Expected interlock
  // denials, cancellation, navigation and stale clicks are not incidents.
  void inspect() {
    if (stage==F15_STAGE_DISPATCH || stage==F15_STAGE_RENDER) return;
    if (stage==F15_STAGE_READ_SETTINGS || stage==F15_STAGE_SUBMIT) {
      const auto status=ui.result().settings().status();
      if (verifying && status!=tuning::Status::Verified)
        failure(F15_STAGE_SUBMIT,F15_REASON_UNVERIFIED);
      else if (status==tuning::Status::Failed || status==tuning::Status::Unavailable)
        failure(stage,F15_REASON_FAILURE);
      else if (status==tuning::Status::Stale)
        failure(stage,F15_REASON_INVALID);
      return;
    }
    using State=engine::State;
    switch (ui.result().engine().state()) {
      case State::ArchiveFailed: failure(F15_STAGE_ARCHIVE,F15_REASON_FAILURE); break;
      case State::ClearFailed:   failure(F15_STAGE_CLEAR,F15_REASON_FAILURE); break;
      case State::Unverified:    failure(F15_STAGE_CLEAR,F15_REASON_UNVERIFIED); break;
      case State::Unavailable:
      case State::Unsupported:   failure(stage,F15_REASON_FAILURE); break;
      case State::Stale:         failure(stage,F15_REASON_INVALID); break;
      case State::Failed:
        failure(stage,readQuality ? F15_REASON_INVALID : F15_REASON_FAILURE);
        break;
      case State::Partial:       failure(stage,F15_REASON_UNVERIFIED); break;
      default: break;
    }
  }
  void disconnect() {
    ui.disconnect();
    wipe(reinterpret_cast<unsigned char*>(&buffer),sizeof buffer);
  }
  void back() {
    ui.back();
    wipe(reinterpret_cast<unsigned char*>(&buffer),sizeof buffer);
  }
  bool advance(uint64_t now) {
    if (now<last) {
      disconnect();
      failure(F15_STAGE_CLOCK,F15_REASON_INVALID);
      return false;
    }
    if (!timed) {
      first=now;
      timed=true;
    }
    last=now;
    ui.tick(now);
    return true;
  }
};

static_assert(sizeof(Instance)<=F15_HOST_BYTES, "Increase f15_host storage");
static_assert(alignof(f15_host)>=alignof(Instance) &&
              offsetof(f15_host,storage)%alignof(Instance)==0, "Misaligned C storage");

Instance* live(f15_host *h,bool allowQuarantine=false) {
  // Reject closed, copied and recursively accessed handles before dispatch.
  if (!h || h->instance!=h->storage.bytes) return nullptr;
  auto *p=static_cast<Instance*>(h->instance);
  if (p->busy || (!allowQuarantine && p->incident.reason==F15_REASON_EXCEPTION)) return nullptr;
  return p;
}
struct Call {
  f15_host *handle;
  Instance *p;
  explicit Call(f15_host *h) : handle(h),p(live(h)) { if (p) p->busy=true; }
  ~Call() { if (p) p->busy=false; }

  // This is the outer boundary for all provider and model callbacks. The
  // rescue sink has an independent guard and never retries a failed save.
  template<class Operation>
  int dispatch(Operation run) {
    p->stage=F15_STAGE_DISPATCH;
    p->verifying=false;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    try {
#endif
      const int result=run();
      p->inspect();
      return result;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      const f15_rescue sink=p->api.rescue;
      const auto event=p->describe(p->stage,F15_REASON_EXCEPTION);
      // All provider stack frames have unwound. Erase the entire old instance
      // before logging and retain only default-deny state and this incident.
      p->~Instance();
      wipe(handle->storage.bytes,sizeof handle->storage.bytes);
      p=new (handle) Instance(f15_config_init());
      handle->instance=p;
      p->busy=true;
      p->record(sink,event);
      return 0;
    }
#endif
  }
};
} // namespace

extern "C" {

uint32_t f15_decode_deck(const char *text,size_t length,f15_report *out) {
  if (!out) return F15_REPORT_FAILED;
  engine::Report report{};
  const auto quality=engine::decode_deck(text,length,report);
  exportReport(*out,report);
  return exportQuality(quality);
}

int f15_host_open(f15_host *h,const f15_config *config) {
  const f15_config expected=f15_config_init();
  if (!h || h->instance || !config || config->abi!=expected.abi ||
      config->size!=expected.size || (config->access&~15u)) return 0;
  h->instance=new (h) Instance(*config);
  return 1;
}
int f15_host_close(f15_host *h) {
  Instance *p=live(h,true);
  if (!p) return 0;
  p->~Instance();
  wipe(h->storage.bytes,sizeof h->storage.bytes);
  h->instance=nullptr;
  return 1;
}
int f15_host_incident(f15_host *h,f15_incident *out,uint32_t *saved) {
  Instance *p=live(h,true);
  if (!p || !out || !saved || !p->incident.version) return 0;
  *out=p->incident;
  *saved=p->saved;
  return 1;
}
int f15_host_tick(f15_host *h,uint64_t now) {
  Call call(h);
  return call.p && call.p->advance(now);
}
int f15_host_disconnect(f15_host *h) {
  Call call(h);
  if (!call.p) return 0;
  call.p->disconnect();
  return 1;
}
int f15_host_back(f15_host *h) {
  Call call(h);
  if (!call.p) return 0;
  call.p->back();
  return 1;
}
int f15_host_show_readonly(f15_host *h,uint32_t app,uint32_t state,uint64_t now) {
  Call call(h);
  // Rejected display calls must not age another session's pending confirmation.
  if (!call.p || !call.p->ui.dedicatedDisplay() || !call.p->advance(now)) return 0;
  if (call.p->ui.showReadOnly(menu::App(app),state)) return 1;
  call.p->back();
  return 0;
}
int f15_host_enabled(f15_host *h,uint32_t app,uint32_t state,uint32_t action) {
  Call call(h);
  if (!call.p) return 0;
  auto& host=call.p->ui;
  return host.menu().enabled(menu::App(app),state,action,host.view());
}
int f15_host_action(f15_host *h,uint32_t app,uint32_t state,uint32_t action,
                    uint64_t now,uint32_t captured) {
  Call call(h);
  if (!call.p || !call.p->advance(now)) return 0;
  auto& host=call.p->ui;
  const auto view=host.view();
  if (!host.menu().enabled(menu::App(app),state,action,view)) return 0;
  const bool confirmation=app==F15_ENGINE_CODES && state==102;
  if (captured!=(confirmation ? view.clearTicket : 0)) return 0;
  return call.dispatch([&] {
    host.action(menu::App(app),state,action,now,captured);
    return 1;
  });
}
int f15_host_prompt(f15_host *h,uint32_t kind,uint32_t value,uint64_t now) {
  Call call(h);
  if (!call.p || kind<F15_REFRESH || kind>F15_CANCEL_CLEAR || !call.p->advance(now)) return 0;
  if (value && kind!=F15_CONFIRM_CONTROL && kind!=F15_REPAIR_CONFIRMED) return 0;
  return call.dispatch([&] {
    return call.p->ui.prompt(menu::Prompt(kind-1),value,now);
  });
}
int f15_host_view(f15_host *h,f15_status *out) {
  Call call(h);
  if (!call.p || !out) return 0;
  auto& host=call.p->ui;
  const auto v=host.view();
  const auto& tuning=host.result().settings();
  const auto& s=tuning.snapshot();
  const auto& d=host.result().engine();
  *out={unsigned(host.menu().app()),host.menu().state(),host.menu().page(),v.supported,
        v.canRefresh,v.canControl,v.canRead,v.canClear && v.reportId,v.controlTicket,v.clearTicket,v.reportId,
        unsigned(tuning.status()),unsigned(tuning.choice()),unsigned(s.flap),unsigned(s.map),
        unsigned(s.sound),unsigned(s.burble),unsigned(s.position),unsigned(d.state()),
        exportQuality(d.quality()),d.report().count,d.report().imported};
  return 1;
}
int f15_host_report(f15_host *h,f15_report *out) {
  Call call(h);
  if (!call.p || !out) return 0;
  exportReport(*out,call.p->ui.result().engine().report());
  return out->session!=0;
}
int f15_host_render(f15_host *h,void *context,f15_update update) {
  Call call(h);
  if (!call.p || !update) return 0;
  return call.dispatch([&] {
    call.p->stage=F15_STAGE_RENDER;
    call.p->ui.render(context,update);
    return 1;
  });
}

} // extern "C"
