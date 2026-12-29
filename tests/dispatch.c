/* Supervised application client. All observations and both slots are local.
   The production path from original reports through BGRA is linked intact. */
#undef NDEBUG
#include "f15_dispatch.h"
#include "instruction_drawing.h"
#ifdef F15_REQUIRE_QNX
#include "provider_layout.h"
#endif
#include <assert.h>
#include <string.h>

enum {
    NORMAL, NEST_START, NEST_READ, NEST_COPY, NEST_SHOW, NEST_RETIRE,
    FAIL_READ, FAIL_COPY, FAIL_SHOW, FAIL_RETIRE, REFUSE_RETIRE
};
static f15_dispatch app;
static f15_pilot_request request;
static f15_dispatch_observation observation;
static f15_dispatch_frame hidden, shown;
static uint8_t plane[F15_INSTRUCTION_HEIGHT * F15_INSTRUCTION_WIDTH];
static uint8_t pixels[F15_READ_BYTES], baseline[F15_READ_BYTES], blank[F15_READ_BYTES];
static int fault, spent, reads, copies, shows, retires;

static int verify(void *ctx, const f15_pilot_request *q) {
    assert(ctx == &spent && f15_pilot_same_request(q, &request));
    if (fault == NEST_START) assert(!f15_dispatch_open(&app, NULL, NULL, NULL));
    return !spent;
}

static int consume(void *ctx, const f15_pilot_request *q, uint64_t *receipt) {
    assert(ctx == &spent && !spent && f15_pilot_same_request(q, &request));
    *receipt = 25;
    return spent = 1;
}

static int confirm(void *ctx, f15_pilot_readback *r) {
    assert(ctx == &spent && spent);
    *r = (f15_pilot_readback){request, 25, 1};
    return 1;
}

static int observe(void *ctx, f15_dispatch_observation *o) {
    assert(ctx == &observation && spent && !o->now_ms && !o->camera_idle && !o->media_idle);
    ++reads;
    if (fault == NEST_READ) assert(f15_dispatch_stop(&app, F15_READ_END).event == F15_READ_CLOSED);
    *o = observation;
    return fault == FAIL_READ ? -1 : 1;
}

static int stage(void *ctx, f15_dispatch_frame next, const uint8_t *bgra) {
    assert(ctx == &observation && !hidden.ticket.revision && bgra);
    assert(next.expires_ms > observation.now_ms && next.ticket.layout == request.layout);
    assert(memcmp(bgra, blank, sizeof pixels));
    memcpy(pixels, bgra, sizeof pixels);
    hidden = next;
    ++copies;
    if (fault == NEST_COPY)
        assert(f15_dispatch_present(&app, next.ticket).event == F15_READ_CLOSED);
    return fault == FAIL_COPY ? 2 : 1; /* copy made, acknowledgement uncertain */
}

static int present(void *ctx, f15_dispatch_frame next, f15_dispatch_frame prior) {
    assert(ctx == &observation && observation.now_ms < next.expires_ms);
    assert(f15_dispatch_same_ticket(next.ticket, hidden.ticket) && next.expires_ms == hidden.expires_ms);
    assert(next.step == hidden.step && next.direction == hidden.direction && next.distance_m == hidden.distance_m);
    assert(prior.expires_ms == shown.expires_ms);
    assert(prior.step == shown.step && prior.direction == shown.direction && prior.distance_m == shown.distance_m);
    assert(!shown.ticket.revision || f15_dispatch_same_ticket(prior.ticket, shown.ticket));
    if (fault == NEST_SHOW) assert(f15_dispatch_push(&app, NULL).event == F15_READ_CLOSED);
    shown = next;
    memset(&hidden, 0, sizeof hidden);
    ++shows;
    return fault == FAIL_SHOW ? 0 : 1; /* lost acknowledgement after a swap */
}

