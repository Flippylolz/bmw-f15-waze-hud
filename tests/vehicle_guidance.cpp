// C++98 owner with independent visibility and text callbacks. The entry and
// status adapter here are the same ones a provider owner would call.
#include "f15_vehicle_guidance.hpp"
#include "f15_card.h"
#include "banner_fixture.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
const char *off="No verified guidance";
const char *active="Waze guidance active";
const uint8_t surface[F15_READ_BYTES]={200,200,200,255};

f15_provider_result event(uint32_t code,uint64_t until=0,uint32_t clear=0) {
  const f15_provider_result r={{0,code,clear,until ? surface : 0,until},0,0,until};
  return r;
}

struct App;
struct Parcel {
  bool visible;
  bool readBool(bool& out) const { out=visible; return true; }
};
struct Handler {
  void *context;
  bool (*invoke)(void*,const Parcel&);
};
typedef f15::VehicleEntry<App,std::string,Parcel,Handler> Entry;
typedef f15::VehicleGuidance<Entry> Status;

struct App {
  Handler focus;
  Status *duringPaint;
  bool fail,waze;
  std::vector<std::string> labels;
  App() : focus(),duringPaint(0),fail(false),waze(false),labels() {}
  void addHandler(unsigned state,unsigned id,const Handler& handler) {
    assert((state==105 || state==100 || state==101) && id==11);
    waze=state==105;
    focus=handler;
  }
  void addHandler(unsigned action,const Handler& handler) {
    // Synchronous dispatch during registration must never reach a reader.
    assert(!waze);
    assert(action==41 || action==23 || action==29);
    assert(!handler.invoke(handler.context,Parcel()));
  }
  bool show(bool visible) {
    const Parcel p={visible};
    return focus.invoke(focus.context,p);
  }
  void updateModel(unsigned id,const std::string& text) {
    assert(waze ? id==54 : id==50 || (id>=80 && id<=94));
    if (fail) throw 1;
    if (duringPaint) assert(!duringPaint->accept(event(F15_READ_YIELD)));
    labels.push_back(text);
  }
};

extern "C" int settings(void*,uint64_t,f15_settings*) { assert(false); return 0; }
extern "C" uint32_t engine(void*,f15_report*) { assert(false); return F15_REPORT_FAILED; }
extern "C" int submit(void*,const f15_change*,f15_reply*) { assert(false); return 0; }
extern "C" int clearFault(void*,const f15_report*) { assert(false); return 0; }

struct Page {
  uint64_t now;
  App app;
  Entry entry;
  Status status;
  explicit Page(unsigned feature=1) : now(2000),app(),entry(app,now),status(entry,now) {
    f15_config config=f15_config_init();
    if (feature==1) {
      config.read_settings=settings;
      config.read_engine=engine;
      config.submit=submit;
      config.clear_eligible=clearFault;
    }
    if (feature==2) { config.access=F15_READ_SETTINGS; config.read_settings=settings; }
    if (feature==6) { config.access=F15_READ_ENGINE; config.read_engine=engine; }
    assert(entry.onInit(feature,config));
  }
  ~Page() { app.focus=Handler(); }
  void picture() {
    assert(status.accept(event(F15_READ_BITMAP,now+1200)));
    assert(app.labels.back()==active);
  }
};

void timing() {
  Page p;
  assert(p.app.show(true) && p.app.labels.back()==off);
  p.app.duringPaint=&p.status;
  assert(p.status.accept(event(F15_READ_READY)) && p.app.labels.size()==1);
  p.picture();
  p.now+=1199;
  assert(p.status.accept(event(F15_READ_NONE,p.now+1)));
  assert(p.status.accept(event(F15_READ_KEYFRAME,p.now+1)));
  assert(p.app.labels.size()==2 && p.app.labels.back()==active);
  ++p.now;
  assert(p.status.accept(event(F15_READ_NONE)) && p.app.labels.back()==off);
  assert(p.status.accept(event(F15_READ_EXPIRED,0,1)) && p.app.labels.size()==3);
  p.picture();
  assert(p.status.accept(event(F15_READ_BITMAP,p.now+1200,1)));
  assert(p.app.labels.size()==6 && p.app.labels[4]==off && p.app.labels[5]==active);
  assert(p.status.accept(event(F15_READ_NONE,0,1)) && p.app.labels.back()==off);
  for (unsigned i=F15_READ_CLEAR;i<=F15_READ_DROPPED;++i) {
    p.picture();
    assert(p.status.accept(event(i)) && p.app.labels.back()==off);
  }
}

