/* This translation unit is compiled as C99 and linked to the C++14 host. */
#include "f15_host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
static void check(int ok,int line) {
  ++checks;
  if (!ok) {
    fprintf(stderr,"C host check failed on line %d\n",line);
    exit(1);
  }
}
#define CHECK(x) check(!!(x),__LINE__)

typedef struct {
  f15_host *host;
  f15_settings settings;
  f15_report report,saved;
  f15_conditions safety;
  uint32_t quality,accepted;
  int settings_ok,submit_ok,safety_ok,archive_ok,clear_ok;
  unsigned proposals,reads,saves,clears;
  unsigned incidents;
  f15_incident event;
  int persisted,wrong_reply,limited_readback;
} fixture;

static int persist(void *ctx,const f15_incident *event) {
  fixture *f=(fixture*)ctx;
  f15_incident latest;
  uint32_t saved;
  CHECK(!f15_host_close(f->host));
  CHECK(!f15_host_incident(f->host,&latest,&saved));
  ++f->incidents;
  f->event=*event;
  return f->persisted;
}

static void incident(fixture *f,unsigned count,unsigned stage,unsigned reason,uint64_t delta) {
  f15_incident latest;
  uint32_t saved;
  CHECK(f->incidents==count);
  CHECK(f15_host_incident(f->host,&latest,&saved));
  CHECK(latest.version==F15_INCIDENT_ABI && latest.area==F15_AREA_IDRIVE);
  CHECK(latest.stage==stage && latest.reason==reason && latest.tick_ms==delta);
  CHECK(f->event.stage==stage && f->event.reason==reason && f->event.tick_ms==delta);
  CHECK(saved==(uint32_t)(f->persisted==1));
}

static f15_status view(f15_host *h) {
  f15_status v;
  CHECK(f15_host_view(h,&v));
  return v;
}

static int read_settings(void *ctx,uint64_t now,f15_settings *out) {
  fixture *f=(fixture*)ctx;
  CHECK(!f15_host_close(f->host)); /* nested teardown forbidden */
  ++f->settings.sequence;
  f->settings.captured_ms=now;
  *out=f->settings;
  return f->settings_ok;
}
static int submit(void *ctx,const f15_change *change,f15_reply *out) {
  fixture *f=(fixture*)ctx;
  CHECK(change->session==f->settings.session && change->sequence==f->settings.sequence);
  CHECK(change->ticket);
  ++f->proposals;
  out->session=change->session;
  out->ticket=change->ticket+(unsigned)f->wrong_reply;
  out->accepted=f->accepted;
  if (f->submit_ok==1 && f->accepted==1) {
    if (change->choice<=F15_CLOSED) f->settings.flap=change->choice;
    else if (change->choice<=F15_MAP4) f->settings.map=change->choice;
    else if (change->choice<=F15_SOUND_ON) f->settings.sound=change->choice;
    else f->settings.burble=change->choice;
  }
  return f->submit_ok;
}
static uint32_t read_engine(void *ctx,f15_report *out) {
  fixture *f=(fixture*)ctx;
  ++f->reads;
  ++f->report.revision;
  *out=f->report;
  return f->quality;
}
static int conditions(void *ctx,f15_conditions *out) {
  const fixture *f=(const fixture*)ctx;
  *out=f->safety;
  return f->safety_ok;
}
static int archive(void *ctx,const f15_report *report) {
  fixture *f=(fixture*)ctx;
  CHECK(report->count==f->report.count && report->session==f->report.session);
  CHECK(!f15_host_back(f->host));
  ++f->saves;
  f->saved=*report;
  return f->archive_ok;
}
static int clear_eligible(void *ctx,const f15_report *r) {
  fixture *f=(fixture*)ctx;
  CHECK(f->saves && f->saved.revision<r->revision);
  CHECK(r->count==5 && r->rows[4].kind==F15_DTC_PERMANENT);
  CHECK(f->safety.parked==1 && f->safety.ignition_on==1 && f->safety.engine_off==1);
  ++f->clears;
  if (f->clear_ok==1) {
    f->report.rows[0]=f->report.rows[4];
    f->report.count=1;
    if (f->limited_readback) f->quality=F15_REPORT_PARTIAL;
  }
  return f->clear_ok;
}

