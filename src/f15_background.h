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

/* Normalized readback from the independent display monitor, never
   inferred from the source card. The epoch names a particular confirmed
   layout within a destination. Rotate on wake, restart or renegotiation
   even when the new nominal box happens to be the same size. */
enum { F15_BG_6WA_HUD = 1 };
typedef struct {
    uint64_t epoch;
    uint32_t profile, width, height;
    int32_t x, y;
} f15_background_target;

/* Half-open edges in ONE independently surveyed windshield coordinate
   system. Use the complete affected area, including any clearing,
   scaling and reserved margins. Each area must be nonempty and all
   three must be pairwise disjoint. These are not bitmap coordinates. */
typedef struct {
    int32_t left, top, right, bottom;
} f15_hud_box;

typedef struct {
    f15_hud_box guidance, speed, signs;
} f15_hud_regions;

/* One measured picture area on the selected two-area profile. The
   monitor assigns a stable, nonzero local identity to each distinct
   area. These are not wire handles, input dimensions or sign bounds. */
typedef struct {
    uint32_t identity, width, height;
} f15_hud_picture;

/* A trusted display monitor supplies this independently of the phone
   and bitmap capabilities. Visible means BMW still owns and presents
   that information normally. RESERVED means BMW currently has no sign
   to show but retains its entire sign area. Zero means unknown.
   The host must withdraw ONLY this app's guidance on a clear. */
enum { F15_BMW_VISIBLE = 1, F15_BMW_SIGNS_RESERVED = 2 };
typedef struct {
    uint64_t destination, layout, observed_ms;
    f15_hud_regions regions;
    uint32_t speed, signs;
    f15_hud_picture pictures[2]; /* same order throughout this layout */
} f15_hud_protection;

/* Report the ACTUAL binding on every callback. The display owner is a
   separate observer. Its route timestamp covers this whole readback.
   The top-level width, height and dark refer to the input, and must
   all be zero for an explicit maneuver. Refresh target even on ticks.
   A different source, role or unit family needs a fresh subscription. */
typedef struct {
    f15_display_status display;
    uint64_t binding;
    uint32_t source, app, units;
    uint32_t width, height, dark;
    f15_background_target target;
    f15_hud_protection bmw;   /* fresh on push, tick, take and recheck */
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
    uint64_t binding, revision, candidate_ms, ready, layout;
    uint32_t source;
    f15_hud_regions regions;
    uint32_t pictures[2];
} f15_background;

/* Keep the original value alongside each callback. Never recreate it
   from the latest readback. A zero revision means no eligible picture.
   A ticket can be taken only once. Keep its identity with the submitted
   picture for rechecks only. Discard it on a newer push, step change,
   its own expiry or stop. Taking a superseded ticket ends the subscription.
   A timer cannot make a picture ready. */
typedef struct {
    uint64_t session, generation, destination, binding, revision, layout;
} f15_background_ticket;

static inline f15_background_ticket f15_background_pending(const f15_background *s) {
    f15_background_ticket t = {0, 0, 0, 0, 0, 0};
    if (s && s->ready) {
        t.session = s->ticket.session;
        t.generation = s->ticket.generation;
        t.destination = s->ticket.display.destination;
        t.binding = s->binding;
        t.revision = s->ready;
        t.layout = s->layout;
    }
    return t;
}

/* Require fresh nonzero identities for a new connection, route,
   destination or subscription, including reconnects and reroutes. */
int f15_background_open(f15_background *, uint64_t now_ms, uint64_t session,
        uint64_t generation, uint64_t destination, uint64_t binding, uint64_t layout,
        uint32_t source);
f15_provider_result f15_background_push(f15_background *, uint64_t now_ms,
        const f15_background_watch *, const f15_background_report *);
/* Check the same binding and current display owner AFTER queueing.
   Handle clear before BITMAP. Only take can publish. Recheck the
   original expiry before display and erase independently by wake_ms. */
f15_provider_result f15_background_take(f15_background *, uint64_t now_ms,
        const f15_background_watch *, f15_background_ticket);
/* Recheck a submitted picture immediately before a delayed presentation
   and on every display change. Supply its original ticket and a new watch.
   The return value must equal the original nonzero expiry. Otherwise drop
   this work locally. A failed recheck does not authorize even a clear.
   The independent display owner must retire only the original picture,
   never a successor's. Do not reset a shared or reassigned display.
   No pixels, new permission or extra time are granted. A late callback
   for a previous picture cannot update the new picture's monitor. Keep
   ticking the active owner independently, even without callbacks. */
uint64_t f15_background_recheck(f15_background *, uint64_t now_ms,
        const f15_background_watch *, f15_background_ticket issued);
f15_provider_result f15_background_tick(f15_background *, uint64_t now_ms,
        const f15_background_watch *);
f15_provider_result f15_background_stop(f15_background *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
