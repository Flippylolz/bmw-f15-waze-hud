/* Compile separately as C99 and C++98. All providers here are local fixtures. */
#include "f15_carplay_host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(test) do { ++checks; if (!(test)) { \
  fprintf(stderr,"CarPlay host line %d failed: %s\n",__LINE__,#test); exit(1); } } while (0)

static const uint64_t session=((uint64_t)54<<32)+11;
static const uint64_t start=((uint64_t)8<<32)+17;
static f15_cp_host host=F15_CP_INIT;
static f15_cp_host copy=F15_CP_INIT;
static f15_cp_config cfg;
static uint8_t y[150*290],u[75*146],v[75*146];
static const uint8_t unit[]={0,0,0,1,0x65};
static f15_cp_frame frame;
static f15_cp_packet packet;

struct chs { int open; };
static struct {
  struct chs client;
  f15_cp_receipt actual;
  uint32_t mode;
  int answer,confirmation,busy,factory,decoder_handle,no_decoder,decode_status,fail;
  unsigned starts,ends,claims,sends,releases,closes,keys,reads,decodes,decoder_closes,saves;
  f15_incident event;
} state;

static void nested(void) {
  f15_incident event;
  uint32_t saved;
  CHECK(!f15_cp_active(&host) && !f15_cp_incident(&host,&event,&saved));
  CHECK(!f15_cp_close(&host) && !f15_cp_open(&host,&cfg));
  CHECK(f15_cp_step(&host,0,0,0)==F15_CP_IGNORED);
  CHECK(f15_cp_unit(&host,0,0,0)==F15_CP_IGNORED);
}

static chs_t* open_client(const char* app,uint32_t abi) {
  CHECK(!strcmp(app,"carplay-video") && abi==CHS_ABI && !state.client.open);
  state.client.open=1;
  return &state.client;
}
static void close_client(chs_t* client) {
  CHECK(client==&state.client && client->open);
  client->open=0;
  ++state.closes;
}
static int poll_event(chs_t* client,struct chs_event* ev) {
  CHECK(client==&state.client && client->open && ev);
  return 0;
}
static int caps(chs_t* client,struct chs_caps* info) {
  struct chs_display_caps* hud=&info->display[CHS_DISPLAY_HUD];
  struct chs_area_caps* map=&hud->area[CHS_AREA_MAP];
  CHECK(client==&state.client && client->open);
  info->size=sizeof *info;
  info->generation=4;
  strcpy(info->family,"bmw-f15-6wa");
  hud->allowed=hud->installed=hud->available=1;
  hud->factory=(uint8_t)state.factory;
  hud->source=CHS_SRC_PROFILE;
  hud->transport=CHS_TRANSPORT_MOST;
  hud->width=286;
  hud->height=150;
  hud->area[CHS_AREA_GUIDANCE].owner_level=map->owner_level=255;
  map->installed=map->available=map->allowed=CHS_KIND_BITMAP;
  map->shares=1u<<CHS_AREA_GUIDANCE;
  return CHS_OK;
}
static void area(chs_t* client,uint8_t display,uint8_t slot) {
  CHECK(client==&state.client && client->open && display==CHS_DISPLAY_HUD && slot==CHS_AREA_MAP);
}
static int probe(chs_t* client,uint8_t display,uint8_t slot,struct chs_bitmap_info* info) {
  area(client,display,slot);
  info->supported=info->transparency=info->replaces=1;
  info->most_tx=info->slots=2;
  info->native_format=CHS_PIX_ABGR8888;
  info->source=CHS_SRC_PROFILE;
  info->max_picture_bytes=info->max_segment_bytes=24576;
  info->nominal.w=286;
  info->nominal.h=150;
  return CHS_OK;
}
static int claim(chs_t* c,uint8_t d,uint8_t a,uint8_t kinds,uint32_t flags) {
  area(c,d,a);
  CHECK(kinds==CHS_KIND_BITMAP && flags==0);
  ++state.claims;
  return CHS_OK;
}
static int release_map(chs_t* c,uint8_t d,uint8_t a) {
  area(c,d,a);
  ++state.releases;
  return CHS_OK;
}
static int bitmap(chs_t* c,uint8_t d,uint8_t a,const struct chs_bitmap* b) {
  const uint32_t* words=(const uint32_t*)b->pixels;
  area(c,d,a);
  CHECK(b->format==CHS_PIX_ARGB8888 && b->stride==286*4 && b->w==286 && b->h==150);
  CHECK(words && words[10*286+29] && !words[10*286+28] && !words[10*286+37]);
  ++state.sends;
  return state.busy ? CHS_E_BUSY : CHS_OK;
}
static int begin(void* ctx,const f15_cp_plan* p) {
  CHECK(ctx==&state && p->session==session && p->stream==111 && p->mode==state.mode);
  CHECK(p->dark==1 && p->destination==CHS_DISPLAY_HUD && strstr(p->url,"maneuverLayout=topAligned"));
  CHECK(p->layout.phone_w==288 && p->layout.phone_h==150 && !p->layout.x && !p->layout.y);
  CHECK(p->layout.output_w==286 && p->layout.output_h==150);
  ++state.starts;
  nested();
  return state.answer;
}
static void end(void* ctx,uint64_t id) {
  CHECK(ctx==&state && id==session);
  ++state.ends;
  nested();
#if defined(__cplusplus) && (defined(__EXCEPTIONS) || defined(__cpp_exceptions))
  if (state.fail) throw 2;
#endif
}
static void keyframe(void* ctx,uint64_t id) {
  CHECK(ctx==&state && id==session);
  ++state.keys;
}
static int readback(void* ctx,uint64_t now,f15_cp_receipt* r) {
  CHECK(ctx==&state && state.starts==1 && !state.ends);
  ++state.reads;
  *r=state.actual;
  if (!r->observed_ms) r->observed_ms=now;
  return state.confirmation;
}
static int save(void* ctx,const f15_incident* event) {
  CHECK(ctx==&state && event->area==F15_AREA_CARPLAY && event->version==F15_INCIDENT_ABI);
  ++state.saves;
  state.event=*event;
  nested();
  return 1;
}
static void* open_decoder(void* ctx) {
  CHECK(ctx==&state && !state.decoder_handle);
  if (state.no_decoder) return 0;
  state.decoder_handle=1;
  return &state.decoder_handle;
}
static int decode(void* d,const uint8_t* data,unsigned n,f15_cp_picture* p) {
  CHECK(d==&state.decoder_handle && state.decoder_handle && data==unit && n==sizeof unit);
  ++state.decodes;
#if defined(__cplusplus) && (defined(__EXCEPTIONS) || defined(__cpp_exceptions))
  if (state.fail) throw 1;
#endif
  if (state.decode_status==1) *p=frame.picture;
  return state.decode_status;
}
static void close_decoder(void* d) {
  CHECK(d==&state.decoder_handle && state.decoder_handle);
  ++state.decoder_closes;
  state.decoder_handle=0;
}

static void reset(uint32_t mode,int compressed) {
  const f15_cp_hud hud={open_client,close_client,poll_event,caps,probe,claim,release_map,bitmap};
  const f15_cp_decoder decoder={open_decoder,close_decoder,decode};
  const f15_cp_receipt actual={session,0,111,mode,1,CHS_DISPLAY_HUD,
      F15_CP_SECONDARY,F15_CP_TOP_ALIGNED,{288,150,286,150,0,0}};
  const f15_cp_frame input={session,start+1,F15_CP_STREAM,F15_CP_SECONDARY,1,
    {y,u,v,288,150,290,146,sizeof y,sizeof u,sizeof v}};
  const f15_cp_packet packet_in={session,start+1,F15_CP_STREAM,F15_CP_SECONDARY,unit,sizeof unit};
  CHECK(!host.instance);
  memset(&state,0,sizeof state);
  state.actual=actual;
  state.mode=mode;
  state.answer=state.decode_status=1;
  state.confirmation=F15_CP_CONFIRMED;
  cfg=f15_cp_config_init();
  cfg.session=session;
  cfg.mode=mode;
  cfg.selected=1;
  cfg.hud=hud;
  cfg.context=&state;
  cfg.begin=begin;
  cfg.end=end;
  cfg.readback=readback;
  cfg.rescue.context=&state;
  cfg.rescue.save=save;
  if (compressed) {
    cfg.decoder=decoder;
    cfg.keyframe=keyframe;
  }
  frame=input;
  packet=packet_in;
}

static uint32_t tick(unsigned ms) {
  return f15_cp_step(&host,start+ms,F15_CP_WAZE_ACTIVE,0);
}
static uint32_t picture(unsigned ms) {
  frame.captured_ms=start+ms;
  return f15_cp_step(&host,start+ms,F15_CP_WAZE_ACTIVE,&frame);
}
static uint32_t compressed(unsigned ms) {
  packet.captured_ms=start+ms;
  return f15_cp_unit(&host,start+ms,F15_CP_WAZE_ACTIVE,&packet);
}
static void incident(uint32_t stage,uint32_t reason,unsigned ms) {
  f15_incident event;
  uint32_t saved;
  CHECK(f15_cp_incident(&host,&event,&saved) && saved==1);
  CHECK(event.stage==stage && event.reason==reason && event.tick_ms==start+ms);
  CHECK(state.event.stage==stage && state.event.reason==reason && state.event.tick_ms==event.tick_ms);
}

static void validation(void) {
  f15_incident event;
  uint32_t saved;
  reset(F15_CP_WAZE_NORMAL,1);
  CHECK(!f15_cp_open(0,&cfg) && !f15_cp_open(&host,0));
  CHECK(!f15_cp_active(0) && !f15_cp_active(&host) && !f15_cp_close(&host));
  CHECK(tick(0)==F15_CP_IGNORED && !f15_cp_incident(&host,&event,&saved));
#define DENY(field,bad) do { f15_cp_config c=cfg; c.field=(bad); CHECK(!f15_cp_open(&host,&c)); } while (0)
  DENY(abi,F15_CP_ABI+1); DENY(size,sizeof cfg-1); DENY(session,0); DENY(selected,2);
  DENY(mode,0); DENY(mode,257); DENY(begin,0); DENY(end,0); DENY(readback,0);
  DENY(hud.open,0); DENY(hud.close,0); DENY(hud.poll,0); DENY(hud.caps,0);
  DENY(hud.probe,0); DENY(hud.claim,0); DENY(hud.release,0); DENY(hud.bitmap,0);
  DENY(decoder.open,0); DENY(decoder.close,0); DENY(decoder.decode,0);
#undef DENY
  CHECK(f15_cp_open(&host,&cfg) && !f15_cp_open(&host,&cfg));
  CHECK(!f15_cp_incident(&host,0,&saved) && !f15_cp_incident(&host,&event,0));
  CHECK(!f15_cp_incident(&host,&event,&saved));
  copy=host;
  CHECK(!f15_cp_active(&copy) && !f15_cp_close(&copy) && !f15_cp_open(&copy,&cfg));
  CHECK(f15_cp_step(&host,start,2,0)==F15_CP_ENDED && !state.starts && !state.closes);
  CHECK(f15_cp_close(&host));
}

static void observed(void) {
#define REJECT(field,bad) do { \
    reset(F15_CP_WAZE_NORMAL,0); state.field=(bad); \
    CHECK(f15_cp_open(&host,&cfg) && tick(0)==F15_CP_REJECTED); \
    CHECK(!f15_cp_active(&host) && state.ends==1 && state.closes==1 && !state.claims); \
    incident(F15_STAGE_SOURCE,F15_REASON_UNVERIFIED,0); \
    CHECK(f15_cp_close(&host)); \
  } while (0)
  REJECT(confirmation,F15_CP_MISSING); REJECT(confirmation,258);
  REJECT(actual.feed,257); REJECT(actual.view,257); REJECT(actual.destination,257);
  REJECT(actual.dark,2); REJECT(actual.session,11); REJECT(actual.observed_ms,start-1);
  REJECT(actual.mode,F15_CP_WAZE_FULL); REJECT(actual.mode,257); REJECT(actual.stream,367);
  REJECT(actual.layout.x,-1); REJECT(actual.layout.phone_w,284);
#undef REJECT
  reset(F15_CP_WAZE_NORMAL,0);
  state.answer=2;
  CHECK(f15_cp_open(&host,&cfg) && tick(0)==F15_CP_REJECTED);
  CHECK(!state.ends && !state.reads && state.closes==1 && f15_cp_close(&host));
}

