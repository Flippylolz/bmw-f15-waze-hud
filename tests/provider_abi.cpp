/* C++98 caller and callbacks linked by the C driver. Generated inputs only.
   Cross the low-word clock rollover and use both words of every identity. */
#include "f15_dispatch.h"
#include "f15_update.h"
#if defined(F15_REQUIRE_QNX) || (defined(__ARM_ARCH_7A__) && !defined(__ARM_PCS_VFP))
#include "provider_layout.h"
#endif

static const uint64_t word = uint64_t(1) << 32;
static const uint64_t id = word + 17;
static const uint64_t start = (uint64_t(0x81234567U) << 32) + 0xffffff80U;
static f15_pilot_request trial = {id, 2*id, 3*id, 4*id, 5*id, 6*id, F15_BG_MANEUVER, {0}};
static f15_dispatch app;
static f15_update_marker marker;
static f15_update_plan plan;
static f15_update_confirmation confirmation;
static bool lose_final_ack;
static f15_dispatch_frame staged;
static uint8_t pixels[F15_READ_BYTES];
static uint64_t now, visible;
static unsigned spent, swaps, retired;

static f15_maneuver_status owner(uint64_t route, uint64_t priority) {
    const f15_maneuver_status m = {2*id, 3*id, route, priority, 1, 1, F15_MANEUVER_AVAILABLE};
    return m;
}

static bool matches(const f15_dispatch_frame &f, uint64_t revision) {
    const f15_background_ticket expected = {2*id, 3*id, 4*id, 5*id, revision, 6*id};
    return f15_dispatch_same_ticket(f.ticket, expected) && f.expires_ms == revision - 4 + 1200 &&
           f.step == 7*id && f.direction == F15_MANEUVER_UTURN_RIGHT && f.distance_m == 1234;
}

extern "C" {
static int inspect(void *ctx, const f15_update_plan *p, f15_update_marker *out) {
    *out = marker;
    return ctx == &marker && p->before.revision == 8*id && p->review[31] == 0x72;
}

static int choose(void *ctx, const f15_update_plan *p, const f15_update_marker *before,
                  const f15_update_marker *after) {
    if (ctx != &marker || !f15_update_same(before, &marker) || after->held_off != 1 ||
        after->revision != marker.revision + 1 || after->review[31] != p->review[31]) return 0;
    marker = *after;
    return !(lose_final_ack && marker.phase == F15_UPDATE_STABLE);
}

static int ready(void *ctx, const f15_update_plan *p, const f15_update_marker *m) {
    return ctx == &marker && p->candidate[31] == 0xa5 && f15_update_same(m, &marker);
}

static int verify(void *ctx, const f15_pilot_request *q) {
    return ctx == &spent && !spent && f15_pilot_same_request(q, &trial) &&
           f15_update_matches(&confirmation, &plan, &marker, q->package);
}

static int consume(void *ctx, const f15_pilot_request *q, uint64_t *receipt) {
    if (!verify(ctx, q)) return 0;
    spent = 1;
    *receipt = 9*id;
    return 1;
}

static int confirm(void *ctx, f15_pilot_readback *out) {
    out->request = trial;
    out->receipt = 9*id;
    out->now_ms = start;
    return ctx == &spent && spent == 1 &&
           f15_update_matches(&confirmation, &plan, &marker, out->request.package);
}

static int observe(void *ctx, f15_dispatch_observation *o) {
    const f15_background_target target = {6*id, F15_BG_6WA_HUD, 286, 150, 0, 0};
    const f15_hud_protection bmw = {
        4*id, 6*id, now, {{0,0,40,30}, {-30,0,0,20}, {0,30,30,50}},
        F15_BMW_VISIBLE, F15_BMW_SIGNS_RESERVED, {{11,286,150}, {22,286,150}}
    };
    const f15_background_watch watch = {
        {owner(now - 1, now), 4*id, 7*id}, 5*id, F15_BG_MANEUVER, F15_RX_WAZE,
        F15_CARD_METRIC, 0, 0, 0, target, bmw
    };
    o->now_ms = now;
    o->watch = watch;
    o->camera_idle = o->media_idle = 1;
    return ctx == &staged;
}

static int stage(void *ctx, f15_dispatch_frame next, const uint8_t *bgra) {
    if (ctx != &staged || !bgra || !matches(next, now - 3)) return 0;
    for (unsigned i = 0; i < F15_READ_BYTES; ++i) pixels[i] = bgra[i];
    staged = next;
    return 1;
}

static int present(void *ctx, f15_dispatch_frame next, f15_dispatch_frame prior) {
    if (ctx != &staged || !matches(next, now - 5) || now >= next.expires_ms ||
        !f15_dispatch_same_ticket(next.ticket, staged.ticket)) return 0;
    if (visible ? !matches(prior, visible) : prior.ticket.revision != 0) return 0;
    unsigned ink = 0;
    for (unsigned i = 0; i < F15_READ_BYTES; ++i) ink |= pixels[i];
    if (!ink) return 0;
    visible = next.ticket.revision;
    ++swaps;
    return 1;
}

static int retire(void *ctx, f15_dispatch_frame f) {
    if (ctx != &staged || !visible || !matches(f, visible)) return 0;
    visible = 0;
    ++retired;
    return 1;
}
}

