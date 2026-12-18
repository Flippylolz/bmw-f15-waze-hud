/* C99 / C++98 interface to one serial bench session. See docs/CARPLAY_HOST.md. */
#ifndef F15_CARPLAY_HOST_H
#define F15_CARPLAY_HOST_H
#include <stddef.h>
#include <stdint.h>
#include "clusterhud.h"
#include "f15_rescue.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { F15_CP_ABI=1, F15_CP_BYTES=416*1024, F15_CP_STREAM=111 };
enum { F15_CP_WAZE_NORMAL=1, F15_CP_WAZE_FULL=2 };
enum { F15_CP_INACTIVE=0, F15_CP_WAZE_ACTIVE=1 };
enum { F15_CP_SECONDARY=1, F15_CP_TOP_ALIGNED=1 };
enum { F15_CP_MISSING=0, F15_CP_PENDING=1, F15_CP_CONFIRMED=2 };
enum {
  F15_CP_IGNORED=0, F15_CP_WAITING, F15_CP_BUSY, F15_CP_SENT, F15_CP_CLEARED,
  F15_CP_REJECTED, F15_CP_YIELDED, F15_CP_ENDED, F15_CP_NEGOTIATING, F15_CP_READY
};

typedef struct {
  uint32_t phone_w, phone_h, output_w, output_h;
  int32_t x, y;
} f15_cp_layout;

typedef struct {
  uint64_t session;
  uint32_t stream, mode, dark, destination;
  f15_cp_layout layout;
  const char *url;
} f15_cp_plan;

/* Observations from the provider. Never fill from the requested plan. */
typedef struct {
  uint64_t session, observed_ms;
  uint32_t stream, mode, dark, destination, feed, view;
  f15_cp_layout layout;
} f15_cp_receipt;

/* I420. Each byte count starts at its plane pointer and includes row padding. */
typedef struct {
  const uint8_t *y, *u, *v;
  int32_t w, h, ys, uvs;
  size_t y_bytes, u_bytes, v_bytes;
} f15_cp_picture;

typedef struct {
  uint64_t session, captured_ms;
  uint32_t stream, feed;
  int32_t status; /* 1 picture, 0 need more data, -1 decode failure */
  f15_cp_picture picture;
} f15_cp_frame;

typedef struct {
  uint64_t session, captured_ms;
  uint32_t stream, feed;
  const uint8_t *data;
  size_t bytes;
} f15_cp_packet;

/* Dedicated client. Signatures match the public clusterhud functions. */
typedef struct {
  chs_t *(*open)(const char *, uint32_t);
  void (*close)(chs_t *);
  int (*poll)(chs_t *, struct chs_event *);
  int (*caps)(chs_t *, struct chs_caps *);
  int (*probe)(chs_t *, uint8_t, uint8_t, struct chs_bitmap_info *);
  int (*claim)(chs_t *, uint8_t, uint8_t, uint8_t, uint32_t);
  int (*release)(chs_t *, uint8_t, uint8_t);
  int (*bitmap)(chs_t *, uint8_t, uint8_t, const struct chs_bitmap *);
} f15_cp_hud;

/* Supply all three for Annex B or none for decoded frames. open receives
   config.context. decode and close receive the handle returned by open.
   The picture must remain readable until the next decode or close. */
typedef struct {
  void *(*open)(void *);
  void (*close)(void *);
  int (*decode)(void *, const uint8_t *, unsigned, f15_cp_picture *);
} f15_cp_decoder;

typedef struct {
  uint32_t abi, size, mode, selected;
  uint64_t session;
  f15_cp_hud hud;
  void *context;
  int (*begin)(void *, const f15_cp_plan *); /* return exactly 1 on success */
  void (*end)(void *, uint64_t session);
  void (*keyframe)(void *, uint64_t session); /* optional */
  int (*readback)(void *, uint64_t now_ms, f15_cp_receipt *); /* MISSING, PENDING, CONFIRMED */
  f15_cp_decoder decoder;
  f15_rescue rescue; /* optional */
} f15_cp_config;

#ifndef __cplusplus
static
#endif
inline f15_cp_config f15_cp_config_init(void) {
  const f15_cp_config denied={F15_CP_ABI,sizeof(f15_cp_config),0,0,0,
      {0,0,0,0,0,0,0,0},0,0,0,0,0,{0,0,0},{0,0}};
  return denied;
}

/* Place at a fixed address in static or heap storage. Never move or copy
   an open host. Initialize with F15_CP_INIT before first open. */
typedef struct {
  void *instance;
  union {
    unsigned char bytes[F15_CP_BYTES];
    uint64_t alignment;
    void (*function_alignment)(void);
  } storage;
} f15_cp_host;
#define F15_CP_INIT {0, {{0}}}

/* Synchronous. All calls on a host must be serialized. A null sample is a
   timer tick. Only current Waze route evidence permits continued delivery. */
int f15_cp_open(f15_cp_host *, const f15_cp_config *);
uint32_t f15_cp_step(f15_cp_host *, uint64_t now_ms, uint32_t route, const f15_cp_frame *);
uint32_t f15_cp_unit(f15_cp_host *, uint64_t now_ms, uint32_t route, const f15_cp_packet *);
int f15_cp_active(f15_cp_host *);
int f15_cp_incident(f15_cp_host *, f15_incident *out, uint32_t *saved);
int f15_cp_close(f15_cp_host *);

#ifdef __cplusplus
}
#endif
#endif
