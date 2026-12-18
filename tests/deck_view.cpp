// Independent C++98 HMI stand-in. The separate pinned compatibility test
// exercises the same bridge with the upstream framework test double.
#include "f15_deck_session.hpp"
#include "f15_vehicle_entry.hpp"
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

struct Error {};
struct Input {
  int value;
  explicit Input(int flag=-1) : value(flag) {}
  bool readBool(bool& out) const {
    if (value==-2) throw Error();
    if (value==-1) return false;
    out=value!=0;
    return true;
  }
};
struct Handler {
  void *m_obj;
  bool (*m_exec)(void *,const Input&);
};
class Screen;
typedef f15::DeckView<Screen,std::string,Input,Handler> View;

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
// Exercise the owner through the same two addHandler overloads as the
// upstream fake. This independent dispatcher can also inject failures.
class Dispatcher {
 public:
  Handler states[6],actions[42];
  uint64_t now;
  unsigned handlers,writes,reads,logs;
  unsigned failBinding,failModel;
  bool throwRead,throwLog;
  std::string labels[100];

  Dispatcher() : states(),actions(),now(100),handlers(0),writes(0),reads(0),logs(0),
                 failBinding(0),failModel(0),throwRead(false),throwLog(false) {}
  virtual ~Dispatcher() {}
  virtual void checkLocked()=0;
  bool visible(unsigned state,int flag) {
    const Handler& h=states[state-100];
    return h.m_exec && h.m_exec(h.m_obj,Input(flag));
  }
  bool fire(unsigned action) {
    const Handler& h=actions[action];
    return h.m_exec && h.m_exec(h.m_obj,Input());
  }
  void bind(Handler& slot,const Handler& callback) {
    CHECK(!slot.m_exec && callback.m_obj && callback.m_exec);
    slot=callback;
    checkLocked();
    if (++handlers==failBinding) throw Error();
  }
  void addHandler(unsigned state,unsigned action,const Handler& callback) {
    CHECK(state>=100 && state<=105 && action==11);
    bind(states[state-100],callback);
  }
  void addHandler(unsigned action,const Handler& callback) {
    CHECK(action==23 || action==29 || action==41);
    bind(actions[action],callback);
  }
  void updateModel(unsigned id,const std::string& value) {
    CHECK(id<100);
    checkLocked();
    if (id==failModel) throw Error();
    ++writes;
    labels[id]=value;
  }
};

class Display : public Dispatcher {
 public:
  f15::DeckSession<Display,std::string,Input,Handler> session;
  Display() : session(*this,now) {}
  void checkLocked() {
    CHECK(!states[5].m_exec && !actions[41].m_exec);
    CHECK(!session.onInit(F15_ENGINE_CODES,f15_config_init()));
    CHECK(!session.onFinalize() && !session.deactivate());
    CHECK(!session.repaint() && !session.refreshSettings());
    CHECK(!fire(23) && !visible(101,1) && !visible(100,1));
    f15_incident event;
    uint32_t saved;
    CHECK(!session.incident(event,saved));
  }
};

extern "C" int sessionSave(void *ctx,const f15_incident *event) {
  Dispatcher& display=*static_cast<Dispatcher*>(ctx);
  display.checkLocked();
  CHECK(event->version==F15_INCIDENT_ABI && event->area==F15_AREA_IDRIVE);
  ++display.logs;
  if (display.throwLog) throw Error();
  return 1;
}
extern "C" uint32_t sessionRead(void *ctx,f15_report *out) {
  Dispatcher& display=*static_cast<Dispatcher*>(ctx);
  display.checkLocked();
  ++display.reads;
  if (display.throwRead) throw Error();
  const char sample[]="Engine: 5 codes\nA00100  status 08\nA00200  status 04\n"
                      "A00300  status 08\nA00400  status 04\nA00500  status 08\n";
  const uint32_t result=f15_decode_deck(sample,sizeof sample-1,out);
  out->session=1;
  out->revision=display.reads;
  return result;
}
extern "C" int sessionSettings(void *ctx,uint64_t now,f15_settings *out) {
  Dispatcher& display=*static_cast<Dispatcher*>(ctx);
  display.checkLocked();
  out->session=out->profile=1;
  out->sequence=++display.reads;
  if (display.throwRead) throw Error();
  out->captured_ms=now;
  out->map=F15_MAP4;
  out->flap=F15_AUTO;
  out->sound=F15_SOUND_ON;
  out->burble=F15_BURBLE_8;
  return 1;
}
f15_config readers(Dispatcher& display,uint32_t access) {
  f15_config c=f15_config_init();
  c.context=&display;
  c.access=access;
  c.read_engine=sessionRead;
  c.read_settings=sessionSettings;
  c.rescue.context=&display;
  c.rescue.save=sessionSave;
  return c;
}

