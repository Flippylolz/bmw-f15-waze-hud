/* C99 / C++98 clients for a visible Waze banner or independently supplied
   maneuver data. This SDK cannot discover a source, grant consent or drive a car. */
#ifndef F15_CARD_H
#define F15_CARD_H
#include "f15_provider.h"
#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_CARD_METRIC = 1, F15_CARD_IMPERIAL = 2,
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
    uint8_t units; /* zero only for diagnostic replay or semantic input */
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
           frame->captured_ms > card->captured_ms &&
           (card->units ? frame->route_ms > card->captured_ms : frame->route_ms >= card->route_ms);
}

/* Exactly one serialized owner. Never alias card with frame or pixels.
   Pack B,G,R,X with optional end-of-row padding (including the last row).
   The recognizer does not retain the input, street name or an input image.
   The caller must pass the original observation times, never replay a
   capture as a second observation or renew it on receipt. */
int f15_card_open(f15_card *card, uint64_t session); /* unfiltered diagnostics only */

/* Select the independently confirmed Waze setting before the first frame.
   Require a new route observation after each previous capture. Close and
   reopen on any change. Never guess from a partially legible suffix. */
int f15_card_open_units(f15_card *card, uint64_t session, uint32_t units);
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

/* Optional consumer for a bench display with an independent timer and
   an independent observer of route, step and final display ownership.
   One outstanding bitmap. No threads, transport, drawing or car access.
   Use one serialized owner, one clock and static or heap storage.
   Open the consumer before collecting the first source observation.
   Forward a stop to both ends immediately. A producer stop alone
   cannot notify a separate consumer. Report monitor events even
   when no source samples arrive. Use fresh nonzero identities
   after a restart, reroute or destination change. Never copy live state. */
typedef struct {
    f15_maneuver_status owner;
    uint64_t destination, step;
} f15_display_status;

typedef struct {
    uint64_t destination, route_ms, session, generation;
} f15_display_ticket;

typedef struct {
    uint64_t session, generation, destination, opened_ms, clock_ms;
    uint64_t route_ms, priority_ms, step, last_offer_ms;
    uint64_t visible_until, queued_until, queued_at;
    uint8_t surface[F15_READ_BYTES];
} f15_display;

int f15_display_open(f15_display *, uint64_t now_ms, uint64_t session,
                     uint64_t generation, uint64_t destination);
/* Call after EVERY maneuver push. Use its current unmodified session.
   A ticket is an opaque correlation value. Never reconstruct or renew
   a ticket. It grants no right to display. Zero means no queued frame.
   The caller must report stop events and monitor changes immediately. */
f15_provider_result f15_display_offer(f15_display *, uint64_t now_ms,
        const f15_display_status *, const f15_maneuver_session *, f15_display_ticket *);
/* Require a route observation after enqueue and a priority observation
   at the current decision timestamp. Use only a BITMAP
   result, synchronously, before expires_ms, and before the next operation.
   Apply display.clear first, only to the caller's own previous drawing. */
f15_provider_result f15_display_take(f15_display *, uint64_t now_ms,
        const f15_display_status *, f15_display_ticket);
/* Optional early timer for a synchronous take() result. Apply clear first.
   Supply a nonzero, independently justified scheduling allowance and recheck
   after copying, before showing. A zero result means withhold or erase now.
   Schedule removal at this exclusive time, even if no more samples arrive.
   Still honor an earlier stop, BMW ownership or warning immediately. This
   arithmetic cannot supervise a hung renderer or establish authority. */
uint64_t f15_display_retire_at(const f15_provider_result *delivery,
                              uint64_t now_ms, uint32_t reserve_ms);
/* The independent consumer must run this at every ownership change and by
   wake_ms even if the producer stalls. Zero wake means no image to expire.
   Clearing the physical display on an application hang or termination
   requires a separate display service guarantee. */
f15_provider_result f15_display_tick(f15_display *, uint64_t now_ms, const f15_display_status *);
f15_provider_result f15_display_stop(f15_display *, uint32_t reason);

/* Paired host owner. Use these operations exclusively for both endpoints.
   Keep the private storage at one fixed address and serialize all calls.
   Stop before reuse. Assign fresh identities on reconnect or reroute.
   A ticket is single use and belongs to exactly one session and route. */
typedef struct {
    f15_maneuver_session producer;
    f15_display consumer;
} f15_owner;
typedef struct {
    uint64_t session, generation;
    struct { uint64_t destination, route_ms; } display;
} f15_owner_ticket;

int f15_owner_open(f15_owner *, uint64_t now_ms, uint64_t session,
                   uint64_t generation, uint64_t destination);
/* Push one original sample with independent, same-step display status.
   Observe display priority at now_ms. A zero ticket means nothing queued.
   Only take can publish, after a new route check and current priority. */
f15_provider_result f15_owner_push(f15_owner *, uint64_t now_ms,
        const f15_maneuver_sample *, const f15_display_status *, f15_owner_ticket *);
f15_provider_result f15_owner_take(f15_owner *, uint64_t now_ms,
        const f15_display_status *, f15_owner_ticket);
/* Tick on monitor changes and by wake_ms, even on a silent feed. An
   observed end, reroute, disconnect or failure requires immediate stop.
   Every terminal result retires both ends. Honor clear before BITMAP.
   Consume the borrowed pixels synchronously, before the next operation. */
f15_provider_result f15_owner_tick(f15_owner *, uint64_t now_ms, const f15_display_status *);
f15_provider_result f15_owner_stop(f15_owner *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
