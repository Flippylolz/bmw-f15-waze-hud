// Independent C++98 HMI stand-in. The separate pinned compatibility test
// exercises the same bridge with the upstream framework test double.
#include "f15_deck_view.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
unsigned checks;
void check(bool passed,int line) {
  ++checks;
  if (!passed) {
    std::fprintf(stderr,"Deck view check failed at line %d\n",line);
    std::exit(1);
  }
}
#define CHECK(x) check(!!(x),__LINE__)

struct Input {};
struct Handler {
  void *m_obj;
  bool (*m_exec)(void *,const Input&);
};
class Screen;
typedef f15::DeckView<Screen,std::string,Input,Handler> View;
struct Error {};

class Screen {
 public:
  Handler actions[34];
  std::string text[100];
  unsigned handlers,writes,reads,logs;
  unsigned throwRegistration,throwModel;
  bool failRead,throwLog;
  View *view;

  Screen() : actions(),handlers(0),writes(0),reads(0),logs(0),
             throwRegistration(0),throwModel(0),failRead(false),throwLog(false),view(0) {}
  bool send(unsigned action) {
    const Handler& h=actions[action];
    return h.m_exec && h.m_exec(h.m_obj,Input());
  }
  void addHandler(unsigned action,const Handler& handler) {
    CHECK(action==23 || action==29);
    CHECK(!actions[action].m_exec && handler.m_obj && handler.m_exec);
    actions[action]=handler;
    ++handlers;
    // Even a framework that dispatches during setup cannot start a read.
    CHECK(!send(action) && !view->show(101));
    CHECK(!view->open(F15_ENGINE_CODES,f15_config_init()));
    CHECK(!view->hide() && !view->disconnect() && !view->tick());
    f15_incident event;
    uint32_t saved;
    CHECK(!view->incident(event,saved));
    if (throwRegistration==action) throw Error();
  }
  void updateModel(unsigned model,const std::string& value) {
    CHECK(model<100);
    CHECK(!view->repaint() && !view->tick());
    CHECK(!view->hide() && !view->disconnect());
    CHECK(!view->show(101) && !send(23) && !view->refreshSettings());
    if (throwModel==model) throw Error();
    text[model]=value;
    ++writes;
  }
};

extern "C" int store(void *context,const f15_incident *event) {
  Screen& h=*static_cast<Screen*>(context);
  CHECK(event->version==F15_INCIDENT_ABI && event->area==F15_AREA_IDRIVE);
  ++h.logs;
  f15_incident other;
  uint32_t saved;
  CHECK(!h.view->incident(other,saved));
  CHECK(!h.view->open(F15_ENGINE_CODES,f15_config_init()));
  CHECK(!h.send(23) && !h.view->repaint());
  if (h.throwLog) throw Error();
  return 1;
}
extern "C" uint32_t readReport(void *context,f15_report *out) {
  Screen& h=*static_cast<Screen*>(context);
  ++h.reads;
  CHECK(!h.send(23) && !h.send(29) && !h.view->repaint());
  const char sample[]="Engine: 5 codes\nA00100  status 08\nA00200  status 08\n"
                      "A00300  status 04\nA00400  status 04\nA00500  status 01\n";
  if (h.failRead) return F15_REPORT_FAILED;
  const uint32_t quality=f15_decode_deck(sample,sizeof sample-1,out);
  out->session=1;
  out->revision=h.reads;
  const char label[]="Synthetic detail";
  std::memcpy(out->rows[2].description,label,sizeof label);
  return quality;
}
extern "C" int readSettings(void *context,uint64_t now,f15_settings *out) {
  Screen& h=*static_cast<Screen*>(context);
  CHECK(!h.view->refreshSettings() && !h.view->show(100));
  const uint32_t flaps[]={F15_AUTO,F15_OPEN,F15_CLOSED,F15_UNKNOWN};
  const unsigned sample=h.reads%4;
  out->session=out->profile=1;
  out->sequence=++h.reads;
  out->captured_ms=now;
  out->flap=flaps[sample];
  out->map=F15_MAP1+sample;
  out->sound=sample%2 ? F15_SOUND_ON : F15_SOUND_OFF;
  out->burble=F15_BURBLE_OFF+sample;
  return !h.failRead;
}
f15_config config(Screen& owner,View& view,uint32_t access) {
  owner.view=&view;
  f15_config c=f15_config_init();
  c.context=&owner;
  c.read_engine=readReport;
  c.read_settings=readSettings;
  c.access=access;
  c.rescue.context=&owner;
  c.rescue.save=store;
  return c;
}

