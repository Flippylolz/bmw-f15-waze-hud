/* Local inspection of a user-selected window. Two matching samples are a
   visual candidate only. This interface has no route or display authority. */
#ifndef F15_VISUAL_REVIEW_H
#define F15_VISUAL_REVIEW_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_VISUAL_WIDTH = 1440, F15_VISUAL_HEIGHT = 540,
    F15_VISUAL_BYTES = F15_VISUAL_WIDTH * F15_VISUAL_HEIGHT * 4,
    F15_VISUAL_PREVIEW_WIDTH = 286, F15_VISUAL_PREVIEW_HEIGHT = 150,
    F15_VISUAL_PREVIEW_BYTES = F15_VISUAL_PREVIEW_WIDTH * F15_VISUAL_PREVIEW_HEIGHT * 4,
    F15_VISUAL_AGE_MS = 1200
};
/* The Standard simulator can also recognize a standalone U-turn.
   This is a local preview enum. It does not extend the vehicle ABI. */
enum { F15_VISUAL_LEFT = 1, F15_VISUAL_RIGHT = 2,
       F15_VISUAL_UTURN_LEFT = 3, F15_VISUAL_UTURN_RIGHT = 4 };
enum { F15_VISUAL_FULL = 0, F15_VISUAL_DASHBOARD = 1 };
typedef enum {
    F15_VISUAL_BLANK, F15_VISUAL_WAITING, F15_VISUAL_READY, F15_VISUAL_EXPIRED,
    F15_VISUAL_STALE, F15_VISUAL_INVALID, F15_VISUAL_ERROR, F15_VISUAL_UNIT_CONFLICT
} f15_visual_status;

/* Clear the preview for every status except READY. Only READY returns
   labels and a packed 286 x 150 BGRA surface borrowed until the next call.
   WAITING and READY have an exclusive expiry. checked_ms is the clock at
   the last check. Tick even on an idle window and recheck time after
   recognition, immediately before displaying. */
typedef struct {
    f15_visual_status status;
    int direction, layout;
    char digits[6], unit[3];
    uint64_t expires_ms, checked_ms;
    const uint8_t *bgra;
} f15_visual_result;

/* Last check on the most recent result, before copying to the local UI.
   Never reuse a borrowed result after another operation on the reader. */
#ifndef __cplusplus
static
#endif
inline int f15_visual_visible(const f15_visual_result *view, uint64_t now_ms) {
    return view && view->status == F15_VISUAL_READY && view->bgra && view->checked_ms &&
           view->checked_ms <= now_ms && now_ms < view->expires_ms;
}

/* Private fields. Keep one fixed-address heap or static instance per window.
   Serialize operations. Reset before first use and on stop or source change.
   Discard callbacks from the old source before starting a new one. */
typedef struct {
    uint64_t clock_ms, displayed_ms, expires_ms;
    f15_visual_status status;
    int direction, layout, unit;
    int check_units, metric;
    char digits[6];
    uint8_t surface[F15_VISUAL_PREVIEW_BYTES];
} f15_visual_review;

void f15_visual_reset(f15_visual_review *);

/* Start every simulator review with the independently confirmed Waze unit
   family. Nonzero selects m/km, zero selects ft/yd/mi. Reset alone is
   for raw parser tests. A mismatch clears both the picture and the pair. */
void f15_visual_begin(f15_visual_review *, int metric);

/* Borrow exactly one packed 1440 x 540 BGRX sample for this call. Both
   times must be positive milliseconds on the same monotonic clock.
   now_ms never decreases. Supply the original display time, never arrival
   time. Equal display times contribute no evidence and never renew expiry.
   A regressing or >= 1200 ms old sample clears the candidate. */
f15_visual_result f15_visual_push(f15_visual_review *, uint64_t now_ms,
        uint64_t displayed_ms, const uint8_t *packed_bgrx, size_t byte_count);
f15_visual_result f15_visual_tick(f15_visual_review *, uint64_t now_ms);

#ifdef __cplusplus
}
#endif
#endif
