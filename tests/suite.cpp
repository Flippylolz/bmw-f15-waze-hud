// Cross the real ID6 adapter, controller and provider boundaries. The same
// simulation entry points are exported by tools/cockpit.cpp in WebAssembly.
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <cstring>
#include "../tools/cockpit.cpp"
#include "f15_idrive_host.hpp"

using namespace f15;
using namespace f15::demo;
using namespace f15::idrive;
using namespace f15::vehicle;
using controls::Choice;
using controls::Status;
using faults::State;

static unsigned checks;
#define CHECK(test) do { ++checks; if (!(test)) { \
 std::fprintf(stderr,"suite.cpp:%d check failed: %s\n",__LINE__,#test); \
 std::exit(1); } } while(0)

static bool has(const char* body,const char* token) { return std::strstr(body,token)!=nullptr; }
static void control_scenarios() {
  Cockpit d;
  auto& v=d.data;
  const auto& c=d.suite.settings();
  CHECK(d.suite.available()==16382);
  CHECK(has(d.step(0,0,1),"\"map\":4"));
  CHECK(has(d.step(2,2,2),"\"pending\":2"));
  CHECK(v.submissions==0);
  d.step(4,0,3);
  CHECK(c.status()==Status::Cancelled);
  d.step(2,2,4);
  d.step(3,123,5);
  CHECK(!v.submissions && c.status()==Status::Stale);
  d.step(2,2,6);
  d.step(0,0,7);
  CHECK(c.ticket());
  d.step(3,c.ticket(),10006);
  CHECK(c.status()==Status::Stale && !v.submissions);
  d.step(2,2,10007);
  d.step(11,2,10007);
  CHECK(c.status()==Status::Cancelled);
  d.step(2,2,10008);
  const unsigned old=unsigned(c.ticket());
  d.step(9,0,10009);
  d.step(2,2,10010);
  CHECK(c.ticket()!=old);
  d.step(3,old,10011);
  CHECK(!v.submissions);
  d.step(2,258,10012);
  CHECK(c.status()==Status::Unsupported);
  d.step(9,0,10013);
  unsigned now=10014;
  for (auto selection:{2u,3u,1u,5u,6u,7u,4u,9u,8u,11u,12u,13u,10u}) {
    unsigned before=v.submissions;
    d.step(2,selection,now++);
    CHECK(c.ticket() && v.submissions==before);
    const auto t=uint32_t(c.ticket());
    CHECK(has(d.step(3,t,now++),"\"control\":\"Verified\""));
    CHECK(v.submissions==before+1);
    d.step(3,t,now++);
    CHECK(v.submissions==before+1);
  }
  CHECK(v.submissions==13 && c.snapshot().position==controls::Position::Unknown);
  now+=2000;
  CHECK(has(d.step(0,0,now++),"Stale") && !d.suite.available());
  CHECK(has(d.step(2,1,now++),"Unchanged"));
  d.step(9,1,now++);
  d.step(2,2,now++);
  CHECK(c.status()==Status::Locked && !v.submissions);
  d.step(9,2,now++);
  CHECK(d.suite.available()==14);
  d.step(2,11,now++);
  CHECK(c.status()==Status::Unsupported);
  d.step(9,3,now++);
  CHECK(!d.suite.available() && c.status()==Status::Unavailable);
  d.step(9,4,now++);
  d.step(2,6,now++);
  d.step(3,c.ticket(),now++);
  CHECK(c.status()==Status::Unavailable && v.submissions==1);
  d.step(1,0,now++);
  CHECK(c.status()==Status::Unavailable && v.submissions==1);
  d.step(9,0,now++);
  d.step(2,2,now++);
  d.step(3,c.ticket(),1); // monotonic clock restarted
  CHECK(c.status()==Status::Unavailable && !v.submissions);
  CHECK(has(d.step(12,1,now++),"\"frame\":4,\"factory\":true"));
  CHECK(has(d.step(11,3,now++),"\"frame\":4"));
  CHECK(has(d.step(12,1,now++),"\"frame\":4,\"factory\":true"));
  CHECK(has(d.step(12,0,now++),"\"frame\":4,\"factory\":false"));
  CHECK(has(d.step(11,3,now++),"\"frame\":3"));
  CHECK(has(d.step(11,5,now++),"\"frame\":3"));
  CHECK(has(d.step(12,0,now++),"\"frame\":3,\"factory\":false"));
  CHECK(has(d.step(9,5,now++),"\"scenario\":0"));
}

