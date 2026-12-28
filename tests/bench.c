/* Host tests only. Reuse the upstream scripted endpoint and clock.
   No physical interface, socket or default link is built. */
#if !defined(CHS_F15_LAB) || !defined(CHS_HOST) || !defined(MOST_REAL_RENDER) || defined(__QNXNTO__)
#error This program is solely for offline host testing
#endif
#define main unused_upstream_main
#include "../vendor/clusterhud/tests/most/test_most.c"
#undef main
#include "bench.h"
#include "bitmap.h"
#include "null/null.h"

static struct observed last;
/* Observe every change on the scripted display, including setup and
   removal. A log reset between those phases must not hide a violation. */
static int inspect_scope, outside_scope, scope_changes;
/* The scripted link has a separate batch entry. F15 presentations are
   singles only. A batch in the observed interval must fail the test,
   even when the underlying fake would otherwise accept the records. */
static int capture_batch(struct most_link *l, uint16_t dst, uint8_t inst,
                         const uint8_t *records, uint32_t n)
{
  if (inspect_scope) {
    ++scope_changes;
    ++outside_scope;
    return -1;
  }
  return fake_send_batch(l,dst,inst,records,n);
}

static int in_scope(uint16_t func,const uint8_t *d,uint32_t n)
{
  unsigned a=n>=2 ? ((unsigned)d[0]<<8)|d[1] : 0;
  unsigned b=n>=4 ? ((unsigned)d[2]<<8)|d[3] : 0;
  if (func==F_SETVIS)
    return n==3 && d[2]<=1 && ((a==3 && !d[2]) || a==21 || a==22);
  if (func==F_SWITCHVIS)
    return n==4 && ((a==21 && b==22) || (a==22 && b==21) ||
                    (a==3 && b==1) || (a==1 && b==3));
  if (func==F_REMOVEALL) return n==2 && (a==21 || a==22);
  if (func==F_BITMAP) return n>10 && (a==21 || a==22);
  /* Do not silently skip a bar write, text, drawing command, batch or
     a future function that the observer has not classified. */
  return 0;
}
static int validate_observer(void)
{
  static const uint16_t unrelated[]={
    F_CREATE,F_SETTEXT,F_LINECOLOR,F_LINEWIDTH,F_FILLCOLOR,F_POLYGON,
    F_BARVALUE,F_BARRANGE,F_FRAMEADD,F_BATCH,F_HUDSEL,F_SCREEN,F_KOMBISEL,0xffff
  };
  static const uint8_t bar[]={0,42,0,21},frame[]={0,3,1},slot[11]={0,21};
  /* Exercise the separate observer through the installed callback.
     No records reach the fake backend during this negative control. */
  if (F->link.send_batch!=capture_batch || inspect_scope) return 0;
  const int before=scope_changes, errors=outside_scope;
  inspect_scope=1;
  const int denied=F->link.send_batch(&F->link,F->link.host_of[0],0,bar,sizeof bar);
  inspect_scope=0;
  if (denied>=0 || scope_changes!=before+1 || outside_scope!=errors+1) return 0;
  scope_changes=before;
  outside_scope=errors;
  for (unsigned i=0;i<sizeof unrelated/sizeof *unrelated;i++)
    if (in_scope(unrelated[i],slot,sizeof slot)) return 0;
  return !in_scope(F_SETVIS,bar,3) && !in_scope(F_SETVIS,frame,3) &&
         !in_scope(F_SWITCHVIS,bar,4) && !in_scope(F_SWITCHVIS,slot,2) &&
         !in_scope(F_REMOVEALL,bar,2) && !in_scope(F_REMOVEALL,slot,3) &&
         !in_scope(F_BITMAP,slot,10) && in_scope(F_BITMAP,slot,11) &&
         in_scope(F_REMOVEALL,slot,2);
}
enum { W=286, H=150, N=W*H };
static int capture(struct most_link *l, uint16_t dst, uint8_t fb, uint8_t inst,
                   uint16_t func, uint8_t op, const uint8_t *d, uint32_t n, uint8_t tx)
{
  if (inspect_scope) {
    ++scope_changes;
    if (dst!=l->host_of[0] || fb!=MOST_FB_HUD || inst!=0 || op!=MOST_OP_START_RA ||
        !in_scope(func,d,n)) ++outside_scope;
  }
  if (func==F_BITMAP) {
    ++last.uploads;
    if (fb!=MOST_FB_HUD || inst!=0) last.bad_destination++;
    if (n<10 || n-10>sizeof(last.payload)) { last.bad_geometry++; return -1; }
    last.surface = ((unsigned)d[0]<<8) | d[1];
    if (d[2]||d[3]||d[4]||d[5]||d[7]!=1) last.bad_geometry++;
    last.encoding=d[6]; last.nfragments=d[8]; last.image_id=d[9]; last.type=tx;
    last.bytes=n-10;
    memcpy(last.payload,d+10,last.bytes);
  }
  return fake_send(l,dst,fb,inst,func,op,d,n,tx);
}

/* Only after lab_open has created the private test directory. Every case
   gets its own backend state, scripted link, clock and empty reply queue. */
static int start_link(const char *saved_handles)
{
  const char *home=getenv("CLUSTERHUD_HOME");
  if (!home || strcmp(home,"state-lab") || strcmp(g_home,"state-lab")) return 1;
  wipe();
  g_now=1000;
  memset(&last,0,sizeof last);
  if (saved_handles) put_state("most_handles_00",saved_handles);
  set_pref("family","bmw-f15-6wa");
  cluster(0x0101,0);
  F->link.send=capture;
  F->link.send_batch=capture_batch;
  fake_size(F,21,W,H);
  fake_size(F,22,W,H);
  if (open_be()!=CHS_OK) return 2;
  run(500);
  clear_log();
  return 0;
}

int lab_new_link(void) { return start_link(NULL); }