static f15_config configure(fixture *f,f15_host *host) {
  unsigned i;
  f15_config c=f15_config_init();
  memset(f,0,sizeof *f);
  f->host=host;
  f->settings.session=1;
  f->settings.profile=1;
  f->settings.parked=f->settings.ignition_on=f->settings.engine_off=1;
  f->settings.map=F15_MAP1;
  f->settings.flap=F15_AUTO;
  f->settings.sound=F15_SOUND_OFF;
  f->settings.burble=F15_BURBLE_OFF;
  f->settings.supported=0x3ffe;
  f->report.session=f->safety.session=11;
  f->safety.parked=f->safety.ignition_on=f->safety.engine_off=f->safety.clear_supported=1;
  f->settings_ok=f->submit_ok=f->safety_ok=f->archive_ok=f->clear_ok=1;
  f->quality=F15_REPORT_COMPLETE;
  f->accepted=1;
  f->report.count=5;
  for (i=0;i<5;++i) {
    memcpy(f->report.rows[i].code,"A00100",7);
    f->report.rows[i].code[3]=(char)('1'+i);
    f->report.rows[i].kind=F15_DTC_STORED;
  }
  memcpy(f->report.rows[0].description,"Synthetic example",18);
  f->report.rows[1].kind=F15_DTC_PENDING;
  f->report.rows[1].status=4;
  f->report.rows[4].kind=F15_DTC_PERMANENT;
  memcpy(f->report.rows[4].code,"P0420",6);
  c.context=f;
  f->persisted=1;
  c.rescue.context=f;
  c.rescue.save=persist;
  c.read_settings=read_settings;
  c.submit=submit;
  c.read_engine=read_engine;
  c.conditions=conditions;
  c.archive=archive;
  c.clear_eligible=clear_eligible;
  c.access=F15_READ_SETTINGS|F15_CHANGE_SETTINGS|F15_READ_ENGINE|F15_CLEAR_ENGINE;
  return c;
}

typedef struct {
  f15_host *active,*other;
  unsigned calls;
  char labels[100][128];
} display;
static void update(void *ctx,uint32_t id,const char *label) {
  display *d=(display*)ctx;
  f15_status v;
  CHECK(!f15_host_view(d->active,&v));
  CHECK(!f15_host_show_readonly(d->active,F15_BOOTMOD3,104,0));
  CHECK(f15_host_view(d->other,&v));
  CHECK(id<100 && label && strlen(label)<sizeof d->labels[0]);
  memcpy(d->labels[id],label,strlen(label)+1);
  ++d->calls;
}

