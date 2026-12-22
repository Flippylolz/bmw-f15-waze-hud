// A status label for one guidance session and its read-only Waze entry.
#ifndef F15_VEHICLE_GUIDANCE_HPP
#define F15_VEHICLE_GUIDANCE_HPP
#include "f15_provider.h"
#include "f15_vehicle_entry.hpp"

namespace f15 {

template<class Entry>
class VehicleGuidance {
 public:
  // Share the entry's monotonic clock. Forward every result in order,
  // including timers, writes and the final abort. Use a new adapter for
  // each new provider or banner reader. Never replay a hidden frame.
  VehicleGuidance(Entry& target,uint64_t& clock)
    : entry(target),now(clock),until(0),closed(false),busy(false) {}

  bool accept(const f15_provider_result& result) {
    return accept(result.display);
  }

  bool accept(const f15_read_result& d) {
    if (closed || busy) return false;
    closed=f15_read_terminal(d.event)!=0;
    if (entry.selected()!=1) {
      until=0;
      return true;
    }
    // A clear can accompany the very next picture. Retire the previous
    // label first. Even a factory takeover says nothing about its duration.
    if (until && (d.clear || d.event>=F15_READ_CLEAR || now>=until)) {
      if (!publish(0)) return false;
    }
    if (d.event!=F15_READ_BITMAP) return true;
    if (!d.bgra || !d.expires_ms) {
      publish(0);
      return false;
    }
    return publish(d.expires_ms);
  }

 private:
  VehicleGuidance(const VehicleGuidance&);
  VehicleGuidance& operator=(const VehicleGuidance&);
  Entry& entry;
  const uint64_t& now;
  uint64_t until;
  bool closed,busy;

  bool publish(uint64_t expiry) {
    // VehicleEntry checks the original deadline and resets the status on
    // rejection. Repaint that withdrawal even when a delayed frame failed.
    const bool accepted=entry.guidance(expiry ? GuidanceActive : GuidanceOff,expiry);
    until=accepted ? expiry : 0;
    busy=true;
    const bool painted=entry.repaint();
    busy=false;
    return painted && accepted;
  }
};

} // namespace f15
#endif
