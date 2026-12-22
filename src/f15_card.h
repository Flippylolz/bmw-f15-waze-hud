/* C99 / C++98 client for a *visible* Waze banner on an authorized local
   source. This SDK cannot discover a source, grant consent, or drive a car. */
#ifndef F15_CARD_H
#define F15_CARD_H
#include "f15_provider.h"
#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_CARD_WIDTH = 1440, F15_CARD_HEIGHT = 540,
    F15_CARD_STRIDE = F15_CARD_WIDTH * 4, F15_CARD_MAX_STRIDE = 65536
};

/* Evidence from the owner, independent of the recognizer. Use one monotonic
   millisecond clock. Capture follows the route observation it belongs to.
   All three flags must be exactly 1 for every submitted frame. */
typedef struct {
    uint64_t session, route_ms, captured_ms;
    uint32_t waze_guiding, visible, permitted;
    uint32_t width, height, stride;
} f15_card_frame;

/* Caller-owned fixed storage. Initialize once per session on the heap or in
   static storage. Keep members private, never copy an open session. */
typedef struct {
    uint64_t session, clock_ms, route_ms, captured_ms, deadline_ms;
    int direction, unit, layout, showing;
    uint8_t surface[F15_READ_BYTES];
    char digits[6];
} f15_card;

#ifndef __cplusplus
static
#endif
inline uint64_t f15_card_deadline(const f15_card *card) {
    return card ? card->deadline_ms : 0;
}

/* A prefix-only ordering check. Does not advance state, check age, verify
   permissions or authorize display. Reject stale session data before I/O. */
#ifndef __cplusplus
static
#endif
inline int f15_card_advances(const f15_card *card, const f15_card_frame *frame) {
    return card && frame && card->session && frame->session == card->session &&
           frame->route_ms >= card->route_ms && frame->captured_ms > card->captured_ms;
}

/* Exactly one serialized owner. Never alias card with frame or pixels.
   Pack B,G,R,X with optional end-of-row padding (including the last row).
   The recognizer does not retain the input, street name or an input image.
   The caller must pass the original observation times, never replay a
   capture as a second observation or renew it on receipt. */
int f15_card_open(f15_card *card, uint64_t session);
f15_provider_result f15_card_push(f15_card *card, uint64_t now_ms,
        const f15_card_frame *frame, const uint8_t *bgrx, size_t size);

/* Always apply clear first. Only BITMAP publishes. Check the original
   deadline again after recognition and before display, erase independently
   on expiry even if the producer stalls. Output is borrowed until the next
   operation. Use wake_ms for timer scheduling, no outbound bytes exist. */
f15_provider_result f15_card_tick(f15_card *card, uint64_t now_ms);

/* Hand back immediately on END, FACTORY, YIELD, EOF, IO_ERROR or REVOKED.
   Discard all queued frames and create a fresh session after retirement. */
f15_provider_result f15_card_stop(f15_card *card, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
