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
enum { W=286, H=150, N=W*H };
static int capture(struct most_link *l, uint16_t dst, uint8_t fb, uint8_t inst,
                   uint16_t func, uint8_t op, const uint8_t *d, uint32_t n, uint8_t tx)
{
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
  set_pref("family","bmw-f15-6wa");
  cluster(0x0101,0);
  F->link.send=capture;
  fake_size(F,21,W,H);
  fake_size(F,22,W,H);
  if(open_be()!=CHS_OK) return 3;
  run(500);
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
int lab_present(const uint32_t *px,unsigned w,unsigned h,int x,int y,struct observed *o)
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
  run(600);
  sent=strstr(LOG,"c05:");
  shown=strstr(LOG,last.surface==21?"20e:00160015":"20e:00150016");
  last.switched=shown!=NULL;
  last.bad_order=(!sent||!shown||sent>=shown);
  if (getenv("F15_TEST_VERBOSE") && rc==0) fprintf(stderr,"%.520s\n",LOG);
  if(o)*o=last;
  return rc;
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
/* Each scenario starts with the same card on surface 21. A failed stage
   must leave it there. The final scenario cancels and cleans up both slots. */
int lab_ack_case(unsigned scenario)
{
  static uint32_t pixels[N];
  struct observed got;
  uint8_t ack[4]={0,22,0,1};
  unsigned len=4;
  pixels[W*35+40]=0xffffffffu;
  F->silent_c05=1;
  if (scenario==0) ack[1]=21;
  if (scenario==7) {
    F->silent_c05=0;
    F->refuse_fkt=F_BITMAP;
    F->refuse_n=0xff;
  }
  if (lab_present(pixels,W,H,0,0,&got)!=CHS_OK || got.uploads!=1) return 1;
  if (got.surface!=ack[1] || count("20e:00160015") || count("20e:00150016")) return 2;
  switch(scenario) {
    case 0: break;                       /* correct, delayed positive result */
    case 1: ack[1]=21; break;            /* wrong target */
    case 2: ack[2]=1; break;             /* nonzero status */
    case 3: ack[3]=2; break;             /* wrong segment */
    case 4: len=2; break;                /* incomplete */
    case 5: run(660); break;             /* expired */
    case 6: case 7: break;               /* missing, refused */
    case 8: break;                       /* wrong synthetic sender */
    case 9: B->clear(C,CHS_DISPLAY_HUD,CHS_AREA_MAP); break;
    case 10: ack[0]=1; break;            /* wrong high byte of the surface */
    default: return 3;
  }
  if (scenario!=6 && scenario!=7)
    fake_push(F,(uint16_t)(F->link.host_of[0]+(scenario==8)),F->link.self,MOST_FB_HUD,0,F_BITMAP,MOST_OP_RESULTACK,1,ack,len);
  run(1800);
  F->silent_c05=0;
  F->refuse_n=0;
  if (last.uploads!=1 || count("20e:00150016")) return 4;
  if (scenario==0) {
    if (count("20e:00160015")!=1 || count("20e:00010003")!=1) return 5;
  } else if (count("20e:00160015") || count("20e:00010003")) return 6;
  if (scenario==9 && (!count("220:0015") || !count("220:0016"))) return 7;
  return 0;
}
/* Exercise a reply after ownership, geometry or state changes. Start with a
   copy of the ready simulated display and a private, unpumped call queue. */
int lab_race_case(unsigned scenario)
{
  static struct most_call queue[MOST_QUEUE];
  static uint32_t pixels[N];
  struct most_ctx ctx=*(struct most_ctx *)C;
  struct most_term *t=most_term_of_display(&ctx,CHS_DISPLAY_HUD);
  struct chs_picture p;
  uint8_t area=CHS_AREA_MAP;
  unsigned i;
  if (!t || !term_idle(t) || t->bs.active) return 1;
  ctx.gen=*ctx.prof;
  ctx.prof=&ctx.gen;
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
