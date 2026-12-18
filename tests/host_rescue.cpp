// Throwing C++ provider and display callbacks exercise the actual C entry points.
#include "f15_host.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
unsigned checks;
void check(bool ok,int line) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr,"Host rescue check failed on line %d\n",line);
    std::exit(1);
  }
}
#define CHECK(x) check(!!(x),__LINE__)

const char marker[]="Synthetic private report content";
struct Failure { const char *private_message; };
struct Fixture {
  f15_host h=F15_HOST_INIT;
  uint64_t now=400000;
  uint32_t fail=0, occurrence=1, ticket=0;
  unsigned attempts=0, atStage=0, reads=0, submissions=0, clears=0, draws=0, saves=0;
  bool throwOnSave=false, rejectRead=false;
  f15_incident copy{};
  bool containsMarker() const {
    for (size_t i=0;i+sizeof marker<=sizeof h.storage.bytes;++i)
      if (!std::memcmp(h.storage.bytes+i,marker,sizeof marker)) return true;
    return false;
  }
  void hit(uint32_t stage) {
    ++attempts;
    if (stage==fail && ++atStage==occurrence) throw Failure{marker};
  }
  f15_status status() {
    f15_status s{};
    CHECK(f15_host_view(&h,&s));
    return s;
  }
};
Fixture& fixture(void *ctx) { return *static_cast<Fixture*>(ctx); }

extern "C" {
int settings(void *ctx,uint64_t now,f15_settings *out) {
  auto& f=fixture(ctx);
  out->session=out->profile=1;
  out->sequence=++f.reads;
  out->captured_ms=now;
  out->parked=out->ignition_on=out->engine_off=1;
  out->supported=(1u<<F15_MAP1)|(1u<<F15_MAP2);
  out->map=F15_MAP1;
  f.hit(F15_STAGE_READ_SETTINGS);
  return !f.rejectRead;
}
int submit(void *ctx,const f15_change *change,f15_reply *out) {
  auto& f=fixture(ctx);
  ++f.submissions;
  *out={change->session,change->ticket,1};
  f.hit(F15_STAGE_SUBMIT);
  return 1;
}
uint32_t read_engine(void *ctx,f15_report *out) {
  auto& f=fixture(ctx);
  out->session=1;
  out->revision=++f.reads;
  out->count=1;
  std::memcpy(out->rows[0].code,"A00100",7);
  std::memcpy(out->rows[0].description,marker,sizeof marker);
  out->rows[0].kind=F15_DTC_STORED;
  f.hit(F15_STAGE_READ_ENGINE);
  return F15_REPORT_COMPLETE;
}
int conditions(void *ctx,f15_conditions *out) {
  fixture(ctx).hit(F15_STAGE_CONDITIONS);
  *out={1,1,1,1,1};
  return 1;
}
int archive(void *ctx,const f15_report *report) {
  CHECK(!std::strcmp(report->rows[0].description,marker));
  fixture(ctx).hit(F15_STAGE_ARCHIVE);
  return 1;
}
int clear_eligible(void *ctx,const f15_report *) {
  auto& f=fixture(ctx);
  ++f.clears;
  f.hit(F15_STAGE_CLEAR);
  return 1;
}
void draw(void *ctx,uint32_t,const char *) {
  auto& f=fixture(ctx);
  ++f.draws;
  f.hit(F15_STAGE_RENDER);
}
int persist(void *ctx,const f15_incident *event) {
  auto& f=fixture(ctx);
  ++f.saves;
  f.copy=*event;
  uint32_t saved=0;
  f15_incident nested{};
  CHECK(!f15_host_incident(&f.h,&nested,&saved));
  CHECK(!f15_host_close(&f.h));
  CHECK(!f15_host_tick(&f.h,f.now));
  if (event->reason==F15_REASON_EXCEPTION) CHECK(!f.containsMarker());
  if (f.throwOnSave) throw Failure{marker};
  return 1;
}
}