static void lifecycle(void) {
  fixture f;
  f15_host h=F15_HOST_INIT,copy=F15_HOST_INIT;
  f15_config c=f15_config_init();
  f15_config bad=c;
  f15_incident event;
  uint32_t saved;
  f15_report report;
  f15_status v;
  size_t i;
  CHECK(!f15_host_open(NULL,&c));
  CHECK(!f15_host_open(&h,NULL));
  ++bad.abi;
  CHECK(!f15_host_open(&h,&bad));
  bad=c;
  --bad.size;
  CHECK(!f15_host_open(&h,&bad));
  bad=c;
  bad.access=16;
  CHECK(!f15_host_open(&h,&bad));
  CHECK(!f15_host_view(&h,&v));
  CHECK(!f15_host_action(&h,0,0,0,0,0));
  CHECK(!f15_host_prompt(&h,0,0,0));
  CHECK(!f15_host_enabled(&h,0,0,0));
  CHECK(!f15_host_render(&h,NULL,NULL));
  CHECK(!f15_host_report(&h,&report));
  CHECK(!f15_host_back(&h));
  CHECK(!f15_host_show_readonly(&h,F15_BOOTMOD3,100,0));
  CHECK(!f15_host_close(&h));
  CHECK(!f15_host_disconnect(&h));
  CHECK(!f15_host_tick(NULL,0));
  CHECK(!c.access && !c.rescue.save && !c.rescue.context);
  CHECK(!f15_host_incident(&h,&event,&saved));
  c.access=15; /* granting access cannot create missing callbacks */
  CHECK(f15_host_open(&h,&c));
  CHECK(!f15_host_open(&h,&c));
  CHECK(!f15_host_incident(&h,&event,&saved));
  CHECK(!f15_host_incident(&h,NULL,&saved));
  CHECK(!f15_host_incident(&h,&event,NULL));
  CHECK(!f15_host_view(&h,NULL));
  CHECK(!f15_host_report(&h,NULL));
  CHECK(!f15_host_render(&h,NULL,NULL));
  CHECK(!f15_host_report(&h,&report) && !report.count);
  copy=h;
  CHECK(!f15_host_view(&copy,&v));
  CHECK(!f15_host_show_readonly(&copy,F15_BOOTMOD3,100,0));
  CHECK(!f15_host_close(&copy));
  v=view(&h);
  CHECK(!v.app && !v.can_refresh && !v.can_read && !v.can_control && !v.can_clear);
  CHECK(!f15_host_enabled(&h,0,0,10));
  CHECK(f15_host_action(&h,F15_BOOTMOD3,0,10,10,0));
  CHECK(!f15_host_prompt(&h,F15_REFRESH,0,11));
  CHECK(!f15_host_prompt(&h,0,0,12));
  CHECK(!f15_host_prompt(&h,6,0,13));
  CHECK(!f15_host_action(&h,F15_BOOTMOD3,100,21,14,0));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,0,10,15,1));
  CHECK(f15_host_tick(&h,18));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,0,10,17,0));
  CHECK(!view(&h).app);
  CHECK(!f15_host_prompt(&h,F15_REFRESH,0,16));
  CHECK(!f15_host_tick(&h,15));
  CHECK(f15_host_incident(&h,&event,&saved));
  CHECK(!saved && event.stage==F15_STAGE_CLOCK && event.reason==F15_REASON_INVALID);
  CHECK(event.tick_ms==8); /* elapsed through the last valid tick */
  CHECK(f15_host_close(&h));
  for (i=0;i<sizeof h.storage.bytes && !h.storage.bytes[i];++i) {}
  CHECK(i==sizeof h.storage.bytes);
  c=configure(&f,&h);
  c.access=0;
  CHECK(f15_host_open(&h,&c));
  c.access=15; /* the host took a copy */
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,0,10,1,0));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,23,2,0));
  CHECK(!f.reads);
  CHECK(f15_host_close(&h));
}

static void display_policy(void) {
  f15_host h=F15_HOST_INIT;
  f15_config c=f15_config_init();
  unsigned access;
  CHECK(!f15_host_show_readonly(NULL,F15_BOOTMOD3,100,0));
  /* Even without callbacks, only the requested app's read bit is permitted. */
  for (access=0;access<=15;++access) {
    c.access=access;
    CHECK(f15_host_open(&h,&c));
    CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,100,0)==
          (!access || access==F15_READ_SETTINGS));
    CHECK(f15_host_close(&h));
    CHECK(f15_host_open(&h,&c));
    CHECK(f15_host_show_readonly(&h,F15_ENGINE_CODES,101,0)==
          (!access || access==F15_READ_ENGINE));
    CHECK(f15_host_close(&h));
  }
  c.access=0;
  CHECK(f15_host_open(&h,&c));
  CHECK(!f15_host_show_readonly(&h,0,100,0));
  CHECK(!f15_host_show_readonly(&h,UINT32_MAX,101,0));
  CHECK(!f15_host_show_readonly(&h,256+F15_BOOTMOD3,100,0));
  CHECK(!f15_host_show_readonly(&h,F15_BOOTMOD3,101,0));
  CHECK(!f15_host_show_readonly(&h,F15_BOOTMOD3,UINT32_MAX,0));
  CHECK(f15_host_tick(&h,1));
  CHECK(!f15_host_show_readonly(&h,F15_ENGINE_CODES,101,0));
  CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,104,1));
  CHECK(!f15_host_prompt(&h,F15_REFRESH,0,1));
  CHECK(!f15_host_show_readonly(&h,F15_ENGINE_CODES,101,1));
  CHECK(!view(&h).app && !view(&h).state);
  CHECK(f15_host_disconnect(&h));
  CHECK(!f15_host_show_readonly(&h,F15_ENGINE_CODES,101,1));
  CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,100,1));
  CHECK(f15_host_close(&h));
}

