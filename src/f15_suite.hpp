// High-level menu dispatcher. Hosts provide synchronous, non-reentrant reads
// and separate, explicitly authorised operations. No transport is installed.
#pragma once
#include "f15_controls.hpp"
#include "f15_faults.hpp"

namespace f15 { namespace vehicle {

inline const char* choiceName(controls::Choice c) {
  const char* const names[]={"Unknown","Auto","Open","Closed","Map 1","Map 2",
    "Map 3","Map 4","Off","On","Off","4","8","12"};
  return unsigned(c)<14 ? names[unsigned(c)] : "Unknown";
}

class Suite {
 public:
  Suite(controls::Provider tuning,faults::Provider diagnostics)
    : modes(tuning),codes(diagnostics) {}

  const controls::Controller& settings() const { return modes; }
  const faults::Controller& engine() const { return codes; }

  // Report only options valid for the active profile and current map.
  uint32_t available() const {
    uint32_t choices=0;
    for (unsigned i=1;i<=13;i++)
      if (modes.supports(controls::Choice(i))) choices|=uint32_t(1)<<i;
    return choices;
  }
  bool eligible() const { return codes.eligible(); }
  // Cancel both prompts on navigation away or on losing focus.
  void leave() {
    modes.cancel();
    codes.cancel();
  }
  void disconnect() {
    modes.disconnect();
    codes.reset();
  }
  void hideDisplay() {
    modes.hide();
    codes.reset();
  }

  // The host calls this on its serial event loop using a monotonic clock.
  // Never synthesize confirmation from a proposed change or a visible menu.
  void act(unsigned op,uint64_t value,uint64_t now) {
    if (now<last) {
      disconnect();
      return;
    }
    last=now;
    if (codes.ticket() && now-armedAt>=20000) codes.cancel();
    if (op==0) {
      modes.tick(now);
      return;
    }
    if (op!=3) modes.cancel();
    if (op!=7) codes.cancel();
    switch (op) {
      case 1: modes.refresh(now); break;
      case 2:
        // A proposal always gets a new capability snapshot.
        modes.refresh(now);
        modes.propose(value<=13 ? controls::Choice(value) : controls::Choice::Unknown,now);
        break;
      case 3:
        if (modes.confirm(value,now)==controls::Status::Accepted) modes.verify(now);
        break;
      case 5: codes.read(); break;
      case 6:
        if (codes.prepare(value==1)==faults::State::Confirm) armedAt=now;
        break;
      case 7: codes.confirm(value); break;
      // 4 and 8 explicitly cancel. Unknown actions also disarm both prompts.
      default: break;
    }
  }

 private:
  controls::Controller modes;
  faults::Controller codes;
  uint64_t last=0, armedAt=0;
};
}}  // namespace f15::vehicle