static void faults_and_import() {
  Cockpit d;
  const auto& c=d.suite.engine();
  CHECK(!d.suite.eligible());
  CHECK(has(d.step(5,0,4),"\"canClear\":true"));
  CHECK(has(d.step(6,0,5),"RepairRequired") && d.suite.eligible());
  CHECK(!d.data.archive[0]);
  CHECK(has(d.step(6,1,6),"\"fault\":\"Confirm\""));
  CHECK(has(d.data.archive,"P0301 Stored") && has(d.data.archive,"P0420 Permanent"));
  const auto saved=c.ticket();
  d.step(8,0,7);
  CHECK(c.state()==State::Cancelled && d.suite.eligible());
  d.step(6,1,8);
  d.step(7,saved,9);
  CHECK(c.state()==State::Stale && !d.data.clears);
  d.step(5,0,10);
  d.step(6,1,11);
  d.step(7,c.ticket(),20011);
  CHECK(c.state()==State::Stale && !d.data.clears);
  d.step(5,0,20012);
  d.step(6,1,20013);
  d.step(2,2,20014);
  CHECK(c.state()==State::Cancelled && !d.data.clears);
  d.step(6,1,20015);
  CHECK(!d.suite.settings().ticket());
  const auto id=c.ticket();
  const auto* after=d.step(7,id,20016);
  CHECK(has(after,"\"fault\":\"Remaining\""));
  CHECK(has(after,"\"kind\":\"Permanent\""));
  CHECK(d.data.clears==1 && c.report().count==1 && !d.suite.eligible());
  CHECK(has(d.data.archive,"P0171 Pending"));
  d.step(7,id,20017);
  d.step(5,0,20018);
  CHECK(d.data.clears==1 && !d.suite.eligible());
  d.step(9,1,20019);
  CHECK(!d.data.archive[0] && c.state()==State::Idle);
  d.step(5,0,20020);
  CHECK(has(d.step(6,1,20021),"Unsafe") && !c.ticket());
  d.step(9,2,20022);
  CHECK(has(d.step(5,0,20023),"Partial") && !d.suite.eligible());
  d.step(9,3,20024);
  CHECK(has(d.step(5,0,20025),"\"fault\":\"Unavailable\""));
  d.step(9,4,20026);
  d.step(5,0,20027);
  d.step(6,1,20028);
  CHECK(has(d.step(7,c.ticket(),20029),"Unverified"));
  CHECK(d.data.clears==1 && d.data.archive[0]);
  const char* empty="Engine: 0 codes\n";
  std::memcpy(d.data.input,empty,std::strlen(empty));
  CHECK(has(d.step(10,unsigned(std::strlen(empty)),20030),"Empty"));
  CHECK(!d.data.archive[0] && !d.suite.eligible());

  const char* text="Engine: 2 codes\n12AB34  status 08\n10DC56  status 04\n";
  std::memcpy(cockpit_input(),text,std::strlen(text));
  const char* parsed=cockpit_send(10,unsigned(std::strlen(text)),1);
  CHECK(has(parsed,"12AB34") && has(parsed,"Pending") && has(parsed,"\"imported\":true"));
  CHECK(!app().suite.eligible());
  for (char c:app().data.input) CHECK(!c);
  CHECK(has(cockpit_send(6,1,2),"Ineligible"));
  CHECK(has(cockpit_send(10,8193,3),"Failed"));
  CHECK(!has(cockpit_send(0,0,4),"12AB34"));
  CHECK(has(cockpit_send(5,0,5),"\"imported\":false"));
  CHECK(has(cockpit_send(5,0,6),"P0301"));
}