static void display_settings(void) {
  const uint32_t states[]={100,102,103,104};
  const uint32_t choices[]={21,25,28,30};
  const char *labels[]={"Map 1","Auto","Off","Off"};
  f15_host h=F15_HOST_INIT,other=F15_HOST_INIT;
  fixture f;
  f15_config c=configure(&f,&h);
  display d;
  f15_status v;
  unsigned i;
  c.access=F15_READ_SETTINGS;
  CHECK(f15_host_open(&h,&c));
  CHECK(f15_host_open(&other,&c));
  CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,104,1));
  CHECK(!f.settings.sequence);
  for (i=0;i<4;++i) {
    memset(&d,0,sizeof d);
    d.active=&h;
    d.other=&other;
    CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,states[i],3+i));
    CHECK(view(&h).map==F15_UNKNOWN && f.settings.sequence==i);
    CHECK(f15_host_prompt(&h,F15_REFRESH,0,3+i));
    v=view(&h);
    CHECK(v.app==F15_BOOTMOD3 && v.state==states[i] && !v.page);
    CHECK(v.can_refresh && !v.can_control && !v.can_read && !v.can_clear);
    CHECK(f15_host_render(&h,&d,update));
    CHECK(d.calls==1 && !strcmp(d.labels[50+i],labels[i]));
    CHECK(!f15_host_action(&h,F15_BOOTMOD3,states[i],choices[i],3+i,0));
    CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,23,3+i,0));
    CHECK(f15_host_back(&h));
    CHECK(!view(&h).app && !view(&h).state);
    CHECK(f15_host_render(&h,&d,update) && d.calls==1);
    CHECK(!f15_host_prompt(&h,F15_REFRESH,0,3+i));
    CHECK(!f15_host_action(&h,F15_BOOTMOD3,0,10,3+i,0));
    CHECK(f.settings.sequence==i+1 && !f.proposals && !f.reads);
  }
  CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,102,7));
  CHECK(!f15_host_show_readonly(&h,F15_BOOTMOD3,105,7));
  CHECK(!view(&h).app && !f15_host_prompt(&h,F15_REFRESH,0,7));
  CHECK(f15_host_show_readonly(&h,F15_BOOTMOD3,103,8));
  CHECK(!f15_host_show_readonly(&h,F15_BOOTMOD3,104,7));
  incident(&f,1,F15_STAGE_CLOCK,F15_REASON_INVALID,7);
  CHECK(!view(&h).app && !f15_host_prompt(&h,F15_REFRESH,0,9));
  CHECK(f.settings.sequence==4 && !f.proposals && !f.reads);
  CHECK(f15_host_close(&h));
  CHECK(f15_host_close(&other));
}

static void display_engine(void) {
  f15_host h=F15_HOST_INIT,other=F15_HOST_INIT;
  fixture f;
  f15_config c=configure(&f,&h);
  display d;
  f15_status v;
  memset(&d,0,sizeof d);
  d.active=&h;
  d.other=&other;
  c.access=F15_READ_ENGINE;
  CHECK(f15_host_open(&h,&c));
  CHECK(f15_host_open(&other,&c));
  CHECK(f15_host_show_readonly(&h,F15_ENGINE_CODES,101,1));
  v=view(&h);
  CHECK(v.app==F15_ENGINE_CODES && v.state==101 && !v.page);
  CHECK(v.can_read && !v.can_clear && !v.can_refresh && !v.can_control);
  CHECK(!f.reads && !f15_host_prompt(&h,F15_REFRESH,0,1));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,23,2,0));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,25,2,0));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,29,3,0));
  CHECK(f15_host_show_readonly(&h,F15_ENGINE_CODES,101,3));
  CHECK(view(&h).page==1 && f.reads==1);
  CHECK(f15_host_render(&h,&d,update));
  CHECK(d.calls==9 && !strcmp(d.labels[81],"P0420 Permanent"));
  CHECK(!f15_host_show_readonly(&h,F15_ENGINE_CODES,102,4));
  CHECK(!view(&h).app && !f15_host_action(&h,F15_ENGINE_CODES,101,23,4,0));
  CHECK(f15_host_show_readonly(&h,F15_ENGINE_CODES,101,5));
  CHECK(!view(&h).page && !view(&h).count && f15_host_back(&h));
  CHECK(!view(&h).app && !view(&h).state);
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,0,10,6,0));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,23,6,0));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,29,6,0));
  CHECK(f.reads==1 && !f.settings.sequence && !f.saves && !f.clears);
  CHECK(f15_host_close(&h));
  CHECK(f15_host_close(&other));
}