int lab_open(struct lab_caps *o,struct chs_caps *abilities,struct chs_bitmap_info *bitmap)
{
  struct chs_caps caps;
  struct chs_bitmap_info bi;
  const char *home=getenv("CLUSTERHUD_HOME");
  /* Only the lab's own fresh relative directory is permitted. */
  if (!o || !abilities || !bitmap || !home || strcmp(home,"state-lab")!=0) return 1;
  if (mkdir(home,0700)!=0) return 2;
  chs_scopy(g_home,"state-lab",sizeof g_home);
  /* The null backend also writes a log. Force it into the same private
     per-run directory and check that it can append without opening access. */
  {
    void *ctx=NULL;
    const char *dir=getenv("CHS_SHM_DIR");
    struct stat mode;
    char marker[12];
    put_state("private-check", "ok");
    if (get_state("private-check",marker,sizeof marker)!=2 || strcmp(marker,"ok") ||
        stat("state-lab/state/private-check",&mode) || (mode.st_mode & 0777)!=0600) return 7;
    if (!dir || strcmp(dir,home)) return 5;
    if (unsetenv("CHS_SHM_DIR") || chs_backend_null.open(NULL,&ctx)!=-1) return 11;
    if (setenv("CHS_SHM_DIR","unlisted-test-folder",1) || chs_backend_null.open(NULL,&ctx)!=-1) return 12;
    if (setenv("CHS_SHM_DIR","state-lab",1) || chs_backend_null.open(NULL,&ctx)!=0) return 13;
    chs_backend_null.close(ctx);
    if (stat("state-lab/clusterhud-null.log",&mode) || (mode.st_mode & 0777)!=0600) return 6;
  }
  /* No caller may redirect backend writes via CLUSTERHUD_HOME. */
  {
    void *unopened=NULL;
    if (unsetenv("CLUSTERHUD_HOME") || B->open(NULL,&unopened)!=CHS_E_ARG) return 8;
    if (setenv("CLUSTERHUD_HOME","unlisted-test-folder",1) || B->open(NULL,&unopened)!=CHS_E_ARG) return 9;
    if (setenv("CLUSTERHUD_HOME","state-lab",1)) return 10;
  }
  memset(o,0,sizeof *o);
  if (lab_new_link()) return 3;
  memset(&caps,0,sizeof caps);
  B->caps(C,&caps);
  memset(&bi,0,sizeof bi);
  if (B->bitmap_probe(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&bi)<0) return 4;
  /* The backend fills display capabilities. The service normally fills
     the size and owners. This test has no live clients or service. */
  caps.size=sizeof caps;
  caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].owner_level=255;
  caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_GUIDANCE].owner_level=255;
  caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_SIDE].owner_level=255;
  *abilities=caps;
  *bitmap=bi;
  o->w=bi.nominal.w; o->h=bi.nominal.h;
  o->slot_count=bi.slots;
  o->transport=bi.most_tx;
  o->selected=caps.display[CHS_DISPLAY_HUD].source==CHS_SRC_PROFILE;
  o->bitmap=bi.supported && (caps.display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].available&CHS_KIND_BITMAP);
  o->cluster_bitmap=caps.display[CHS_DISPLAY_CLUSTER].area[CHS_AREA_MAP].installed&CHS_KIND_BITMAP;
  snprintf(o->family,sizeof o->family,"%s",caps.family);
  return 0;
}
static int present_for(const uint32_t *px,unsigned w,unsigned h,int x,int y,struct observed *o,unsigned ms)
{
  struct chs_picture p;
  struct chs_limit lim;
  int rc;
  const char *sent, *shown;
  memset(&last,0,sizeof last);
  memset(&p,0,sizeof p);
  memset(&lim,0,sizeof lim);
  p.argb=px; p.w=(uint16_t)w; p.h=(uint16_t)h; p.x=(int16_t)x; p.y=(int16_t)y;
  clear_log();
  rc=B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,&lim);
  run(ms);
  sent=strstr(LOG,"c05:");
  shown=strstr(LOG,last.surface==21?"20e:00160015":"20e:00150016");
  last.switched=shown!=NULL;
  last.bad_order=(!sent||!shown||sent>=shown);
  if (getenv("F15_TEST_VERBOSE") && rc==0) fprintf(stderr,"%.520s\n",LOG);
  if(o)*o=last;
  return rc;
}
int lab_present(const uint32_t *px,unsigned w,unsigned h,int x,int y,struct observed *o)
{
  return present_for(px,w,h,x,y,o,600);
}
int lab_submit(uint8_t display,uint8_t area,const struct chs_bitmap *b,struct observed *o)
{
  if (display!=CHS_DISPLAY_HUD || area!=CHS_AREA_MAP || !b || !b->pixels ||
      b->format!=CHS_PIX_ARGB8888 || b->flags || b->colours || b->slot ||
      b->stride!=W*4 || b->w!=W || b->h!=H || b->x || b->y) return CHS_E_ARG;
  return lab_present(b->pixels,b->w,b->h,b->x,b->y,o);
}
int lab_withdraw(void)
{
  clear_log();
  B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
  run(1200);
  return count("220:0015")>0 && count("220:0016")>0 && count("204:000300")>0 && count("20e:00030001")==1 && count("c05:")==0;
}
static const uint32_t first_card[N]={[W*35+40]=0xffffffffu};
static const uint32_t next_card[N]={[W*62+85]=0xffffffffu};

static int promoted(void)
{
  return count("20e:00160015") || count("20e:00150016") ||
         count("20e:00010003") || count("204:000301");
}

/* The first case starts blank. Each later case first establishes its own
   accepted picture on surface 21 before testing a replacement on 22. */
