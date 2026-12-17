// Standalone host tests. No vehicle, diagnostic service or file access.
#include "f15_faults.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
using namespace f15::faults;
unsigned checks=0;
void expect(bool pass, const char* expression, int line) {
  ++checks;
  if (!pass) {
    std::fprintf(stderr,"faults.cpp:%d failed %s\n",line,expression);
    std::exit(1);
  }
}
#define REQUIRE(expr) expect(bool(expr),#expr,__LINE__)

template<size_t N> void field(char (&dst)[N],const char* text) {
  const size_t n=std::strlen(text);
  REQUIRE(n<N);
  std::memcpy(dst,text,n+1);
}

const Entry stored{"P0301",Kind::Stored,"Example misfire",8};
const Entry pending{"12AB34",Kind::Pending,"",4};
const Entry permanent{"P0301",Kind::Permanent,"Example permanent code"};
Report sample() {
  return Report{41,1,2,{stored,pending}};
}

// Host records the exact order of read, permission, archive and clear calls.
struct Host {
  Report data=sample(), archived{}, after{41,3,0,{}};
  Read quality=Read::Complete, after_quality=Read::Complete;
  Conditions live{41,true,true,true,true};
  bool available=true, durable=true, acknowledge=true, advance=true;
  bool advance_after=true;
  Controller* nested=nullptr;
  std::string calls;
  uint64_t serial=0;

  static Read fetch(void* p,Report& r) {
    auto& h=*static_cast<Host*>(p);
    h.calls+='R';
    if (h.advance) h.data.revision=++h.serial;
    r=h.data;
    return h.quality;
  }
  static bool conditions(void* p,Conditions& c) {
    auto& h=*static_cast<Host*>(p);
    h.calls+='P';
    c=h.live;
    return h.available;
  }
  static bool archive(void* p,const Report& r) {
    auto& h=*static_cast<Host*>(p);
    h.calls+='A';
    h.archived=r;
    return h.durable;
  }
  static bool request(void* p,const Report& r) {
    auto& h=*static_cast<Host*>(p);
    h.calls+='C';
    REQUIRE(r.revision==h.serial);
    REQUIRE(h.archived.revision<r.revision);
    REQUIRE(h.archived.session==r.session);
    REQUIRE(h.durable && h.available && h.live.clear_supported);
    REQUIRE(h.live.parked && h.live.ignition_on && h.live.engine_off);
    if (h.nested) {
      REQUIRE(!h.nested->ticket());
      REQUIRE(h.nested->read()==State::Unavailable);
      REQUIRE(h.nested->prepare(true)==State::Unavailable);
      REQUIRE(h.nested->confirm(1)==State::Unavailable);
      REQUIRE(h.nested->cancel()==State::Unavailable);
      REQUIRE(h.nested->reset()==State::Unavailable);
    }
    h.data=h.after;
    h.advance=h.advance_after;
    h.quality=h.after_quality;
    return h.acknowledge;
  }
  Provider provider() {
    return Provider{this,fetch,conditions,archive,request};
  }
};

void labels() {
  for (int i=0;i<=int(State::Verified);i++) REQUIRE(text(State(i))[0]);
  for (int i=0;i<=int(Read::Failed);i++) REQUIRE(text(Read(i))[0]);
  for (int i=0;i<=int(Kind::Unknown);i++) REQUIRE(text(Kind(i))[0]);
  REQUIRE(!std::strcmp(text(State(77)),"Unknown"));
  REQUIRE(!std::strcmp(text(Read(77)),"Invalid report"));
  REQUIRE(!std::strcmp(text(Kind(77)),"Unknown"));
  REQUIRE(!std::strcmp(text(permanent),"Permanent"));
  REQUIRE(!std::strcmp(text(stored),"Stored"));
  REQUIRE(!std::strcmp(text(pending),"Pending"));
  REQUIRE(!std::strcmp(text(Entry{}),"Unknown"));
}