void setup() {
  Screen h;
  uint64_t now=0;
  View view(h,now);
  f15_config c=config(h,view,F15_READ_ENGINE);
  CHECK(!view.show(101) && !view.repaint());
  CHECK(!view.open(0,c) && !view.open(F15_BOOTMOD3,c));
  c.access=F15_CLEAR_ENGINE|F15_READ_ENGINE;
  CHECK(!view.open(F15_ENGINE_CODES,c));
  c.access=F15_CHANGE_SETTINGS|F15_READ_SETTINGS;
  CHECK(!view.open(F15_BOOTMOD3,c));
  c.access=F15_READ_ENGINE;
  --c.abi;
  CHECK(!view.open(F15_ENGINE_CODES,c));
  ++c.abi;
  --c.size;
  CHECK(!view.open(F15_ENGINE_CODES,c));
  ++c.size;
  c.read_engine=0;
  CHECK(view.open(F15_ENGINE_CODES,c) && view.show(101));
  CHECK(!h.handlers && !h.send(23) && !view.refreshSettings());
  CHECK(!view.open(F15_ENGINE_CODES,c));
  CHECK(!h.reads && !h.logs);
  Screen disabled;
  View denied(disabled,now);
  CHECK(denied.open(F15_ENGINE_CODES,config(disabled,denied,0)));
  CHECK(denied.show(101) && !disabled.handlers && !disabled.reads);
}

void engine() {
  Screen h;
  uint64_t now=100;
  View view(h,now);
  CHECK(view.open(F15_ENGINE_CODES,config(h,view,F15_READ_ENGINE)));
  CHECK(h.handlers==2 && !h.writes && !h.reads && !view.repaint());
  CHECK(!h.send(23) && !h.send(29));
  CHECK(view.show(101) && h.writes==9 && !h.reads);
  CHECK(h.text[80]=="Read engine codes" && !h.send(29));
  for (unsigned i=0;i<34;++i)
    if (i!=23 && i!=29) CHECK(!h.send(i));
  CHECK(h.send(23) && h.reads==1 && h.writes==18);
  CHECK(h.text[81]=="A00100 Stored" && h.text[93]=="Synthetic detail");
  ++now;
  CHECK(h.send(29) && h.reads==1 && h.writes==27);
  CHECK(h.text[81]=="A00500 Active" && h.text[82].empty() && h.text[93].empty());
  CHECK(h.send(29) && h.text[93]=="Synthetic detail" && h.reads==1);
  CHECK(!view.show(102) && !h.send(23) && !h.send(27) && !view.repaint());
  CHECK(view.show(101) && !h.logs && h.reads==1);
  h.failRead=true;
  ++now;
  CHECK(h.send(23) && h.reads==2 && h.logs==1);
  CHECK(h.text[81].empty() && h.text[93].empty() && !h.send(29));
  f15_incident event;
  uint32_t saved;
  CHECK(view.incident(event,saved) && saved==1);
  CHECK(event.reason==F15_REASON_FAILURE && event.stage==F15_STAGE_READ_ENGINE);
  CHECK(view.disconnect() && !view.repaint() && !h.send(23));
}