static int retire(void *ctx, f15_dispatch_frame frame) {
    assert(ctx == &observation && frame.ticket.revision && frame.expires_ms);
    ++retires;
    if (fault == REFUSE_RETIRE) return 0;
    if (fault == NEST_RETIRE) assert(f15_dispatch_tick(&app).event == F15_READ_CLOSED);
    if (f15_dispatch_same_ticket(frame.ticket, hidden.ticket)) memset(&hidden, 0, sizeof hidden);
    if (f15_dispatch_same_ticket(frame.ticket, shown.ticket)) memset(&shown, 0, sizeof shown);
    return fault == FAIL_RETIRE ? 0 : 1;
}

static const f15_pilot_host pilot = {&spent, verify, consume, confirm};
static const f15_dispatch_host host = {&observation, observe, stage, present, retire};

static void reset(uint32_t source) {
    assert(!hidden.ticket.revision && !shown.ticket.revision);
    assert(f15_dispatch_tick(&app).event == F15_READ_CLOSED);
    spent = reads = copies = shows = retires = fault = 0;
    request = (f15_pilot_request){9, 21, 22, 23, 71, 81, source, {0x35}};
    memset(&observation, 0, sizeof observation);
    observation.camera_idle = observation.media_idle = 1;
    f15_background_watch *w = &observation.watch;
    w->display = (f15_display_status){{21, 22, 0, 0, 1, 1, F15_MANEUVER_AVAILABLE}, 23, 1};
    w->binding = 71;
    w->source = source;
    w->app = F15_RX_WAZE;
    w->units = F15_CARD_METRIC;
    w->target = (f15_background_target){81, F15_BG_6WA_HUD, 286, 150, 0, 0};
    w->bmw = (f15_hud_protection){
        23, 81, 0, {{0, 0, 40, 30}, {-30, 0, 0, 20}, {0, 30, 30, 50}},
        F15_BMW_VISIBLE, F15_BMW_VISIBLE, {{1,286,150}, {2,286,150}}
    };
    if (source == F15_BG_INSTRUCTION) {
        w->width = F15_INSTRUCTION_WIDTH;
        w->height = F15_INSTRUCTION_HEIGHT;
        w->dark = 1;
    }
}

static void clock_at(uint64_t ms) {
    observation.now_ms = observation.watch.bmw.observed_ms = ms;
    observation.watch.display.owner.priority_ms = ms;
    observation.watch.display.owner.route_ms = ms - 1;
}

/* Keep the independently reported facts separate from the pixels. */
static f15_dispatch_result submit(uint64_t ms, uint32_t direction, uint32_t metres,
        int centered, uint32_t drawn_direction, uint32_t drawn_metres) {
    clock_at(ms);
    f15_background_report r = {.binding = 0};
    r.owner = observation.watch.display.owner;
    r.owner.route_ms = ms - 4;
    r.owner.priority_ms = ms - 1;
    r.binding = request.binding;
    r.step = observation.watch.display.step;
    r.observed_ms = ms - 2;
    r.revision = ms + 100;
    r.kind = metres ? request.source : F15_BG_NO_CUE;
    r.direction = direction;
    r.distance_m = metres;
    if (r.kind == F15_BG_INSTRUCTION) {
        r.stride = F15_INSTRUCTION_WIDTH;
        if (centered) instruction_black(plane, r.stride, drawn_direction, drawn_metres, 42, 97, 35);
        else instruction_draw(plane, r.stride, drawn_direction, drawn_metres);
        r.luma = plane;
        r.size = sizeof plane;
    }
    return f15_dispatch_push(&app, &r);
}

static f15_dispatch_result turn(uint64_t ms, uint32_t direction, uint32_t metres) {
    return submit(ms, direction, metres, 0, direction, metres);
}

static f15_dispatch_result push(uint64_t ms, uint32_t metres) {
    return turn(ms, F15_MANEUVER_RIGHT, metres);
}

static f15_dispatch_result tick(uint64_t ms) {
    clock_at(ms);
    return f15_dispatch_tick(&app);
}

static f15_dispatch_result show(uint64_t ms) {
    clock_at(ms);
    return f15_dispatch_present(&app, hidden.ticket);
}

static void ended(f15_dispatch_result r, uint32_t reason) {
    assert(r.event == reason && !r.queued && !r.wake_ms && !r.visible_until);
    assert(!app.queued.step && !app.staged.direction && !app.visible.distance_m);
    assert(!hidden.ticket.revision && !shown.ticket.revision);
    const int before = retires;
    assert(f15_dispatch_stop(&app, F15_READ_END).event == F15_READ_CLOSED);
    assert(retires == before);
}