int lab_ack_case(unsigned scenario)
{
  struct observed got;
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  uint8_t ack[4]={0,22,0,1};
  unsigned len=4;
  if (scenario && (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || got.uploads!=1 ||
                   got.surface!=21 || got.bad_order || count("20e:00010003")!=1)) return 8;
  F->silent_c05=1;
  if (scenario==0) ack[1]=21;
  if (scenario==7) {
    F->silent_c05=0;
    F->refuse_fkt=F_BITMAP;
    F->refuse_n=0xff;
  }
  if (present_for(next_card,W,H,0,0,&got,200)!=CHS_OK || got.uploads!=1) return 1;
  if (got.surface!=ack[1] || promoted()) return 2;
  /* Faults must reach a pending picture before either deadline. */
  if (scenario!=7 && (!t->bs.active || !t->lab_wait || !t->bmp_out || t->lab_retired)) return 9;
  switch(scenario) {
    case 0: break;                       /* correct, delayed positive result */
    case 1: ack[1]=21; break;            /* wrong target */
    case 2: ack[2]=1; break;             /* nonzero status */
    case 3: ack[3]=2; break;             /* wrong segment */
    case 4: len=2; break;                /* incomplete */
    case 5: run(810); break;             /* previous visible cue expired */
    case 6: case 7: break;               /* missing, refused */
    case 8: break;                       /* wrong synthetic sender */
    case 9: B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP); break;
    case 10: ack[0]=1; break;            /* wrong high byte of the surface */
    case 11: break;                      /* valid replacement control */
    case 12: break;                      /* send status only */
    default: return 3;
  }
  if (scenario!=6 && scenario!=7)
    fake_push(F,(uint16_t)(F->link.host_of[0]+(scenario==8)),F->link.self,MOST_FB_HUD,0,F_BITMAP,MOST_OP_RESULTACK,scenario!=12,ack,len);
  run(100);
  if (scenario==11 && (count("20e:00150016")!=1 || t->swap_up!=22 || t->lab_retired)) return 10;
  if (scenario==1 || scenario==2 || scenario==3 || scenario==4 || scenario==10) {
    if (!t->lab_retired || !t->bs.lost) return 11;
  }
  run(1800);
  F->silent_c05=0;
  F->refuse_n=0;
  if (last.uploads!=1 || count("20e:00150016")!=(scenario==11)) return 4;
  if (scenario==0) {
    if (count("20e:00160015")!=1 || count("20e:00010003")!=1) return 5;
  } else if (scenario!=11 && promoted()) return 6;
  if (scenario==9 && (!count("220:0015") || !count("220:0016"))) return 7;
  return 0;
}
/* Interpose only on the scripted link. Simulate a delayed surface switch
   or a BUSY answer to the first attempt to make the frame visible. */
enum switch_fault { NORMAL_SWITCH, HOLD_SURFACE, BUSY_FRAME };
static enum switch_fault fault;
static int intercepted;
static uint8_t held_switch[4];
static int intercept_switch(struct most_link *l, uint16_t dst, uint8_t fb, uint8_t inst,
                            uint16_t func, uint8_t op, const uint8_t *d, uint32_t n, uint8_t tx)
{
  if (!intercepted && func==F_SWITCHVIS && n==4) {
    if (fault==HOLD_SURFACE && d[1]==22 && d[3]==21) {
      intercepted=1;
      memcpy(held_switch,d,sizeof held_switch);
      F->silent_tx1=1;
      int rc=capture(l,dst,fb,inst,func,op,d,n,tx);
      F->silent_tx1=0;
      return rc;
    }
    if (fault==BUSY_FRAME && d[1]==1 && d[3]==3) {
      intercepted=1;
      F->busy_n=1;
    }
  }
  return capture(l,dst,fb,inst,func,op,d,n,tx);
}

static void release_switch(void)
{
  fake_push(F,F->link.host_of[0],F->link.self,MOST_FB_HUD,0,F_SWITCHVIS,
            MOST_OP_RESULTACK,1,held_switch,sizeof held_switch);
}

/* After forget or a factory takeover even a delayed cleanup is unsafe. */
static int wrote_display(void)
{
  return count("20e:") || count("204:") || count("220:") || count("c05:");
}

/* Pause on a real generated cue at four different points in the fake
   service. The C++ caller obtains a new independent BMW observation
   while this picture is outstanding. No time passes on a physical link. */
int lab_stage_picture(const uint32_t *pixels,enum lab_stage point,int remap_bar)
{
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  struct observed got;
  if (!t || !pixels) return 1;
  if (remap_bar) t->map.bar=42;
  int bar=t->last_bar;
  inspect_scope=1;
  scope_changes=outside_scope=0;
  if (point==LAB_REPLACEMENT &&
      (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !t->lab_visible)) return 2;
  if (point==LAB_UPLOAD || point==LAB_REPLACEMENT) F->hold_c05=1;
  if (point==LAB_SURFACE) {
    intercepted=0;
    fault=HOLD_SURFACE;
    F->link.send=intercept_switch;
  }
  if (present_for(pixels,W,H,0,0,&got,200)!=CHS_OK || got.uploads!=1 ||
      got.surface!=(point==LAB_REPLACEMENT ? 22u : 21u)) return 3;
  if (!scope_changes || outside_scope || t->dirty || t->last_bar!=bar) return 4;
  if (point==LAB_SURFACE && (!intercepted || t->lab_frame)) return 5;
  if (point==LAB_VISIBLE && (!t->lab_visible || !t->lab_frame)) return 6;
  if (F->hold_c05 && (F->nlate!=1 || !t->lab_wait || promoted())) return 7;
  /* Clearing an unrelated drawing must never see a dirty guidance layer. */
  int before=scope_changes;
  B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_GUIDANCE);
  if (scope_changes!=before || !t->bmp_shown[CHS_AREA_MAP]) return 8;
  clear_log();
  return 0;
}

static void finish_delayed_reply(enum lab_stage point)
{
  if (point==LAB_SURFACE) release_switch();
  if (F->hold_c05) {
    F->hold_c05=0;
    fake_release(F);
  }
  run(250);
}

int lab_finish_picture(enum lab_stage point,int keep)
{
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  /* The link belongs only to this submission. A failed check can mean
     that its slots have changed owners. Cancel local work without even
     a cleanup write, including during a late reply, timeout or close.
     Physical retirement belongs to an independent display owner. */
  const int at_recheck=scope_changes;
  if (!keep) B->forget(C,CHS_DISPLAY_HUD);
  finish_delayed_reply(point);
  if (keep) {
    if (!t->lab_visible || t->swap_up!=(point==LAB_REPLACEMENT ? 22 : 21) ||
        !t->lab_frame || t->lab_retired) return 1;
    if (point!=LAB_VISIBLE && !promoted()) return 2;
    clear_log();
    B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
  }
  run(1800);
  if (promoted() || count("c05:") || t->swap_up || t->lab_frame ||
      t->lab_visible || t->bmp_shown[CHS_AREA_MAP] || t->qn) return 3;
  if (keep) {
    if (!count("220:0015") || !count("220:0016")) return 4;
    if (count("20e:00030001")!=1) return 5;
  } else if (wrote_display()) return 7;
  lab_close();
  inspect_scope=0;
  if (!keep && scope_changes!=at_recheck) return 8;
  return outside_scope ? 6 : 0;
}