static void decoded_path(void) {
  size_t i;
  reset(F15_CP_WAZE_NORMAL,0);
  state.confirmation=F15_CP_PENDING;
  CHECK(f15_cp_open(&host,&cfg) && f15_cp_active(&host));
  cfg=f15_cp_config_init(); /* the host took its own callback table */
  CHECK(tick(0)==F15_CP_NEGOTIATING && !state.claims);
  state.confirmation=F15_CP_CONFIRMED;
  CHECK(tick(1)==F15_CP_READY && !state.claims);
  CHECK(picture(1)==F15_CP_WAITING); /* captured through confirmation */
  frame.session=11; CHECK(picture(2)==F15_CP_WAITING);
  frame.session=session; frame.stream=367; CHECK(picture(2)==F15_CP_WAITING);
  frame.stream=111; frame.feed=257; CHECK(picture(2)==F15_CP_WAITING);
  frame.feed=F15_CP_SECONDARY; frame.status=0; CHECK(picture(2)==F15_CP_WAITING);
  frame.status=1; frame.picture.v_bytes-=3;
  CHECK(picture(2)==F15_CP_REJECTED && f15_cp_active(&host) && !state.claims);
  incident(F15_STAGE_INPUT,F15_REASON_INVALID,2);
  frame.picture.v_bytes+=3;
  state.busy=1;
  CHECK(picture(3)==F15_CP_BUSY && state.sends==1 && state.claims==1);
  state.busy=0;
  CHECK(tick(22)==F15_CP_BUSY && state.sends==1);
  CHECK(tick(23)==F15_CP_SENT && state.sends==2 && state.claims==1);
  CHECK(tick(1203)==F15_CP_CLEARED && state.releases==1);
  CHECK(picture(1204)==F15_CP_SENT && state.claims==2);
  state.factory=1;
  CHECK(tick(1205)==F15_CP_YIELDED && !f15_cp_active(&host));
  CHECK(state.releases==1 && state.ends==1 && state.closes==1 && state.saves==1);
  CHECK(tick(1206)==F15_CP_IGNORED && f15_cp_close(&host));
  for (i=0;i<sizeof host.storage.bytes;++i) if (host.storage.bytes[i]) break;
  CHECK(i==sizeof host.storage.bytes);
}

