// All observations and acknowledgements are independently scripted in memory.
#include "f15_controls.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace f15::controls;
using C=Choice;
using S=Status;
unsigned checks=0;
#define EXPECT(c) do { ++checks; if(!(c)) { std::fprintf(stderr,"controls.cpp:%d failed: %s\n",__LINE__,#c); std::exit(1); } } while(0)

const C menu[]={
  C::Auto,C::Open,C::Closed,C::Map1,C::Map2,C::Map3,C::Map4,C::SoundOff,C::SoundOn,
  C::BurbleOff,C::Burble4,C::Burble8,C::Burble12
};

struct Fake {
  Snapshot data{};
  unsigned reads=0, requests=0;
  bool live=true, sample_clock=true, increment=true, accept=true;
  bool old_session=false, old_ticket=false;
  Request last{};
  Fake() {
    data.session=3;
    data.profile=7;
    data.parked=data.ignition_on=data.engine_off=true;
    for (C c: menu) data.supported|=bit(c);
    data.flap=C::Auto;
    data.map=C::Map1;
    data.sound=C::SoundOff;
    data.burble=C::BurbleOff;
  }
  static bool read(void* ctx,uint64_t now,Snapshot& out) {
    auto& test=*static_cast<Fake*>(ctx);
    ++test.reads;
    if (test.increment) ++test.data.sequence;
    if (test.sample_clock) test.data.captured_ms=now;
    out=test.data;
    return test.live;
  }
  static Reply submit(void* ctx,const Request& request) {
    auto& test=*static_cast<Fake*>(ctx);
    EXPECT(test.data.parked && test.data.engine_off && test.data.ignition_on);
    EXPECT(request.session==test.data.session && request.sequence==test.data.sequence);
    EXPECT(request.ticket && (test.data.supported & bit(request.choice)));
    ++test.requests;
    test.last=request;
    return {request.session-test.old_session,request.ticket-test.old_ticket,test.accept};
  }
  Provider io() { return {this,read,submit}; }
  void fixed_time(uint64_t ms) { sample_clock=false; data.captured_ms=ms; }
};

struct Rig {
  Fake f;
  Controller c{f.io()};
  uint64_t prepare(C choice=C::Open) {
    EXPECT(c.refresh(100)==S::Ready);
    EXPECT(c.propose(choice,110)==S::Pending);
    EXPECT(c.choice()==choice && c.ticket());
    EXPECT(f.reads==1 && f.requests==0);
    return c.ticket();
  }
  void accepted(C choice=C::Open) {
    auto ticket=prepare(choice);
    EXPECT(c.confirm(ticket,120)==S::Accepted);
    EXPECT(!c.ticket() && f.requests==1 && f.reads==2);
    EXPECT(f.last.choice==choice && f.last.ticket==ticket);
  }
};

void all_choices() {
  uint32_t mask=0;
  for (C target:menu) {
    EXPECT(bit(target) && !(mask & bit(target)));
    mask|=bit(target);
    Rig r;
    if (target==C::Auto) r.f.data.flap=C::Open;
    if (target==C::Map1) r.f.data.map=C::Map4;
    if (target==C::SoundOff) r.f.data.sound=C::SoundOn;
    if (target==C::BurbleOff) r.f.data.burble=C::Burble4;
    r.accepted(target);
    auto& c=r.c;
    EXPECT(c.supports(target) && c.status()==S::Accepted);
    EXPECT(c.propose(C::Closed,121)==S::Accepted && c.choice()==target);
    EXPECT(c.confirm(r.f.last.ticket,121)==S::Accepted && r.f.requests==1);
    EXPECT(c.cancel()==S::Accepted);
    // Neither an acknowledgement nor an attempted second request changes state.
    EXPECT(c.snapshot().flap==r.f.data.flap && c.snapshot().map==r.f.data.map);
    EXPECT(c.snapshot().sound==r.f.data.sound && c.snapshot().burble==r.f.data.burble);
    if (target<=C::Closed) r.f.data.flap=target;
    else if (target<=C::Map4) r.f.data.map=target;
    else if (target<=C::SoundOn) r.f.data.sound=target;
    else r.f.data.burble=target;
    EXPECT(c.verify(125)==S::Verified);
    EXPECT(c.snapshot().position==Position::Unknown && c.snapshot().sequence==3);
    EXPECT(c.verify(126)==S::Verified && r.f.reads==3);
    EXPECT(c.propose(target,127)==S::Unchanged);
    EXPECT(c.confirm(0,128)==S::Unchanged && r.f.requests==1);
  }
  EXPECT(mask==0x3ffeu);
}