/* Test independently learnt control handles. If another control claims
   an address, even a cleanup touching that address is no longer safe. */
int lab_mapping_conflict(unsigned scenario)
{
  static const uint16_t reserved[]={1,3,21,22};
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  if (!t || scenario>=120) return 1;
  uint16_t *controls[]={&t->map.bar,&t->map.street,&t->map.dist,&t->map.unit,
                        &t->map.bufA,&t->map.bufB};
  const unsigned phase=scenario/24;
  uint16_t *field=controls[(scenario%24)/4];
  uint16_t conflict=reserved[scenario%4];
  if (!phase) {
    *field=conflict;
    inspect_scope=1;
    outside_scope=scope_changes=0;
    if (lab_present(first_card,W,H,0,0,NULL)!=CHS_E_UNSUPPORTED || scope_changes) return 2;
  } else {
    const enum lab_stage point=(enum lab_stage)(phase-1);
    if (lab_stage_picture(first_card,point,0)) return 3;
    const int before=scope_changes;
    *field=conflict;
    if (draw_lab_current(C,t)) return 4;
    finish_delayed_reply(point);
    B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
    run(1800);
    if (scope_changes!=before || t->qn || t->bs.active || t->swap_up || t->lab_frame ||
        t->lab_visible || t->bmp_shown[CHS_AREA_MAP]) return 5;
  }
  const int before=scope_changes;
  lab_close();
  inspect_scope=0;
  return (outside_scope || scope_changes!=before) ? 6 : 0;
}

/* Also go through the normal saved-state loader. Check the actual map
   before submitting, so a fallback to defaults cannot pass as a veto. */
int lab_saved_mappings(void)
{
  static const unsigned handles[]={1,3,21,22,42};
  unsigned accepted=0,refused=0;
  for (unsigned field=1;field<=6;field++) {
    /* Only the bar can duplicate frame 1 in an accepted saved record. */
    for (unsigned k=(field==6?0:1);k<5;k++) {
      unsigned v[]={1,12,16,13,4,5,19};
      char record[80];
      struct most_map expected;
      v[field]=handles[k];
      snprintf(record,sizeof record,"%u %u %u %u %u %u %u",v[0],v[1],v[2],v[3],v[4],v[5],v[6]);
      if (start_link(record)) return 1;
      struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
      if (!t || !most_map_parse(record,&expected) || !most_map_same(&expected,&t->map)) return 2;
      inspect_scope=1;
      outside_scope=scope_changes=0;
      int rc=lab_present(first_card,W,H,0,0,NULL);
      if (handles[k]==42) {
        if (rc!=CHS_OK || !t->lab_visible || !lab_withdraw() || !scope_changes) return 3;
        ++accepted;
      } else {
        if (rc!=CHS_E_UNSUPPORTED || t->lab_visible) return 4;
        ++refused;
      }
      lab_close();
      inspect_scope=0;
      if (outside_scope || (handles[k]!=42 && scope_changes)) return 5;
    }
  }
  return accepted==6 && refused==19 ? 0 : 6;
}

int lab_guard_case(unsigned scenario)
{
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  struct chs_picture p={0};
  if (!t || scenario>11) return 1;
  p.argb=first_card; p.w=W; p.h=H;
  fault=(scenario==0 || scenario==8) ? HOLD_SURFACE : scenario>=9 ? BUSY_FRAME : NORMAL_SWITCH;
  intercepted=0;
  F->link.send=intercept_switch;
  if (scenario>=4 && scenario<=8) F->hold_c05=1;
  if (B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,NULL)!=CHS_OK) return 2;
  for (unsigned i=0;i<80 && !intercepted;i++) run(10);
  if (last.uploads!=1 || last.surface!=21) return 3;

  if (scenario==0) { /* withdraw between the surface and frame switches */
    if (!intercepted || count("20e:00160015")!=1 || count("20e:00010003")) return 4;
    clear_log();
    B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
    release_switch();
    run(1800);
    if (promoted() || count("c05:") || t->swap_up) return 5;
  } else if (scenario<=3) {
    if (count("20e:00010003")!=1 || t->swap_up!=21) return 6;
    clear_log();
    if (scenario==1) { /* no delayed second clear after a handover */
      B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
      run(450);
      if (count("20e:00030001")!=1 || !count("220:0015") || !count("220:0016")) return 7;
    } else { /* a silent replacement must not keep the previous card visible */
      F->silent_c05=1;
      p.argb=next_card;
      if (B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,NULL)!=CHS_OK) return 8;
      run(60);
      if (last.uploads!=2 || last.surface!=22 || !t->bs.active || !t->bmp_out ||
          t->swap_up!=21 || promoted()) return 9;
      clear_log();
      B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
    }
    if (scenario==2) {
      run(250);
      if (count("20e:00030001")!=1 || t->swap_up || promoted()) return 10;
      run(1600);
      if (promoted() || count("c05:") || !count("220:0015") || !count("220:0016")) return 11;
    } else {
      clear_log();
      B->forget(C,CHS_DISPLAY_HUD);
      run(1900);
      if (wrote_display()) return 12;
    }
  } else if (scenario<=8) {
    if (promoted() || F->nlate!=1) return 13;
    if (scenario==6) { /* correct payload, wrong synthetic destination */
      F->late[0].dst++;
    } else if (scenario==8) { /* bitmap reply in time, switch reply too late */
      run(370);
      fake_release(F);
      run(10);
      if (!intercepted || count("20e:00010003")) return 14;
      clear_log();
      run(110);
      release_switch();
      run(1600);
      return promoted() || count("c05:") ? 15 : 0;
    } else {
      /* No sequence number distinguishes an old answer from a new answer
         on the same slot. A timeout, clear or forget cannot reset the link. */
      if (scenario==5) B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
      if (scenario==7) B->forget(C,CHS_DISPLAY_HUD);
      run(1900);
      F->hold_c05=0;
      F->silent_c05=1;
      p.argb=next_card;
      if (B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,NULL)==CHS_OK) return 16;
      run(340);
    }
    fake_release(F);
    run(1900);
    if (last.uploads!=1 || t->swap_up || promoted()) return 17;
  } else {
    if (!intercepted || F->busy_n || count("20e:00010003")!=1) return 18;
    clear_log();
    if (scenario==9) B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
    if (scenario==10) B->forget(C,CHS_DISPLAY_HUD);
    if (scenario==11) t->nav_ms=g_now;
    run(300);
    if (scenario==11 && !t->factory_last) return 19;
    if (promoted() || count("c05:") || (scenario!=9 && wrote_display())) return 20;
  }
  return 0;
}

