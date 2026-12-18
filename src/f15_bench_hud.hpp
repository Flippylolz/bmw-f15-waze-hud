// Private display for the Mac command. The real pure arbitration policy and
// the F15 data profile run in this process. No service or transport is linked.
#pragma once
#include "f15_carplay_host.h"
#include "f15_player.hpp"
#include <cstring>

extern "C" {
#include "backend.h"
#include "arbiter.h"
extern const struct chs_profile chs_profile_bmw_f15_6wa;
}

struct chs {
  static constexpr unsigned HUD=CHS_DISPLAY_HUD, MAP=CHS_AREA_MAP, GUIDE=CHS_AREA_GUIDANCE;
  static constexpr unsigned Preview=1, Other=2;
  arb_env env{};
  arb_claim claims[2]{};
  arb_result result{};
  struct chs_event pending{};
  unsigned char pixels[f15::FrameBytes]{};

  static const chs_profile_display& profile() { return chs_profile_bmw_f15_6wa.display[HUD]; }
  void decide() { arb_decide(claims,2,&env,&result); }
  void reset() {
    env={};
    for (unsigned i=0;i<CHS_AREAS;++i) {
      env.display[HUD].usable[i]=profile().area[i].kinds;
      env.display[HUD].shares[i]=profile().area[i].shares;
    }
    claims[1]={};
    close(this);
  }
  static void close(chs_t* c) {
    c->claims[0]={};
    c->pending={};
    std::memset(c->pixels,0,sizeof c->pixels);
    c->decide();
  }
  static int poll(chs_t* c,struct chs_event* e) {
    *e=c->pending;
    c->pending={};
    return e->type!=0;
  }
  static int caps(chs_t* c,struct chs_caps* info) {
    info->size=sizeof *info;
    info->generation=1;
    std::memcpy(info->family,chs_profile_bmw_f15_6wa.family,sizeof info->family);
    auto& hud=info->display[HUD];
    hud.allowed=hud.installed=hud.available=1;
    hud.source=CHS_SRC_PROFILE;
    hud.transport=profile().transport;
    hud.height=profile().height;
    hud.width=profile().width;
    hud.factory=c->env.display[HUD].factory;
    for (unsigned i=0;i<CHS_AREAS;++i) {
      auto& area=hud.area[i];
      area.installed=area.available=area.allowed=profile().area[i].kinds;
      area.shares=profile().area[i].shares;
      const auto& owner=c->result.owner[HUD][i];
      area.owner_level=owner.level;
      if (owner.session==Preview) std::memcpy(area.owner,c->claims[0].app,sizeof area.owner);
    }
    return CHS_OK;
  }
  static int probe(chs_t*,uint8_t,uint8_t,struct chs_bitmap_info* p) {
    const auto& b=profile().area[MAP].bmp;
    p->supported=b.supported;
    p->transparency=b.transparency;
    p->replaces=b.replaces;
    p->most_tx=b.most_tx;
    p->slots=b.slots;
    p->native_format=b.native_format;
    p->source=CHS_SRC_PROFILE;
    p->max_picture_bytes=b.max_picture_bytes;
    p->max_segment_bytes=b.max_segment_bytes;
    p->nominal=b.nominal;
    p->colours=b.colours;
    return CHS_OK;
  }
  static int claim(chs_t* c,uint8_t display,uint8_t area,uint8_t kinds,uint32_t) {
    auto& request=c->claims[0];
    request.session=Preview;
    std::memcpy(request.app,"carplay-video",sizeof "carplay-video");
    request.display=display;
    request.area=area;
    request.kinds=kinds;
    c->decide();  // A claim on its own does not own the map.
    return CHS_OK;
  }
  static int release(chs_t* c,uint8_t,uint8_t) {
    close(c);
    return CHS_OK;
  }
  static int bitmap(chs_t* c,uint8_t,uint8_t,const struct chs_bitmap* b) {
    const bool owned=c->result.owner[HUD][MAP].session==Preview;
    c->claims[0].fresh=CHS_KIND_BITMAP;
    c->decide();
    if (c->result.owner[HUD][MAP].session!=Preview) return CHS_E_NOT_ALLOWED;
    if (!owned) {
      auto& e=c->pending;
      e.type=CHS_EV_OWNED;
      e.display=HUD;
      e.area=MAP;
      std::memcpy(e.app,c->claims[0].app,sizeof e.app);
    }
    std::memcpy(c->pixels,b->pixels,sizeof c->pixels);
    return CHS_OK;
  }

  // The trusted owner independently stops presentation on a loss of priority.
  // Model either BMW taking the display or a competing near-turn drawing.
  // Replace any unread OWNED notice before the next poll.
  void takeover(bool factory) {
    if (factory) env.display[HUD].factory=1;
    else {
      auto& guide=claims[1];
      guide.session=Other;
      std::memcpy(guide.app,"other",sizeof "other");
      guide.display=HUD;
      guide.area=GUIDE;
      guide.kinds=guide.fresh=CHS_KIND_DRAWING;
      guide.near=1;
    }
    decide();
    std::memset(pixels,0,sizeof pixels);
    pending={};
    pending.type=factory ? CHS_EV_FACTORY : CHS_EV_PREEMPTED;
    pending.display=HUD;
    pending.area=MAP;
    pending.detail=1;
  }
};