void lifecycle() {
  Page p;
  assert(p.status.accept(event(F15_READ_BITMAP,p.now+100)) && p.app.labels.empty());
  assert(p.app.show(true) && p.app.labels.back()==off);
  p.picture();
  assert(p.app.show(false) && !p.entry.selected());
  assert(p.status.accept(event(F15_READ_BITMAP,p.now+1200)) && p.app.labels.size()==2);
  assert(p.app.show(true) && p.app.labels.back()==off);
  // A partial reply can still carry the previous surface. It cannot
  // re-activate a hidden or deactivated page on the next visit.
  assert(p.status.accept(event(F15_READ_NONE,p.now+1200)) && p.app.labels.size()==3);
  p.picture();
  assert(p.entry.deactivate() && p.app.show(true) && p.app.labels.back()==off);
  assert(p.status.accept(event(F15_READ_KEYFRAME,p.now+1200)) && p.app.labels.size()==5);
  p.picture();
  assert(p.entry.disconnect() && !p.entry.selected());
  assert(p.status.accept(event(F15_READ_EOF)) && p.app.labels.size()==6);
  assert(p.app.show(true) && p.app.labels.back()==off);
  assert(!p.status.accept(event(F15_READ_BITMAP,p.now+100)));
  Status next(p.entry,p.now);
  assert(next.accept(event(F15_READ_BITMAP,p.now+500)) && p.app.labels.back()==active);
  assert(p.entry.onFinalize() && next.accept(event(F15_READ_REVOKED)) && p.app.labels.size()==8);

  for (unsigned feature=2;feature<=6;feature+=4) {
    Page other(feature);
    assert(other.app.show(true) && other.entry.selected()==feature);
    const size_t count=other.app.labels.size();
    assert(other.status.accept(event(F15_READ_BITMAP,other.now+50)));
    assert(other.status.accept(event(F15_READ_FACTORY)) && other.app.labels.size()==count);
  }
}

void retire() {
  for (unsigned reason=F15_READ_END;reason<=F15_READ_CLOSED;++reason) {
    Page p;
    assert(p.app.show(true));
    p.picture();
    assert(p.status.accept(event(reason)));
    assert(p.app.labels.size()==3 && p.app.labels.back()==off);
    assert(!p.status.accept(event(F15_READ_BITMAP,p.now+1200)) && p.app.labels.size()==3);
  }
}

void invalid() {
  Page p;
  assert(p.app.show(true));
  p.picture();
  f15_provider_result empty=event(F15_READ_BITMAP,p.now+2);
  empty.display.bgra=0;
  assert(!p.status.accept(empty) && p.app.labels.back()==off);
  empty.display.bgra=surface;
  empty.display.expires_ms=0;
  assert(!p.status.accept(empty) && p.app.labels.back()==off);
  p.picture();
  assert(!p.status.accept(event(F15_READ_BITMAP,p.now)) && p.app.labels.back()==off);
  assert(!p.status.accept(event(F15_READ_BITMAP,p.now+1201)) && p.app.labels.back()==off);
  p.picture();
  p.app.fail=true;
  assert(!p.status.accept(event(F15_READ_BITMAP,p.now+1200,1)));
  f15_incident incident;
  uint32_t saved=1;
  assert(!p.entry.selected() && p.entry.incident(incident,saved));
  assert(incident.stage==F15_STAGE_RENDER && incident.reason==F15_REASON_EXCEPTION && !saved);
}