/* Only an exact acknowledgment on the outstanding direct call may let
   the next frame appear. Every case gets a new simulated connection. */
int lab_identity_case(unsigned scenario)
{
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  struct chs_picture p={0};
  struct observed got;
  uint8_t d[4]={0,22,0,21};
  uint8_t batch[10]={0,8,0x20,0xed,0,4,0,22,0,21};
  struct most_rx rx={
    .src=F->link.host_of[0],.dst=F->link.self,.fb=MOST_FB_HUD,.inst=0,
    .normal=1,.fkt=F_SWITCHVIS,.op=MOST_OP_RESULTACK,.d=d,.n=4,.full=4
  };
  if (!t) return 1;
  p.argb=first_card; p.w=W; p.h=H;
  if (scenario<8) {
    fault=HOLD_SURFACE;
    intercepted=0;
    F->link.send=intercept_switch;
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK ||
        !intercepted || t->inf.answered || t->inf.fkt!=F_SWITCHVIS ||
        count("20e:00010003") || memcmp(held_switch,d,sizeof d)) return 2;
    switch(scenario) {
      case 0: rx.src++; break;
      case 1: rx.n=rx.full=1; break;
      case 2: d[1]=3; d[3]=1; break; /* a previous release */
      case 3: rx.normal=0; break;     /* local send status only */
      case 4: rx.full++; break;
      case 5:
        F->link.batch_tx1=1;
        rx.fkt=F_BATCH; rx.d=batch; rx.n=rx.full=sizeof batch;
        break;
      case 6: rx.dst++; break;
      case 7: break;                /* genuine delayed switch */
    }
    clear_log();
    term_on_rx(C,&rx);
    if (!!t->inf.answered!=(scenario==7)) return 3;
    run(1300);
    if (count("20e:00010003")!=(scenario==7) || !!t->lab_retired!=(scenario!=7)) return 4;
  } else if (scenario<12) {
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !t->lab_visible) return 5;
    clear_log();
    if (scenario==8) F->mode[0]=FK_SILENT;
    if (scenario==9) F->busy_n=1;
    if (scenario==10) { F->refuse_fkt=F_SWITCHVIS; F->refuse_n=1; }
    B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
    run(1500);
    if (count("20e:00030001")!=1 || !term_idle(t) || !!t->lab_retired!=(scenario!=11)) return 6;
    F->mode[0]=FK_ANSWER;
    if ((B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,NULL)==CHS_OK)!=(scenario==11)) return 7;
  } else if (scenario<16) {
    /* A spurious reply must not free a slot for a late genuine one. */
    F->hold_c05=1;
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !t->lab_wait || F->nlate!=1) return 8;
    if (scenario==12) {
      term_on_rx(C,&rx); /* a switch while waiting for bitmap data */
      if (t->inf.answered) return 9;
    }
    rx.fkt=F_BITMAP;
    d[1]=21; d[3]=1;
    if (scenario==12) d[1]=22;
    if (scenario==13) rx.n=rx.full=2;
    if (scenario==14) d[3]=3;
    if (scenario==15) rx.normal=0;
    term_on_rx(C,&rx);
    run(1500);
    if (!t->lab_retired || promoted()) return 10;
    F->hold_c05=0;
    p.argb=next_card;
    if (B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,NULL)!=CHS_E_BUSY) return 11;
    fake_release(F);
    run(300);
    if (promoted() || last.uploads!=1) return 12;
  } else if (scenario==16) {
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !term_idle(t)) return 13;
    clear_log();
    term_on_rx(C,&rx); /* no switch outstanding */
    rx.op=MOST_OP_STATUS;
    term_on_rx(C,&rx);
    term_on_seen(C,&rx);
    run(100);
    if (wrote_display() || !t->lab_visible) return 14;
  } else if (scenario==17) {
    /* A size query after release gets dimensions back, not an echo. */
    const uint8_t surface[]={0,21};
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !lab_withdraw()) return 16;
    clear_log();
    if (term_call(C,t,F_GETSIZE,surface,sizeof surface,MOST_TX_TERM,CALL_SINGLE)<0) return 17;
    run(120);
    if (!term_idle(t) || t->inf.fkt!=F_GETSIZE || !t->inf.answered || t->inf.err || wrote_display()) return 18;
  } else return 15;
  return 0;
}

static struct fake_rx pending;
static uint16_t stall_fkt;
static int defer_one(struct most_link *l,uint16_t dst,uint8_t fb,uint8_t inst,
                     uint16_t func,uint8_t op,const uint8_t *d,uint32_t n,uint8_t tx)
{
  int rc=capture(l,dst,fb,inst,func,op,d,n,tx);
  if (func==stall_fkt && F->qn) {
    pending=F->q[(F->qh+F->qn-1)&511];
    --F->qn;
    stall_fkt=0;
  }
  return rc;
}

