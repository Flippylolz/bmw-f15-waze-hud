/* Compile as C99 and as C++98. All observations here are artificial. */
#include "f15_receiver_writer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(test) do { ++checks; if (!(test)) { \
  fprintf(stderr,"Writer line %d failed: %s\n",__LINE__,#test); exit(1); } } while (0)

#define SESSION (((uint64_t)0x83a1b2c3u<<32) | 0xd4e5f607u)
#define BASE (((uint64_t)0x11223344u<<32) | 0x55667788u)
#define NOW (BASE+15)
static const f15_rx_route route={{SESSION,BASE,111},F15_RX_WAZE,1};
static const f15_rx_screen screen={{SESSION,BASE+3,111},1,2,1,1,1,1,288,150,286,150,0,0};
static const f15_rx_frame frame={{SESSION,BASE+1,111},1,64800};
static const uint8_t expected[]={1,1,1,1,1,0x20,0,0x96,1,0x1e,0,0x96,0,0,0,0};
static const uint8_t none[44]={0};
static f15_rx_prefix out;

static void verify(uint8_t kind,uint8_t flag,uint8_t stamp,uint8_t a,uint8_t b,uint8_t c,
                   const uint8_t *body) {
  const uint8_t header[]={0x46,0x31,0x35,1,kind,flag,0,0x6f,
    0x83,0xa1,0xb2,0xc3,0xd4,0xe5,0xf6,0x07,0x11,0x22,0x33,0x44,0x55,0x66,0x77,stamp,
    0,a,b,c};
  uint8_t assembled[44];
  size_t offset=0;
  CHECK(out.size==(body ? 44u : 28u));
  /* Deliberately split a tag, length and observation across writes. */
  while (offset<out.size) {
    size_t take=out.size-offset;
    if (take>5) take=5;
    CHECK(f15_rx_fresh(NOW,out.oldest_ms));
    memcpy(assembled+offset,out.data+offset,take);
    offset+=take;
  }
  CHECK(!memcmp(assembled,header,28));
  if (body) CHECK(!memcmp(assembled+28,body,16));
  else CHECK(!memcmp(out.data+28,none,16));
}

static void records(void) {
  f15_rx_frame access=frame;
  f15_rx_screen changed=screen;
  f15_rx_route recent=route;
  const uint8_t measured[]={1,4,0,2,0,0xf8,0,0x74,0xff,0xff,0,1,0x80,0,0x7f,0xff};
  CHECK(f15_rx_open(&out,NOW,&route,F15_RX_NORMAL,F15_RX_I420));
  verify(1,1,0x88,0,0,0,0);
  CHECK(f15_rx_open(&out,NOW,&route,F15_RX_FULL,F15_RX_I420));
  verify(1,2,0x88,0,0,0,0);
  CHECK(f15_rx_open(&out,NOW,&route,F15_RX_NORMAL,F15_RX_ANNEXB));
  verify(1,3,0x88,0,0,0,0);
  CHECK(f15_rx_open(&out,NOW,&route,F15_RX_FULL,F15_RX_ANNEXB));
  verify(1,4,0x88,0,0,0,0);
  CHECK(f15_rx_observe(&out,NOW,&route,&screen) && out.oldest_ms==BASE);
  verify(2,2,0x88,0,0,16,expected);
  recent.observed.ms=BASE+4;
  changed.mode=1; changed.view=4; changed.dark=0; changed.destination=2;
  changed.input_w=248; changed.input_h=116; changed.output_w=65535; changed.output_h=1;
  changed.x=-32768; changed.y=32767;
  CHECK(f15_rx_observe(&out,NOW,&recent,&changed) && out.oldest_ms==BASE+3);
  verify(2,1,0x8b,0,0,16,measured); /* faithfully report an unsupported layout */
  CHECK(f15_rx_i420(&out,NOW,&route,&frame) && out.oldest_ms==BASE);
  verify(3,1,0x89,0,0xfd,0x20,0); /* newer picture retains its capture timestamp */
  CHECK(f15_rx_fresh(BASE+1199,out.oldest_ms));
  CHECK(!f15_rx_fresh(BASE+1200,out.oldest_ms));
  access.bytes=0x10203;
  CHECK(f15_rx_annexb(&out,NOW,&recent,&access) && out.oldest_ms==BASE+1);
  verify(3,1,0x89,1,2,3,0);
  access.bytes=4;
  CHECK(f15_rx_annexb(&out,NOW,&route,&access));
  verify(3,1,0x89,0,0,4,0);
  access.bytes=1u<<20;
  CHECK(f15_rx_annexb(&out,NOW,&route,&access));
  verify(3,1,0x89,0x10,0,0,0);
  CHECK(f15_rx_end(&out,NOW,&recent.observed));
  verify(4,0,0x8c,0,0,0,0);
  CHECK(f15_rx_factory(&out,NOW,&recent.observed));
  verify(5,0,0x8c,0,0,0,0);
  CHECK(f15_rx_yield(&out,NOW,&recent.observed));
  verify(6,0,0x8c,0,0,0,0);
}

/* Every failed construction must erase a previously sendable observation. */
#define REJECT(call) do { \
  CHECK(f15_rx_observe(&out,NOW,&route,&screen)); \
  CHECK(!(call)); \
  CHECK(!out.size && !out.oldest_ms && !memcmp(out.data,none,44)); \
} while (0)