static controls::Provider modes(Simulated& d) {
  return {&d,Simulated::readMode,Simulated::submit};
}
static faults::Provider engine(Simulated& d) {
  return {&d,Simulated::readReport,Simulated::conditions,Simulated::preserve,Simulated::clear};
}
static void check_providers() {
  Simulated d;
  d.reset(Scenario::Parked);
  controls::Request r{d.session,d.seq,8,Choice::Open};
  r.session++; CHECK(!Simulated::submit(&d,r).accepted); r.session--;
  r.sequence++; CHECK(!Simulated::submit(&d,r).accepted); r.sequence--;
  d.values.parked=false; CHECK(!Simulated::submit(&d,r).accepted); d.values.parked=true;
  d.values.engine_off=false; CHECK(!Simulated::submit(&d,r).accepted); d.values.engine_off=true;
  d.values.ignition_on=false; CHECK(!Simulated::submit(&d,r).accepted); d.values.ignition_on=true;
  r.choice=Choice::Unknown;
  CHECK(!Simulated::submit(&d,r).accepted && !d.submissions);
  Report f;
  CHECK(!Simulated::clear(&d,f)); f.session=d.session;
  f.revision=++d.revision+1; CHECK(!Simulated::clear(&d,f)); --f.revision;
  f.imported=true; CHECK(!Simulated::clear(&d,f)); f.imported=false;
  d.scenario=Scenario::Limited; CHECK(!Simulated::clear(&d,f));
  d.scenario=Scenario::Parked; CHECK(!Simulated::clear(&d,f));
  CHECK(!d.clears);

  auto unknown=engine(d);
  unknown.read=[](void*,Report& f) {
    f.session=f.revision=f.count=1;
    f.entries[0]={"P0001",faults::Kind::Unknown,""};
    return Read::Complete;
  };
  Suite s(modes(d),unknown);
  s.act(5,0,1);
  CHECK(!s.eligible());
  char tiny[2],escaped[64];
  CHECK(!app().render(tiny,sizeof tiny));
  CHECK(!app().render(nullptr,sizeof tiny));
  tiny[0]='X';
  CHECK(!app().render(tiny,0) && tiny[0]=='X');
  Text writer(escaped,sizeof escaped);
  writer.quoted("a\"z\\q\n");
  CHECK(!std::strcmp(escaped,"\"a\\\"z\\\\q\\u000a\"") && writer.ok());
}