void capabilities() {
  Provider empty;
  Controller none(empty);
  EXPECT(none.status()==S::Unavailable && none.choice()==C::Unknown);
  EXPECT(none.refresh(30)==S::Unavailable);
  EXPECT(none.propose(C::Open,30)==S::Unavailable);
  Fake f;
  Controller reader({&f,Fake::read,nullptr});
  EXPECT(reader.refresh(31)==S::Ready && reader.snapshot().map==C::Map1);
  EXPECT(reader.propose(C::Map4,31)==S::Unavailable);
  EXPECT(reader.confirm(0,32)==S::Unavailable && !f.requests);

  for (C target:menu) {
    Rig r;
    r.f.data.supported&=~bit(target);
    EXPECT(r.c.refresh(10)==S::Ready && !r.c.supports(target));
    EXPECT(r.c.propose(target,20)==S::Unsupported && !r.c.ticket());
    EXPECT(r.c.confirm(0,20)==S::Unsupported && !r.f.requests);
  }
  Rig bad;
  EXPECT(bad.c.refresh(10)==S::Ready);
  for (unsigned i=0;i<256;i++) {
    C c=static_cast<C>(i);
    if (i>=1 && i<=13) continue;
    EXPECT(!bit(c) && !bad.c.supports(c));
    EXPECT(bad.c.propose(c,11)==S::Unsupported && !bad.c.ticket());
    EXPECT(bad.c.choice()==C::Unknown);
  }
  Rig auto_only;
  auto_only.f.data.supported&=~bit(C::Auto);
  EXPECT(auto_only.c.refresh(10)==S::Ready);
  EXPECT(!auto_only.c.supports(C::Open) && !auto_only.c.supports(C::Closed));
  EXPECT(auto_only.c.propose(C::Open,10)==S::Unsupported);
  Rig missing;
  missing.f.data.profile=0;
  EXPECT(missing.c.refresh(10)==S::Ready);
  EXPECT(missing.c.snapshot().map==C::Unknown && missing.c.snapshot().burble==C::Unknown);
  EXPECT(missing.c.supports(C::SoundOn) && missing.c.supports(C::Auto));
  EXPECT(!missing.c.supports(C::Map1) && !missing.c.supports(C::BurbleOff));
  EXPECT(missing.c.propose(C::Map3,11)==S::Missing);
  missing.f.data.profile=5;
  missing.f.data.map=C::Unknown;
  EXPECT(missing.c.refresh(12)==S::Ready);
  EXPECT(missing.c.propose(C::Burble4,13)==S::Missing);
  missing.f.data.map=C::Map3;
  missing.f.data.supported&=~bit(C::Map3);
  EXPECT(missing.c.refresh(14)==S::Ready);
  EXPECT(missing.c.propose(C::Map2,15)==S::Missing);
  EXPECT(!missing.f.requests);
  Rig manual;
  manual.f.data.profile=0;
  manual.f.data.flap=C::Closed;
  manual.f.data.supported=bit(C::Auto);
  manual.accepted(C::Auto);
  manual.f.data.flap=C::Auto;
  manual.f.data.position=Position::Closed;
  EXPECT(manual.c.verify(125)==S::Verified);
  EXPECT(manual.c.snapshot().position==Position::Closed);
}

void interlocks() {
  for (C target:menu) {
    for (unsigned mask=0;mask<7;mask++) {
      Rig r;
      auto& data=r.f.data;
      data.parked=mask & 1;
      data.ignition_on=mask & 2;
      data.engine_off=mask & 4;
      EXPECT(r.c.refresh(10)==S::Locked);
      EXPECT(r.c.snapshot().map==C::Map1);
      EXPECT(r.c.propose(target,11)==S::Locked);
      EXPECT(r.c.confirm(0,12)==S::Locked && !r.f.requests);
    }
  }
  for (unsigned i=0;i<3;i++) {
    Rig r;
    auto t=r.prepare();
    if (i==0) r.f.data.parked=false;
    if (i==1) r.f.data.ignition_on=false;
    if (i==2) r.f.data.engine_off=false;
    EXPECT(r.c.confirm(t,115)==S::Locked);
    EXPECT(r.c.confirm(t,116)==S::Locked && !r.f.requests);
  }
  Rig moving;
  moving.accepted();
  moving.f.data.parked=false;
  EXPECT(moving.c.verify(130)==S::Locked && moving.f.requests==1);
}