static void controls(void) {
  f15_host h=F15_HOST_INIT;
  fixture f;
  f15_config c=configure(&f,&h);
  f15_status v;
  const uint32_t actions[]={23,26,29,32};
  const uint32_t choices[]={F15_MAP3,F15_OPEN,F15_SOUND_ON,F15_BURBLE_8};
  unsigned i;
  uint64_t now=0;
  CHECK(f15_host_open(&h,&c));
  CHECK(f15_host_action(&h,F15_BOOTMOD3,0,10,++now,0));
  CHECK(!f.settings.sequence);
  CHECK(!f15_host_prompt(&h,F15_REFRESH,25,++now));
  CHECK(!f.settings.sequence);
  CHECK(!f15_host_action(&h,F15_BOOTMOD3,100,11,++now,0));
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  v=view(&h);
  CHECK(v.can_control && v.map==F15_MAP1 && v.supported==0x3ffe);
  for (i=0;i<4;i++) {
    uint32_t state=100;
    if (i) {
      CHECK(f15_host_action(&h,F15_BOOTMOD3,100,11+i,++now,0));
      state=101+i;
    }
    CHECK(f15_host_enabled(&h,F15_BOOTMOD3,state,actions[i]));
    CHECK(f15_host_action(&h,F15_BOOTMOD3,state,actions[i],++now,0));
    v=view(&h);
    CHECK(v.control_status==F15_CONTROL_PENDING && v.choice==choices[i]);
    CHECK(v.control_ticket && f.proposals==i);
    CHECK(!f15_host_show_readonly(&h,F15_BOOTMOD3,104,now+30000));
    CHECK(view(&h).control_ticket==v.control_ticket && view(&h).state==state);
    CHECK(f15_host_prompt(&h,F15_CONFIRM_CONTROL,v.control_ticket,++now));
    CHECK(!f15_host_prompt(&h,F15_CONFIRM_CONTROL,v.control_ticket,++now));
    CHECK(view(&h).control_status==F15_CONTROL_VERIFIED && f.proposals==i+1);
    if (i) CHECK(f15_host_back(&h));
  }
  v=view(&h);
  CHECK(v.flap==F15_OPEN && v.position==F15_POSITION_UNKNOWN);
  CHECK(v.map==F15_MAP3 && v.sound==F15_SOUND_ON && v.burble==F15_BURBLE_8);
  CHECK(f15_host_action(&h,F15_BOOTMOD3,100,21,++now,0));
  v=view(&h);
  CHECK(!f15_host_prompt(&h,F15_CONFIRM_CONTROL,v.control_ticket+1,++now));
  CHECK(!view(&h).control_ticket && f.proposals==4);
  CHECK(f15_host_action(&h,F15_BOOTMOD3,100,21,++now,0));
  CHECK(f15_host_prompt(&h,F15_CANCEL_CONTROL,0,++now));
  CHECK(!view(&h).control_ticket && f.proposals==4);

  for (i=0;i<2;++i) {
    f.submit_ok=i ? 1 : -1;
    f.accepted=i ? 2 : 1;
    CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
    CHECK(f15_host_action(&h,F15_BOOTMOD3,100,21,++now,0));
    v=view(&h);
    CHECK(f15_host_prompt(&h,F15_CONFIRM_CONTROL,v.control_ticket,++now));
    CHECK(view(&h).control_status==F15_CONTROL_FAILED);
    incident(&f,i+1,F15_STAGE_SUBMIT,F15_REASON_FAILURE,now-1);
  }
  f.settings_ok=-1;
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  CHECK(!view(&h).can_control);
  incident(&f,3,F15_STAGE_READ_SETTINGS,F15_REASON_FAILURE,now-1);
  f.settings_ok=1;
  f.settings.parked=2;
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  CHECK(!view(&h).can_control);
  f.settings.parked=1;
  f.settings.map=256+F15_MAP1;
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  CHECK(!view(&h).can_control);
  f.settings.map=F15_MAP3;
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  CHECK(f15_host_action(&h,F15_BOOTMOD3,100,21,++now,0));
  v=view(&h);
  now+=10000;
  CHECK(f15_host_tick(&h,now));
  CHECK(!view(&h).control_ticket);
  CHECK(!f15_host_prompt(&h,F15_CONFIRM_CONTROL,v.control_ticket,++now));
  CHECK(f.proposals==6 && f.incidents==5);
  f.persisted=0;
  f.settings.session=0;
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  incident(&f,6,F15_STAGE_READ_SETTINGS,F15_REASON_INVALID,now-1);
  f.persisted=2;
  f.settings.session=1;
  f.wrong_reply=1;
  f.accepted=1;
  CHECK(f15_host_prompt(&h,F15_REFRESH,0,++now));
  CHECK(f15_host_action(&h,F15_BOOTMOD3,100,21,++now,0));
  v=view(&h);
  CHECK(f15_host_prompt(&h,F15_CONFIRM_CONTROL,v.control_ticket,++now));
  incident(&f,7,F15_STAGE_SUBMIT,F15_REASON_UNVERIFIED,now-1);
  CHECK(view(&h).control_status==F15_CONTROL_STALE);
  CHECK(f15_host_disconnect(&h));
  CHECK(!view(&h).app);
  CHECK(f15_host_close(&h));
}