static void menu_binding() {
  Simulated d;
  d.reset(Scenario::Parked);
  constexpr auto bm=App::Bootmod3Suite;
  constexpr auto dtc=App::EngineCodes;
  constexpr Access all{true,true,true,true};
  IDriveHost absent({}, {},all);
  CHECK(!absent.showReadOnly(bm,104));
  CHECK(!absent.view().canRead && !absent.view().canRefresh);
  for (int missing=0;missing<3;missing++) {
    auto provider=engine(d);
    if (missing==0) provider.archive=nullptr;
    if (missing==1) provider.conditions=nullptr;
    if (missing==2) provider.clear_eligible=nullptr;
    auto readOnly=modes(d);
    readOnly.submit=nullptr;
    IDriveHost partial(readOnly,provider,all);
    partial.action(bm,0,10,1);
    partial.prompt(Prompt::Refresh,0,2);
    CHECK(!partial.view().canControl);
    partial.action(dtc,0,10,3);
    partial.action(dtc,101,23,4);
    CHECK(partial.view().count==3 && !partial.view().canClear);
  }
  d.reset(Scenario::Parked);
  IDriveHost locked(modes(d),engine(d),{});
  locked.action(bm,0,10,1);
  locked.prompt(Prompt::Refresh,0,2);
  locked.action(dtc,0,10,3);
  locked.action(dtc,101,23,4);
  CHECK(d.seq==0 && d.revision==0);
  CHECK(!locked.view().canControl && !locked.view().canClear);
  IDriveHost inspect(modes(d),engine(d),{true,false,true,false});
  CHECK(!inspect.showReadOnly(dtc,101));
  inspect.action(bm,0,10,5);
  inspect.prompt(Prompt::Refresh,0,6);
  inspect.action(bm,100,22,7);
  CHECK(d.seq==1 && !inspect.view().controlTicket);
  inspect.action(dtc,0,10,8);
  inspect.action(dtc,101,23,9);
  CHECK(!inspect.view().canClear && inspect.view().count==3);
  IDriveHost h(modes(d),engine(d),{true,true,true,true});
  using P=Prompt;
  h.action(bm,0,99,10);
  CHECK(h.menu().app()==App::None);
  h.action(bm,0,10,10);
  h.action(bm,100,11,11);
  CHECK(d.seq==1 && !h.view().canControl);
  h.prompt(P::Refresh,0,12);
  CHECK(h.view().canControl && !std::strcmp(h.view().controls[0],"Map 1"));
  d.values.ignition_on=false;
  h.prompt(P::Refresh,0,12);
  CHECK(!h.view().canControl && h.result().settings().status()==Status::Locked);
  d.values.ignition_on=true;
  d.values.engine_off=false;
  h.prompt(P::Refresh,0,12);
  CHECK(!h.view().canControl);
  d.values.engine_off=true;
  h.prompt(P::Refresh,0,12);
  h.action(bm,100,23,13);
  CHECK(h.view().controlTicket && !d.submissions);
  h.prompt(P::ConfirmControl,h.view().controlTicket+1,14);
  CHECK(!h.view().controlTicket && !d.submissions);
  h.action(bm,100,23,15);
  h.prompt(P::ConfirmControl,h.view().controlTicket,16);
  CHECK(!std::strcmp(h.view().controls[0],"Map 3") && d.submissions==1);
  h.action(bm,100,12,17);
  h.action(bm,102,26,18);
  h.prompt(P::ConfirmControl,h.view().controlTicket,19);
  CHECK(!std::strcmp(h.view().controls[1],"Open"));
  h.back();
  h.action(bm,100,13,20);
  h.action(bm,103,29,21);
  h.prompt(P::ConfirmControl,h.view().controlTicket,22);
  CHECK(!std::strcmp(h.view().controls[2],"On"));
  h.back();
  h.action(bm,100,14,23);
  h.action(bm,104,32,24);
  h.prompt(P::ConfirmControl,h.view().controlTicket,25);
  CHECK(!std::strcmp(h.view().controls[3],"8"));
  h.action(bm,104,33,26);
  h.action(dtc,0,10,27);
  CHECK(!h.view().controlTicket && d.submissions==4);
  h.action(dtc,101,23,28);
  CHECK(h.view().canClear && h.view().count==3);
  CHECK(!std::strcmp(h.view().rows[0].code,"P0301 Stored"));
  unsigned changes=0;
  h.render(&changes,[](void* counter,uint32_t,const char*){ ++*static_cast<unsigned*>(counter); });
  CHECK(changes==9);
  h.action(dtc,101,25,29);
  h.action(dtc,102,27,30); // no repair attestation or archive
  CHECK(d.clears==0 && !h.view().clearTicket);
  const auto reviewed=h.view().reportId;
  h.prompt(P::RepairConfirmed,reviewed,31);
  CHECK(h.view().clearTicket && d.archive[0]);
  h.action(bm,102,27,32); // colliding flap event
  CHECK(d.clears==0);
  const auto oldTicket=h.view().clearTicket;
  h.prompt(P::CancelClear,0,33);
  h.action(dtc,101,23,34);
  h.action(dtc,101,25,35);
  h.prompt(P::RepairConfirmed,reviewed,35);
  CHECK(!h.view().clearTicket);
  h.prompt(P::RepairConfirmed,h.view().reportId,36);
  const auto armed=h.view().clearTicket;
  CHECK(armed && oldTicket!=armed);
  h.action(dtc,102,27,37,oldTicket);
  h.action(dtc,102,27,38); // no captured ticket
  CHECK(d.clears==0 && h.view().clearTicket==armed);
  h.action(dtc,102,27,39,armed);
  CHECK(d.clears==1 && h.view().count==1);
  CHECK(!std::strcmp(h.view().rows[0].code,"P0420 Permanent"));
  h.action(dtc,102,27,40,armed);
  CHECK(d.clears==1);
  h.disconnect();
  CHECK(!h.view().count && !h.view().canControl && h.menu().app()==App::None);
  CHECK(!IDriveHost::uiId(UINT64_MAX));
  CHECK(!std::strcmp(choiceName(Choice(33)),"Unknown"));
}