int lab_disconnect_case(unsigned scenario)
{
  struct most_term *t=most_term_of_display(C,CHS_DISPLAY_HUD);
  struct observed got;
  uint16_t host=F->link.host_of[0];
  if (!t) return 1;
  if (scenario<5) {
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !t->lab_frame) return 2;
    stall_fkt=F_SWITCHVIS;
    F->link.send=defer_one;
    B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP);
    run(60);
    if (stall_fkt || !t->qn || pending.fkt!=F_SWITCHVIS || pending.d[1]!=3) return 3;
    if (scenario==0 || scenario==4) F->link.registered=0;
    if (scenario==1 || scenario==4) F->link.registry=0;
    if (scenario==2) F->link.host_of[0]=0;
    if (scenario==3 || scenario==4) F->link.attached=0;
    clear_log();
    run(60);
    if (t->qn || !t->lab_retired) return 4;
    F->link.registered=F->link.registry=F->link.attached=1;
    F->link.host_of[0]=host;
    fake_push(F,pending.src,pending.dst,pending.fb,pending.inst,pending.fkt,pending.op,pending.normal,pending.d,pending.n);
    run(1500);
    if (wrote_display()) return 5;
  } else if (scenario<12) {
    /* A reply of the right type but the wrong shape, handle or state must
       never unlock the upload. The last two cases are positive controls. */
    uint16_t expected=(scenario==6 || scenario==8 || scenario==11)?F_REMOVEALL:F_SETVIS;
    stall_fkt=expected;
    F->link.send=defer_one;
    if (present_for(first_card,W,H,0,0,&got,100)!=CHS_OK || got.uploads ||
        stall_fkt || pending.fkt!=expected || t->inf.answered || t->inf.fkt!=expected) return 6;
    if (scenario==5 || scenario==6) pending.d[1]^=8;
    if (scenario==7 || scenario==8) pending.n=1;
    if (scenario==9) pending.d[2]^=1;
    clear_log();
    fake_push(F,pending.src,pending.dst,pending.fb,pending.inst,pending.fkt,pending.op,pending.normal,pending.d,pending.n);
    run(250);
    if (!!promoted()!=(scenario>=10) || last.uploads!=(scenario>=10)) return 7;
    run(1200);
    if (!!t->lab_retired!=(scenario<10)) return 8;
  } else if (scenario<14) {
    uint8_t batch[10]={0,8,0x20,0xed,0,4,0,22,0,21};
    fault=HOLD_SURFACE;
    intercepted=0;
    F->link.send=intercept_switch;
    if (present_for(first_card,W,H,0,0,&got,200)!=CHS_OK || !intercepted || t->lab_frame) return 9;
    clear_log();
    F->link.batch_tx1=1;
    fake_push(F,host,F->link.self,MOST_FB_HUD,0,F_BATCH,
              scenario==12?MOST_OP_STATUS:MOST_OP_START_RA,1,batch,sizeof batch);
    run(1300);
    if (promoted() || count("20e:00030001") || !t->lab_retired) return 10;
  } else return 11;
  return 0;
}

int lab_close_pending(void)
{
  struct observed got;
  int ok;
  if (lab_new_link()) return 1;
  fault=HOLD_SURFACE;
  intercepted=0;
  F->link.send=intercept_switch;
  ok=present_for(first_card,W,H,0,0,&got,200)==CHS_OK && intercepted && !count("20e:00010003");
  clear_log();
  release_switch();
  lab_close();
  return ok && !promoted() && !count("20e:00030001") ? 0 : 2;
}

/* Exercise a reply after ownership, geometry or state changes. Start with a
   copy of the ready simulated display and a private, unpumped call queue. */
