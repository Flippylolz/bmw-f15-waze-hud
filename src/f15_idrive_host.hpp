// Connect the two ID6 event maps to the typed providers. A serial host sends
// UI events and receives model updates. It owns transport, consent and timing.
#pragma once
#include "f15_idrive.hpp"
#include "f15_suite.hpp"

namespace f15 { namespace vehicle {

struct Access {
  bool readSettings=false, changeSettings=false;
  bool readEngine=false, clearEngine=false;
};

class IDriveHost {
 public:
  IDriveHost(controls::Provider controls,faults::Provider faults,Access policy)
    : suite(controls,faults),configured(policy),access(policy) {
    if (!controls.read) access.readSettings=false;
    if (!controls.submit) access.changeSettings=false;
    if (!faults.read) access.readEngine=false;
    if (!faults.conditions || !faults.archive || !faults.clear_eligible) access.clearEngine=false;
  }
  const Suite& result() const { return suite; }
  const idrive::Menu& menu() const { return ui; }

  // Check requested permissions even when no callbacks are installed.
  bool dedicatedDisplay() const {
    return !configured.changeSettings && !configured.clearEngine &&
           !(configured.readSettings && configured.readEngine);
  }
  bool showReadOnly(idrive::App app,uint32_t state) {
    if (!dedicatedDisplay()) return false;
    if ((configured.readSettings && app!=idrive::App::Bootmod3Suite) ||
        (configured.readEngine && app!=idrive::App::EngineCodes))
      app=idrive::App::None;
    return ui.showReadOnly(app,state);
  }

  // UI identifiers are narrower than provider identifiers. Never truncate a
  // report or ticket into an earlier one. Recreate the host before exhaustion.
  static uint32_t uiId(uint64_t id) { return id<=UINT32_MAX ? uint32_t(id) : 0; }

  // Model strings are borrowed until the next event. Copy for asynchronous use.
  idrive::View view() {
    idrive::View v{};
    const auto& c=suite.settings();
    const auto& d=suite.engine();
    const auto& s=c.snapshot();
    const auto& r=d.report();
    v.controlTicket=uiId(c.ticket());
    v.clearTicket=uiId(d.ticket());
    v.reportId=uiId(r.revision);
    v.canRefresh=access.readSettings;
    v.canRead=access.readEngine;
    v.canControl=access.readSettings && access.changeSettings && s.parked &&
                 s.ignition_on && s.engine_off;
    v.canClear=access.readEngine && access.clearEngine && suite.eligible();
    v.complete=d.quality()==faults::Read::Complete;
    v.supported=suite.available();
    v.controls[0]=choiceName(s.map);
    v.controls[1]=choiceName(s.flap);
    v.controls[2]=choiceName(s.sound);
    v.controls[3]=choiceName(s.burble);
    v.header=faults::text(d.state());
    v.count=r.count;
    v.rows=rows;
    for (unsigned i=0;i<r.count;i++) {
      const auto& e=r.entries[i];
      char* dst=labels[i];
      for (const char* p=e.code;*p;p++) *dst++=*p;
      *dst++=' ';
      for (const char* p=faults::text(e);*p;p++) *dst++=*p;
      *dst=0;
      rows[i]={labels[i],e.description};
    }
    return v;
  }
  void render(void* context,idrive::Menu::Update update) {
    ui.render(view(),context,update);
  }

  void tick(uint64_t now) { suite.act(0,0,now); }
  void action(idrive::App app,uint32_t state,uint32_t actionId,uint64_t now,
              uint32_t capturedTicket=0) {
    tick(now);
    if (!state && actionId==10) suite.leave();
    const auto cmd=ui.translate(app,state,actionId,view(),capturedTicket);
    suite.act(cmd.op,cmd.value,now);
  }
  bool prompt(idrive::Prompt kind,uint32_t value,uint64_t now) {
    tick(now);
    const auto cmd=ui.prompt(kind,value,view());
    if (!cmd.op && kind==idrive::Prompt::ConfirmControl) suite.leave();
    suite.act(cmd.op,cmd.value,now);
    return cmd.op!=0;
  }
  void back() {
    if (ui.isDirect()) {
      suite.hideDisplay();
      clearRows();
    }
    else suite.leave();
    ui.back();
  }
  void disconnect() {
    suite.disconnect();
    clearRows();
    ui.reset();
  }

 private:
  void clearRows() {
    for (auto& row:rows) row={};
    for (auto& label:labels) for (auto& byte:label) byte=0;
  }
  Suite suite;
  Access configured, access;
  idrive::Menu ui;
  idrive::Row rows[faults::Capacity]{};
  // Validated six-character DTC, space, longest kind "Permanent", NUL.
  char labels[faults::Capacity][24]{};
};

}} // namespace f15::vehicle