void settings() {
  Screen h;
  uint64_t now=100;
  View view(h,now);
  CHECK(view.open(F15_BOOTMOD3,config(h,view,F15_READ_SETTINGS)));
  CHECK(!view.refreshSettings() && !h.handlers);
  const unsigned states[]={100,102,103,104};
  const char *maps[]={"Map 1","Map 2","Map 3","Map 4"};
  const char *flaps[]={"Auto","Open","Closed","Unknown"};
  const char *burbles[]={"Off","4","8","12"};
  CHECK(view.show(100) && !h.reads && h.writes==4);
  for (unsigned model=50;model<=53;++model) CHECK(h.text[model]=="Unknown");
  for (unsigned i=0;i<4;++i) {
    ++now;
    CHECK(view.show(states[i]) && h.reads==i);
    CHECK(view.refreshSettings() && h.reads==i+1);
    CHECK(h.text[50]==maps[i] && h.text[51]==flaps[i]);
    CHECK(h.text[52]==(i%2 ? "On" : "Off") && h.text[53]==burbles[i]);
  }
  CHECK(!view.show(105) && !view.refreshSettings() && !view.repaint());
  CHECK(view.show(100));
  now+=2000;
  CHECK(view.tick() && view.repaint());
  for (unsigned model=50;model<=53;++model) CHECK(h.text[model]=="Unknown");
  CHECK(h.reads==4 && !h.logs && !h.handlers);
  CHECK(view.hide() && !view.refreshSettings());
}

void failedSetup(bool throwLog) {
  Screen h;
  uint64_t now=50;
  View view(h,now);
  h.throwRegistration=29;
  h.throwLog=throwLog;
  f15_config c=config(h,view,F15_READ_ENGINE);
  CHECK(!view.open(F15_ENGINE_CODES,c));
  f15_incident event;
  uint32_t saved=99;
  CHECK(view.incident(event,saved) && saved==unsigned(!throwLog));
  CHECK(event.stage==F15_STAGE_SETUP && event.reason==F15_REASON_EXCEPTION);
  CHECK(!view.open(F15_ENGINE_CODES,c) && !view.show(101));
  CHECK(!h.send(23) && !h.send(29) && !view.repaint());
  CHECK(h.logs==1 && !h.reads && !h.writes);
}

void failedDisplay() {
  Screen h;
  uint64_t now=1;
  View view(h,now);
  CHECK(view.open(F15_ENGINE_CODES,config(h,view,F15_READ_ENGINE)));
  f15_incident event;
  uint32_t saved;
  CHECK(!view.incident(event,saved));
  CHECK(view.show(101));
  h.throwModel=81;
  CHECK(!h.send(23));
  CHECK(h.writes==10 && h.logs==1 && h.reads==1);
  CHECK(view.incident(event,saved) && saved==1);
  CHECK(event.stage==F15_STAGE_RENDER && event.reason==F15_REASON_EXCEPTION);
  CHECK(!h.send(23) && !h.send(29) && !view.show(101));
  CHECK(!view.tick() && !view.hide() && !view.disconnect());
  CHECK(h.reads==1 && h.logs==1);

  Screen other;
  View second(other,now);
  CHECK(second.open(F15_BOOTMOD3,config(other,second,F15_READ_SETTINGS)));
  CHECK(second.show(100));
  other.throwModel=52;
  CHECK(!second.refreshSettings() && other.writes==6);
  CHECK(second.incident(event,saved) && event.stage==F15_STAGE_RENDER);
  CHECK(!second.refreshSettings() && other.reads==1);

  Screen entry;
  View third(entry,now);
  entry.throwModel=80;
  CHECK(third.open(F15_ENGINE_CODES,config(entry,third,F15_READ_ENGINE)));
  CHECK(!third.show(101) && !entry.reads && !entry.writes);
  CHECK(third.incident(event,saved) && event.stage==F15_STAGE_RENDER);
  CHECK(!entry.send(23) && entry.logs==1);
}
} // namespace

int main() {
  setup();
  engine();
  settings();
  failedSetup(false);
  failedSetup(true);
  failedDisplay();
  std::printf("Deck read-only view: %u checks passed.\n",checks);
}