static f15_dispatch_result push(uint64_t ms) {
    now = ms;
    const f15_background_report r = {owner(ms - 4, ms - 1), 5*id, ms, 7*id, ms - 2,
        F15_BG_MANEUVER, F15_MANEUVER_UTURN_RIGHT, 1234, 0, 0, 0};
    return f15_dispatch_push(&app, &r);
}

int main() {
    const f15_update_host selector = {&marker, inspect, choose, ready};
    const f15_pilot_host pilot = {&spent, verify, consume, confirm};
    const f15_dispatch_host display = {&staged, observe, stage, present, retire};
    marker.revision = 8*id;
    marker.phase = F15_UPDATE_STABLE;
    marker.held_off = 1;
    marker.package[31] = 0x31;
    plan.before = marker;
    plan.candidate[31] = trial.package[31] = 0xa5;
    plan.review[31] = 0x72;
    /* A committed marker can look identical after a lost acknowledgement.
       A fresh authorization must not spend a trial on that observation. */
    lose_final_ack = true;
    if (f15_update_select_confirmed(&selector, &plan, &confirmation) != F15_UPDATE_UNKNOWN ||
        marker.phase != F15_UPDATE_STABLE ||
        f15_dispatch_open(&app, &pilot, &trial, &display) || spent) return 10;
    const f15_update_marker uncertain = marker;

    /* Independent, clean fixture with the same nominal selection. */
    marker = plan.before;
    lose_final_ack = false;
    if (f15_update_select_confirmed(&selector, &plan, &confirmation) != F15_UPDATE_HELD ||
        !f15_update_same(&uncertain, &marker) ||
        marker.revision != 8*id + 2 || marker.fallback[31] != 0x31 || spent) return 1;
    marker.package[0] ^= 1; /* would match a comparison of the last byte only */
    if (f15_dispatch_open(&app, &pilot, &trial, &display) || spent) return 11;
    marker.package[0] ^= 1;
    if (!f15_dispatch_open(&app, &pilot, &trial, &display)) return 2;
    if (push(start + 10).event != F15_READ_CLEAR) return 3;
    for (unsigned i = 0; i < 2; ++i) {
        const uint64_t ms = start + 310 + 400*i;
        const uint64_t expiry = ms - 4 + 1200;
        const uint64_t prior = i ? expiry - 400 : 0;
        f15_dispatch_result r = push(ms);
        if (!r.queued || r.visible_until != prior || r.wake_ms != (i ? prior : expiry)) return 4;
        now = ms + 3;
        r = f15_dispatch_tick(&app);
        if (r.event != F15_READ_READY || r.queued || r.visible_until != prior) return 5;
        f15_background_ticket old = staged.ticket;
        old.revision ^= word; /* identical low word, different submission */
        if (f15_dispatch_present(&app, old).event != F15_READ_DROPPED || swaps != i) return 6;
        now = ms + 5;
        r = f15_dispatch_present(&app, staged.ticket);
        if (r.event != F15_READ_BITMAP || r.queued || r.wake_ms != expiry ||
            r.visible_until != expiry || visible != ms || swaps != i + 1) return 7;
    }
    const f15_dispatch_result end = f15_dispatch_stop(&app, F15_READ_END);
    if (end.event != F15_READ_END || end.wake_ms || end.visible_until || visible || retired != 1) return 8;
    if (f15_update_restore(&selector, &plan) != F15_UPDATE_BACK || marker.phase != F15_UPDATE_RESTORED ||
        marker.revision != 8*id + 3 || marker.package[31] != 0x31 || marker.held_off != 1 ||
        f15_update_matches(&confirmation, &plan, &marker, trial.package)) return 9;
    return 0;
}