void confirmation() {
  Rig a;
  auto t=a.prepare();
  EXPECT(a.c.cancel()==S::Cancelled && a.c.choice()==C::Unknown && !a.c.ticket());
  EXPECT(a.c.confirm(t,115)==S::Cancelled && !a.f.requests);
  EXPECT(a.c.propose(C::Map4,120)==S::Pending && a.c.ticket()!=t);
  EXPECT(a.c.confirm(t,125)==S::Stale && !a.f.requests);
  EXPECT(!a.c.snapshot().session);
  Rig b;
  auto first=b.prepare();
  EXPECT(b.c.propose(C::Closed,115)==S::Pending);
  EXPECT(b.c.ticket()!=first && b.c.choice()==C::Closed);
  EXPECT(b.c.confirm(first,116)==S::Stale && !b.f.requests);
  Rig reloaded;
  t=reloaded.prepare();
  EXPECT(reloaded.c.refresh(115)==S::Ready);
  EXPECT(reloaded.c.confirm(t,120)==S::Ready && !reloaded.f.requests);
  for (unsigned i=0;i<7;i++) {
    Rig r;
    t=r.prepare();
    if (i==0) ++r.f.data.profile;
    if (i==1) r.f.data.supported&=~bit(C::Open);
    if (i==2) r.f.data.map=C::Map3;
    if (i==3) r.f.data.flap=C::Closed;
    if (i==4) ++r.f.data.session;
    if (i==5) r.f.increment=false;
    if (i==6) r.f.fixed_time(105);
    EXPECT(r.c.confirm(t,120)==S::Stale && !r.c.ticket());
    EXPECT(!r.f.requests && !r.c.snapshot().session);
  }
  Rig lost;
  t=lost.prepare();
  lost.f.live=false;
  EXPECT(lost.c.confirm(t,120)==S::Unavailable);
  EXPECT(lost.c.confirm(t,121)==S::Unavailable && !lost.f.requests);
  for (unsigned i=0;i<3;i++) {
    Rig ack;
    t=ack.prepare();
    if (i==0) ack.f.old_ticket=true;
    if (i==1) ack.f.old_session=true;
    if (i==2) ack.f.accept=false;
    auto result=i==2?S::Failed:S::Stale;
    EXPECT(ack.c.confirm(t,130)==result && !ack.c.snapshot().session);
    EXPECT(ack.c.confirm(t,131)==result && ack.c.verify(132)==result);
    EXPECT(ack.f.requests==1 && ack.f.reads==2);
  }
}

void same_flap_mode() {
  const C modes[]={C::Open,C::Closed};
  for (C mode:modes) {
    Rig r;
    r.f.data.flap=mode;
    r.f.data.position=mode==C::Open ? Position::Closed : Position::Open;
    EXPECT(r.c.refresh(10)==S::Ready);
    EXPECT(r.c.propose(mode,11)==S::Failed);
    EXPECT(!r.c.ticket() && r.c.snapshot().position==r.f.data.position);
    EXPECT(r.c.confirm(0,12)==S::Failed && !r.f.requests);
    r.f.data.position=mode==C::Open ? Position::Open : Position::Closed;
    EXPECT(r.c.refresh(13)==S::Ready);
    EXPECT(r.c.propose(mode,14)==S::Unchanged && !r.f.requests);
  }
}

void readback() {
  Rig mode;
  mode.accepted();
  mode.f.data.position=Position::Open;
  mode.f.data.flap=C::Unknown;
  EXPECT(mode.c.verify(130)==S::Missing && mode.c.snapshot().position==Position::Open);
  Rig position;
  position.accepted(C::Closed);
  position.f.data.flap=C::Closed;
  position.f.data.position=Position::Open;
  EXPECT(position.c.verify(132)==S::Failed);
  EXPECT(position.c.snapshot().flap==C::Closed && position.c.snapshot().position==Position::Open);
  Rig opposite;
  opposite.accepted();
  opposite.f.data.flap=C::Open;
  opposite.f.data.position=Position::Closed;
  EXPECT(opposite.c.verify(130)==S::Failed);
  Rig other;
  other.accepted(C::Map3);
  other.f.data.map=C::Map2;
  EXPECT(other.c.verify(130)==S::Failed && other.c.snapshot().map==C::Map2);
  EXPECT(other.c.verify(131)==S::Failed && other.f.requests==1);
  Rig no_reply;
  no_reply.accepted(C::SoundOn);
  no_reply.f.live=false;
  EXPECT(no_reply.c.verify(130)==S::Unavailable && !no_reply.c.snapshot().session);
  EXPECT(no_reply.c.verify(131)==S::Unavailable && no_reply.f.requests==1);
  for (unsigned i=0;i<5;i++) {
    Rig r;
    r.accepted(C::Burble12);
    r.f.data.burble=C::Burble12;
    if (i==0) ++r.f.data.profile;
    if (i==1) r.f.data.supported&=~bit(C::Burble12);
    if (i==2) r.f.data.map=C::Map2;
    if (i==3) r.f.increment=false;
    if (i==4) ++r.f.data.session;
    EXPECT(r.c.verify(130)==S::Stale && r.f.requests==1);
    EXPECT(r.c.verify(131)==S::Stale && !r.c.ticket());
  }
  Rig early;
  auto t=early.prepare();
  early.f.fixed_time(111);
  EXPECT(early.c.confirm(t,120)==S::Accepted);
  early.f.fixed_time(119);
  early.f.data.flap=C::Open;
  EXPECT(early.c.verify(130)==S::Stale);
}