static bool all_zero(const uint8_t* p,size_t n) {
  for (size_t i=0;i<n;++i) if (p[i]) return false;
  return true;
}

static void test_local_clip() {
  CHECK(!f15_clip_frames(0) && !f15_clip_frames(PlanarBytes-1));
  CHECK(f15_clip_frames(PlanarBytes)==1 && f15_clip_frames(600*PlanarBytes)==600);
  CHECK(!f15_clip_frames(601*PlanarBytes) && !f15_clip_frames(UINT64_MAX));
  CHECK(LocalFrame::hiddenStatus(Reason::InvalidFrame)==F15_CLIP_INVALID);
  CHECK(LocalFrame::packetStatus(0)==F15_CLIP_INVALID && LocalFrame::packetStatus(1)==F15_CLIP_INVALID);
  CHECK(LocalFrame::packetStatus(-int(MaxPacket))==F15_CLIP_VISIBLE);
  CHECK(LocalFrame::packetStatus(-int(MaxPacket)-1)==F15_CLIP_OVERSIZE);
  CHECK(cockpit_process_clip_frame(PlanarBytes)==F15_CLIP_INVALID);
  CHECK(!cockpit_clip_source() && !cockpit_clip_hud());
  constexpr unsigned Y=SourceW*H, UV=Y/4;
  auto* raw=cockpit_clip_input();
  std::memset(raw,128,PlanarBytes);
  std::memset(raw,0,50*SourceW);
  for(unsigned y=10;y<22;y++) {
    std::memset(raw+y*SourceW+28,255,8);
    std::memset(raw+y*SourceW+100,255,11);
  }
  // Two uncropped corners and one coloured sample shared by preview and HUD.
  raw[0]=201; raw[Y-1]=44;
  raw[10*SourceW+28]=112;
  raw[Y+5*SourceW/2+14]=131;
  raw[Y+UV+5*SourceW/2+14]=122;
  CHECK(cockpit_process_clip_frame(PlanarBytes)==F15_CLIP_VISIBLE);
  const auto* src=cockpit_clip_source();
  const auto* hud=cockpit_clip_hud();
  CHECK(src && hud && all_zero(raw,PlanarBytes));
  CHECK(src[0]==201 && src[SourceBytes-2]==44 && src[SourceBytes-1]==255);
  const uint8_t colour[]={103,116,117,255};
  CHECK(!std::memcmp(src+4*(10*SourceW+28),colour,4));
  CHECK(!std::memcmp(hud+4*(10*W+27),colour,4));
  CHECK(!hud[3] && !hud[FrameBytes-1]);
  raw=cockpit_clip_input();
  CHECK(!cockpit_clip_source() && !cockpit_clip_hud());
  CHECK(all_zero(src,SourceBytes) && all_zero(hud,FrameBytes));
  std::memset(raw,128,PlanarBytes);
  CHECK(cockpit_process_clip_frame(PlanarBytes)==F15_CLIP_CLEAR);
  CHECK(cockpit_clip_source()==src && src[0]==128 && src[3]==255 && !cockpit_clip_hud());
  CHECK(cockpit_process_clip_frame(PlanarBytes)==F15_CLIP_INVALID);
  CHECK(all_zero(src,SourceBytes) && !cockpit_clip_source());
  // A full dark picture is ambiguous. A dense plausible banner exceeds budget.
  raw=cockpit_clip_input();
  std::memset(raw+Y,128,2*UV);
  CHECK(cockpit_process_clip_frame(PlanarBytes)==F15_CLIP_CLEAR);
  raw=cockpit_clip_input();
  std::memset(raw+88*SourceW,128,PlanarBytes-88*SourceW);
  for(unsigned y=1;y<88;y++) for(unsigned x=60;x<222;x++) raw[y*SourceW+x]=uint8_t(x);
  CHECK(cockpit_process_clip_frame(PlanarBytes)==F15_CLIP_OVERSIZE);
  CHECK(!cockpit_clip_source() && !cockpit_clip_hud());
  CHECK(all_zero(raw,PlanarBytes) && all_zero(src,SourceBytes) && all_zero(hud,FrameBytes));
  for (unsigned n:{0u,PlanarBytes-1,PlanarBytes+1,UINT32_MAX}) {
    raw=cockpit_clip_input();
    std::memset(raw,9,PlanarBytes);
    CHECK(cockpit_process_clip_frame(n)==F15_CLIP_INVALID && all_zero(raw,PlanarBytes));
  }
  raw=cockpit_clip_input();
  raw[5]=77;
  CHECK(!cockpit_process_frame(SourceBytes) && !raw[5]);
  raw=cockpit_clip_input();
  raw[6]=11;
  cockpit_drop_frame();
  CHECK(!raw[6] && !cockpit_clip_source() && !cockpit_clip_hud());
}