// Use the library's real producer, reply parser and deadline tracking. Only
// the source observation, picture and receiver bytes are scripted here.
struct Stream {
  Page page;
  f15_provider& wire;
  uint64_t& now;
  f15_rx_route route;
  Stream(f15_provider& owner,uint64_t session) : page(),wire(owner),now(page.now),route() {
    route.observed.session=session;
    route.observed.stream=F15_RX_STREAM;
    route.observed.ms=now;
    route.app=F15_RX_WAZE;
    route.guiding=1;
    assert(page.app.show(true));
    send(f15_provider_open(&wire,now,&route,F15_RX_NORMAL,F15_RX_I420));
    reply("plan normal\n",F15_READ_PLAN_NORMAL);
    observe();
    reply("ready\n",F15_READ_READY);
    assert(page.app.labels.size()==1 && page.app.labels.back()==off);
  }
  void send(f15_provider_result packet) {
    assert(packet.output && packet.length && page.status.accept(packet));
    const f15_provider_result done=f15_provider_sent(&wire,now,packet.length);
    assert(!done.length && !done.output && page.status.accept(done));
  }
  void reply(const char *text,unsigned code) {
    const size_t n=std::strlen(text);
    const uint8_t *bytes=reinterpret_cast<const uint8_t*>(text);
    const f15_provider_result answer=f15_provider_read(&wire,now,bytes,n);
    assert(answer.display.consumed==n && answer.display.event==code);
    assert(page.status.accept(answer));
  }
  void observe() {
    route.observed.ms=now;
    const f15_rx_screen screen={route.observed,1,F15_RX_NORMAL,F15_RX_SECONDARY,
                                1,1,1,288,150,286,150,0,0};
    send(f15_provider_observe(&wire,now,&route,&screen));
  }
  void turn(uint64_t deadline) {
    static const uint8_t i420[64800]={16};
    uint8_t head[15]={'b','i','t','m','a','p','\n'};
    for (unsigned i=0;i<8;++i) head[7+i]=uint8_t(deadline>>(56-8*i));
    route.observed.ms=++now;
    const f15_rx_frame f={route.observed,F15_RX_SECONDARY,sizeof i420};
    send(f15_provider_frame(&wire,now,&route,&f,i420,sizeof i420));
    assert(page.status.accept(f15_provider_read(&wire,now,head,sizeof head)));
    assert(page.app.labels.back()==off);
    const f15_provider_result image=f15_provider_read(&wire,now,surface,sizeof surface);
    assert(image.display.event==F15_READ_BITMAP && image.display.expires_ms==deadline);
    assert(page.status.accept(image) && page.app.labels.back()==active);
  }
};

void provider() {
  static f15_provider wire;
  Stream s(wire,17);
  Page& p=s.page;
  const uint64_t first=p.now;
  const uint64_t expiry=first+F15_RX_MAX_AGE_MS;
  s.turn(expiry);
  p.now=expiry-1;
  assert(f15_rx_fresh(p.now,first));
  assert(p.app.show(true) && p.app.labels.back()==active);
  s.observe(); // The refreshed observation cannot extend an existing label.
  assert(f15_provider_deadline(&wire)==expiry);
  ++p.now;
  assert(!f15_rx_fresh(p.now,first));
  assert(p.status.accept(f15_provider_read(&wire,p.now,0,0)) && p.app.labels.back()==off);
  s.turn(f15_provider_deadline(&wire));
  assert(p.entry.deactivate() && p.app.show(true) && p.app.labels.back()==off);
  const f15_provider_result tick=f15_provider_read(&wire,p.now,0,0);
  assert(tick.display.bgra && p.status.accept(tick) && p.app.labels.back()==off);
  s.turn(f15_provider_deadline(&wire));
  assert(p.status.accept(f15_provider_abort(&wire,F15_READ_EOF)));
  assert(!f15_provider_deadline(&wire) && p.app.labels.back()==off);
  assert(p.entry.disconnect() && p.app.show(true) && p.app.labels.back()==off);
  assert(!p.status.accept(event(F15_READ_BITMAP,p.now+1)) && p.app.labels.back()==off);

  Stream next(wire,18);
  next.turn(f15_provider_deadline(&wire));
  const f15_provider_result ending=f15_provider_finish(&wire,next.now,F15_READ_FACTORY,&next.route.observed);
  assert(ending.display.clear && next.page.status.accept(ending));
  assert(next.page.app.labels.back()==off); // Withdraw before sending the final bytes.
  assert(next.page.status.accept(f15_provider_sent(&wire,next.now,ending.length)));
  next.reply("factory\n",F15_READ_FACTORY);
  assert(next.page.app.labels.back()==off && next.page.app.labels.size()==3);
}

// Each reply goes straight from the banner reader into that pipe's owner.
// The registered visibility handler and its monotonic clock survive a reconnect.
struct BannerPipe {
  f15_read_state& reader;
  Status& status;
  Page& page;