int lab_race_case(unsigned scenario)
{
  static struct most_call queue[MOST_QUEUE];
  static uint32_t pixels[N];
  struct most_ctx ctx=*(struct most_ctx *)C;
  static struct fake endpoint;
  struct most_term *t=most_term_of_display(&ctx,CHS_DISPLAY_HUD);
  struct chs_picture p;
  uint8_t area=CHS_AREA_MAP;
  unsigned i;
  if (!t || !term_idle(t) || t->bs.active) return 1;
  ctx.gen=*ctx.prof;
  ctx.prof=&ctx.gen;
  endpoint=*F;
  ctx.link=&endpoint.link;
  memset(queue,0,sizeof queue);
  t->q=queue;
  t->qh=0;
  t->bmp_out=t->bmp_clear_due=t->bmp_clear_again=0;
  t->swap_up=0;
  t->bmp_shown[area]=1;
  memset(&t->bs,0,sizeof t->bs);
  t->bs.f15=1; t->bs.fmt=1; t->bs.flags=2; t->bs.area=area;
  t->bs.segs=t->bs.taken=1;
  t->bs.start_ms=most_now(&ctx);
  t->bs.surf=21;
  t->lab_peer=t->host;
  t->lab_self=ctx.link->self;
  t->lab_wait=t->lab_retired=t->lab_visible=0;
  memset(&p,0,sizeof p); p.argb=pixels; p.w=W; p.h=H;
  switch (scenario) {
    case 0: t->bs.segs=2; break;
    case 1: t->bs.flags=0; break;
    case 2: ctx.prof=NULL; break;
    case 3: ctx.gen.family[0]='x'; break;
    case 4: t->disp=CHS_DISPLAY_CLUSTER; break;
    case 5: t->inst=2; break;
    case 6: t->bs.area=CHS_AREA_SIDE; break;
    case 7: t->map.frame=0; break;
    case 8: t->names.jv[0]=23; break;
    case 9: t->names.jv[1]=21; break;
    case 10: t->names.frame3=4; break;
    case 11: t->bmp_shown[area]=0; break;
    case 12: t->bmp_clear_due=(uint8_t)(area+1); break;
    case 13: t->factory_last=1; break;
    case 14: t->tx_state=TXS_FAILED; break;
    case 15: t->bs.surf=22; break;
    case 16: case 17: case 18: case 19:
      if (scenario==16) {p.x=1; p.w--;}
      if (scenario==17) {p.y=1; p.h--;}
      if (scenario==18) ctx.pref_col=32;
      if (scenario==19) ctx.pref_seg_max=64;
      if (draw_bitmap(&ctx,t,area,&p,NULL)!=(scenario==19?CHS_E_TOO_BIG:CHS_E_ARG)) return 2;
      return (t->qn || t->bs.active) ? 3 : 0;
    case 20: case 25:
      if (scenario==25) t->bs.f15=0; /* a different picture cannot replay on F15 */
      t->bs.len=128; t->bs.buf=(uint8_t *)pixels;
      draw_bitmap_again(&ctx,t,area);
      return (t->qn || t->bs.active) ? 4 : 0;
    case 21: case 22: case 23: case 24: case 30:
      t->swap_up=21;
      if (scenario==21) t->factory_last=1;
      if (scenario==22) t->map.frame=0;
      if (scenario==23) ctx.prof=NULL; /* selection disappeared during cleanup */
      if (scenario==24) { ctx.prof=NULL; t->bs.f15=0; t->bs.fmt=0; t->swap_up=0; } /* generic cleanup */
      if (scenario==30) t->bs.f15=0; /* a previous family's picture does not belong to F15 */
      draw_bitmap_clear(&ctx,t,area);
      if (t->swap_up || t->bmp_shown[area] || (scenario!=24 && t->qn)) return 5;
      break;
    case 26: case 31:
      if (scenario==26) ctx.gen.display[CHS_DISPLAY_HUD].area[area].bmp.c05_format=0x81;
      if (scenario==31) ctx.gen.family[0]='x'; /* neither reviewed 0x01 profile */
      if (draw_bitmap(&ctx,t,area,&p,NULL)!=CHS_E_UNSUPPORTED) return 9;
      break;
    case 27: /* a different family now has identical size, format and surface handles */
      ctx.prof=chs_profile_find("rr-nbt");
      t->bs.active=2;
      draw_step(&ctx,t);
      if (t->bs.active || t->swap_up || t->qn) return 10;
      break;
    case 28: case 29: case 32:
      t->bmp_shown[area]=0;
      t->bmp_clear_again=(uint8_t)(area+1);
      t->bmp_clear_ms=most_now(&ctx)-701;
      if (scenario==28) ctx.prof=chs_profile_find("rr-nbt");
      if (scenario==29) t->names.jv[0]=23;
      if (scenario==32) t->bs.f15=0;
      draw_step(&ctx,t);
      if (t->bmp_clear_again || t->qn) return 11;
      break;
    case 33: case 34: case 35: case 36: case 37: case 38:
      /* Check immediately before sending, independently of draw_step. */
      t->qn=1;
      queue[0].reserved=LAB_PAINT;
      queue[0].fkt=F_SWITCHVIS;
      if (scenario==33) ctx.link->registry=0;
      if (scenario==34) ctx.link->self++;
      if (scenario==35) t->host++;
      if (scenario==36) ctx.link->host_of[0]++;
      if (scenario==37) t->cover_ms=g_now;
      if (scenario==38) {
        ctx.gen.display[CHS_DISPLAY_HUD].area[CHS_AREA_SIDE].bmp=ctx.gen.display[CHS_DISPLAY_HUD].area[area].bmp;
        t->bmp_shown[CHS_AREA_SIDE]=1;
      }
      clear_log();
      term_pump(&ctx,t);
      return (wrote_display() || t->qn || t->bmp_shown[area]) ? 12 : 0;
    case 39: case 40:
      if (scenario==39) t->qn=1;
      if (scenario==40) t->cover_ms=g_now;
      return draw_bitmap(&ctx,t,area,&p,NULL)==CHS_E_BUSY ? 0 : 13;
    case 41:
      draw_bitmap_clear(&ctx,t,CHS_AREA_SIDE);
      return (!t->bmp_shown[area] || t->qn) ? 14 : 0;
    case 42:
      t->side_shown=1;
      t->lab_frame=1;
      t->swap_up=21;
      draw_bitmap_clear(&ctx,t,area);
      return t->bmp_shown[area] || t->qn || t->lab_frame ? 15 : 0;
    case 43:
      /* Keep unrelated calls in order, even across a ring wrap. */
      t->qh=MOST_QUEUE-1;
      t->qn=4;
      queue[MOST_QUEUE-1].fkt=F_HUDSEL;
      queue[0].reserved=LAB_PAINT;
      queue[1].fkt=F_CREATE;
      queue[2].reserved=LAB_ERASE;
      term_cancel_lab(t);
      return t->qn==2 && queue[MOST_QUEUE-1].fkt==F_HUDSEL && queue[0].fkt==F_CREATE ? 0 : 17;
    case 44:
      t->qn=1;
      queue[0].reserved=LAB_PAINT;
      term_cancel_lab(t);
      return (t->qn || t->lab_retired) ? 18 : 0;
    case 45: case 46:
      t->bs.active=2;
      if (scenario==45) t->bs.taken=0;
      if (scenario==46) t->bs.lost=1;
      draw_step(&ctx,t);
      return t->bs.active || t->swap_up || t->qn ? 19 : 0;
    case 47:
      t->qn=1;
      queue[0].reserved=LAB_PAINT;
      queue[0].fkt=F_SWITCHVIS;
      t->bs.start_ms-=1200;
      clear_log();
      term_pump(&ctx,t);
      return (t->bmp_shown[area] || promoted() || !t->lab_retired) ? 20 : 0;
    case 48: case 49: case 50: case 51:
      if (scenario==48) t->swap_up=42;
      if (scenario==49) ctx.gen.display[CHS_DISPLAY_HUD].area[area].bmp.surface=42;
      if (scenario==50) t->shown=1;
      if (scenario==51) t->have_d=1;
      if (draw_lab_current(&ctx,t)) return 21;
      if (draw_bitmap(&ctx,t,area,&p,NULL)!=(scenario<50 ? CHS_E_UNSUPPORTED : CHS_E_BUSY)) return 22;
      return (t->qn || t->bs.active) ? 23 : 0;
    case 52: case 53: case 54: case 55: {
      static const uint16_t conflict[]={1,3,21,22};
      t->map.bar=0; /* no learned bar, use the currently selected profile */
      ctx.gen.display[CHS_DISPLAY_HUD].handles.bar[0]=conflict[scenario-52];
      if (most_bar_handle(&ctx,t)!=conflict[scenario-52] || draw_lab_current(&ctx,t)) return 24;
      if (draw_bitmap(&ctx,t,area,&p,NULL)!=CHS_E_UNSUPPORTED) return 25;
      return (t->qn || t->bs.active) ? 26 : 0;
    }
    default: return 6;
  }
  if (scenario < 16) {
    t->bs.active=2;
    draw_step(&ctx,t);
    if (t->bs.active || t->swap_up) return 7;
  }
  for (i=0;i<t->qn;i++)
    if (queue[i].fkt==F_SWITCHVIS || queue[i].fkt==F_BITMAP) return 8;
  return 0;
}
void lab_close(void){close_be();}