static void test_local_frame() {
  auto* p=cockpit_frame_input();
  std::memset(p,0xf0,SourceBytes);
  CHECK(!cockpit_process_frame(SourceBytes-1));
  CHECK(!p[0] && !p[SourceBytes-1]);
  CHECK(!cockpit_process_frame(SourceBytes));
  CHECK(!LocalFrame::fits(0) && LocalFrame::fits(MaxPacket));
  // A colour sentinel and two strokes within the dark navigation band.
  std::memset(p,0xe0,SourceBytes);
  std::memset(p,0,f15::Row*50);
  for(unsigned i=1;i<=20;i++) {
    auto* sample=p+f15::Row*5+(60+i)*4;
    sample[0]=255; sample[1]=100; sample[2]=33; sample[3]=255;
  }
  for(unsigned y=10;y<22;y++) {
    std::memset(p+f15::Row*y+28*4,255,8*4);
    std::memset(p+f15::Row*y+93*4,255,11*4);
  }
  const auto* rgba=cockpit_process_frame(SourceBytes);
  CHECK(rgba==p);
  const unsigned offset=(W*5+60)*4;
  CHECK(p[offset]==255 && p[offset+1]==100 && p[offset+2]==33 && p[offset+3]==255);
  CHECK(p[0]==0 && p[FrameBytes-1]==0 && p[SourceBytes-1]==0);
  cockpit_drop_frame();
  CHECK(!p[offset]);
  // Reject a card whose encoded image would exceed the packet budget.
  std::memset(p,0x90,SourceBytes);
  std::memset(p,0,f15::Row*88);
  for (unsigned y=1;y<87;y++) for (unsigned x=60;x<222;x++) {
    auto* sample=p+f15::Row*y+4*x;
    sample[0]=210; sample[1]=uint8_t(y); sample[2]=uint8_t(x); sample[3]=255;
  }
  CHECK(!cockpit_process_frame(SourceBytes));
  CHECK(p[offset]==0);
}

