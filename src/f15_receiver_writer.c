/* Pure encoder for dedicated local pipes. No I/O, clock access or allocation. */
#include "f15_receiver_writer.h"

static void put(uint8_t *dst,unsigned count,uint64_t value) {
  while (count) {
    dst[--count]=(uint8_t)value;
    value>>=8;
  }
}

static int clear(f15_rx_prefix *out) {
  if (!out) return 0;
  *out=(f15_rx_prefix){{0},0,0};
  return 1;
}

static int valid(uint64_t now,const f15_rx_sample *s) {
  return s->session && s->stream==F15_RX_STREAM && f15_rx_fresh(now,s->ms);
}

static int active(f15_rx_prefix *out,uint64_t now,const f15_rx_route *r) {
  return clear(out) && r && r->app==F15_RX_WAZE && r->guiding==1 && valid(now,&r->observed);
}

static int mode_ok(uint32_t mode) {
  return mode==F15_RX_NORMAL || mode==F15_RX_FULL;
}

static int header(f15_rx_prefix *out,const f15_rx_sample *s,uint8_t type,
                  uint8_t flag,uint32_t length,uint64_t other_ms) {
  uint8_t *p=out->data;
  p[0]='F'; p[1]='1'; p[2]='5'; p[3]=1; p[4]=type; p[5]=flag;
  put(p+6,2,s->stream);
  put(p+8,8,s->session);
  out->oldest_ms=s->ms<other_ms ? s->ms : other_ms;
  /* Only an observation joins two timestamps. A picture keeps capture time. */
  put(p+16,8,type==2 ? out->oldest_ms : s->ms);
  put(p+24,4,length);
  out->size=F15_RX_HEADER;
  return 1;
}

int f15_rx_open(f15_rx_prefix *out,uint64_t now,const f15_rx_route *r,uint32_t mode,uint32_t format) {
  if (!active(out,now,r) || !mode_ok(mode) ||
      (format!=F15_RX_I420 && format!=F15_RX_ANNEXB)) return 0;
  return header(out,&r->observed,1,(uint8_t)(mode+2*(format-1)),0,r->observed.ms);
}

static int dimension(uint32_t value) {
  return value && value<=UINT16_MAX;
}

static int offset(int32_t value) {
  return value>=INT16_MIN && value<=INT16_MAX;
}

int f15_rx_observe(f15_rx_prefix *out,uint64_t now,const f15_rx_route *r,const f15_rx_screen *s) {
  if (!active(out,now,r) || !s || s->confirmed!=1 || !valid(now,&s->observed) ||
      s->observed.session!=r->observed.session || !mode_ok(s->mode) ||
      s->feed!=F15_RX_SECONDARY || (s->view|s->dark|s->destination)>UINT8_MAX ||
      !dimension(s->input_w) || !dimension(s->input_h) ||
      !dimension(s->output_w) || !dimension(s->output_h) || !offset(s->x) || !offset(s->y)) return 0;
  /* Preserve the measured layout. The receiver decides if it is supported. */
  uint8_t *p=out->data+F15_RX_HEADER;
  p[0]=(uint8_t)s->feed; p[1]=(uint8_t)s->view; p[2]=(uint8_t)s->dark; p[3]=(uint8_t)s->destination;
  put(p+4,2,s->input_w); put(p+6,2,s->input_h);
  put(p+8,2,s->output_w); put(p+10,2,s->output_h);
  put(p+12,2,(uint16_t)s->x); put(p+14,2,(uint16_t)s->y);
  header(out,&s->observed,2,(uint8_t)s->mode,16,r->observed.ms);
  out->size=F15_RX_OBSERVATION;
  return 1;
}

static int frame(f15_rx_prefix *out,uint64_t now,const f15_rx_route *r,const f15_rx_frame *f,
                 size_t low,size_t high) {
  if (!active(out,now,r) || !f || !valid(now,&f->captured) ||
      f->captured.session!=r->observed.session || f->feed!=F15_RX_SECONDARY ||
      f->bytes<low || f->bytes>high) return 0;
  return header(out,&f->captured,3,(uint8_t)f->feed,(uint32_t)f->bytes,r->observed.ms);
}

int f15_rx_i420(f15_rx_prefix *out,uint64_t now,const f15_rx_route *r,const f15_rx_frame *f) {
  return frame(out,now,r,f,64800,64800);
}
int f15_rx_annexb(f15_rx_prefix *out,uint64_t now,const f15_rx_route *r,const f15_rx_frame *f) {
  return frame(out,now,r,f,4,1u<<20);
}

static int stop(f15_rx_prefix *out,uint64_t now,const f15_rx_sample *s,uint8_t type) {
  if (!clear(out) || !s || !valid(now,s)) return 0;
  return header(out,s,type,0,0,s->ms);
}
int f15_rx_end(f15_rx_prefix *out,uint64_t now,const f15_rx_sample *s) {
  return stop(out,now,s,4);
}
int f15_rx_factory(f15_rx_prefix *out,uint64_t now,const f15_rx_sample *s) {
  return stop(out,now,s,5);
}
int f15_rx_yield(f15_rx_prefix *out,uint64_t now,const f15_rx_sample *s) {
  return stop(out,now,s,6);
}