void deniedSessions() {
  Display invalid;
  CHECK(!invalid.session.onInit(F15_ENGINE_CODES,readers(invalid,F15_READ_ENGINE|F15_CLEAR_ENGINE)));
  CHECK(!invalid.handlers && !invalid.session.onInit(F15_ENGINE_CODES,readers(invalid,F15_READ_ENGINE)));
  Display write;
  CHECK(!write.session.onInit(F15_BOOTMOD3,readers(write,F15_CHANGE_SETTINGS)));
  CHECK(!write.handlers && !write.session.onFinalize());
  for (unsigned i=0;i<2;++i) {
    Display denied;
    f15_config c=readers(denied,i ? F15_READ_ENGINE : 0);
    if (i) c.read_engine=0;
    CHECK(denied.session.onInit(F15_ENGINE_CODES,c));
    CHECK(denied.handlers==2 && !denied.fire(23) && !denied.fire(29));
    CHECK(denied.visible(101,1) && !denied.fire(23) && !denied.reads);
    CHECK(denied.session.onFinalize());
  }
}

void engineSession() {
  Display d;
  f15_incident event;
  uint32_t saved;
  CHECK(!d.session.incident(event,saved));
  CHECK(d.session.onInit(F15_ENGINE_CODES,readers(d,F15_READ_ENGINE)));
  CHECK(!d.session.incident(event,saved));
  CHECK(d.handlers==4 && !d.fire(23) && !d.reads && !d.writes);
  CHECK(!d.session.repaint() && !d.session.refreshSettings());
  CHECK(d.visible(101,1) && !d.fire(29) && !d.session.refreshSettings());
  CHECK(!d.fire(25) && !d.fire(27) && !d.reads);
  CHECK(d.fire(23) && d.fire(29) && d.labels[81]=="A00500 Stored");
  CHECK(d.visible(101,1) && d.labels[81]=="A00500 Stored" && d.reads==1);
  CHECK(!d.visible(101,-1) && !d.fire(23)); // malformed visibility fails closed
  CHECK(d.visible(101,1) && !d.visible(102,1) && !d.fire(29));
  CHECK(d.visible(101,1) && d.visible(102,0) && d.fire(29)); // delayed hide
  CHECK(d.visible(101,0) && !d.fire(23) && !d.session.repaint());
  CHECK(d.visible(101,1) && d.session.deactivate() && !d.fire(29));
  CHECK(d.visible(101,1) && d.session.onFinalize());
  CHECK(!d.visible(101,1) && !d.fire(23) && !d.fire(29));
  CHECK(!d.session.onFinalize() && !d.session.onInit(F15_ENGINE_CODES,readers(d,F15_READ_ENGINE)));
  CHECK(!d.session.incident(event,saved) && d.reads==1 && !d.logs);
}

void settingsSession() {
  Display d;
  CHECK(d.session.onInit(F15_BOOTMOD3,readers(d,F15_READ_SETTINGS)));
  CHECK(d.handlers==4 && !d.session.refreshSettings());
  CHECK(d.visible(100,1) && d.visible(102,1) && d.visible(103,1) && d.visible(104,1));
  CHECK(d.visible(100,0) && !d.reads && d.labels[50]=="Unknown");
  CHECK(d.session.refreshSettings() && d.labels[50]=="Map 4" && d.reads==1);
  d.now+=2000;
  CHECK(d.session.repaint() && d.labels[50]=="Unknown" && d.reads==1);
  CHECK(d.visible(104,0) && !d.session.refreshSettings());
  CHECK(d.session.onFinalize() && !d.visible(100,1) && !d.session.repaint());
}