static void queue(uint32_t source) {
    reset(source);
    assert(f15_dispatch_open(&app, &pilot, &request, &host) && spent);
    assert(push(10, 40).event == F15_READ_CLEAR && !retires);
    f15_dispatch_result r = push(310, 40);
    assert(r.queued && !r.visible_until && r.wake_ms == 1506);
    assert(tick(311).queued && !copies); /* route timestamp equals enqueue */
}

static void visible(uint32_t source) {
    queue(source);
    assert(tick(312).event == F15_READ_READY && copies == 1 && !shows);
    assert(hidden.expires_ms == 1506 && hidden.ticket.revision == 410);
    assert(hidden.step == 1 && hidden.direction == F15_MANEUVER_RIGHT && hidden.distance_m == 40);
    const f15_dispatch_result r = show(313);
    assert(r.event == F15_READ_BITMAP && !r.queued && shows == 1);
    assert(r.visible_until == 1506 && r.wake_ms == 1506);
}

static void lifecycle(uint32_t source) {
    visible(source);
    if (source == F15_BG_MANEUVER) memcpy(baseline, pixels, sizeof pixels);
    else assert(!memcmp(baseline, pixels, sizeof pixels));
    assert(push(700, 40).queued);
    f15_dispatch_result r = tick(703);
    assert(r.event == F15_READ_READY && r.wake_ms == 1506 && r.visible_until == 1506);
    assert(hidden.expires_ms == 1896 && shown.expires_ms == 1506);
    r = tick(1506);
    assert(!r.visible_until && r.wake_ms == 1896 && retires == 1 && hidden.ticket.revision);
    assert(show(1510).visible_until == 1896);
    assert(tick(1896).event == F15_READ_EXPIRED && retires == 2);
    assert(push(2000, 30).event == F15_READ_CLEAR);
    assert(push(2300, 30).queued && tick(2302).event == F15_READ_READY);
    assert(hidden.step == 1 && hidden.direction == F15_MANEUVER_RIGHT && hidden.distance_m == 30);
    assert(memcmp(baseline, pixels, sizeof pixels));
    assert(show(2304).visible_until == 3496);
    assert(push(2400, 0).event == F15_READ_CLEAR && retires == 3);
    ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
    assert(!f15_dispatch_open(&app, &pilot, &request, &host)); /* spent */
}

/* Countdown on one independent step. A conflicting image must retire an
   already visible turn as well as a queued replacement. Two clean samples
   are again required, and cancellation must clear without another picture. */
static void countdown(int centered, int wrong_symbol) {
    const uint32_t right = F15_MANEUVER_RIGHT;
    const uint32_t ink = wrong_symbol ? F15_MANEUVER_LEFT : right;
    const unsigned metres = wrong_symbol ? 30u : 300u;
    visible(F15_BG_INSTRUCTION);
    assert(submit(610, right, 40, centered, right, 40).queued);
    assert(shown.distance_m == 40 && app.queued.distance_m == 40);
    f15_dispatch_result r = submit(710, right, 30, centered, ink, metres);
    assert(r.event == F15_READ_CLEAR && !r.queued && !r.visible_until && retires == 1);
    assert(!shown.ticket.revision && !hidden.ticket.revision && !app.queued.ticket.revision);
    assert(!submit(1010, right, 30, centered, ink, metres).queued);
    assert(!submit(1310, right, 30, centered, right, 30).queued && copies == 1);
    assert(submit(1610, right, 30, centered, right, 30).queued);
    assert(tick(1612).event == F15_READ_READY && show(1613).event == F15_READ_BITMAP);
    assert(shown.distance_m == 30 && shown.step == 1 && shows == 2);
    /* A fresh same-step change can arrive before the first cue expires. */
    assert(!submit(1910, right, 20, centered, right, 20).queued);
    assert(submit(2210, right, 20, centered, right, 20).queued);
    assert(tick(2212).event == F15_READ_READY && show(2213).event == F15_READ_BITMAP);
    assert(shown.step == 1 && shown.distance_m == 20 && shows == 3 && retires == 2);
    observation.watch.display.owner.waze_guiding = 0;
    ended(tick(2214), F15_READ_REVOKED);
    assert(retires == 3);
}