  BannerPipe(f15_read_state& r,Status& s,Page& p) : reader(r),status(s),page(p) {
    assert(f15_read_banner_open(&reader));
  }
  f15_read_result part(const uint8_t *bytes,size_t n,unsigned event) {
    const size_t count=page.app.labels.size();
    const f15_read_result r=f15_read_next(&reader,page.now,bytes,n);
    assert(r.consumed==n && r.event==event && status.accept(r));
    if (event==F15_READ_NONE) assert(page.app.labels.size()==count);
    return r;
  }
  void word(const char *text,unsigned event) {
    const uint8_t *bytes=reinterpret_cast<const uint8_t*>(text);
    const size_t n=std::strlen(text);
    part(bytes,n-1,F15_READ_NONE);
    const f15_read_result done=part(bytes+n-1,1,event);
    assert(done.clear && !done.bgra && !done.expires_ms);
  }
  void begin() {
    uint8_t head[15]={'b','i','t','m','a','p','\n'};
    const uint64_t deadline=page.now+F15_RX_MAX_AGE_MS;
    for (unsigned i=0;i<8;++i) head[i+7]=uint8_t(deadline>>(56-8*i));
    part(head,2,F15_READ_NONE);
    part(head+2,9,F15_READ_NONE);
    part(head+11,4,F15_READ_NONE);
  }
  f15_read_result turn() {
    begin();
    part(surface,sizeof surface-1,F15_READ_NONE);
    f15_read_result r=part(surface+sizeof surface-1,1,F15_READ_BITMAP);
    assert(r.expires_ms==page.now+F15_RX_MAX_AGE_MS && !std::memcmp(r.bgra,surface,sizeof surface));
    // Keep an independent fixture for the delayed callback, never a borrow.
    r.bgra=surface;
    return r;
  }
};

void banner_reader() {
  static f15_read_state old_reader,new_reader;
  Page p;
  assert(p.app.show(true) && p.app.labels.back()==off);
  BannerPipe first(old_reader,p.status,p);
  first.word("clear\n",F15_READ_CLEAR);
  assert(p.app.labels.size()==1);
  const uint64_t expiry=first.turn().expires_ms;
  assert(p.app.labels.size()==2 && p.app.labels.back()==active);
  p.now=expiry-1;
  assert(first.part(0,0,F15_READ_NONE).bgra);
  ++p.now;
  assert(first.part(0,0,F15_READ_EXPIRED).clear && p.app.labels.back()==off);
  first.word("expired\n",F15_READ_EXPIRED);
  assert(p.app.labels.size()==3); // the receiver's notification is idempotent

  const f15_read_result late=first.turn();
  first.begin();
  assert(first.part(surface,91,F15_READ_NONE).bgra && p.app.labels.back()==active);
  const f15_read_result lost=f15_read_stop(&old_reader,F15_READ_REVOKED);
  assert(lost.clear && p.status.accept(lost) && p.app.labels.back()==off);
  assert(p.entry.disconnect() && p.app.show(true) && p.app.labels.back()==off);

  ++p.now;
  Status next(p.entry,p.now);
  BannerPipe fresh(new_reader,next,p);
  const size_t start=p.app.labels.size();
  assert(p.now<late.expires_ms && !p.status.accept(late) && p.app.labels.size()==start);
  fresh.turn();
  assert(!p.status.accept(lost) && p.app.labels.size()==start+1 && p.app.labels.back()==active);
  fresh.word("factory\n",F15_READ_FACTORY);
  assert(!next.accept(late) && p.app.labels.size()==start+2 && p.app.labels.back()==off);

  for (unsigned feature=2;feature<=6;feature+=4) {
    Page other(feature);
    assert(other.app.show(true));
    const size_t before=other.app.labels.size();
    BannerPipe unrelated(old_reader,other.status,other);
    unrelated.turn();
    unrelated.word("revoked\n",F15_READ_REVOKED);
    assert(other.app.labels.size()==before && other.entry.selected()==feature);
  }
}
}