void expiry() {
  Rig proposal;
  auto t=proposal.prepare();
  EXPECT(proposal.c.tick(10109)==S::Pending);
  EXPECT(proposal.c.confirm(t,10110)==S::Stale && !proposal.f.requests);
  Rig idle;
  EXPECT(idle.c.refresh(30)==S::Ready && idle.c.tick(2029)==S::Ready);
  EXPECT(idle.c.propose(C::Open,2030)==S::Stale && !idle.c.snapshot().session);
  Rig replace;
  replace.prepare();
  EXPECT(replace.c.propose(C::SoundOn,2100)==S::Stale && !replace.c.ticket());
  Rig response;
  response.accepted();
  EXPECT(response.c.tick(5119)==S::Accepted);
  EXPECT(response.c.verify(5120)==S::Stale && response.f.requests==1);
  Rig backwards;
  t=backwards.prepare();
  EXPECT(backwards.c.confirm(t,109)==S::Stale && !backwards.f.requests);
  EXPECT(backwards.c.refresh(108)==S::Stale);
  Rig disconnected;
  t=disconnected.prepare();
  EXPECT(disconnected.c.disconnect()==S::Unavailable && !disconnected.c.ticket());
  EXPECT(disconnected.c.refresh(121)==S::Stale);
  ++disconnected.f.data.session;
  disconnected.f.data.sequence=0;
  EXPECT(disconnected.c.refresh(122)==S::Ready);
  EXPECT(disconnected.c.confirm(t,123)==S::Ready && !disconnected.f.requests);
  Rig lost;
  lost.accepted(C::Map2);
  EXPECT(lost.c.disconnect()==S::Unavailable && !lost.c.snapshot().session);
  EXPECT(lost.c.verify(130)==S::Unavailable && lost.f.requests==1);
}

void observation_order() {
  Rig rebound;
  auto t=rebound.prepare();
  ++rebound.f.data.session;
  EXPECT(rebound.c.confirm(t,120)==S::Stale);
  --rebound.f.data.session;
  // A delayed sample from the previous connection can have a high sequence.
  rebound.f.data.sequence=100;
  EXPECT(rebound.c.refresh(121)==S::Stale && !rebound.c.snapshot().session);
  ++rebound.f.data.session;
  rebound.f.data.sequence=2;
  EXPECT(rebound.c.refresh(122)==S::Ready);
  EXPECT(rebound.c.confirm(t,123)==S::Ready && !rebound.f.requests);

  Rig malformed;
  EXPECT(malformed.c.refresh(10)==S::Ready);
  malformed.f.data.sequence=4;
  malformed.f.data.flap=C::Map1;
  EXPECT(malformed.c.refresh(11)==S::Failed);
  malformed.f.data.flap=C::Auto;
  malformed.f.data.sequence=2;
  EXPECT(malformed.c.refresh(12)==S::Stale);
  malformed.f.data.sequence=5;
  EXPECT(malformed.c.refresh(13)==S::Ready);
}

void malformed() {
  for (unsigned i=0;i<12;i++) {
    Rig r;
    EXPECT(r.c.refresh(2000)==S::Ready);
    if (i==0) r.f.data.flap=C::Map3;
    if (i==1) r.f.data.map=C::Open;
    if (i==2) r.f.data.sound=C::Burble4;
    if (i==3) r.f.data.burble=C::Auto;
    if (i==4) r.f.data.position=static_cast<Position>(99);
    if (i==5) r.f.data.supported|=1u<<14;
    if (i==6) r.f.data.supported|=1u;
    if (i==7) r.f.data.session=0;
    if (i==8) { r.f.data.sequence=0; r.f.increment=false; }
    if (i==9) r.f.fixed_time(3000);
    if (i==10) r.f.fixed_time(500);
    if (i==11) r.f.fixed_time(1999);
    EXPECT(r.c.refresh(2500)==(i<7?S::Failed:S::Stale));
    EXPECT(!r.c.snapshot().session && !r.c.supports(C::Open) && !r.f.requests);
  }
}
} // namespace

int main() {
  all_choices();
  capabilities();
  interlocks();
  confirmation();
  same_flap_mode();
  readback();
  expiry();
  observation_order();
  malformed();
  std::printf("Control suite: %u checks, 0 failed. All 13 choices used a simulated provider.\n",checks);
}