static void superseded_turn(uint32_t source) {
    queue(source);
    observation.watch.display.step = 2;
    assert(tick(312).event == F15_READ_CLEAR && !copies);
    assert(!app.queued.ticket.revision && !app.queued.step && !app.queued.direction && !app.queued.distance_m);
    assert(!turn(320, F15_MANEUVER_UTURN_LEFT, 120).queued);
    assert(turn(620, F15_MANEUVER_UTURN_LEFT, 120).queued);
    assert(!turn(630, F15_MANEUVER_UTURN_LEFT, 80).queued);
    assert(!app.queued.step && !app.queued.direction && !app.queued.distance_m && !copies);
    assert(turn(930, F15_MANEUVER_UTURN_LEFT, 80).queued);
    assert(tick(933).event == F15_READ_READY && copies == 1 && !shows);
    assert(hidden.ticket.revision == 1030 && hidden.expires_ms == 2126);
    assert(hidden.step == 2 && hidden.direction == F15_MANEUVER_UTURN_LEFT && hidden.distance_m == 80);
    assert(show(940).visible_until == 2126 && shown.step == 2 && shown.distance_m == 80);
    ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
}

static void replacements(void) {
    queue(F15_BG_MANEUVER);
    assert(tick(312).event == F15_READ_READY);
    const f15_background_ticket old = hidden.ticket;
    assert(push(620, 40).queued && retires == 1);
    assert(tick(624).event == F15_READ_READY);
    const int before = reads;
    assert(f15_dispatch_present(&app, old).event == F15_READ_DROPPED);
    for (int i = 0; i < 6; ++i) {
        f15_background_ticket t = hidden.ticket;
        if (i == 0) t.revision = 0;
        if (i == 1) ++t.session;
        if (i == 2) ++t.generation;
        if (i == 3) ++t.destination;
        if (i == 4) ++t.binding;
        if (i == 5) ++t.layout;
        assert(f15_dispatch_present(&app, t).event == F15_READ_DROPPED);
    }
    assert(reads == before && !shows && retires == 1);
    assert(show(630).visible_until == 1816);
    assert(f15_dispatch_present(&app, shown.ticket).event == F15_READ_DROPPED);
    assert(push(950, 40).queued && tick(954).event == F15_READ_READY);
    assert(show(960).visible_until == 2146 && retires == 1 && shows == 2);
    assert(push(1000, 40).queued && tick(1003).event == F15_READ_READY);
    ended(f15_dispatch_stop(&app, F15_READ_EOF), F15_READ_EOF);
    assert(retires == 3); /* one staged and one visible on shutdown */
}

static void priority(uint32_t source, int boundary) {
    /* The final two cases revoke a delayed copy. During ordinary input,
       a newer step or a deadline clears the picture without stopping. */
    for (int i = 0; i < (boundary == 2 ? 11 : 9); ++i) {
        visible(source);
        assert(push(610, 40).queued);
        assert(tick(615).event == F15_READ_READY);
        f15_background_watch *w = &observation.watch;
        uint32_t reason = F15_READ_YIELD;
        if (i == 0) observation.camera_idle = 0;
        if (i == 1) observation.media_idle = 2;
        if (i == 2) w->display.owner.priority = F15_MANEUVER_WARNING;
        if (i == 3) w->display.owner.priority = F15_MANEUVER_OCCUPIED;
        if (i == 4) {
            w->display.owner.priority = F15_MANEUVER_BMW;
            reason = F15_READ_FACTORY;
        }
        if (i >= 5) reason = F15_READ_REVOKED;
        if (i == 5) w->bmw.speed = 0;
        if (i == 6) w->bmw.signs = 0;
        if (i == 7) ++w->bmw.pictures[1].identity;
        if (i == 8) w->display.owner.priority = 0;
        if (i == 9) ++w->display.step;
        if (boundary == 0) ended(push(620, 40), reason);
        else if (boundary == 1) ended(tick(618), reason);
        else ended(show(i == 10 ? 1806 : 618), reason);
        assert(shows == 1 && retires == 2);
    }
}