// Real banner recognition and rasterization into the existing My Vehicle
// model. The same status callback must also relinquish BMW priority.
static void visible_banner() {
  Page p;
  assert(p.app.show(true) && p.app.labels.back()==off);
  static f15_card card;
  assert(f15_card_open(&card,29));
  f15card_test::Banner pixels;
  for (int i=0;i<5;++i) {
    p.now+=90;
    const f15_card_frame f={29,p.now-5,p.now,1,1,1,1440,540,5760};
    if (i==2) pixels.paint(false,false);
    const f15_provider_result r=f15_card_push(&card,p.now,&f,pixels.data(),pixels.size());
    assert(!r.output && !r.length && p.status.accept(r));
    assert(p.app.labels.back()==(i==0 || i==2 ? off : active));
  }
  assert(p.status.accept(f15_card_stop(&card,F15_READ_FACTORY)) && p.app.labels.back()==off);
  assert(!p.status.accept(event(F15_READ_BITMAP,p.now+1)));
}

// An independent route owner can keep reporting while the menu is hidden.
// Hidden results cannot revive a label on focus or after a new connection.
static void independent_owner(f15_maneuver_direction direction,unsigned distance) {
  static f15_maneuver_session session;
  Page p;
  f15_maneuver_sample f={{77,31,p.now,p.now,1,1,F15_MANEUVER_AVAILABLE},
                         p.now,1,direction,distance};
  assert(f15_maneuver_open(&session,p.now,77,31));
  assert(p.app.show(true) && p.app.labels.back()==off);
  for (int i=0;i<5;++i) {
    p.now+=100;
    f.status.route_ms=f.status.priority_ms=f.observed_ms=p.now;
    if (i==2) assert(p.app.show(false));
    if (i==4) {
      assert(p.app.show(true) && p.app.labels.back()==off);
      assert(p.status.accept(f15_maneuver_tick(&session,p.now,&f.status)));
      assert(p.app.labels.back()==off); // an active monitor alone cannot paint
    }
    const f15_provider_result r=f15_maneuver_push(&session,p.now,&f);
    assert(r.display.event==(i ? F15_READ_BITMAP : F15_READ_NONE));
    assert(p.status.accept(r));
    if (i==2 || i==3) assert(p.app.labels.size()==2);
    else assert(p.app.labels.back()==(i ? active : off));
  }
  f.status.priority=F15_MANEUVER_WARNING;
  assert(p.status.accept(f15_maneuver_tick(&session,++p.now,&f.status)));
  assert(p.app.labels.back()==off);
  assert(p.entry.disconnect() && p.app.show(true) && p.app.labels.back()==off);

  Status next(p.entry,p.now);
  assert(f15_maneuver_open(&session,p.now,78,32));
  f.status.session=78;
  f.status.generation=32;
  f.status.priority=F15_MANEUVER_AVAILABLE;
  for (int i=0;i<2;++i) {
    p.now+=100;
    f.status.route_ms=f.status.priority_ms=f.observed_ms=p.now;
    const f15_provider_result r=f15_maneuver_push(&session,p.now,&f);
    assert(!p.status.accept(r) && next.accept(r));
    assert(p.app.labels.back()==(i ? active : off));
  }
  // The receiving clock must reject late work even without a source tick.
  p.now+=100;
  f.status.route_ms=f.status.priority_ms=f.observed_ms=p.now;
  const f15_provider_result queued=f15_maneuver_push(&session,p.now,&f);
  assert(queued.display.event==F15_READ_BITMAP && queued.display.expires_ms==p.now+1200);
  p.now=queued.display.expires_ms;
  assert(!next.accept(queued) && p.app.labels.back()==off);
  for (int i=0;i<2;++i) {
    p.now+=100;
    f.status.route_ms=f.status.priority_ms=f.observed_ms=p.now;
    const f15_provider_result r=f15_maneuver_push(&session,p.now,&f);
    assert(r.display.event==(i ? F15_READ_BITMAP : F15_READ_EXPIRED));
    assert(next.accept(r) && p.app.labels.back()==(i ? active : off));
  }
  f.status.priority=F15_MANEUVER_BMW;
  assert(next.accept(f15_maneuver_tick(&session,++p.now,&f.status)));
  assert(p.app.labels.back()==off && !next.accept(event(F15_READ_BITMAP,p.now+500)));
}

int main() {
  independent_owner(F15_MANEUVER_LEFT,320);
  independent_owner(F15_MANEUVER_UTURN_LEFT,120);
  independent_owner(F15_MANEUVER_UTURN_RIGHT,120);
  visible_banner();
  banner_reader();
  provider();
  timing();
  lifecycle();
  retire();
  invalid();
  std::puts("My Vehicle Waze status passed visibility, deadlines, handover and withdrawal.");
}
