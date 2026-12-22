/* Version 1 record prefixes for the local receiver. C99 or C++98. */
#ifndef F15_RECEIVER_WRITER_H
#define F15_RECEIVER_WRITER_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { F15_RX_HEADER=28, F15_RX_OBSERVATION=44, F15_RX_MAX_AGE_MS=1200 };
enum { F15_RX_WAZE=1, F15_RX_SECONDARY=1, F15_RX_STREAM=111 };
enum { F15_RX_NORMAL=1, F15_RX_FULL=2 };
enum { F15_RX_I420=1, F15_RX_ANNEXB=2 };

/* All times use the same local CLOCK_MONOTONIC millisecond epoch. */
typedef struct {
  uint64_t session, ms;
  uint32_t stream;
} f15_rx_sample;

typedef struct {
  f15_rx_sample observed;
  uint32_t app, guiding; /* explicit F15_RX_WAZE and 1 while guiding */
} f15_rx_route;

/* Independent readback. Never copy a requested plan into these fields. */
typedef struct {
  f15_rx_sample observed;
  uint32_t confirmed, mode, feed, view, dark, destination;
  uint32_t input_w, input_h, output_w, output_h;
  int32_t x, y;
} f15_rx_screen;

typedef struct {
  f15_rx_sample captured;
  uint32_t feed;
  size_t bytes; /* original packed I420 picture or one Annex B access unit */
} f15_rx_frame;

/* Send exactly size bytes from data. A picture's original payload follows
   the 28-byte header. Keep both immutable across partial writes. */
typedef struct {
  uint8_t data[F15_RX_OBSERVATION];
  size_t size;
  uint64_t oldest_ms;
} f15_rx_prefix;

/* Check the oldest evidence before every write, including a partial payload. */
#ifndef __cplusplus
static
#endif
inline int f15_rx_fresh(uint64_t now_ms,uint64_t source_ms) {
  return source_ms && source_ms<=now_ms && now_ms-source_ms<F15_RX_MAX_AGE_MS;
}

/* Return 1 only for a complete prefix. Failure clears the supplied output.
   All input objects must be separate from the output. */
int f15_rx_open(f15_rx_prefix *,uint64_t now_ms,const f15_rx_route *,uint32_t mode,uint32_t format);
int f15_rx_observe(f15_rx_prefix *,uint64_t now_ms,const f15_rx_route *,const f15_rx_screen *);
int f15_rx_i420(f15_rx_prefix *,uint64_t now_ms,const f15_rx_route *,const f15_rx_frame *);
int f15_rx_annexb(f15_rx_prefix *,uint64_t now_ms,const f15_rx_route *,const f15_rx_frame *);
int f15_rx_end(f15_rx_prefix *,uint64_t now_ms,const f15_rx_sample *event);
int f15_rx_factory(f15_rx_prefix *,uint64_t now_ms,const f15_rx_sample *event);
int f15_rx_yield(f15_rx_prefix *,uint64_t now_ms,const f15_rx_sample *event);

#ifdef __cplusplus
}
#endif
#endif
