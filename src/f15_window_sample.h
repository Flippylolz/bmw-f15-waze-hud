/* Mac visual review only. No stream creation, I/O or vehicle authority. */
#ifndef F15_WINDOW_SAMPLE_H
#define F15_WINDOW_SAMPLE_H
#include <CoreMedia/CMSampleBuffer.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_WINDOW_INVALID, F15_WINDOW_FRAME, F15_WINDOW_IDLE, F15_WINDOW_WAIT,
    F15_WINDOW_LOST, F15_WINDOW_RESIZED, F15_WINDOW_CROP,
    F15_WINDOW_BLANK, F15_WINDOW_SUSPENDED,
    F15_WINDOW_IDLE_LAYOUT /* Standard only. New picture, no pixels returned. */
};
enum {
    F15_WINDOW_WIDTH = 1440, F15_WINDOW_HEIGHT = 540,
    F15_WINDOW_BYTES = F15_WINDOW_WIDTH * F15_WINDOW_HEIGHT * 4
};

typedef struct {
    uint32_t width, height; /* original full window in pixels */
    double scale;           /* filter pointPixelScale at selection */
    uint32_t x, y;          /* top-left crop offset in pixels */
} f15_window_spec;

typedef struct {
    uint32_t status, width, height; /* actual buffer size when available */
    uint64_t captured_ms;          /* display time of FRAME, IDLE_LAYOUT or bounds-only CROP */
} f15_window_result;

/* Geometry only. Subtract before checking offsets so they cannot wrap. */
#ifndef __cplusplus
static
#endif
inline int f15_window_crop_fits(const f15_window_spec *spec) {
    return spec && spec->width >= F15_WINDOW_WIDTH && spec->height >= F15_WINDOW_HEIGHT &&
           spec->x <= spec->width - F15_WINDOW_WIDTH &&
           spec->y <= spec->height - F15_WINDOW_HEIGHT;
}

/* Use this same Mach absolute clock for expiry, including on idle ticks.
   The visual reader must reject stale or repeated observations. */
uint64_t f15_window_now_ms(void);

/* Borrow one ScreenCaptureKit screen sample. Destination must be separate
   from the input, with at least F15_WINDOW_BYTES of caller-owned storage.
   Only FRAME returns a packed BGRX crop. All other results blank the crop.
   IDLE does not refresh the preview. WAIT marks stream startup. Clear on
   every other non-frame event. Never infer live route identity from pixels. */
f15_window_result f15_window_sample(CMSampleBufferRef sample, const f15_window_spec *spec,
                                    uint8_t *bgrx, size_t capacity);

#ifdef __cplusplus
}

#include "f15_standard.hpp"
// Same timestamp and stream checks as the native crop, for one explicit,
// measured simulator configuration. No resampling or automatic fallback.
// IDLE_LAYOUT can only clear a visual cue. Unlike an idle stream tick it
// has an original display time, subject to all normal freshness checks.
f15_window_result f15_standard_sample(CMSampleBufferRef sample,
                                     uint8_t (&pixels)[f15standard::bytes]);
#endif
#endif