static void diagnostics(void) {
  f15_host h=F15_HOST_INIT,other=F15_HOST_INIT;
  fixture f;
  f15_config c=configure(&f,&h);
  f15_status v;
  f15_report r;
  uint32_t old,captured;
  display d;
  memset(&d,0,sizeof d);
  d.active=&h;
  d.other=&other;
  CHECK(f15_host_open(&h,&c));
  CHECK(f15_host_open(&other,&c));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,0,10,1,0));
  CHECK(!f.reads && !f.clears);
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,23,2,0));
  CHECK(f15_host_report(&h,&r) && r.count==5);
  CHECK(r.rows[1].kind==F15_DTC_PENDING && r.rows[1].status==4);
  CHECK(!strcmp(r.rows[0].description,"Synthetic example"));
  CHECK(f15_host_render(&h,&d,update));
  CHECK(d.calls==9 && !strcmp(d.labels[81],"A00100 Stored"));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,29,3,0));
  CHECK(f15_host_render(&h,&d,update));
  CHECK(!strcmp(d.labels[81],"P0420 Permanent") && !d.labels[82][0]);
  v=view(&h);
  CHECK(v.report_id && v.can_clear && v.page==1 && v.quality==F15_REPORT_COMPLETE);
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,25,4,0));
  CHECK(!f15_host_prompt(&h,F15_REPAIR_CONFIRMED,v.report_id+1,5));
  CHECK(!f.saves && !f.clears);
  CHECK(f15_host_prompt(&h,F15_REPAIR_CONFIRMED,v.report_id,6));
  old=view(&h).clear_ticket;
  CHECK(old && f.saves==1 && !f.clears);
  CHECK(f15_host_prompt(&h,F15_CANCEL_CLEAR,0,7));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,25,8,0));
  CHECK(f15_host_prompt(&h,F15_REPAIR_CONFIRMED,v.report_id,9));
  captured=view(&h).clear_ticket;
  CHECK(captured && old!=captured);
  CHECK(!f15_host_action(&h,F15_BOOTMOD3,102,27,10,0));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,102,27,11,old));
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,102,27,12,0));
  CHECK(!f.clears && f.reads==1);
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,102,27,13,captured));
  CHECK(f.clears==1 && f.reads==3);
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,102,27,14,captured));
  CHECK(f15_host_report(&h,&r) && r.count==1 && r.rows[0].kind==F15_DTC_PERMANENT);
  CHECK(view(&h).engine_status==F15_ENGINE_REMAINING);
  CHECK(!view(&other).count && !view(&other).app);
  CHECK(!f.incidents); /* interlocks, cancellations and stale clicks are expected */
  CHECK(f15_host_close(&other));
  CHECK(f15_host_close(&h));
}

