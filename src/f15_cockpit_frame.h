/* Single-caller offline picture buffers. See docs/CLIP_ABI.md. */
#ifndef F15_COCKPIT_FRAME_H
#define F15_COCKPIT_FRAME_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
  F15_CLIP_BYTES=288*150*3/2, F15_CLIP_LIMIT=600,
  F15_SOURCE_RGBA_BYTES=288*150*4, F15_HUD_RGBA_BYTES=286*150*4
};
enum { F15_CLIP_INVALID=0, F15_CLIP_VISIBLE=1, F15_CLIP_CLEAR=2, F15_CLIP_OVERSIZE=3 };

/* Validate the entire file length before seeking. Zero means invalid. */
static inline uint32_t f15_clip_frames(uint64_t bytes) {
  if (bytes>F15_CLIP_LIMIT*F15_CLIP_BYTES || bytes%F15_CLIP_BYTES) return 0;
  return (uint32_t)(bytes/F15_CLIP_BYTES);
}

/* Obtain a fresh buffer for every frame. Write exactly F15_CLIP_BYTES to it. */
uint8_t* cockpit_clip_input(void);
uint32_t cockpit_process_clip_frame(uint32_t size);
const uint8_t* cockpit_clip_source(void); /* visible or clear */
const uint8_t* cockpit_clip_hud(void);    /* visible only */

/* Existing decoded PNG entry points. Both modes share one working area. */
uint8_t* cockpit_frame_input(void);
const uint8_t* cockpit_process_frame(uint32_t size);
void cockpit_drop_frame(void);

#ifdef __cplusplus
}
#endif
#endif