f15_config config(Fixture& f) {
  auto c=f15_config_init();
  c.context=&f;
  c.access=F15_READ_SETTINGS|F15_CHANGE_SETTINGS|F15_READ_ENGINE|F15_CLEAR_ENGINE;
  c.read_settings=settings;
  c.submit=submit;
  c.read_engine=read_engine;
  c.conditions=conditions;
  c.archive=archive;
  c.clear_eligible=clear_eligible;
  c.rescue={&f,persist};
  return c;
}

void quarantine(Fixture& f,bool sink) {
  const unsigned calls=f.attempts;
  f15_incident latest{};
  uint32_t saved=99;
  CHECK(f15_host_incident(&f.h,&latest,&saved));
  CHECK(latest.version==F15_INCIDENT_ABI && latest.area==F15_AREA_IDRIVE);
  CHECK(latest.stage==f.fail && latest.reason==F15_REASON_EXCEPTION);
  CHECK(latest.tick_ms==f.now-400000);
  CHECK(saved==unsigned(sink && !f.throwOnSave));
  if (sink) {
    CHECK(f.copy.stage==latest.stage && f.copy.reason==latest.reason);
    CHECK(f.copy.tick_ms==latest.tick_ms);
  }
  CHECK(!f.containsMarker());
  f15_status status{};
  f15_report report{};
  CHECK(!f15_host_view(&f.h,&status));
  CHECK(!f15_host_report(&f.h,&report));
  CHECK(!f15_host_render(&f.h,&f,draw));
  CHECK(!f15_host_tick(&f.h,++f.now));
  CHECK(!f15_host_back(&f.h));
  CHECK(!f15_host_show_readonly(&f.h,F15_BOOTMOD3,104,++f.now));
  CHECK(!f15_host_disconnect(&f.h));
  CHECK(!f15_host_enabled(&f.h,F15_ENGINE_CODES,0,10));
  CHECK(!f15_host_prompt(&f.h,F15_CONFIRM_CONTROL,f.ticket,++f.now));
  CHECK(!f15_host_action(&f.h,F15_ENGINE_CODES,102,27,++f.now,f.ticket));
  CHECK(!f15_host_action(&f.h,F15_ENGINE_CODES,0,10,++f.now,0));
  const auto c=config(f);
  CHECK(!f15_host_open(&f.h,&c));
  CHECK(f15_host_incident(&f.h,&latest,&saved));
  CHECK(latest.stage==f.fail && latest.reason==F15_REASON_EXCEPTION);
  CHECK(f.attempts==calls && f.saves==unsigned(sink));
  CHECK(f15_host_close(&f.h));
  CHECK(!f15_host_incident(&f.h,&latest,&saved));
  CHECK(f15_host_open(&f.h,&c));
  CHECK(!f15_host_incident(&f.h,&latest,&saved));
  CHECK(!f.status().app && !f.status().count);
  CHECK(!f15_host_prompt(&f.h,F15_CONFIRM_CONTROL,f.ticket,++f.now));
  CHECK(!f15_host_action(&f.h,F15_ENGINE_CODES,102,27,++f.now,f.ticket));
  CHECK(f.attempts==calls && f.saves==unsigned(sink));
  CHECK(f15_host_close(&f.h));
}

void control_failure(uint32_t stage,unsigned occurrence) {
  Fixture f;
  f.fail=stage;
  f.occurrence=occurrence;
  const auto c=config(f);
  CHECK(f15_host_open(&f.h,&c));
  CHECK(f15_host_action(&f.h,F15_BOOTMOD3,0,10,f.now,0));
  if (stage==F15_STAGE_READ_SETTINGS && occurrence==1) {
    CHECK(!f15_host_prompt(&f.h,F15_REFRESH,0,++f.now));
    CHECK(!f.submissions);
  } else {
    CHECK(f15_host_prompt(&f.h,F15_REFRESH,0,++f.now));
    CHECK(f15_host_action(&f.h,F15_BOOTMOD3,100,22,++f.now,0));
    f.ticket=f.status().control_ticket;
    CHECK(f.ticket && !f.submissions);
    CHECK(!f15_host_prompt(&f.h,F15_CONFIRM_CONTROL,f.ticket,++f.now));
    CHECK(f.submissions==1);
  }
  quarantine(f,true);
}