void decoder() {
  Report r;
  auto parse=[&](const std::string& report) {
    r=sample();
    Read result=decode_deck(report.data(),report.size(),r);
    REQUIRE(r.imported && !r.session && !r.revision);
    if (result==Read::Failed) REQUIRE(!r.count);
    return result;
  };
  REQUIRE(decode_deck(nullptr,1,r)==Read::Failed);
  REQUIRE(parse("")==Read::Failed);
  REQUIRE(parse(std::string(8193,'A'))==Read::Failed);
  REQUIRE(parse("Engine: 0 codes")==Read::Complete && !r.count);
  REQUIRE(parse("Engine: 1 code\r\n101ABC  status 08\r\n")==Read::Complete);
  REQUIRE(r.count==1 && !std::strcmp(r.entries[0].code,"101ABC"));
  REQUIRE(r.entries[0].kind==Kind::Stored && r.entries[0].status==8);
  REQUIRE(!r.entries[0].description[0]);
  REQUIRE(parse("Engine: 3 codes\n11F00D  status 0D\n111DDD  status 0C\n000101  status 20")==Read::Complete);
  REQUIRE(r.count==3 && !std::strcmp(text(r.entries[0]),"Active"));
  REQUIRE(!std::strcmp(text(r.entries[1]),"Pending"));
  REQUIRE(!std::strcmp(text(r.entries[2]),"Unknown"));
  REQUIRE(r.entries[1].kind==Kind::Pending && r.entries[2].kind==Kind::Unknown);
  REQUIRE(parse("Engine: 0 codes (pending/confirmed only)\n")==Read::Partial);
  REQUIRE(parse("Engine: 1 code\n111111  status AF\nMore codes may exist\n")==Read::Partial);
  REQUIRE(parse("Engine: 2 codes\n111111  status 08\n")==Read::Partial && r.count==1);

  // Match the source's status priority without treating any flag as permanent.
  for (unsigned flags=1;flags<=255;++flags) {
    char report[64];
    int n=std::snprintf(report,sizeof report,"Engine: 1 code\n012345  status %02X\n",flags);
    const char* expected=(flags&1) ? "Active" : (flags&4) ? "Pending" :
                         (flags&8) ? "Stored" : "Unknown";
    REQUIRE(decode_deck(report,size_t(n),r)==Read::Complete &&
            r.imported && r.count==1 && r.entries[0].status==flags &&
            !std::strcmp(text(r.entries[0]),expected));
  }

  const std::string bad[]={
    "Clear accepted", "Engine: ", "Engine: x", "Engine: 01 code\n",
    "Engine: 1111111 codes", "Engine: 1 codes\n", "Engine: 0 code\n",
    "Engine: 2 codes\nX", "Engine: 1 code\n111111  status 08x",
    "Engine: 1 code\n11111G  status 04", "Engine: 1 code\n111111  status G5",
    "Engine: 1 code\n111111  status 4X", "Engine: 1 code\n111111  status 00",
    "Engine: 1 code\n111111  STATUS 04", "Engine: 0 codes\n111111  status 08",
    "Engine: 2 codes\nAAAAAA  status 08\nAAAAAA  status 08",
    "Engine: 0 codes\nMore codes returned; first 128 shown",
    "Engine: 0 codes\nMore codes may exist?", "Engine: 0 codes\nMisc",
    std::string("Engine: 1 code\nB1234\0  status 08",32),
    std::string("Engine: 0 codes\0suffix",22)
  };
  for (const auto& data:bad) REQUIRE(parse(data)==Read::Failed);

  std::string rows;
  for (unsigned i=1;i<=128;i++) {
    char row[36];
    std::snprintf(row,sizeof row,"%06X  status 08\n",i);
    rows+=row;
    if (i==32) REQUIRE(parse("Engine: 32 codes\n"+rows)==Read::Complete && r.count==32);
    if (i==33) REQUIRE(parse("Engine: 33 codes\n"+rows)==Read::Partial && r.count==32);
  }
  const std::string notice="More codes returned; first 128 shown";
  const std::string many="Engine: 129 codes\n"+rows;
  REQUIRE(parse(many+notice+"\nMore codes may exist")==Read::Partial && r.count==Capacity);
  REQUIRE(parse(many+notice+"!")==Read::Failed);
  REQUIRE(parse("Engine: 128 codes\n"+rows+notice)==Read::Failed);
  REQUIRE(parse(many+"ABC123  status 04")==Read::Failed);

  Host h;
  REQUIRE(parse("Engine: 1 code\nA11111  status 08\n")==Read::Complete);
  r.session=41;
  h.data=r;
  Controller c(h.provider());
  REQUIRE(c.read()==State::Ready && c.report().imported);
  REQUIRE(c.prepare(true)==State::Ineligible && h.calls=="R");
}