void clockRollback() {
  Display d;
  CHECK(d.session.onInit(F15_ENGINE_CODES,readers(d,F15_READ_ENGINE)));
  CHECK(d.visible(101,1));
  --d.now;
  CHECK(!d.session.repaint() && !d.fire(23) && !d.reads);
  d.now=101;
  CHECK(d.visible(101,1) && d.fire(23));
  d.now=100;
  CHECK(!d.fire(23) && !d.session.repaint() && d.reads==1);
  d.now=102;
  CHECK(d.visible(101,1) && d.labels[81].empty() && d.reads==1);
  CHECK(d.session.onFinalize());
  f15_incident event;
  uint32_t saved;
  CHECK(d.session.incident(event,saved) && saved && d.logs==2);
  CHECK(event.stage==F15_STAGE_CLOCK && event.reason==F15_REASON_INVALID);
}

void sessionFailures() {
  const unsigned stages[]={F15_STAGE_SETUP,F15_STAGE_DISPATCH,F15_STAGE_READ_ENGINE,
                           F15_STAGE_RENDER,F15_STAGE_RENDER};
  for (unsigned i=0;i<5;++i) {
    Display d;
    if (i==0) d.failBinding=4; // both visibility routes and first read were bound
    d.throwLog=i==1;
    CHECK(d.session.onInit(F15_ENGINE_CODES,readers(d,F15_READ_ENGINE))==(i!=0));
    if (i) CHECK(d.visible(101,1));
    if (i==1) CHECK(!d.visible(101,-2));
    if (i==2) {
      d.throwRead=true;
      CHECK(!d.fire(23));
    }
    if (i==3 || i==4) {
      d.failModel=81;
      if (i==3) CHECK(!d.session.repaint());
      else CHECK(!d.fire(23));
    }
    f15_incident event;
    uint32_t saved;
    CHECK(d.session.incident(event,saved) && event.stage==stages[i]);
    CHECK(event.reason==F15_REASON_EXCEPTION && saved==unsigned(!d.throwLog));
    CHECK(!d.visible(101,1) && !d.fire(23) && !d.fire(29));
    CHECK(!d.session.onFinalize() && !d.session.repaint() && !d.session.deactivate());
    CHECK(d.logs==1 && d.reads==unsigned(i==2 || i==4));
  }
}

// Each experimental My Vehicle row owns its own dispatcher. Exercise the
// borrowed callbacks even during setup, updates, provider reads and rescue.
class EntryDisplay : public Dispatcher {
 public:
  f15::VehicleEntry<EntryDisplay,std::string,Input,Handler> entry;
  EntryDisplay() : entry(*this,now) {}
  void checkLocked() {
    CHECK(!entry.onInit(1,f15_config_init()) && !entry.onFinalize());
    CHECK(!entry.deactivate() && !entry.repaint() && !entry.guidance(f15::GuidanceOff,0));
    CHECK(!fire(23) && !fire(29) && !fire(41));
    for (unsigned state=100;state<=105;++state) CHECK(!visible(state,1));
    f15_incident event;
    uint32_t saved;
    CHECK(!entry.incident(event,saved));
  }
};

void entryPermissions() {
  const unsigned denied[][2]={
    {0,0},{7,0},{1,F15_READ_SETTINGS},{1,F15_READ_ENGINE},{2,F15_READ_ENGINE},
    {2,F15_READ_SETTINGS|F15_CHANGE_SETTINGS},{6,F15_READ_SETTINGS},
    {6,F15_READ_ENGINE|F15_CLEAR_ENGINE},{6,0x80000000u}
  };
  for (unsigned i=0;i<sizeof denied/sizeof denied[0];++i) {
    EntryDisplay d;
    CHECK(!d.entry.onInit(denied[i][0],readers(d,denied[i][1])));
    CHECK(!d.entry.onInit(1,f15_config_init()) && !d.handlers && !d.entry.selected());
  }
  EntryDisplay abi,size;
  f15_config c=f15_config_init();
  --c.abi;
  CHECK(!abi.entry.onInit(1,c) && !abi.handlers);
  ++c.abi;
  --c.size;
  CHECK(!size.entry.onInit(1,c) && !size.handlers);

  // Both access and a matching reader are necessary. A reader for the
  // other feature must never become a substitute.
  for (unsigned engine=0;engine<2;++engine) {
    for (unsigned access=0;access<2;++access) {
      EntryDisplay d;
      c=readers(d,access ? (engine ? F15_READ_ENGINE : F15_READ_SETTINGS) : 0);
      if (access && engine) c.read_engine=0;
      if (access && !engine) c.read_settings=0;
      CHECK(d.entry.onInit(engine ? 6 : 2,c) && d.handlers==1);
      CHECK(d.visible(engine ? 101 : 100,1));
      CHECK(!d.fire(23) && !d.fire(29) && !d.fire(41) && !d.reads);
      CHECK(d.entry.onFinalize());
    }
  }
}

