// An independent model of ID6 option, selection and confirmation events.
#include "f15_idrive.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace f15::idrive;

namespace {
constexpr App bm=App::Bootmod3Suite, engine=App::EngineCodes;
unsigned checks=0;

void check(bool valid, int line) {
  ++checks;
  if (!valid) {
    fprintf(stderr,"iDrive adapter check failed on line %d\n",line);
    exit(1);
  }
}
#define CHECK(x) check((x),__LINE__)
void expect(Command cmd, uint32_t op=0, uint32_t value=0) {
  CHECK(cmd.op==op && cmd.value==value);
}
void equal(const char *actual,const char *expected) {
  CHECK(actual && strcmp(actual,expected)==0);
}

struct Display {
  const char* labels[100]={};
  unsigned calls=0;
};
void update(void *opaque,uint32_t id,const char *text) {
  Display& screen=*static_cast<Display*>(opaque);
  CHECK(id<100 && text);
  screen.labels[id]=text;
  ++screen.calls;
}
View capabilities() {
  View v{};
  v.canRefresh=v.canControl=v.canRead=v.canClear=v.complete=true;
  v.supported=0x3ffe;
  v.controls[0]="Map 2";
  v.controls[1]="OEM";
  v.controls[2]="Sound off";
  v.controls[3]="Burble 4";
  return v;
}

void navigation() {
  Menu m;
  View v;
  Display out;
  CHECK(m.app()==App::None && !m.state() && !m.page());
  equal(m.model(80,v),"");
  m.render(v,&out,nullptr);
  m.render(v,&out,update);
  CHECK(out.calls==0);
  expect(m.translate(App::None,0,10,v));
  expect(m.translate(static_cast<App>(1234),0,10,v));
  expect(m.translate(App::None,0,27,v));
  expect(m.prompt(Prompt::RepairConfirmed,1,v));
  CHECK(m.app()==App::None);

  // Neither opening the map page nor visibility 11 is a diagnostic request.
  expect(m.translate(bm,0,10,v));
  CHECK(m.app()==bm && m.state()==100);
  expect(m.translate(bm,100,11,v));
  expect(m.translate(bm,100,21,v));
  expect(m.translate(bm,100,12,v));
  expect(m.prompt(Prompt::Refresh,0,v));
  expect(m.prompt(Prompt::ConfirmControl,1,v));
  CHECK(m.state()==100);
  equal(m.model(50,v),"");

  v=capabilities();
  expect(m.translate(engine,100,23,v));
  expect(m.translate(bm,101,23,v));
  expect(m.translate(bm,100,10,v));
  expect(m.translate(bm,100,0,v));
  expect(m.translate(bm,100,UINT32_MAX,v));
  expect(m.prompt(Prompt::Refresh,0,v),1);
  v.controlTicket=9;
  expect(m.prompt(Prompt::Refresh,0,v));
  expect(m.translate(bm,100,21,v));
  v.controlTicket=0;
  v.clearTicket=7;
  expect(m.prompt(Prompt::Refresh,0,v));
  expect(m.translate(bm,100,21,v));
  v.clearTicket=0;
  v.supported=1; // bit zero is reserved
  expect(m.translate(bm,100,12,v));
  CHECK(m.state()==100);
  expect(m.translate(bm,100,24,v));
  v.supported=1u<<8;
  expect(m.translate(bm,100,13,v));
  CHECK(m.state()==103);
  expect(m.prompt(Prompt::Refresh,0,v),1);
  CHECK(m.state()==103);
  expect(m.translate(bm,103,29,v));
  expect(m.translate(bm,103,28,v),2,8);
  m.back();
  CHECK(m.state()==100);
  expect(m.prompt(Prompt::CancelControl,0,v));
  m.back();
  CHECK(m.app()==App::None);
}

void directDisplay() {
  // Even a stale view advertising writable capabilities cannot rearm a
  // proposal, open a clear prompt or navigate away from a direct page.
  Menu settings,diagnostics;
  View v=capabilities();
  expect(settings.translate(bm,0,10,v));
  expect(settings.translate(bm,100,21,v),2,4);
  CHECK(settings.showReadOnly(bm,100));
  v.controlTicket=9;
  expect(settings.prompt(Prompt::ConfirmControl,9,v));
  v.controlTicket=0;
  expect(settings.translate(bm,100,12,v));
  CHECK(settings.state()==100);
  CHECK(settings.showReadOnly(bm,103));
  expect(settings.translate(bm,103,29,v));
  expect(settings.prompt(Prompt::Refresh,0,v),1);
  CHECK(settings.state()==103);
  const Row rows[]={{"A00100 Stored","Synthetic"}};
  v.rows=rows;
  v.count=1;
  v.reportId=7;
  CHECK(diagnostics.showReadOnly(engine,101));
  expect(diagnostics.translate(engine,101,25,v));
  CHECK(diagnostics.state()==101);
  expect(diagnostics.prompt(Prompt::RepairConfirmed,7,v));
  expect(diagnostics.translate(engine,101,23,v),5);
  diagnostics.back();
  expect(diagnostics.translate(engine,0,10,v));
  CHECK(!diagnostics.state() && diagnostics.app()==App::None);
}

void choices() {
  // IDs 23, 25, 27 and 29 also have completely different EngineCodes meanings.
  struct Page { unsigned option,state,model,action,first,count; };
  const Page pages[]={{0,100,50,21,4,4},{12,102,51,25,1,3},
                      {13,103,52,28,8,2},{14,104,53,30,10,4}};
  for (const Page& p:pages) {
    Menu m;
    View v=capabilities();
    expect(m.translate(bm,0,10,v));
    if (p.option) expect(m.translate(bm,100,p.option,v));
    CHECK(m.state()==p.state);
    // Expired changes stay locked. Manual reads remain available on every page.
    v.canControl=false;
    expect(m.prompt(Prompt::Refresh,0,v),1);
    CHECK(m.state()==p.state);
    v.canRefresh=false;
    expect(m.prompt(Prompt::Refresh,0,v));
    v.canControl=v.canRefresh=true;
    Display out;
    m.render(v,&out,update);
    CHECK(out.calls==1);
    equal(out.labels[p.model],v.controls[p.model-50]);
    equal(m.model(80,v),"");
    for (unsigned action=0;action<40;++action) {
      bool visible=action>=p.action && action<p.action+p.count;
      if (p.state==100 && action>=12 && action<=14) visible=true;
      CHECK(m.enabled(bm,p.state,action,v)==visible);
      CHECK(!m.enabled(engine,p.state,action,v));
    }
    for (unsigned i=0;i<p.count;++i) {
      const unsigned choice=p.first+i;
      v.supported=1u<<choice;
      expect(m.translate(bm,p.state,p.action+i,v),2,choice);
      v.controlTicket=101+i;
      expect(m.prompt(Prompt::Refresh,0,v));
      expect(m.translate(bm,p.state,p.action+i,v));
      expect(m.prompt(Prompt::ConfirmControl,v.controlTicket,v),3,v.controlTicket);
      expect(m.prompt(Prompt::ConfirmControl,v.controlTicket,v));
      v.controlTicket=0;
      v.supported=0x3ffe^(1u<<choice);
      expect(m.translate(bm,p.state,p.action+i,v));
    }
    m.back();
  }
}

void confirmation() {
  Menu m;
  View v=capabilities();
  expect(m.translate(bm,0,10,v));
  expect(m.translate(bm,100,23,v),2,6);
  expect(m.prompt(Prompt::RepairConfirmed,1,v));
  expect(m.prompt(Prompt::CancelControl,0,v),4);
  expect(m.prompt(Prompt::CancelControl,0,v));

  for (unsigned bad=0;bad<5;++bad) {
    v=capabilities();
    expect(m.translate(bm,100,24,v),2,7);
    v.controlTicket=12;
    uint32_t answer=12;
    if (bad==0) answer=0;
    if (bad==1) answer=11;
    if (bad==2) v.canControl=false;
    if (bad==3) v.clearTicket=55;
    if (bad==4) v.supported=0;
    expect(m.prompt(Prompt::ConfirmControl,answer,v));
    v=capabilities();
    v.controlTicket=12;
    expect(m.prompt(Prompt::ConfirmControl,12,v)); // consumed
  }
  m.reset();
  CHECK(m.app()==App::None && !m.state());
}

void reports() {
  Menu m;
  View v;
  Display out;
  expect(m.translate(engine,0,10,v));
  CHECK(m.app()==engine && m.state()==101);
  expect(m.translate(engine,101,23,v));
  expect(m.translate(engine,101,25,v));
  expect(m.translate(engine,101,29,v));
  expect(m.prompt(Prompt::RepairConfirmed,1,v));
  m.render(v,&out,update);
  CHECK(out.calls==9);
  equal(out.labels[80],"");
  equal(out.labels[81],"");
  equal(m.model(0,v),"");
  equal(m.model(UINT32_MAX,v),"");

  const Row rows[]={{"A00100 Active","First"},{"A00200 Pending","Second"},
                    {"A00300 Stored",nullptr},{"A00400 Permanent","Fourth"},
                    {"A00500 Active","Fifth"}};
  v=capabilities();
  v.header="5 engine codes";
  v.count=5;
  v.rows=rows;
  v.reportId=41;
  expect(m.translate(engine,101,23,v),5);
  expect(m.translate(engine,101,27,v));
  expect(m.translate(bm,101,23,v));
  expect(m.translate(engine,101,11,v));
  m.render(v,&out,update);
  equal(out.labels[80],v.header);
  equal(out.labels[81],rows[0].code);
  equal(out.labels[84],rows[3].code);
  equal(out.labels[91],rows[0].detail);
  equal(out.labels[93],"");
  equal(out.labels[94],rows[3].detail);
  equal(m.model(85,v),"");
  equal(m.model(89,v),"");
  equal(m.model(95,v),"");
  expect(m.translate(engine,101,29,v));
  CHECK(m.page()==1);
  m.render(v,&out,update);
  equal(out.labels[81],rows[4].code);
  equal(out.labels[91],rows[4].detail);
  for (unsigned i=1;i<4;++i) {
    equal(out.labels[81+i],"");
    equal(out.labels[91+i],"");
  }
  expect(m.translate(engine,101,29,v));
  CHECK(m.page()==0);
  expect(m.translate(engine,101,29,v));
  CHECK(m.page()==1);
  ++v.reportId;
  equal(m.model(81,v),rows[0].code);
  expect(m.translate(engine,101,29,v));
  CHECK(m.page()==1);
  v.count=4;
  equal(m.model(81,v),rows[0].code);
  CHECK(!m.enabled(engine,101,29,v));
  expect(m.translate(engine,101,23,v),5);
  CHECK(m.page()==0);
  v.clearTicket=1;
  expect(m.translate(engine,101,23,v));
  v.clearTicket=0;
  v.count=MaxRows+1;
  equal(m.model(81,v),"");
  expect(m.translate(engine,101,25,v));
  CHECK(m.state()==101);
  v.count=1;
  v.rows=nullptr;
  equal(m.model(81,v),"");
  expect(m.translate(engine,101,25,v));
  CHECK(m.state()==101);
  m.back();
  CHECK(m.app()==App::None);
}

void clearFlow() {
  Menu m;
  const Row rows[]={{"A00100 Stored","Synthetic"}};
  View v=capabilities();
  v.rows=rows;
  v.count=1;
  v.reportId=7;
  expect(m.translate(engine,0,10,v));
  const Row blank[]={{nullptr,"missing code"}};
  for (unsigned bad=0;bad<5;++bad) {
    View rejected=v;
    if (bad==0) rejected.canClear=false;
    if (bad==1) rejected.complete=false;
    if (bad==2) rejected.count=0;
    if (bad==3) rejected.reportId=0;
    if (bad==4) rejected.rows=blank;
    expect(m.translate(engine,101,25,rejected));
    CHECK(m.state()==101);
  }
  expect(m.translate(engine,101,25,v));
  CHECK(m.state()==102);
  Display out;
  m.render(v,&out,update);
  CHECK(out.calls==3);
  equal(out.labels[89],"Engine fault memory");
  CHECK(strstr(out.labels[90],"freeze-frame")!=nullptr);
  equal(m.model(81,v),"");
  expect(m.translate(engine,102,23,v));
  expect(m.translate(engine,102,27,v));
  expect(m.translate(bm,102,27,v));
  expect(m.prompt(Prompt::ConfirmControl,5,v));
  const uint32_t previousReport=v.reportId;
  expect(m.prompt(Prompt::RepairConfirmed,0,v));
  expect(m.prompt(Prompt::CancelClear,0,v),8);
  CHECK(m.state()==101);

  ++v.reportId;
  expect(m.translate(engine,101,25,v));
  const uint32_t reviewed=v.reportId;
  expect(m.prompt(Prompt::RepairConfirmed,previousReport,v));
  expect(m.prompt(Prompt::RepairConfirmed,1,v)); // a boolean is not the displayed report
  for (unsigned bad=0;bad<4;++bad) {
    View rejected=v;
    if (bad==0) rejected.controlTicket=9;
    if (bad==1) rejected.clearTicket=77;
    if (bad==2) ++rejected.reportId;
    if (bad==3) rejected.complete=false;
    expect(m.prompt(Prompt::RepairConfirmed,reviewed,rejected));
  }
  expect(m.prompt(Prompt::RepairConfirmed,reviewed,v),6,1);
  expect(m.prompt(Prompt::RepairConfirmed,reviewed,v));
  expect(m.translate(engine,102,27,v)); // no host ticket
  v.clearTicket=23;
  const uint32_t stale=v.clearTicket;
  View changed=v;
  ++changed.reportId;
  expect(m.translate(engine,102,27,changed,stale));
  changed=v;
  changed.canClear=false;
  expect(m.translate(engine,102,27,changed,stale));
  expect(m.prompt(Prompt::CancelClear,0,v),8);
  expect(m.translate(engine,102,27,v));

  v.clearTicket=0;
  expect(m.translate(engine,101,25,v));
  expect(m.prompt(Prompt::RepairConfirmed,reviewed,v),6,1);
  v.clearTicket=88;
  const uint32_t captured=v.clearTicket;
  CHECK(m.enabled(engine,102,27,v));
  expect(m.translate(engine,102,27,v)); // a raw button ID cannot confirm
  expect(m.translate(engine,102,27,v,stale)); // delayed click from cancelled prompt
  CHECK(m.state()==102);
  expect(m.translate(engine,102,27,v,captured),7,captured);
  CHECK(m.state()==101 && !m.page());
  expect(m.translate(engine,102,27,v,captured));
  expect(m.translate(engine,101,27,v));
}
} // namespace

int main() {
  navigation();
  directDisplay();
  choices();
  confirmation();
  reports();
  clearFlow();
  printf("iDrive menu adapter: %u checks passed.\n",checks);
}
