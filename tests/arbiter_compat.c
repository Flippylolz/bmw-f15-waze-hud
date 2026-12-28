/* A C caller links the unmodified clusterhud ownership policy and the F15
 * lab profile. The event delivery below is a fixture. No service is linked. */
#include "f15_carplay_host.h"
#include "arbiter.h"
#include "backend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const struct chs_profile chs_profile_bmw_f15_6wa;
#define HUD CHS_DISPLAY_HUD
#define MAP CHS_AREA_MAP
#define GUIDE CHS_AREA_GUIDANCE
#define CHECK(test) do { ++checks; if (!(test)) { \
  fprintf(stderr,"Arbiter compatibility line %d failed: %s\n",__LINE__,#test); exit(1); } } while (0)

struct chs { uint32_t id; };
static struct chs client;
static struct chs_event event;
static struct arb_env environment;
static struct arb_claim claims[2];
static uint8_t overlay_feature, visible_overlays;
static struct arb_result result;
static const struct chs_profile_display* profile=&chs_profile_bmw_f15_6wa.display[HUD];
static f15_cp_host host=F15_CP_INIT;
static uint64_t route;
static unsigned checks,opens,ends,claims_sent,queued,shown,releases;
static enum { NORMAL, AT_CLAIM, AT_SUBMISSION, OTHER_AT_SUBMISSION } takeover;
static uint8_t y[288*150],u[144*75],v[144*75];
static f15_cp_frame frame={0,0,F15_CP_STREAM,F15_CP_SECONDARY,1,
                           {y,u,v,288,150,288,144,sizeof y,sizeof u,sizeof v}};

static struct arb_owner map(void) { return result.owner[HUD][MAP]; }

/* Only the transitions used in this test are projected into poll events.
 * The upstream arbiter, not our callbacks, chooses all of the owners. */
static void decide(void) {
  struct arb_owner old=map(), next;
  arb_decide(claims,2,&environment,&result);
  next=map();
  if (!claims[0].session || (next.level==old.level && next.session==old.session)) return;
  CHECK(!event.type);
  event.display=HUD;
  if (next.why==ARB_WHY_FACTORY) {
    event.type=CHS_EV_FACTORY;
    event.detail=1;
    memcpy(event.app,"bmw",sizeof "bmw");
  } else if (next.why==ARB_WHY_COVERED) {
    event.type=CHS_EV_PREEMPTED;
    event.area=MAP;
    memcpy(event.app,claims[1].app,sizeof event.app);
  } else if (next.session==client.id) {
    event.type=CHS_EV_OWNED;
    event.area=MAP;
    event.detail=next.kinds;
    memcpy(event.app,claims[0].app,sizeof event.app);
  }
}
static chs_t* open_client(const char* app,uint32_t abi) {
  CHECK(!client.id && !strcmp(app,"carplay-video") && abi==CHS_ABI);
  client.id=++opens;
  return &client;
}
static void close_client(chs_t* c) {
  CHECK(c==&client && c->id);
  c->id=0;
  memset(&claims[0],0,sizeof claims[0]);
  memset(&event,0,sizeof event);
  decide();
}
static int poll_event(chs_t* c,struct chs_event* e) {
  CHECK(c==&client && c->id);
  *e=event;
  memset(&event,0,sizeof event);
  return !!e->type;
}
static int capabilities(chs_t* c,struct chs_caps* info) {
  struct chs_display_caps* hud=&info->display[HUD];
  CHECK(c==&client && c->id);
  info->size=sizeof *info;
  info->generation=1;
  info->features=overlay_feature;
  hud->area[MAP].overlays=visible_overlays;
  memcpy(info->family,chs_profile_bmw_f15_6wa.family,sizeof info->family);
  hud->allowed=hud->installed=hud->available=1;
  hud->factory=environment.display[HUD].factory;
  hud->source=CHS_SRC_PROFILE;
  hud->transport=profile->transport;
  hud->width=profile->width;
  hud->height=profile->height;
  for (unsigned a=0;a<CHS_AREAS;++a) {
    struct chs_area_caps* area=&hud->area[a];
    struct arb_owner owner=result.owner[HUD][a];
    area->installed=area->allowed=area->available=profile->area[a].kinds;
    area->shares=profile->area[a].shares;
    area->owner_level=owner.level;
    if (owner.session) {
      const struct arb_claim* claim=owner.session==client.id ? &claims[0] : &claims[1];
      CHECK(owner.session==claim->session);
      memcpy(area->owner,claim->app,sizeof area->owner);
    }
  }
  return CHS_OK;
}
static int probe(chs_t* c,uint8_t d,uint8_t a,struct chs_bitmap_info* p) {
  const struct chs_profile_bitmap* b=&profile->area[MAP].bmp;
  CHECK(c==&client && d==HUD && a==MAP);
  p->supported=b->supported;
  p->source=CHS_SRC_PROFILE;
  p->native_format=b->native_format;
  p->transparency=b->transparency;
  p->replaces=b->replaces;
  p->most_tx=b->most_tx;
  p->slots=b->slots;
  p->nominal=b->nominal;
  p->max_segment_bytes=b->max_segment_bytes;
  p->max_picture_bytes=b->max_picture_bytes;
  return CHS_OK;
}
static int claim(chs_t* c,uint8_t d,uint8_t a,uint8_t kinds,uint32_t flags) {
  CHECK(c==&client && d==HUD && a==MAP && kinds==CHS_KIND_BITMAP);
  CHECK(flags==(overlay_feature ? CHS_CLAIM_NO_OVERLAY : 0));
  ++claims_sent;
  claims[0]=(struct arb_claim){.session=c->id,.app="carplay-video",.display=d,.area=a,.kinds=kinds};
  decide();
  CHECK(map().level==255 && !map().session); /* no fresh content yet */
  if (takeover==AT_CLAIM) {
    environment.display[HUD].factory=1;
    decide();
  }
  return CHS_OK;
}
static int release_map(chs_t* c,uint8_t d,uint8_t a) {
  CHECK(c==&client && d==HUD && a==MAP && map().session==c->id);
  ++releases;
  memset(&claims[0],0,sizeof claims[0]);
  decide();
  return CHS_OK;
}
static int bitmap(chs_t* c,uint8_t d,uint8_t a,const struct chs_bitmap* b) {
  CHECK(c==&client && d==HUD && a==MAP && b->pixels && b->w==286 && b->h==150);
  ++queued;
  if (takeover==AT_SUBMISSION) environment.display[HUD].factory=1;
  if (takeover==OTHER_AT_SUBMISSION)
    claims[1]=(struct arb_claim){.session=99,.app="overlay",.display=HUD,.area=GUIDE,
                                 .kinds=CHS_KIND_DRAWING,.fresh=CHS_KIND_DRAWING,.near=1};
  claims[0].fresh=CHS_KIND_BITMAP;
  decide();
  if (map().session==c->id) ++shown;
  return CHS_OK;
}
static int begin(void* ctx,const f15_cp_plan* request) {
  CHECK(!ctx && request->session==route);
  return 1;
}
static void end(void* ctx,uint64_t session) {
  CHECK(!ctx && session==route);
  ++ends;
}
static int observed(void* ctx,uint64_t now,f15_cp_receipt* out) {
  CHECK(!ctx);
  *out=(f15_cp_receipt){route,now,111,F15_CP_WAZE_NORMAL,1,HUD,
                         F15_CP_SECONDARY,F15_CP_TOP_ALIGNED,{288,150,286,150,0,0}};
  return F15_CP_CONFIRMED;
}
static uint32_t tick(uint64_t ms) { return f15_cp_step(&host,ms,F15_CP_WAZE_ACTIVE,NULL); }
static uint32_t send_frame(uint64_t ms) {
  frame.session=route;
  frame.captured_ms=ms;
  return f15_cp_step(&host,ms,F15_CP_WAZE_ACTIVE,&frame);
}
static void start(uint64_t ms) {
  f15_cp_config cfg=f15_cp_config_init();
  cfg.session=++route;
  cfg.selected=1;
  cfg.mode=F15_CP_WAZE_NORMAL;
  cfg.hud=(f15_cp_hud){open_client,close_client,poll_event,capabilities,probe,claim,release_map,bitmap};
  cfg.begin=begin;
  cfg.end=end;
  cfg.readback=observed;
  CHECK(f15_cp_open(&host,&cfg));
  CHECK(tick(ms)==F15_CP_READY && !map().session && map().level==255);
}
static void finish(void) {
  CHECK(!client.id && !f15_cp_active(&host) && ends==route);
  CHECK(f15_cp_close(&host));
}

int main(void) {
  for (unsigned a=0;a<CHS_AREAS;++a) {
    environment.display[HUD].usable[a]=profile->area[a].kinds;
    environment.display[HUD].shares[a]=profile->area[a].shares;
  }
  decide();
  memset(y,160,sizeof y);
  memset(u,128,sizeof u);
  memset(v,128,sizeof v);
  memset(y,0,40*288);
  for (unsigned row=10;row<22;++row) {
    memset(y+row*288+30,208,8);
    memset(y+row*288+92,208,6);
    memset(y+row*288+105,208,5);
  }
  start(1);
  CHECK(send_frame(2)==F15_CP_SENT && map().session==client.id && map().kinds==CHS_KIND_BITMAP);
  /* Browsing status or maps takes no HUD ownership. Exercise the time
   * while those menus are visible without asserting a real HMI event. */
  CHECK(tick(300)==F15_CP_WAITING && tick(600)==F15_CP_WAITING && tick(900)==F15_CP_WAITING);
  CHECK(map().session==client.id && claims_sent==1 && queued==1 && shown==1 && !releases);
  environment.display[HUD].factory=1;
  decide();
  CHECK(map().level==0 && map().why==ARB_WHY_FACTORY && !map().session);
  CHECK(send_frame(920)==F15_CP_YIELDED && !releases && queued==1);
  CHECK(map().level==0 && map().why==ARB_WHY_FACTORY);
  environment.display[HUD].factory=0;
  decide();
  CHECK(send_frame(940)==F15_CP_IGNORED && !map().session && map().level==255);
  finish();

  start(960);
  frame.captured_ms=980; /* fresh enough to render, tagged with the old session */
  CHECK(f15_cp_step(&host,980,F15_CP_WAZE_ACTIVE,&frame)==F15_CP_WAITING); /* old route */
  CHECK(!map().session && shown==1);
  CHECK(send_frame(1000)==F15_CP_SENT && shown==2 && map().session==client.id);
  CHECK(tick(1020)==F15_CP_WAITING);
  claims[1]=(struct arb_claim){.session=99,.app="other",.display=HUD,.area=GUIDE,
                               .kinds=CHS_KIND_DRAWING,.fresh=CHS_KIND_DRAWING};
  decide();
  CHECK(result.owner[HUD][GUIDE].session==99 && map().why==ARB_WHY_COVERED && map().by==99);
  CHECK(tick(1040)==F15_CP_YIELDED && !releases && result.owner[HUD][GUIDE].session==99);
  finish();

  memset(&claims[1],0,sizeof claims[1]);
  decide();
  takeover=AT_CLAIM;
  start(1060);
  CHECK(send_frame(1080)==F15_CP_YIELDED && queued==2 && !releases);
  finish();

  environment.display[HUD].factory=0;
  decide();
  takeover=AT_SUBMISSION;
  start(1100);
  /* A takeover after the last poll can coincide with a successful enqueue.
   * The upstream ownership decision still withholds this picture. */
  CHECK(send_frame(1120)==F15_CP_SENT && queued==3 && shown==2 && map().level==0);
  CHECK(tick(1140)==F15_CP_YIELDED && !releases && map().why==ARB_WHY_FACTORY);
  finish();

  environment.display[HUD].factory=0;
  decide();
  takeover=NORMAL;
  start(1160);
  CHECK(send_frame(1180)==F15_CP_SENT && shown==3);
  CHECK(tick(2379)==F15_CP_WAITING && map().session==client.id);
  CHECK(tick(2380)==F15_CP_CLEARED && releases==1 && map().level==255);
  CHECK(f15_cp_step(&host,2400,F15_CP_INACTIVE,NULL)==F15_CP_ENDED);
  finish();
  /* An independent drawing becomes active between the last poll and
   * enqueue. No old Waze preview can reclaim the shared area when that
   * drawing ends. This relies on both writers using the same arbiter. */
  takeover=OTHER_AT_SUBMISSION;
  start(2420);
  CHECK(send_frame(2440)==F15_CP_SENT && queued==5 && shown==3);
  CHECK(map().why==ARB_WHY_COVERED && map().by==99 && result.owner[HUD][GUIDE].session==99);
  CHECK(tick(2460)==F15_CP_YIELDED && releases==1);
  CHECK(result.owner[HUD][GUIDE].session==99);
  memset(&claims[1],0,sizeof claims[1]);
  decide();
  CHECK(send_frame(2480)==F15_CP_IGNORED && !map().session && map().level==255);
  CHECK(queued==5 && shown==3);
  finish();
  takeover=NORMAL;
  start(2500);
  CHECK(send_frame(2520)==F15_CP_SENT && shown==4 && map().session==client.id);
  CHECK(f15_cp_step(&host,2540,F15_CP_INACTIVE,NULL)==F15_CP_ENDED);
  finish();
  /* An overlay never owns an area, even with fresh content. A displayed
   * overlay still causes the client to yield without submitting or clearing. */
  claims[1]=(struct arb_claim){.session=99,.app="badge",.display=HUD,.area=MAP,
                               .kinds=CHS_KIND_BITMAP,.fresh=CHS_KIND_BITMAP,.overlay=1};
  overlay_feature=CHS_FEAT_OVERLAY;
  decide();
  CHECK(!map().session && map().level==255);
  start(2560);
  CHECK(send_frame(2580)==F15_CP_SENT && shown==5 && map().session==client.id);
  visible_overlays=1;
  unsigned before=releases;
  CHECK(send_frame(2600)==F15_CP_YIELDED && queued==7 && shown==5 && releases==before);
  finish();
  printf("F15 ownership: %u checks, fresh claims, factory and shared-area priority, handback and expiry.\n",checks);
  return 0;
}
