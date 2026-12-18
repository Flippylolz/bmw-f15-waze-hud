// Optional typed event bridge for one VehicleEntry. The owner must detach all
// borrowed delegates before destroying the bridge, even after failed setup.
#ifndef F15_VEHICLE_DISPATCH_HPP
#define F15_VEHICLE_DISPATCH_HPP
#include "f15_vehicle_entry.hpp"

namespace f15 {

template<class App,class Text,class Map,class Parcel,class MapHandler,class ParcelHandler>
class VehicleDispatch {
 public:
  // The owner validates the actual map's key and boolean type. No fallback
  // decoder is provided. Exactly 1 means that the output was populated.
  typedef int Extract(const Map&,unsigned,bool&);
  class Event {
   public:
    Event() : data(0),extract(0) {}
    Event(const Map& map,Extract& get) : data(&map),extract(&get) {}
    bool readBool(bool& visible) const {
      return data && extract(*data,23u,visible)==1;
    }
   private:
    const Map *data;
    Extract *extract;
  };

 private:
  struct Handler {
    void *context;
    bool (*invoke)(void*,const Event&);
  };
  friend class VehicleEntry<VehicleDispatch,Text,Event,Handler>;
  VehicleDispatch(const VehicleDispatch&);
  VehicleDispatch& operator=(const VehicleDispatch&);
  App& owner;
  Extract& extract;
  Handler visibility,primary,page;

  // Only the embedded entry registers delegates. Event 11 is a state map,
  // whereas action 23 is a separate explicit read, never a visibility bit.
  void addHandler(unsigned state,unsigned event,const Handler& handler) {
    visibility=handler;
    MapHandler native={this,&VehicleDispatch::onMap};
    owner.addHandlerWithMap(state,event,native);
  }
  void addHandler(unsigned action,const Handler& handler) {
    // One entry has at most a read (23) or refresh (41), plus paging (29).
    Handler& slot=action==29u ? page : primary;
    slot=handler;
    ParcelHandler native={&slot,&VehicleDispatch::onAction};
    owner.addHandler(action,native);
  }
  void updateModel(unsigned model,const Text& label) {
    owner.updateModel(model,label);
  }
  static bool onMap(void *context,const Map& map) {
    VehicleDispatch& self=*static_cast<VehicleDispatch*>(context);
    // Delay extraction until VehicleEntry has checked its lifecycle, taken
    // its reentry guard and entered its exception boundary. Never store a map.
    const Event event(map,self.extract);
    return self.visibility.invoke(self.visibility.context,event);
  }
  static bool onAction(void *context,const Parcel&) {
    const Handler& slot=*static_cast<Handler*>(context);
    return slot.invoke(slot.context,Event());
  }

 public:
  typedef VehicleEntry<VehicleDispatch,Text,Event,Handler> Entry;
  Entry entry;
  VehicleDispatch(App& app,uint64_t& clock,Extract& get)
    : owner(app),extract(get),visibility(),primary(),page(),entry(*this,clock) {}
};

} // namespace f15
#endif