/* Losing the service before it acts is different from losing just its
   reply. Clearing local state cannot make either external slot go away. */
static void lost_service(int duplicate) {
    visible(F15_BG_MANEUVER);
    assert(push(700, 40).queued && tick(703).event == F15_READ_READY);
    const f15_background_ticket late = hidden.ticket;
    fault = REFUSE_RETIRE;
    if (duplicate) assert(!f15_dispatch_open(&app, &pilot, &request, &host));
    else assert(f15_dispatch_stop(&app, F15_READ_END).event == F15_READ_IO_ERROR);
    assert(retires == 2 && hidden.ticket.revision && shown.ticket.revision);
    assert(f15_dispatch_present(&app, late).event == F15_READ_CLOSED);
    assert(f15_dispatch_tick(&app).event == F15_READ_CLOSED);
    assert(retires == 2 && copies == 2 && shows == 1 && spent == 1);
    /* Independent withdrawal by the simulated display owner. */
    memset(&hidden, 0, sizeof hidden);
    memset(&shown, 0, sizeof shown);
}

static void failures(void) {
    assert(!f15_dispatch_open(NULL, NULL, NULL, NULL));
    assert(f15_dispatch_tick(NULL).event == F15_READ_CLOSED);
    assert(f15_dispatch_stop(NULL, 0).event == F15_READ_CLOSED);
    reset(F15_BG_MANEUVER);
    for (int i = 0; i < 5; ++i) {
        f15_dispatch_host bad = host;
        if (i == 1) bad.observe = NULL;
        if (i == 2) bad.stage = NULL;
        if (i == 3) bad.present = NULL;
        if (i == 4) bad.retire = NULL;
        assert(!f15_dispatch_open(&app, &pilot, &request, i ? &bad : NULL) && !spent);
    }
    fault = NEST_START;
    assert(!f15_dispatch_open(&app, &pilot, &request, &host) && !reads);
    visible(F15_BG_MANEUVER);
    assert(!f15_dispatch_open(&app, &pilot, &request, &host) && retires == 1);
    for (int i = NEST_READ; i <= FAIL_RETIRE; ++i) {
        visible(F15_BG_MANEUVER);
        assert(push(1400, 40).queued);
        if (i == NEST_SHOW || i == FAIL_SHOW) assert(tick(1403).event == F15_READ_READY);
        fault = i;
        f15_dispatch_result r;
        if (i == NEST_SHOW || i == FAIL_SHOW) r = show(1405);
        else if (i == NEST_RETIRE || i == FAIL_RETIRE) r = tick(1506);
        else r = tick(1405);
        ended(r, i == FAIL_READ ? F15_READ_REVOKED : F15_READ_IO_ERROR);
        if (i == FAIL_RETIRE || i == NEST_RETIRE) assert(retires == 1 && copies == 1);
        if (i == FAIL_SHOW || i == FAIL_COPY || i == NEST_COPY) assert(retires == 2);
    }
    queue(F15_BG_MANEUVER);
    ended(f15_dispatch_stop(&app, F15_READ_NONE), F15_READ_INVALID);
    queue(F15_BG_MANEUVER);
    ended(f15_dispatch_stop(&app, F15_READ_CLOSED), F15_READ_INVALID);
    visible(F15_BG_MANEUVER);
    ended(f15_dispatch_push(&app, NULL), F15_READ_INVALID);
}

int main(void) {
    lifecycle(F15_BG_MANEUVER);
    lifecycle(F15_BG_INSTRUCTION);
    for (int centered = 0; centered <= 1; ++centered) {
        countdown(centered, 0);
        countdown(centered, 1);
    }
    superseded_turn(F15_BG_MANEUVER);
    superseded_turn(F15_BG_INSTRUCTION);
    replacements();
    for (int boundary = 0; boundary < 3; ++boundary) {
        priority(F15_BG_MANEUVER, boundary);
        priority(F15_BG_INSTRUCTION, boundary);
    }
    lost_service(0);
    lost_service(1);
    failures();
    return 0;
}