void engine_failure(uint32_t stage,unsigned occurrence,bool sink=true,bool throwOnSave=false) {
  Fixture f;
  f.fail=stage;
  f.occurrence=occurrence;
  f.throwOnSave=throwOnSave;
  auto c=config(f);
  if (!sink) c.rescue={nullptr,nullptr};
  CHECK(f15_host_open(&f.h,&c));
  CHECK(f15_host_action(&f.h,F15_ENGINE_CODES,0,10,f.now,0));
  if (stage==F15_STAGE_READ_ENGINE && occurrence==1) {
    CHECK(!f15_host_action(&f.h,F15_ENGINE_CODES,101,23,++f.now,0));
  } else {
    CHECK(f15_host_action(&f.h,F15_ENGINE_CODES,101,23,++f.now,0));
    CHECK(f.containsMarker());
    const uint32_t id=f.status().report_id;
    CHECK(f15_host_action(&f.h,F15_ENGINE_CODES,101,25,++f.now,0));
    if (stage==F15_STAGE_ARCHIVE || stage==F15_STAGE_CONDITIONS) {
      CHECK(!f15_host_prompt(&f.h,F15_REPAIR_CONFIRMED,id,++f.now));
    } else {
      CHECK(f15_host_prompt(&f.h,F15_REPAIR_CONFIRMED,id,++f.now));
      f.ticket=f.status().clear_ticket;
      CHECK(f.ticket && !f.clears);
      if (stage==F15_STAGE_RENDER) {
        CHECK(!f15_host_render(&f.h,&f,draw));
        CHECK(f.draws==occurrence);
      } else {
        CHECK(!f15_host_action(&f.h,F15_ENGINE_CODES,102,27,++f.now,f.ticket));
      }
    }
  }
  CHECK(f.clears==unsigned(stage==F15_STAGE_CLEAR || occurrence==3));
  if (stage==F15_STAGE_CLEAR) CHECK(f.reads==2); // no speculative read after a throw
  quarantine(f,sink);
}

void failed_logger() {
  Fixture f;
  const auto c=config(f);
  f.throwOnSave=f.rejectRead=true;
  CHECK(f15_host_open(&f.h,&c));
  CHECK(f15_host_action(&f.h,F15_BOOTMOD3,0,10,f.now,0));
  CHECK(f15_host_prompt(&f.h,F15_REFRESH,0,++f.now));
  f15_incident latest{};
  uint32_t saved=99;
  CHECK(f15_host_incident(&f.h,&latest,&saved));
  CHECK(!saved && f.saves==1 && latest.reason==F15_REASON_FAILURE);
  CHECK(latest.stage==F15_STAGE_READ_SETTINGS && latest.tick_ms==1);
  CHECK(!f.status().can_control);
  f.rejectRead=false;
  CHECK(f15_host_prompt(&f.h,F15_REFRESH,0,++f.now));
  CHECK(f.status().can_control && f.saves==1);
  CHECK(f15_host_incident(&f.h,&latest,&saved) && !saved && latest.tick_ms==1);
  CHECK(f15_host_close(&f.h));
}
} // namespace

int main() {
  control_failure(F15_STAGE_READ_SETTINGS,1);
  control_failure(F15_STAGE_SUBMIT,1);
  control_failure(F15_STAGE_READ_SETTINGS,4); // post-submit readback
  engine_failure(F15_STAGE_READ_ENGINE,1,false);
  engine_failure(F15_STAGE_CONDITIONS,1);
  engine_failure(F15_STAGE_ARCHIVE,1);
  engine_failure(F15_STAGE_CLEAR,1,true,true);
  engine_failure(F15_STAGE_READ_ENGINE,2); // preflight reread
  engine_failure(F15_STAGE_READ_ENGINE,3); // post-clear readback
  engine_failure(F15_STAGE_RENDER,2);      // stop midway through a page
  failed_logger();
  std::printf("Host rescue: %u checks passed.\n",checks);
}
