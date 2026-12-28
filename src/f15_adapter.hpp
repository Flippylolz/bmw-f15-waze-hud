// Host-only translation at the public clusterhud structure boundary.
// No service calls, waits, transport, or operating-system I/O here.
#pragma once
#include "f15_player.hpp"
#include "clusterhud.h"

namespace f15 {
enum class Request { Disabled, WazeNormal, WazeFull, Other };
enum class State { Ready, Disabled, Incompatible, Occupied };
struct Selection {
  State state;
  Target target;
  Layout plan;
};

// Callers identify the session and family separately. A verified owner can
// account for its own claim before negotiation. Any other claim blocks us.
inline Selection negotiate(const struct chs_caps& caps,
                           const struct chs_bitmap_info& bitmap,
                           Request mode, bool selected) {
  Selection result{State::Incompatible, {}, {}};
  if (caps.size != sizeof caps || !selected ||
      memcmp(caps.family, "bmw-f15-6wa", sizeof("bmw-f15-6wa"))) return result;
  const auto& hud = caps.display[CHS_DISPLAY_HUD];
  const auto& map = hud.area[CHS_AREA_MAP];
  const auto& arrow = hud.area[CHS_AREA_GUIDANCE];
  // Overlay claims have no owner level. A composited picture is occupied too.
  if (hud.factory || map.owner_level != 255 || arrow.owner_level != 255 ||
      map.overlays || arrow.overlays || hud.area[CHS_AREA_SIDE].overlays) {
    result.state=State::Occupied;
    return result;
  }
  if (!hud.installed || !hud.allowed || !hud.available ||
      hud.source != CHS_SRC_PROFILE || hud.transport != CHS_TRANSPORT_MOST ||
      hud.width != W || hud.height != H ||
      !(map.installed & map.allowed & map.available & CHS_KIND_BITMAP) ||
      !(map.shares & (1u<<CHS_AREA_GUIDANCE)) ||
      !bitmap.supported || bitmap.source != CHS_SRC_PROFILE || bitmap.slots != 2 ||
      bitmap.native_format != CHS_PIX_ABGR8888 || !bitmap.replaces ||
      !bitmap.transparency || bitmap.colours || bitmap.most_tx != 2 ||
      bitmap.max_picture_bytes != MaxPacket || bitmap.max_segment_bytes != MaxPacket ||
      bitmap.nominal.x || bitmap.nominal.y ||
      bitmap.nominal.w != W || bitmap.nominal.h != H) return result;
  if (mode != Request::WazeNormal && mode != Request::WazeFull) {
    if (mode == Request::Disabled) result.state=State::Disabled;
    return result;
  }
  result.target={"bmw-f15-6wa",true,true,true,true,0,0,W,H};
  result.plan={SourceW,H,W,H,0,0};
  result.state=State::Ready;
  return result;
}

struct Action {
  Decision decision;
  uint8_t display, area;
  struct chs_bitmap bitmap;   // borrowed until the next call on the same adapter
};
class Adapter {
 public:
  // Pass nullptr to advance the simulated clock without receiving pixels.
  Action step(const Selection& cfg, const Frame* input, uint64_t now,
              bool cancel=false) {
    if (cfg.state==State::Occupied || cfg.state==State::Incompatible) {
      auto d = session.tick(now,true,false);  // forget our pixels, no clear
      if (cfg.state==State::Incompatible) d.why=Reason::InvalidTarget;
      return wrap(d);
    }
    if (cancel || cfg.state==State::Disabled) return wrap(session.tick(now,false,true));
    return wrap(input ? session.frame(cfg.target,*input,now) : session.tick(now,false,false));
  }
  Action rejected() { return wrap(session.rejected()); }
  const uint32_t* pixels() const { return session.pixels(); }
 private:
  Session session;
  Action wrap(Decision d) const {
    Action a{d,CHS_DISPLAY_HUD,CHS_AREA_MAP,{}};
    if (d.action==Outcome::Present) {
      a.bitmap.w=W;
      a.bitmap.h=H;
      a.bitmap.stride=W*4;
      a.bitmap.format=CHS_PIX_ARGB8888;
      a.bitmap.pixels=session.pixels();
    }
    // Only Clear authorises a withdrawal. Hold and Yield request no call.
    return a;
  }
};
}  // namespace f15
