// Host adapter for iDriveDeck's two regular ID6 menus. See docs/IDRIVE.md.
// Only high-level UI events cross this boundary. The owner handles all I/O.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace f15 {
namespace idrive {

enum class App : uint32_t { None=0, Bootmod3Suite=111, EngineCodes=102 };
// These prompts belong to the host. They are never native HMI action IDs.
enum class Prompt { Refresh, ConfirmControl, CancelControl, RepairConfirmed, CancelClear };
constexpr uint32_t RowsPerPage=4, MaxRows=128;
struct Command { uint32_t op=0, value=0; };
struct Row { const char *code=nullptr, *detail=nullptr; };
struct View {
  uint32_t supported=0, controlTicket=0, clearTicket=0, reportId=0;
  bool canControl=false, canRefresh=false, canRead=false, canClear=false, complete=false;
  const Row *rows=nullptr;
  size_t count=0;
  const char *controls[4]={}; // Current map, flap, Active Sound, burbles.
  const char *header=nullptr;
};

// Serial, single-session state. Borrowed strings are only used during rendering.
class Menu {
 public:
  App app() const { return current; }
  bool isDirect() const { return direct!=App::None; }
  uint32_t state() const { return screen; }
  uint32_t page() const { return selected; }
  void reset() {
    const App owner=direct;
    *this=Menu{};
    direct=owner; // Hiding a dedicated display does not release its binding.
  }
  // Only repeated visibility of the same direct page keeps report pagination.
  bool showReadOnly(App appId, uint32_t stateId) {
    const bool page=appId==App::Bootmod3Suite
      ? stateId==100 || (stateId>=102 && stateId<=104)
      : appId==App::EngineCodes && stateId==101;
    if (!page || (direct!=App::None && direct!=appId)) {
      reset();
      return false;
    }
    if (direct==App::None || screen!=stateId) reset();
    direct=current=appId;
    screen=stateId;
    return true;
  }
  void back() {
    proposal=review=0;
    prepared=false;
    if (direct==App::None && screen>=102) screen=current==App::Bootmod3Suite ? 100 : 101;
    else reset();
  }

  // The host can grey out controls before sending events. Always check again
  // with fresh data on selection. A visibility event never initiates a read.
  bool enabled(App appId, uint32_t stateId, uint32_t action, const View& v) const {
    // Only the explicit engine read and page events can follow a direct show.
    // An old root-entry action must never bring back a hidden page.
    if (direct!=App::None && (current!=App::EngineCodes || (action!=23 && action!=29)))
      return false;
    if (!stateId && action==10)
      return appId==App::Bootmod3Suite || appId==App::EngineCodes;
    if (appId!=current || stateId!=screen || v.controlTicket) return false;
    if (current==App::Bootmod3Suite) {
      if (!v.canControl || v.clearTicket) return false;
      if (isOption(action))
        return (group(action-11).mask() & v.supported)!=0;
      const uint32_t pick=group(index()).choice(action);
      return pick && supported(pick,v);
    }
    if (current!=App::EngineCodes) return false;
    if (screen==102)
      return action==27 && prepared && v.clearTicket && review==v.reportId && valid(v);
    if (v.clearTicket) return false;
    if (action==23) return v.canRead;
    if (action==29) return list(v) && v.count>RowsPerPage;
    return action==25 && valid(v);
  }

  Command translate(App appId, uint32_t stateId, uint32_t action, const View& v,
                    uint32_t capturedTicket=0) {
    if (!enabled(appId,stateId,action,v)) return {};
    if (!stateId) {
      reset();
      current=appId;
      screen=current==App::Bootmod3Suite ? 100 : 101;
    } else if (current==App::Bootmod3Suite) {
      if (isOption(action)) {
        proposal=0;
        screen=90+action;
      } else {
        proposal=group(index()).choice(action);
        return {2,proposal};
      }
    } else if (action==23) {
      selected=0;
      return {5,0};
    } else if (action==29) {
      selected=pageFor(v)+1;
      if (selected*RowsPerPage>=v.count) selected=0;
      displayed=v.reportId;
    } else if (action==25) {
      review=v.reportId;
      screen=102;
    } else {
      // EngineCodes 102/27 has a nonzero live ticket. A queued click must
      // carry the handle captured by its own prompt, never a later one.
      if (capturedTicket!=v.clearTicket) return {};
      back();
      selected=0;
      return {7,capturedTicket};
    }
    return {};
  }

