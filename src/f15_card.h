/* C99 / C++98 clients for a visible Waze banner or independently supplied
   maneuver data. This SDK cannot discover a source, grant consent or drive a car. */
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

/* Separate bench session for an authorized route owner's semantic reports.
   No video, OCR, route geometry, location, road name or raw protocol values.
   All declarations must come from the owner. Never derive them from a map
   or cached card. Zero-initialized permission and priority deny presentation. */
enum {
    F15_MANEUVER_AVAILABLE = 1, F15_MANEUVER_BMW, F15_MANEUVER_WARNING,
    F15_MANEUVER_OCCUPIED
};
/* SDK values only. U-turn side means the side of the downward arrowhead.
   Never pass visual-reader codes, raw vehicle values or a guessed side. */
typedef enum {
    F15_MANEUVER_LEFT = 1, F15_MANEUVER_RIGHT = 2,
    F15_MANEUVER_UTURN_LEFT = 11, F15_MANEUVER_UTURN_RIGHT = 12
} f15_maneuver_direction;

typedef struct {
    uint64_t session, generation; /* fresh connection and route identities */
    uint64_t route_ms, priority_ms;
    uint32_t waze_guiding, permitted, priority;
} f15_maneuver_status;

typedef struct {
    f15_maneuver_status status;
    uint64_t observed_ms, step; /* original event time and positive maneuver index */
    uint32_t direction, distance_m; /* f15_maneuver_direction, whole metres 1..1500 */
} f15_maneuver_sample;

/* Private members. One fixed-address session in static or heap storage.
   Serialize operations. Do not copy, alias inputs or mix with video calls. */
typedef struct {
    f15_card card;
    uint64_t opened_ms, generation, step;
    uint64_t route_ms, priority_ms, used_priority_ms;
} f15_maneuver_session;

/* Open before collecting observations. Supply a fresh generation on each
   new route or reroute. Use one nonzero monotonic millisecond clock.
   Each sample requires route_ms <= observed_ms <= priority_ms <= now_ms.
   All three times must advance between consecutive samples. Two fresh
   reports must agree on step, turn kind, side and exact distance. */
int f15_maneuver_open(f15_maneuver_session *, uint64_t now_ms, uint64_t session,
                      uint64_t generation);
f15_provider_result f15_maneuver_push(f15_maneuver_session *, uint64_t now_ms,
                                      const f15_maneuver_sample *);

/* On every status change and by wake_ms, check current route and priority.
   Preserve original times. Ticks never confirm a turn or prolong its life.
   Honor display.clear first and publish only BITMAP until expires_ms.
   Retire on cancellation, disconnect, reroute, warning or loss of authority.
   The stop reasons and borrowed output lifetime are the same as for a card. */
f15_provider_result f15_maneuver_tick(f15_maneuver_session *, uint64_t now_ms,
                                      const f15_maneuver_status *);
f15_provider_result f15_maneuver_stop(f15_maneuver_session *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