void samples() {
  Host h;
  Controller c(h.provider());
  REQUIRE(c.state()==State::Idle && c.quality()==Read::Unavailable && !c.eligible());
  REQUIRE(c.prepare(true)==State::Idle && c.cancel()==State::Idle && h.calls.empty());
  REQUIRE(c.read()==State::Ready && c.quality()==Read::Complete);
  REQUIRE(c.report().count==2 && !c.report().entries[1].description[0]);
  h.data.count=0;
  REQUIRE(c.read()==State::Empty && c.prepare(true)==State::Empty);
  h.quality=Read::Partial;
  REQUIRE(c.read()==State::Partial && !c.report().count);
  h.data=sample();
  REQUIRE(c.read()==State::Partial && c.report().count==2);
  REQUIRE(c.prepare(true)==State::Partial && !c.ticket() && !c.eligible());
  h.quality=Read::Unsupported;
  REQUIRE(c.read()==State::Unsupported && !c.report().count);
  h.quality=Read::Unavailable;
  REQUIRE(c.read()==State::Unavailable && !c.report().count);
  h.quality=Read::Failed;
  REQUIRE(c.read()==State::Failed && c.quality()==Read::Failed);
  h.quality=Read(78);
  REQUIRE(c.read()==State::Failed && c.quality()==Read::Failed);
  Controller none({});
  REQUIRE(none.read()==State::Unsupported);
  REQUIRE(none.confirm(0)==State::Stale);

  h.quality=Read::Complete;
  h.data=sample();
  h.data.session=0;
  REQUIRE(c.read()==State::Failed);
  h.data=sample();
  h.advance=false;
  h.data.revision=0;
  REQUIRE(c.read()==State::Failed);
  h.advance=true;
  h.data.count=Capacity+1;
  REQUIRE(c.read()==State::Failed && !c.report().count);
  h.data=sample();
  h.data.entries[1]=stored;
  REQUIRE(c.read()==State::Failed);
  h.data.entries[1]=permanent;
  REQUIRE(c.read()==State::Ready);
  h.data.entries[1].kind=Kind::Unknown;
  REQUIRE(c.read()==State::Ready && c.prepare(true)==State::Ineligible);
  h.data.count=1;
  h.data.entries[0]=permanent;
  REQUIRE(c.read()==State::Ready && c.prepare(true)==State::Ineligible);
  h.data.entries[0]=Entry{"P0123",Kind(75)};
  REQUIRE(c.read()==State::Failed);
  h.data.entries[0]=Entry{"P0123",Kind::Stored,"",256};
  REQUIRE(c.read()==State::Failed);

  for (const char* code:{"P0321","U3123","C1212","B1000","D003FF","ABCDEF","001104"}) {
    h.data.entries[0]=Entry{};
    field(h.data.entries[0].code,code);
    REQUIRE(c.read()==State::Ready);
  }
  for (const char* code:{"","   ","X1234","P/000","P4555","AAAAAG","P00Z1","P0/01","P0000","000000","p0201"}) {
    h.data.entries[0]=Entry{};
    field(h.data.entries[0].code,code);
    REQUIRE(c.read()==State::Failed && !c.report().count);
  }
  std::memset(h.data.entries[0].code,'A',7);
  REQUIRE(c.read()==State::Failed);
  h.data.entries[0]=stored;
  auto& name=h.data.entries[0].description;
  field(name,"Przykład, € \xf0\x9f\x94\xa7");
  REQUIRE(c.read()==State::Ready);
  for (const char* bad:{"\n","\x7f","\x81","\xf5","\xc2\x9d","\xc2","\xe0\x80\x80",
                         "\xed\xa0\x80","\xf4\x90\x80\x80","\xe2\x80\xae","\xe2\x81\xa6"}) {
    field(name,bad);
    REQUIRE(c.read()==State::Failed && !c.report().count);
  }
  std::memset(name,'a',128);
  REQUIRE(c.read()==State::Failed);
  name[126]=char(0xc3);
  REQUIRE(c.read()==State::Failed);
  name[125]=char(0xc3);
  name[126]=char(0xb3);
  name[127]=0;
  REQUIRE(c.read()==State::Ready);
}