static void annex_path(void) {
  reset(F15_CP_WAZE_FULL,1);
  state.no_decoder=1;
  CHECK(f15_cp_open(&host,&cfg) && tick(0)==F15_CP_REJECTED);
  CHECK(!state.starts && !state.decoder_closes && state.closes==1 && f15_cp_close(&host));
  reset(F15_CP_WAZE_FULL,1);
  CHECK(f15_cp_open(&host,&cfg));
  CHECK(f15_cp_unit(&host,start,F15_CP_WAZE_ACTIVE,0)==F15_CP_READY);
  packet.feed=0; CHECK(compressed(1)==F15_CP_WAITING);
  packet.feed=F15_CP_SECONDARY; packet.stream=367; CHECK(compressed(1)==F15_CP_WAITING);
  packet.stream=111; packet.bytes=4;
  CHECK(compressed(1)==F15_CP_REJECTED && !state.decodes && state.keys==1);
  packet.bytes=sizeof unit;
  state.decode_status=0; CHECK(compressed(2)==F15_CP_WAITING);
  state.decode_status=-1; CHECK(compressed(3)==F15_CP_REJECTED && f15_cp_active(&host));
  incident(F15_STAGE_DECODE,F15_REASON_FAILURE,3);
  state.decode_status=1; frame.picture.u_bytes=0;
  CHECK(compressed(4)==F15_CP_REJECTED && !state.claims);
  frame.picture.u_bytes=sizeof u;
  CHECK(compressed(5)==F15_CP_SENT && state.sends==1 && state.decodes==4);
  state.confirmation=F15_CP_PENDING;
  CHECK(tick(6)==F15_CP_REJECTED && !f15_cp_active(&host));
  CHECK(f15_cp_close(&host) && state.ends==1 && state.decoder_closes==1 && state.closes==1);
  reset(F15_CP_WAZE_FULL,1);
  CHECK(f15_cp_open(&host,&cfg) && tick(0)==F15_CP_READY);
  CHECK(compressed(1)==F15_CP_SENT && f15_cp_close(&host)); /* active destructor */
  CHECK(state.ends==1 && state.decoder_closes==1 && state.closes==1);
  reset(F15_CP_WAZE_NORMAL,0);
  CHECK(f15_cp_open(&host,&cfg) && tick(0)==F15_CP_READY);
  CHECK(f15_cp_step(&host,start+1,F15_CP_INACTIVE,&frame)==F15_CP_ENDED);
  CHECK(!state.sends && state.ends==1 && state.closes==1 && f15_cp_close(&host));
#if defined(__cplusplus) && (defined(__EXCEPTIONS) || defined(__cpp_exceptions))
  reset(F15_CP_WAZE_FULL,1);
  CHECK(f15_cp_open(&host,&cfg) && tick(0)==F15_CP_READY);
  state.fail=1;
  CHECK(compressed(1)==F15_CP_REJECTED && !f15_cp_active(&host));
  CHECK(state.saves==2 && state.decoder_closes==1 && state.ends==1 && state.closes==1);
  incident(F15_STAGE_DECODE,F15_REASON_EXCEPTION,1);
  CHECK(f15_cp_close(&host));
#endif
}

int main(void) {
  unsigned row;
  memset(y,160,sizeof y);
  memset(u,128,sizeof u);
  memset(v,128,sizeof v);
  memset(y,0,40*290);
  for (row=10;row<22;++row) {
    memset(y+row*290+30,208,8);
    memset(y+row*290+92,208,6);
    memset(y+row*290+105,208,5);
  }
  validation();
  observed();
  decoded_path();
  annex_path();
  printf("C CarPlay host: %u checks, confirmed secondary frames and bounded teardown.\n",checks);
  return 0;
}