static void fail_model(Text&,unsigned,const char*) { throw 1; }

static void vehicle_entries() {
  char tiny[12];
  CHECK(!menuRoutes(tiny,sizeof tiny));
  const char *list=cockpit_vehicle_routes();
  for (const auto& route:f15_vehicle_routes) {
    CHECK(has(list,route.key) && has(list,route.english) && has(list,route.russian));
  }
  auto menu=cockpit_vehicle_event;
  cockpit_send(9,0,10);
  CHECK(!menu(0,10,10) && !menu(7,10,10) && !menu(2,41,10));
  CHECK(has(menu(1,10,11),"Waze guidance active"));
  CHECK(has(menu(1,11,1209),"Waze guidance active"));
  CHECK(has(menu(1,11,1210),"No verified guidance"));
  CHECK(menu(1,0,1210) && has(menu(1,10,1211),"No verified guidance"));
  cockpit_send(11,2,1211);
  CHECK(has(menu(1,11,1211),"Waze guidance active"));
  CHECK(!menu(1,41,1211) && !menu(1,UINT32_MAX,1211));
  cockpit_send(12,1,1212);
  CHECK(has(menu(1,10,1212),"BMW navigation active"));
  cockpit_send(12,0,1213);
  CHECK(has(menu(1,10,1213),"No verified guidance"));
  CHECK(!menu(1,10,1212)); // Backwards clock on re-entry
  const char *const labels[]={"Map 1","Auto","Off","Off"};
  for (unsigned i=2;i<=5;++i) {
    CHECK(has(menu(i,10,2000),"Unknown"));
    CHECK(!menu(i,23,2000) && !menu(i,25,2000) && !menu(i,29,2000));
    const char *value=menu(i,41,2001);
    CHECK(has(value,labels[i-2]) && has(value,"\"reads\":1"));
    CHECK(has(menu(i,11,4000),labels[i-2]));
    CHECK(has(menu(i,11,4001),"Unknown"));
    CHECK(menu(i,0,4001) && !menu(i,41,4002));
    CHECK(has(menu(i,10,4002),"Unknown"));
    CHECK(has(menu(i,41,4003),labels[i-2]));
  }
  CHECK(has(menu(6,10,5000),"Read engine codes"));
  CHECK(!menu(6,29,5001) && !menu(6,41,5001) && !menu(6,27,5001));
  CHECK(has(menu(6,23,5002),"A00100"));
  const char *second=menu(6,29,5003);
  CHECK(has(second,"A00500") && has(second,"\"reads\":1") && !has(second,"A00100"));
  CHECK(has(menu(6,29,5004),"A00100"));
  CHECK(!app().data.submissions && !app().data.clears);
  cockpit_send(9,3,5010);
  CHECK(menu(6,10,5010) && !has(menu(6,23,5011),"A00100"));
  CHECK(menu(3,10,5010) && has(menu(3,41,5011),"Unknown"));
  cockpit_send(9,0,5012);
  CHECK(!menu(3,41,5012) && menu(3,10,5012));
  CHECK(has(menu(3,41,5012),"Auto"));
  app().data.lostMode=true;
  CHECK(has(menu(3,41,5012),"Unknown"));
  cockpit_send(9,0,5013);
  CHECK(has(cockpit_send(9,5,5013),"\"scenario\":0"));
  // An owner that cannot paint must retire its callbacks and stop dispatch.
  MenuScreen broken(fail_model);
  Text output(tiny,sizeof tiny);
  broken.output=&output;
  broken.bind(f15_vehicle_routes[0]);
  CHECK(!broken.begin() && !broken.entry.selected());
  CHECK(!broken.entry.disconnect());
}

int main() {
  test_local_clip();
  test_local_frame();
  control_scenarios();
  faults_and_import();
  check_providers();
  menu_binding();
  vehicle_entries();
  std::printf("Suite: %u checks, including native ID6 actions and the browser entry points.\n",checks);
}