  Command prompt(Prompt event, uint32_t value, const View& v) {
    if (current==App::Bootmod3Suite) {
      if (event==Prompt::Refresh && v.canRefresh && !v.controlTicket && !v.clearTicket) {
        proposal=0;
        return {1,0};
      }
      if (!proposal) return {};
      if (event==Prompt::CancelControl) {
        proposal=0;
        return {4,0};
      }
      if (event==Prompt::ConfirmControl) {
        const uint32_t pick=proposal;
        proposal=0;
        if (value && value==v.controlTicket && v.canControl && !v.clearTicket &&
            supported(pick,v)) return {3,value};
      }
    } else if (current==App::EngineCodes && screen==102) {
      if (event==Prompt::CancelClear) {
        back();
        return {8,0};
      }
      // Capture the report on opening review. A delayed repair confirmation
      // for an older report cannot arm a later one.
      if (event==Prompt::RepairConfirmed && value==review && !prepared &&
          !v.controlTicket && !v.clearTicket && review==v.reportId && valid(v)) {
        prepared=true;
        return {6,1};
      }
    }
    return {};
  }

  // Blank unused rows so a previous fault cannot linger on a shorter page.
  const char* model(uint32_t id, const View& v) const {
    if (current==App::Bootmod3Suite)
      return id==50+index() ? text(v.controls[index()]) : "";
    if (current!=App::EngineCodes) return "";
    if (id==80) return text(v.header);
    if (screen==102) {
      if (id==89) return "Engine fault memory";
      if (id==90) return "Clearing can erase codes and freeze-frame data";
      return "";
    }
    const bool detail=id>=91;
    const uint32_t first=detail ? 91u : 81u;
    if (id<first || id>=first+RowsPerPage || !list(v)) return "";
    const size_t i=pageFor(v)*RowsPerPage+(id-first);
    if (i>=v.count) return "";
    return text(detail ? v.rows[i].detail : v.rows[i].code);
  }

  using Update=void (*)(void*,uint32_t,const char*);
  void render(const View& v, void* context, Update put) const {
    if (!put) return;
    if (current==App::Bootmod3Suite) {
      const uint32_t id=50+index();
      put(context,id,model(id,v));
    } else if (current==App::EngineCodes) {
      put(context,80,model(80,v));
      const uint32_t first=screen==102 ? 89 : 81;
      const uint32_t count=screen==102 ? 2 : RowsPerPage;
      for (uint32_t i=0;i<count;++i) {
        put(context,first+i,model(first+i,v));
        if (screen==101) put(context,91+i,model(91+i,v));
      }
    }
  }

 private:
  struct Group {
    uint32_t action, start, count;
    uint32_t choice(uint32_t id) const {
      if (id<action || id>=action+count) return 0;
      return start+(id-action);
    }
    uint32_t mask() const { return ((1u<<count)-1u)<<start; }
  };
  static Group group(uint32_t i) {
    // Only the four internal Bootmod3 screens can index this table.
    constexpr Group groups[4]={{21,4,4},{25,1,3},{28,8,2},{30,10,4}};
    return groups[i];
  }
  uint32_t index() const { return screen==100 ? 0 : screen-101; }
  bool isOption(uint32_t action) const {
    return screen==100 && action>=12 && action<=14;
  }
  static bool supported(uint32_t choice, const View& v) {
    return (v.supported & (1u<<choice))!=0;
  }
  static const char* text(const char* s) { return s ? s : ""; }
  static bool list(const View& v) {
    return v.reportId && v.rows && v.count<=MaxRows;
  }
  static bool valid(const View& v) {
    if (!v.canClear || !v.complete || !v.count || !list(v)) return false;
    for (size_t i=0;i<v.count;++i)
      if (!*text(v.rows[i].code)) return false;
    return true;
  }
  uint32_t pageFor(const View& v) const {
    return displayed==v.reportId && selected*RowsPerPage<v.count ? selected : 0;
  }

  App current=App::None, direct=App::None;
  uint32_t screen=0, selected=0, displayed=0;
  uint32_t proposal=0, review=0;
  bool prepared=false;
};

} // namespace idrive
} // namespace f15