static void failures(void) {
  const f15_rx_sample invalid={SESSION,NOW+1,111};
  const f15_rx_route stale={{SESSION,NOW-1200,111},1,1};
  const f15_rx_route wrong_app={{SESSION,BASE,111},257,1};
  const f15_rx_route inactive={{SESSION,BASE,111},1,0};
  CHECK(!f15_rx_open(0,NOW,&route,1,1));
  CHECK(!f15_rx_end(0,NOW,&route.observed));
  CHECK(!f15_rx_fresh(NOW,0) && !f15_rx_fresh(NOW,NOW+1));
  CHECK(f15_rx_fresh(~(uint64_t)0,~(uint64_t)0));
  REJECT(f15_rx_open(&out,NOW,0,1,1));
  REJECT(f15_rx_open(&out,NOW,&wrong_app,1,1));
  REJECT(f15_rx_open(&out,NOW,&inactive,1,1));
  REJECT(f15_rx_open(&out,NOW,&stale,1,1));
  REJECT(f15_rx_open(&out,NOW,&route,257,1));
  REJECT(f15_rx_open(&out,NOW,&route,2,0));
  REJECT(f15_rx_observe(&out,NOW,&wrong_app,&screen));
  REJECT(f15_rx_observe(&out,NOW,&route,0));
#define BAD_SCREEN(field,value) do { f15_rx_screen bad=screen; bad.field=(value); \
  REJECT(f15_rx_observe(&out,NOW,&route,&bad)); } while (0)
  BAD_SCREEN(observed.session,0); BAD_SCREEN(observed.session,SESSION+1);
  BAD_SCREEN(observed.stream,111+65536); BAD_SCREEN(observed.ms,NOW+1);
  BAD_SCREEN(confirmed,2); BAD_SCREEN(mode,0); BAD_SCREEN(feed,257);
  BAD_SCREEN(view,256); BAD_SCREEN(dark,256); BAD_SCREEN(destination,256);
  BAD_SCREEN(input_w,0); BAD_SCREEN(input_h,65536); BAD_SCREEN(output_w,0); BAD_SCREEN(output_h,65536);
  BAD_SCREEN(x,-32769); BAD_SCREEN(y,32768);
  REJECT(f15_rx_i420(&out,NOW,&inactive,&frame));
  REJECT(f15_rx_annexb(&out,NOW,&route,0));
#define BAD_FRAME(field,value,fn) do { f15_rx_frame bad=frame; bad.field=(value); \
  REJECT(fn(&out,NOW,&route,&bad)); } while (0)
  BAD_FRAME(captured.ms,NOW-1200,f15_rx_i420); BAD_FRAME(captured.stream,0,f15_rx_i420);
  BAD_FRAME(captured.session,SESSION+1,f15_rx_annexb); BAD_FRAME(feed,0,f15_rx_annexb);
  BAD_FRAME(bytes,64799,f15_rx_i420); BAD_FRAME(bytes,64801,f15_rx_i420);
  BAD_FRAME(bytes,0,f15_rx_annexb); BAD_FRAME(bytes,3,f15_rx_annexb);
  BAD_FRAME(bytes,(1u<<20)+1,f15_rx_annexb); BAD_FRAME(bytes,(size_t)-1,f15_rx_annexb);
  REJECT(f15_rx_end(&out,NOW,0));
  REJECT(f15_rx_factory(&out,NOW,&invalid));
  REJECT(f15_rx_yield(&out,NOW,&stale.observed));
}

int main(void) {
  records();
  failures();
  printf("Receiver writer: %u checks, byte-accurate records and rejected stale evidence.\n",checks);
  return 0;
}