/* Exercise unmodified upstream 0x01 handling separately, after the F15 session.
   RR uses the row-based encoder, a single size-header removal and image ID 0. */
int lab_rr_nbt(void)
{
  static uint32_t pixels[N];
  static uint8_t expected[24576];
  struct chs_picture p={0};
  struct observed got;
  int n,ok;
  pixels[0]=0xff122334u;
  pixels[W-1]=pixels[W]=0xffab5c2du;
  p.argb=pixels; p.w=W; p.h=H;
  n=chs_c05_rle32(&p,expected,sizeof expected,NULL);
  if (n<=4 || (n&7) || expected[0]!=1 || expected[1]!=30 || expected[2] || expected[3]!=150) return 1;
  g_np=0;
  set_pref("family","rr-nbt");
  cluster(0x0101,0);
  F->link.send=capture;
  if (open_be()!=CHS_OK) return 2;
  run(500);
  ok=lab_present(pixels,W-1,H,0,0,&got)==CHS_E_TOO_BIG && !got.uploads &&
     lab_present(pixels,W,H,0,0,&got)==CHS_OK && got.uploads==1 &&
     !got.bad_geometry && !got.bad_destination && got.surface==21 &&
     got.encoding==1 && got.image_id==0 && got.nfragments==1 &&
     got.bytes==(unsigned)n && !memcmp(got.payload,expected+4,n-4) &&
     !memcmp(got.payload+n-4,"\0\0\0\0",4);
  close_be();
  return ok ? 0 : 3;
}
int lab_reference(const uint32_t *pixels,uint8_t *out,int bytes)
{
  static struct bmp b;
  int n;
  b.w=W;b.h=H;
  memcpy(b.px,pixels,N*sizeof(uint32_t));
  g_bmp_rowsplit=0; g_bmp_fmt=BMPF_ABGR32;
  n=bmp_rle32(&b,out,bytes);
  return n;
}
int lab_encode(const uint32_t *pixels,uint8_t *out,unsigned max)
{
  struct chs_picture p;
  memset(&p,0,sizeof p);p.w=W;p.h=H;p.argb=pixels;
  return chs_f15_rle32(&p,out,max);
}
int lab_negative_cases(void)
{
  static uint32_t pixels[N];
  struct chs_picture p;
  struct chs_limit lim;
  struct observed got;
  unsigned j;
  int r;
  const struct chs_profile *p0=chs_profile_find("bmw-6wa");
  const struct chs_profile *p1=chs_profile_find("bmw-f15-6wa");
  if (!validate_observer()) return -1;
  if(!p0 || !p1 || p0==p1 || p0->display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].bmp.supported) return 1;
  if(p0->display[CHS_DISPLAY_HUD].handles.buf_a!=5 || p0->display[CHS_DISPLAY_HUD].handles.buf_b!=6) return 2;
  if(p1->display[CHS_DISPLAY_HUD].handles.buf_a!=4 || p1->display[CHS_DISPLAY_HUD].handles.buf_b!=5) return 3;
  if(!lab_present(pixels,284,H,0,0,&got) || got.uploads) return 4;
  if(!lab_present(pixels,288,H,0,0,&got) || got.uploads) return 5;
  if(!lab_present(pixels,W,H-1,0,0,&got) || got.uploads) return 6;
  if(!lab_present(pixels,W,H,1,0,&got) || got.uploads) return 7;
  if(!lab_present(pixels,W,H,0,-1,&got) || got.uploads) return 8;
  memset(&p,0,sizeof p);p.argb=pixels;p.w=W;p.h=H;
  if(B->show_bitmap(C,CHS_DISPLAY_CLUSTER,CHS_AREA_MAP,&p,&lim)==CHS_OK) return 9;
  if(B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_SIDE,&p,&lim)==CHS_OK) return 10;
  {
    struct most_term *hud=most_term_of_display(C,CHS_DISPLAY_HUD);
    uint16_t old;
    int result;
    if(!hud) return 17;
    old=hud->names.jv[0];
    hud->names.jv[0]=23; /* unexpected geometry after the probe */
    result=B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,&lim);
    hud->names.jv[0]=old;
    if(result!=CHS_E_UNSUPPORTED) return 16;
  }
  p.slot=1;
  if(B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,&lim)==CHS_OK) return 13;
  p.slot=0;p.flags=CHS_BMP_EXTENDED;
  if(B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,&lim)==CHS_OK) return 14;
  p.flags=0;p.colours=32;
  if(B->show_bitmap(C,CHS_DISPLAY_HUD,CHS_AREA_MAP,&p,&lim)==CHS_OK) return 15;
  p.colours=0;
  {
    uint8_t bytes[12];
    const uint32_t *saved=p.argb;
    if(chs_f15_rle32(NULL,bytes,sizeof bytes) || chs_f15_rle32(&p,NULL,1)) return 18;
    p.argb=NULL;
    if(chs_f15_rle32(&p,bytes,sizeof bytes)) return 19;
    p.argb=(const uint32_t*)((const uint8_t*)saved+1);
    if(chs_f15_rle32(&p,bytes,sizeof bytes)) return 20;
    p.argb=saved; p.x=1;
    if(chs_f15_rle32(&p,bytes,sizeof bytes)) return 21;
    p.x=0; p.y=1;
    if(chs_f15_rle32(&p,bytes,sizeof bytes)) return 22;
    p.y=0; p.w--;
    if(chs_f15_rle32(&p,bytes,sizeof bytes)) return 23;
    p.w++; p.h--;
    if(chs_f15_rle32(&p,bytes,sizeof bytes)) return 24;
    p.h++; p.stride=W*4;
    if(chs_f15_rle32(&p,NULL,0)>=0) return 25;
  }
  p.stride=W*4-4;
  if(chs_f15_rle32(&p,0,0)!=0) return 11;
  for(j=0;j<N;j++) pixels[j]=0xff000000u | ((j*2654435761u)&0xffffffu);
  r=lab_present(pixels,W,H,0,0,&got);
  if(r!=CHS_E_TOO_BIG||got.uploads) return 12;
  return 0;
}
