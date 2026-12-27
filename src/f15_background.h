/* A host supplies one independently identified Waze subscription.
   No center-screen input, system API discovery, device or transport. */
#ifndef F15_BACKGROUND_H
#define F15_BACKGROUND_H
#include "f15_card.h"
#ifdef __cplusplus
extern "C" {
#endif

/* These are SDK labels, not values from a vehicle or phone protocol. */
enum {
    F15_BG_MANEUVER = 1,      /* explicit, current, whole-metre turn */
    F15_BG_INSTRUCTION = 2,   /* dedicated 1280 x 200 dark instruction view */
    F15_BG_NO_CUE = 3,        /* route only, ETA, planned or unavailable */
    F15_BG_SETTLE_MS = 300
};

/* Report the ACTUAL binding on every callback. The display owner is a
   separate observer. Its route timestamp covers this whole readback.
   For an explicit maneuver, width, height and dark must all be zero.
   A different source, role or unit family needs a fresh subscription. */
typedef struct {
    f15_display_status display;
    uint64_t binding;
    uint32_t source, app, units;
    uint32_t width, height, dark;
} f15_background_watch;

/* One original event at observed_ms. Preserve its strictly increasing
   revision even if a cached event gets delivered in a new callback.
   Only use NO_CUE when active guidance and the step are still known.
   When guidance ends or becomes uncertain, call stop immediately.
   For INSTRUCTION, direction and distance_m must independently identify
   the current maneuver at observed_ms for this same step in whole metres.
   Never populate them from the image, prior report, ETA or planned list.
   Missing or disagreeing facts withdraw the cue. A host with pixels
   alone can use f15_instruction_read for offline measurements only.
   Clear unused fields. Borrowed luma is read synchronously only. */
typedef struct {
    f15_maneuver_status owner;
    uint64_t binding, revision, step, observed_ms;
    uint32_t kind, direction, distance_m;
    const uint8_t *luma;
    size_t size;
    uint32_t stride;
} f15_background_report;

/* Private. Fixed-address, caller-owned static or heap storage, serialized
   operations. Never copy a session or alias arguments with its storage. */
typedef struct {
    f15_owner owner;
    f15_owner_ticket ticket;
    uint64_t binding, revision, candidate_ms, ready;
    uint32_t source;
} f15_background;

/* Keep the original value alongside each callback. Never recreate it
   from the latest readback. A zero revision means no eligible picture.
   The ticket is single use. Discard it on a newer push, step change,
   its own expiry or stop. Taking a superseded ticket ends the subscription.
   A timer cannot make a picture ready. */
typedef struct {
    uint64_t session, generation, destination, binding, revision;
} f15_background_ticket;

static inline f15_background_ticket f15_background_pending(const f15_background *s) {
    f15_background_ticket t = {0, 0, 0, 0, 0};
    if (s && s->ready) {
        t.session = s->ticket.session;
        t.generation = s->ticket.generation;
        t.destination = s->ticket.display.destination;
        t.binding = s->binding;
        t.revision = s->ready;
    }
    return t;
}

/* Require fresh nonzero identities for a new connection, route,
   destination or subscription, including reconnects and reroutes. */
int f15_background_open(f15_background *, uint64_t now_ms, uint64_t session,
        uint64_t generation, uint64_t destination, uint64_t binding, uint32_t source);
f15_provider_result f15_background_push(f15_background *, uint64_t now_ms,
        const f15_background_watch *, const f15_background_report *);
/* Check the same binding and current display owner AFTER queueing.
   Handle clear before BITMAP. Only take can publish. Recheck the
   original expiry before display and erase independently by wake_ms. */
f15_provider_result f15_background_take(f15_background *, uint64_t now_ms,
        const f15_background_watch *, f15_background_ticket);
f15_provider_result f15_background_tick(f15_background *, uint64_t now_ms,
        const f15_background_watch *);
f15_provider_result f15_background_stop(f15_background *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