void settingsEntries() {
  const unsigned states[]={100,102,103,104};
  const char *labels[]={"Map 4","Auto","On","8"};
  for (unsigned i=0;i<4;++i) {
    EntryDisplay d;
    const unsigned state=states[i],model=50+i;
    CHECK(d.entry.onInit(2+i,readers(d,F15_READ_SETTINGS)) && d.handlers==2);
    CHECK(!d.fire(41) && !d.entry.selected() && !d.writes);
    CHECK(d.visible(state,1) && d.entry.selected()==2+i && d.writes==1);
    CHECK(d.labels[model]=="Unknown" && !d.reads && !d.fire(23));
    CHECK(!d.entry.guidance(f15::GuidanceActive,d.now+1));
    CHECK(d.fire(41) && d.labels[model]==labels[i] && d.writes==2);
    d.now+=2000;
    CHECK(d.entry.repaint() && d.labels[model]=="Unknown" && d.reads==1);
    CHECK(d.fire(41) && d.labels[model]==labels[i]);
    CHECK(d.visible(state,0) && !d.fire(41) && !d.entry.selected());
    CHECK(d.visible(state,1) && d.labels[model]=="Unknown" && d.reads==2);
    CHECK(d.entry.onFinalize() && !d.fire(41) && !d.logs);
  }
}

void engineEntry() {
  EntryDisplay d;
  f15_incident event;
  uint32_t saved;
  CHECK(!d.entry.incident(event,saved) && !d.entry.selected());
  CHECK(d.entry.onInit(6,readers(d,F15_READ_ENGINE)) && d.handlers==3);
  CHECK(d.visible(101,1) && d.entry.selected()==6 && d.writes==9);
  CHECK(!d.fire(29) && !d.entry.incident(event,saved) && !d.reads);
  CHECK(d.fire(23) && d.fire(29) && d.labels[81]=="A00500 Stored");
  CHECK(d.visible(101,1) && d.labels[81]=="A00500 Stored" && d.reads==1);
  CHECK(!d.visible(101,-1) && !d.entry.selected() && !d.fire(23));
  CHECK(d.visible(101,1) && d.labels[81].empty() && d.fire(23));
  --d.now;
  CHECK(!d.fire(23) && d.reads==2 && !d.entry.selected());
  CHECK(!d.visible(101,1) && !d.entry.selected());
  CHECK(d.entry.incident(event,saved) && saved && event.stage==F15_STAGE_CLOCK);
  ++d.now;
  CHECK(!d.fire(23) && d.visible(101,1) && d.labels[81].empty());
  CHECK(!d.fire(29) && d.fire(23) && d.reads==3); // Prior clock fault is recoverable.
  CHECK(d.entry.deactivate() && !d.fire(23) && !d.entry.repaint());
  CHECK(d.visible(101,1) && d.labels[81].empty() && !d.fire(29));
  CHECK(d.entry.onFinalize() && !d.entry.selected() && !d.visible(101,1));
  CHECK(!d.entry.onFinalize() && !d.entry.onInit(6,readers(d,F15_READ_ENGINE)));
  CHECK(d.entry.incident(event,saved) && event.reason==F15_REASON_INVALID);
}