void arm(Controller& c) {
  REQUIRE(c.read()==State::Ready && !c.ticket());
  REQUIRE(c.prepare(true)==State::Confirm && c.ticket() && c.eligible());
}

void permissions() {
  auto denied=[](Host& h, Provider p, State why) {
    Controller c(p);
    h.calls.clear();
    REQUIRE(c.read()==State::Ready);
    REQUIRE(c.prepare(true)==why && !c.ticket());
    REQUIRE(h.calls.find('C')==std::string::npos);
    REQUIRE(c.confirm(123)==State::Stale);
    REQUIRE(h.calls.find('C')==std::string::npos);
  };
  Host h;
  auto p=h.provider();
  p.conditions=nullptr;
  denied(h,p,State::Unsupported);
  p=h.provider();
  p.clear_eligible=nullptr;
  denied(h,p,State::Unsupported);
  h.available=false;
  denied(h,h.provider(),State::Unavailable);
  h.available=true;
  h.live.session=55;
  denied(h,h.provider(),State::Stale);
  h.live.session=41;
  h.live.clear_supported=false;
  denied(h,h.provider(),State::Unsupported);
  h.live.clear_supported=true;
  h.live.parked=false;
  denied(h,h.provider(),State::Unsafe);
  h.live.parked=true;
  h.live.ignition_on=false;
  denied(h,h.provider(),State::Unsafe);
  h.live.ignition_on=true;
  h.live.engine_off=false;
  denied(h,h.provider(),State::Unsafe);
  h.live.engine_off=true;
  p=h.provider();
  p.archive=nullptr;
  denied(h,p,State::ArchiveFailed);
  h.durable=false;
  denied(h,h.provider(),State::ArchiveFailed);
  REQUIRE(h.calls=="RPA");
}

void lifecycle() {
  Host h;
  Controller c(h.provider());
  REQUIRE(c.read()==State::Ready);
  REQUIRE(c.prepare(false)==State::RepairRequired && h.calls=="R");
  REQUIRE(c.prepare(true)==State::Confirm && h.calls=="RPA");
  uint64_t first=c.ticket();
  REQUIRE(c.prepare(true)==State::Confirm && c.ticket()==first && h.calls=="RPA");
  REQUIRE(c.prepare(false)==State::RepairRequired && !c.ticket());
  REQUIRE(c.prepare(true)==State::Confirm && c.ticket()!=first);
  REQUIRE(c.cancel()==State::Cancelled && !c.ticket());
  REQUIRE(c.prepare(true)==State::Confirm);
  uint64_t prior=c.ticket();
  REQUIRE(c.reset()==State::Idle && !c.report().count && !c.report().session);
  REQUIRE(c.quality()==Read::Unavailable && !c.ticket());
  h.advance=false;
  REQUIRE(c.read()==State::Stale && !c.report().count);
  h.advance=true;
  --h.data.session;
  REQUIRE(c.read()==State::Stale && !c.report().count);
  ++h.data.session;
  arm(c);
  REQUIRE(c.ticket()!=prior && c.confirm(prior)==State::Stale);
  REQUIRE(!c.ticket() && h.calls.find('C')==std::string::npos);
  arm(c);
  prior=c.ticket();
  REQUIRE(c.read()==State::Ready && !c.ticket());
  REQUIRE(c.confirm(prior)==State::Stale);
  arm(c);
  REQUIRE(c.confirm(0)==State::Stale && !c.ticket());
  REQUIRE(h.calls.find('C')==std::string::npos);
}