static void rejected_reports(void) {
  unsigned i;
  for (i=0;i<13;++i) {
    f15_host h=F15_HOST_INIT;
    fixture f;
    f15_config c=configure(&f,&h);
    f15_status v;
    f15_report r;
    switch (i) {
      case 0: f.quality=0; break;
      case 1: f.quality=99; break;
      case 2: f.quality=F15_REPORT_UNSUPPORTED; break;
      case 3: f.report.count=F15_REPORT_MAX+1; break;
      case 4: f.report.imported=2; break;
      case 5: f.report.rows[0].kind=123; break;
      case 6: memset(f.report.rows[0].code,'A',7); break;
      case 7: memset(f.report.rows[0].description,'X',128); break;
      case 8: f.report.rows[0].status=256; break;
      case 9: f.report.rows[0].kind=F15_DTC_UNKNOWN; break;
      case 10: f.report.imported=1; break;
      case 11: f.quality=F15_REPORT_PARTIAL; break;
      case 12: f.report.revision=((uint64_t)1)<<32; break;
    }
    CHECK(f15_host_open(&h,&c));
    CHECK(f15_host_action(&h,F15_ENGINE_CODES,0,10,1,0));
    CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,23,2,0));
    v=view(&h);
    CHECK(!v.can_clear);
    CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,25,3,0));
    if (i<9) {
      CHECK(!f15_host_report(&h,&r) && !r.count);
      CHECK(v.quality==(i==2 ? F15_REPORT_UNSUPPORTED : F15_REPORT_FAILED));
    } else {
      CHECK(f15_host_report(&h,&r));
      if (i==9) CHECK(r.rows[0].kind==F15_DTC_UNKNOWN);
      if (i==10) CHECK(r.imported && v.imported);
      if (i==11) CHECK(v.quality==F15_REPORT_PARTIAL);
      if (i==12) CHECK(!v.report_id && r.revision==f.report.revision);
    }
    if (i<9) incident(&f,1,F15_STAGE_READ_ENGINE,i==0 || i==2 ? F15_REASON_FAILURE : F15_REASON_INVALID,1);
    else if (i==11) incident(&f,1,F15_STAGE_READ_ENGINE,F15_REASON_UNVERIFIED,1);
    else CHECK(!f.incidents);
    CHECK(!f.saves && !f.clears && f15_host_close(&h));
  }
}

static void clear_guards(void) {
  unsigned i;
  for (i=0;i<8;++i) {
    f15_host h=F15_HOST_INIT;
    fixture f;
    f15_config c=configure(&f,&h);
    uint32_t ticket;
    f15_status v;
    if (i==0) f.safety_ok=-1;
    if (i==1) f.safety.engine_off=3;
    if (i==2) f.archive_ok=-1;
    CHECK(f15_host_open(&h,&c));
    CHECK(f15_host_action(&h,F15_ENGINE_CODES,0,10,1,0));
    CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,23,2,0));
    v=view(&h);
    CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,25,3,0));
    CHECK(f15_host_prompt(&h,F15_REPAIR_CONFIRMED,v.report_id,4));
    ticket=view(&h).clear_ticket;
    if (i<3) CHECK(!ticket);
    if (i==3) {
      CHECK(ticket && f15_host_tick(&h,20004));
      CHECK(!f15_host_action(&h,F15_ENGINE_CODES,102,27,20005,ticket));
    }
    if (i==4) {
      f.safety.parked=0;
      CHECK(f15_host_action(&h,F15_ENGINE_CODES,102,27,5,ticket));
      CHECK(view(&h).engine_status==F15_ENGINE_UNSAFE);
    }
    if (i<2) incident(&f,1,F15_STAGE_CONDITIONS,F15_REASON_FAILURE,3);
    if (i==2) incident(&f,1,F15_STAGE_ARCHIVE,F15_REASON_FAILURE,3);
    if (i==3 || i==4) CHECK(!f.incidents);
    if (i>=5) {
      if (i==5) f.clear_ok=0;
      if (i==6) f.limited_readback=1;
      if (i==7) f.report.rows[0].status=4;
      CHECK(f15_host_action(&h,F15_ENGINE_CODES,102,27,5,ticket));
      CHECK(!f15_host_action(&h,F15_ENGINE_CODES,102,27,6,ticket));
      if (i==5) incident(&f,1,F15_STAGE_CLEAR,F15_REASON_FAILURE,4);
      if (i==6) incident(&f,1,F15_STAGE_CLEAR,F15_REASON_UNVERIFIED,4);
      if (i==7) incident(&f,1,F15_STAGE_READ_ENGINE,F15_REASON_INVALID,4);
    }
    CHECK(f.clears==(unsigned)(i==5 || i==6) && f15_host_close(&h));
  }
}