void guidanceEntry() {
  EntryDisplay d;
  CHECK(d.entry.onInit(1,readers(d,0)) && d.handlers==1);
  CHECK(!d.entry.guidance(f15::GuidanceActive,d.now+1) && !d.writes);
  CHECK(d.visible(105,1) && d.labels[54]=="No verified guidance");
  CHECK(d.entry.guidance(f15::GuidanceActive,d.now+1200));
  d.now+=1199;
  CHECK(d.entry.repaint() && d.labels[54]=="Waze guidance active");
  ++d.now;
  CHECK(d.entry.repaint() && d.labels[54]=="No verified guidance");
  const struct { uint32_t mode; uint64_t expires; } invalid[]={
    {f15::GuidanceActive,d.now-1},{f15::GuidanceActive,d.now},{f15::GuidanceActive,d.now+1201},
    {f15::GuidanceOff,1},{f15::GuidanceFactory,1},{99,0}
  };
  for (unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i) {
    CHECK(d.entry.guidance(f15::GuidanceActive,d.now+1));
    CHECK(!d.entry.guidance(invalid[i].mode,invalid[i].expires));
    CHECK(d.entry.repaint() && d.labels[54]=="No verified guidance");
  }
  CHECK(d.entry.guidance(f15::GuidanceFactory,0));
  CHECK(d.entry.repaint() && d.labels[54]=="BMW navigation active");
  CHECK(d.entry.guidance(f15::GuidanceOff,0));
  CHECK(d.entry.repaint() && d.labels[54]=="No verified guidance");
  CHECK(d.entry.guidance(f15::GuidanceActive,d.now+100) && d.entry.deactivate());
  CHECK(d.visible(105,1) && d.labels[54]=="No verified guidance");
  CHECK(d.entry.guidance(f15::GuidanceFactory,0));
  --d.now;
  CHECK(!d.entry.repaint() && !d.entry.selected());
  ++d.now;
  CHECK(!d.entry.repaint() && d.visible(105,1) && d.labels[54]=="No verified guidance");
  d.now=~uint64_t(0)-1;
  CHECK(d.entry.guidance(f15::GuidanceActive,d.now+1) && d.entry.repaint());
  CHECK(d.labels[54]=="Waze guidance active" && !d.reads);
  ++d.now;
  CHECK(d.entry.repaint() && d.labels[54]=="No verified guidance" && d.entry.onFinalize());
}

void entryFailures() {
  struct Failure { unsigned feature,state,access,stage; };
  const Failure cases[]={
    {6,101,F15_READ_ENGINE,F15_STAGE_SETUP},
    {1,105,0,F15_STAGE_DISPATCH},
    {1,105,0,F15_STAGE_RENDER},
    {2,100,F15_READ_SETTINGS,F15_STAGE_READ_SETTINGS},
    {6,101,F15_READ_ENGINE,F15_STAGE_READ_ENGINE},
    {6,101,F15_READ_ENGINE,F15_STAGE_RENDER}
  };
  for (unsigned i=0;i<sizeof cases/sizeof cases[0];++i) {
    EntryDisplay d;
    const Failure& fault=cases[i];
    if (fault.stage==F15_STAGE_SETUP) d.failBinding=3; // A partially registered dispatcher.
    d.throwLog=fault.stage==F15_STAGE_DISPATCH;
    CHECK(d.entry.onInit(fault.feature,readers(d,fault.access))==!d.failBinding);
    if (!d.failBinding) CHECK(d.visible(fault.state,1));
    if (fault.stage==F15_STAGE_DISPATCH) CHECK(!d.visible(fault.state,-2));
    if (fault.stage==F15_STAGE_RENDER) {
      d.failModel=fault.feature==1 ? 54 : 81;
      CHECK(!d.entry.repaint());
    }
    if (fault.stage==F15_STAGE_READ_SETTINGS || fault.stage==F15_STAGE_READ_ENGINE) {
      d.throwRead=true;
      CHECK(!d.fire(fault.stage==F15_STAGE_READ_SETTINGS ? 41 : 23));
    }
    f15_incident event;
    uint32_t saved;
    CHECK(d.entry.incident(event,saved) && event.stage==fault.stage);
    CHECK(event.reason==F15_REASON_EXCEPTION && saved==unsigned(!d.throwLog));
    CHECK(!d.entry.selected() && !d.entry.deactivate() && !d.entry.onFinalize());
    CHECK(!d.visible(fault.state,1));
    CHECK(!d.fire(23) && !d.fire(29) && !d.fire(41) && !d.entry.repaint());
    CHECK(d.logs==1 && d.reads==unsigned(d.throwRead));
  }
}
} // namespace

int main() {
  setup();
  engine();
  settings();
  failedSetup(false);
  failedSetup(true);
  failedDisplay();
  deniedSessions();
  engineSession();
  settingsSession();
  clockRollback();
  sessionFailures();
  entryPermissions();
  settingsEntries();
  engineEntry();
  guidanceEntry();
  entryFailures();
  std::printf("Deck read-only view: %u checks passed.\n",checks);
}