template<class Mutate>
void invalidated(Mutate mutate, State state=State::Stale) {
  Host h;
  Controller c(h.provider());
  arm(c);
  mutate(h);
  REQUIRE(c.confirm(c.ticket())==state && !c.ticket());
  REQUIRE(h.calls.find('C')==std::string::npos);
}

void stale() {
  invalidated([](Host& h){h.advance=false;});
  invalidated([](Host& h){h.data.session=50;});
  invalidated([](Host& h){h.data.count=1;});
  invalidated([](Host& h){h.data.entries[1].kind=Kind::Stored;});
  invalidated([](Host& h){h.data.entries[0].status=4;});
  invalidated([](Host& h){h.data.entries[0].code[4]='7';});
  invalidated([](Host& h){h.data.entries[0].description[1]='z';});
  invalidated([](Host& h){h.quality=Read::Partial;});
  invalidated([](Host& h){h.data.imported=true;});
  invalidated([](Host& h){h.live.parked=false;},State::Unsafe);
  invalidated([](Host& h){h.live.session=9;});
  invalidated([](Host& h){h.available=false;},State::Unavailable);
}

template<class Edit>
void outcome(Edit edit,State result,Read quality,unsigned count) {
  Host h;
  Controller c(h.provider());
  edit(h);
  arm(c);
  const uint64_t ticket=c.ticket();
  REQUIRE(c.confirm(ticket)==result);
  REQUIRE(c.state()==result && c.quality()==quality && c.report().count==count);
  REQUIRE(h.calls=="RPARPCR" && !c.ticket());
  REQUIRE(c.prepare(true)==result);
  REQUIRE(c.confirm(ticket)==State::Stale && h.calls=="RPARPCR");
}

void results() {
  Host h;
  Controller c(h.provider());
  h.nested=&c;
  arm(c);
  REQUIRE(h.archived.count==2 && h.archived.revision==1);
  REQUIRE(!std::strcmp(h.archived.entries[0].code,"P0301"));
  REQUIRE(c.confirm(c.ticket())==State::Verified);
  REQUIRE(!c.report().count && c.report().revision==3 && !c.ticket());
  REQUIRE(h.archived.count==2 && h.archived.revision==1 && h.calls=="RPARPCR");
  REQUIRE(c.read()==State::Empty && h.calls=="RPARPCRR");

  outcome([](Host& s){s.acknowledge=false;},State::ClearFailed,Read::Complete,0);
  outcome([](Host& s){s.after_quality=Read::Unavailable;},State::Unverified,Read::Unavailable,0);
  outcome([](Host& s){s.after_quality=Read::Partial; s.after=sample();},State::Unverified,Read::Partial,2);
  outcome([](Host& s){s.after=sample(); s.after.session=45;},State::Unverified,Read::Failed,0);
  outcome([](Host& s){s.after.imported=true;},State::Unverified,Read::Complete,0);
  outcome([](Host& s){s.after.revision=2; s.advance_after=false;},State::Unverified,Read::Failed,0);
  outcome([](Host& s){s.after=sample();},State::Remaining,Read::Complete,2);
  outcome([](Host& s){s.data.entries[1]=permanent;},State::Unverified,Read::Complete,0);
  outcome([](Host& s){
    s.data.entries[1]=permanent;
    s.after.count=1;
    s.after.entries[0]=permanent;
  },State::Remaining,Read::Complete,1);
}
}  // namespace

int main() {
  labels();
  decoder();
  samples();
  permissions();
  lifecycle();
  stale();
  results();
  std::printf("Engine diagnostics: %u checks, 0 failed. Provider calls simulated.\n",checks);
}