static void imported_text(void) {
  const char good[]="Engine: 2 codes\r\nA00100  status 08\r\nA00200  status 04\r\n";
  const char partial[]="Engine: 1 code (pending/confirmed only)\nA00300  status 01\n";
  const char bad[]="Engine: 1 code\nA00000  status 08\nbad extra row\n";
  const char empty[]="Engine: 0 codes";
  f15_host h=F15_HOST_INIT;
  fixture f;
  f15_config c=configure(&f,&h);
  f15_report r;
  f15_status v;
  unsigned i;
  char large[1024];
  int used=snprintf(large,sizeof large,"Engine: 33 codes\n");
  CHECK(used>0);
  for (i=0;i<33;++i) {
    int n=snprintf(large+used,sizeof large-(size_t)used,"%06X  status 08\n",i+1);
    CHECK(n>0 && n<(int)sizeof large-used);
    used+=n;
  }
  CHECK(f15_decode_deck(large,(size_t)used,&r)==F15_REPORT_PARTIAL);
  CHECK(r.imported && r.count==F15_REPORT_MAX);
  CHECK(f15_decode_deck(NULL,0,&r)==F15_REPORT_FAILED);
  CHECK(r.imported && !r.count);
  CHECK(f15_decode_deck(good,sizeof good-1,NULL)==F15_REPORT_FAILED);
  CHECK(f15_decode_deck(good,8193,&r)==F15_REPORT_FAILED);
  CHECK(f15_decode_deck(good,sizeof good,&r)==F15_REPORT_FAILED); /* trailing NUL */
  CHECK(f15_decode_deck(empty,sizeof empty-1,&r)==F15_REPORT_COMPLETE);
  CHECK(r.imported && !r.count && !r.session && !r.revision);
  CHECK(f15_decode_deck(partial,sizeof partial-1,&r)==F15_REPORT_PARTIAL);
  CHECK(r.count==1 && r.rows[0].kind==F15_DTC_UNKNOWN);
  CHECK(f15_decode_deck(bad,sizeof bad-1,&r)==F15_REPORT_FAILED);
  CHECK(r.imported && !r.count && !r.rows[0].code[0]);
  CHECK(f15_decode_deck(good,sizeof good-1,&f.report)==F15_REPORT_COMPLETE);
  CHECK(f.report.imported && f.report.count==2 && !f.report.session && !f.report.revision);
  CHECK(f.report.rows[0].kind==F15_DTC_STORED && !strcmp(f.report.rows[0].code,"A00100"));
  CHECK(f.report.rows[1].kind==F15_DTC_PENDING && f.report.rows[1].status==4);
  CHECK(!f15_host_view(&h,&v) && !f.reads);
  /* A display provider can assign a local revision, preserving imported. */
  f.report.session=1;
  CHECK(f15_host_open(&h,&c));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,0,10,1,0));
  CHECK(f15_host_action(&h,F15_ENGINE_CODES,101,23,2,0));
  v=view(&h);
  CHECK(v.imported && !v.can_clear && v.count==2);
  CHECK(!f15_host_action(&h,F15_ENGINE_CODES,101,25,3,0));
  CHECK(!f.saves && !f.clears);
  CHECK(f15_host_close(&h));
}

#ifdef F15_TEST_ARM_ENTRY
int f15_vehicle_arm_check(void);
#endif

int main(void) {
#ifdef F15_TEST_ARM_ENTRY
  CHECK(f15_vehicle_arm_check()==1);
  puts("Six C++98 My Vehicle pages exercised on ARM.");
#endif
  imported_text();
  lifecycle();
  display_policy();
  display_settings();
  display_engine();
  controls();
  diagnostics();
  rejected_reports();
  clear_guards();
  printf("C host boundary: %u checks passed.\n",checks);
  return 0;
}
