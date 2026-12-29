/* A center screen is deliberately missing from this client. Input comes
   from the independent source, even while another app is in front. */
#undef NDEBUG
#include "f15_pilot.h"
#include "instruction_drawing.h"
#include <assert.h>
#include <string.h>

enum { STRIDE = 1296, FEED = 71, LAYOUT = 81 };
static f15_background session;
static f15_background_watch watch;
static f15_background_report report;
static uint8_t plane[STRIDE * F15_INSTRUCTION_HEIGHT];
static uint8_t baseline[F15_READ_BYTES], blank[F15_READ_BYTES];

/* Synthetic supervisor for one isolated scenario. The pre-authorized
   scope is independent of the caller. Only this fixture survives a
   simulated client restart. There is no real storage or authentication. */
enum {
    OK, DENIED, WRITE_FAILED, LOST_ACK, NO_RECEIPT, REVOKED, WRONG_WINNER,
    NO_CLOCK, TRIAL, SESSION, GENERATION, DESTINATION, BINDING, TARGET, SOURCE, PACKAGE
};
typedef struct {
    f15_pilot_request approved;
    f15_pilot_readback saved;
    int fault, calls;
} supervisor;

static supervisor authorize(uint32_t source) {
    supervisor h = {.calls = 0};
    h.approved = (f15_pilot_request){9, 21, 22, 23, FEED, LAYOUT, source, {0x35}};
    return h;
}

static int verify_trial(void *ctx, const f15_pilot_request *q) {
    supervisor *h = ctx;
    assert(!session.binding && h->calls++ == 0);
    if (h->fault == DENIED) return -1;
    return f15_pilot_same_request(q, &h->approved);
}

static int consume_trial(void *ctx, const f15_pilot_request *q, uint64_t *receipt) {
    supervisor *h = ctx;
    assert(!session.binding && h->calls++ == 1 && !*receipt);
    assert(f15_pilot_same_request(q, &h->approved));
    if (h->fault == WRITE_FAILED || h->saved.receipt) return 0;
    h->saved.request = *q;
    h->saved.receipt = 73;
    if (h->fault != NO_RECEIPT) *receipt = h->saved.receipt;
    return h->fault == LOST_ACK ? -1 : 1;
}

static void change_scope(f15_pilot_request *q, int fault) {
    switch (fault) {
        case TRIAL: ++q->trial; break;
        case SESSION: ++q->session; break;
        case GENERATION: ++q->generation; break;
        case DESTINATION: ++q->destination; break;
        case BINDING: ++q->binding; break;
        case TARGET: ++q->layout; break;
        case SOURCE: q->source = F15_BG_INSTRUCTION; break;
        case PACKAGE: ++q->package[31]; break;
    }
}

static int confirm_trial(void *ctx, f15_pilot_readback *out) {
    supervisor *h = ctx;
    assert(!session.binding && h->calls++ == 2 && h->saved.receipt);
    *out = h->saved;
    if (h->fault != NO_CLOCK) out->now_ms = 1;
    if (h->fault == WRONG_WINNER) ++out->receipt;
    change_scope(&out->request, h->fault);
    return h->fault == REVOKED ? 2 : 1;
}

static f15_pilot_host callbacks(supervisor *h) {
    const f15_pilot_host host = {h, verify_trial, consume_trial, confirm_trial};
    return host;
}

static void pilot(void) {
    const f15_pilot_request request = {9, 21, 22, 23, FEED, LAYOUT, F15_BG_MANEUVER, {0x35}};
    supervisor h = authorize(F15_BG_MANEUVER);
    f15_pilot_host host = callbacks(&h);
    assert(!f15_pilot_same_request(NULL, &request));
    assert(!f15_pilot_same_request(&request, NULL));
    assert(!f15_pilot_open(NULL, &host, &request));
    assert(!f15_pilot_open(&session, NULL, &request));
    assert(!f15_pilot_open(&session, &host, NULL));
#define INVALID(change) do { \
    f15_pilot_request q = request; f15_pilot_host ops = host; change; \
    assert(!f15_pilot_open(&session, &ops, &q) && !h.calls && !session.binding); \
} while (0)
    INVALID(ops.verify = NULL); INVALID(ops.consume = NULL); INVALID(ops.confirm = NULL);
    INVALID(q.trial = 0); INVALID(q.session = 0); INVALID(q.generation = 0);
    INVALID(q.destination = 0); INVALID(q.binding = 0); INVALID(q.source = F15_BG_NO_CUE);
    INVALID(q.layout = 0); INVALID(q.package[0] = 0);
#undef INVALID

    for (int fault = TRIAL; fault <= PACKAGE; ++fault) {
        f15_pilot_request q = request;
        change_scope(&q, fault);
        h.calls = 0;
        assert(!f15_pilot_open(&session, &host, &q) && h.calls == 1 && !h.saved.receipt);
    }
    for (int fault = DENIED; fault <= PACKAGE; ++fault) {
        h = authorize(F15_BG_MANEUVER);
        h.fault = fault;
        assert(!f15_pilot_open(&session, &host, &request) && !session.binding);
        assert(h.calls == (fault == DENIED ? 1 : fault <= NO_RECEIPT ? 2 : 3));
        h.calls = 0;
        h.fault = OK;
        if (fault == DENIED || fault == WRITE_FAILED) {
            /* The supervisor ends the live request even without a commit. */
            assert(!h.saved.receipt);
            h.approved.trial = 0;
            assert(!f15_pilot_open(&session, &host, &request) && h.calls == 1);
        } else {
            /* Even a lost acknowledgement leaves the trial spent. */
            assert(h.saved.receipt);
            assert(!f15_pilot_open(&session, &host, &request) && h.calls == 2);
        }
    }
    for (int stop = 0; stop < 3; ++stop) {
        h = authorize(F15_BG_MANEUVER);
        assert(f15_pilot_open(&session, &host, &request));
        assert(h.calls == 3 && session.binding == FEED && session.owner.consumer.opened_ms == 1);
        if (stop == 0) {
            assert(f15_background_stop(&session, F15_READ_END).display.clear);
        } else if (stop == 1) {
            memset(&session, 0, sizeof session); /* abrupt client loss */
        } else {
            assert(!f15_pilot_open(&session, &host, &request) && h.calls == 3);
        }
        assert(!session.binding);
        h.calls = 0;
        assert(!f15_pilot_open(&session, &host, &request) && h.calls == 2);
    }
}

static void open_feed(uint32_t source) {
    static supervisor h;
    h = authorize(source);
    const f15_pilot_host host = callbacks(&h);
    const f15_pilot_request request = {9, 21, 22, 23, FEED, LAYOUT, source, {0x35}};
    assert(f15_pilot_open(&session, &host, &request));
    assert(!f15_background_pending(&session).revision);
    memset(&watch, 0, sizeof watch);
    watch.binding = FEED;
    watch.target = (f15_background_target){LAYOUT, F15_BG_6WA_HUD, 286, 150, 0, 0};
    /* Invented common coordinates, unrelated to the 286 x 150 plane.
       Two edges touch guidance. A one-unit overlap must fail. */
    watch.bmw = (f15_hud_protection){
        23, LAYOUT, 0, {{0, 0, 40, 30}, {-30, 0, 0, 20}, {0, 30, 30, 50}},
        F15_BMW_VISIBLE, F15_BMW_VISIBLE, {{1,286,150}, {2,286,150}}
    };
    watch.app = F15_RX_WAZE;
    watch.units = F15_CARD_METRIC;
    watch.source = source;
    if (source == F15_BG_INSTRUCTION) {
        watch.width = 1280;
        watch.height = 200;
        watch.dark = 1;
    }
    watch.display.destination = 23;
    watch.display.step = 1;
    watch.display.owner.session = 21;
    watch.display.owner.generation = 22;
    watch.display.owner.waze_guiding = 1;
    watch.display.owner.priority = F15_MANEUVER_AVAILABLE;
    watch.display.owner.permitted = 1;
}

static void monitor(uint64_t ms) {
    watch.bmw.observed_ms = ms;
    watch.display.owner.route_ms = ms - 1;
    watch.display.owner.priority_ms = ms;
}

static void observe(uint64_t ms, uint32_t direction, uint32_t metres) {
    monitor(ms);
    memset(&report, 0, sizeof report);
    report.owner = watch.display.owner;
    report.owner.route_ms = ms - 4;
    report.owner.priority_ms = ms - 1;
    report.observed_ms = ms - 2;
    report.step = watch.display.step;
    report.binding = watch.binding;
    report.revision = ms + 100;
    report.kind = watch.source;
    report.direction = direction;
    report.distance_m = metres;
    if (watch.source == F15_BG_INSTRUCTION) {
        instruction_draw(plane, STRIDE, direction, metres);
        report.luma = plane;
        report.stride = STRIDE;
        report.size = sizeof plane;
    }
}

static f15_provider_result push(uint64_t ms) {
    f15_provider_result r = f15_background_push(&session, ms, &watch, &report);
    assert(!r.display.bgra && !r.length && !r.output);
    return r;
}

static f15_provider_result take(uint64_t ms) {
    const f15_background_ticket ticket = f15_background_pending(&session);
    monitor(ms);
    assert(ticket.revision == report.revision);
    f15_provider_result r = f15_background_take(&session, ms, &watch, ticket);
    assert(!f15_background_pending(&session).revision);
    assert(r.display.event == F15_READ_BITMAP && r.display.bgra);
    assert(memcmp(r.display.bgra, blank, F15_READ_BYTES) != 0);
    assert(r.display.expires_ms == report.owner.route_ms + 1200 && r.wake_ms == r.display.expires_ms);
    return r;
}

static void terminated(f15_provider_result r, uint32_t reason) {
    assert(r.display.event == reason && r.display.clear && !r.display.bgra);
    assert(!r.wake_ms && !r.display.expires_ms && !r.output && !r.length);
    assert(!f15_background_pending(&session).revision);
    assert(!session.binding && !session.owner.consumer.destination);
    assert(memcmp(session.owner.producer.card.surface, blank, sizeof blank) == 0);
    assert(memcmp(session.owner.consumer.surface, blank, sizeof blank) == 0);
}

static void first(uint64_t ms, uint32_t direction, uint32_t metres) {
    observe(ms, direction, metres);
    assert(push(ms).display.clear && !f15_background_pending(&session).revision);
}

static void pair(uint64_t ms, uint32_t direction, uint32_t metres) {
    first(ms, direction, metres);
    observe(ms + 300, direction, metres);
    assert(!push(ms + 300).display.clear);
    assert(f15_background_pending(&session).revision == report.revision);
}

static void recheck_after_take(uint32_t source) {
    open_feed(source);
    pair(10, F15_MANEUVER_RIGHT, 40);
    const f15_background_ticket staged = f15_background_pending(&session);
    monitor(313);
    assert(!f15_background_recheck(NULL, 313, &watch, staged));
    assert(!f15_background_recheck(&session, 313, &watch, staged)); /* not taken */
    const uint64_t deadline = take(315).display.expires_ms;
    for (unsigned field = 0; field < 7; ++field) {
        f15_background_ticket old = staged;
        switch (field) {
            case 0: old.revision = 0; break;
            case 1: old.revision++; break;
            case 2: old.binding++; break;
            case 3: old.layout++; break;
            case 4: old.session++; break;
            case 5: old.generation++; break;
            case 6: old.destination++; break;
        }
        /* A retired reply, even with no watch, cannot stop the successor. */
        assert(!f15_background_recheck(&session, 9999, NULL, old));
        monitor(320 + field);
        assert(f15_background_recheck(&session, 320 + field, &watch, staged) == deadline);
    }
    observe(620, F15_MANEUVER_RIGHT, 40);
    assert(!push(620).display.clear);
    const f15_background_ticket newer = f15_background_pending(&session);
    assert(newer.revision && newer.revision != staged.revision);
    monitor(625);
    assert(!f15_background_recheck(&session, 625, &watch, staged));
    assert(!f15_background_recheck(&session, 625, &watch, newer)); /* previous expiry */
    const uint64_t next = take(630).display.expires_ms;
    assert(next > deadline);
    monitor(next - 1);
    assert(f15_background_recheck(&session, next - 1, &watch, newer) == next);
    monitor(next);
    assert(!f15_background_recheck(&session, next, &watch, newer));
    monitor(next + 1);
    assert(!f15_background_recheck(&session, next + 1, &watch, newer));
    terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
    assert(!f15_background_recheck(&session, next + 2, NULL, newer));

    for (unsigned fault = 0; fault < 6; ++fault) {
        open_feed(source);
        pair(10, F15_MANEUVER_RIGHT, 40);
        const f15_background_ticket id = f15_background_pending(&session);
        take(315);
        monitor(330);
        if (fault == 0) watch.bmw.speed = 0;
        if (fault == 1) watch.bmw.signs = 0;
        if (fault == 2) watch.bmw.regions.signs.top--;
        if (fault == 3) watch.display.owner.priority = F15_MANEUVER_WARNING;
        if (fault == 4) watch.display.step++;
        assert(!f15_background_recheck(&session, 330, fault == 5 ? NULL : &watch, id));
        assert(!memcmp(session.owner.consumer.surface, blank, F15_READ_BYTES));
        monitor(340);
        assert(!f15_background_recheck(&session, 340, &watch, id));
        if (fault == 4)
            terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
        else assert(!session.binding);
    }
}

static void route(uint32_t source) {
    open_feed(source);
    /* Right 40 m, then a confirmed U-turn while the main screen is
       covered. Only the test input changes. There is no map or ETA. */
    pair(10, F15_MANEUVER_RIGHT, 40);
    memcpy(baseline, take(314).display.bgra, sizeof baseline);
    monitor(350);
    assert(!f15_background_tick(&session, 350, &watch).display.clear);
    watch.display.step++;
    pair(400, F15_MANEUVER_UTURN_LEFT, 120);
    f15_provider_result turn = take(705);
    assert(memcmp(baseline, turn.display.bgra, sizeof baseline) != 0);
    memcpy(baseline, turn.display.bgra, sizeof baseline);
    /* An updated distance on the same step withdraws immediately. */
    pair(800, F15_MANEUVER_UTURN_LEFT, 80);
    turn = take(1105);
    assert(memcmp(baseline, turn.display.bgra, sizeof baseline) != 0);
    const uint64_t deadline = turn.wake_ms;
    assert(f15_display_retire_at(&turn, 1106, 25) == deadline - 25);
    monitor(deadline - 1);
    assert(f15_background_tick(&session, deadline - 1, &watch).wake_ms == deadline);
    monitor(deadline);
    assert(f15_background_tick(&session, deadline, &watch).display.event == F15_READ_EXPIRED);
    pair(2400, F15_MANEUVER_LEFT, 170);
    take(2704);
    observe(2710, F15_MANEUVER_LEFT, 170);
    assert(!push(2710).display.clear && f15_background_pending(&session).revision);
    /* Stop with one visible picture and another in flight. */
    const f15_background_ticket t = f15_background_pending(&session);
    terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
    terminated(f15_background_take(&session, 2715, &watch, t), F15_READ_CLOSED);
    terminated(push(2716), F15_READ_CLOSED);
}

static void no_turn(void) {
    open_feed(F15_BG_MANEUVER);
    pair(10, F15_MANEUVER_LEFT, 170);
    take(315);
    for (unsigned i = 0; i < 62; ++i) {
        /* Increasing ETA/report counters and a planned instruction do
           not identify a current maneuver, even on an active route. */
        const uint64_t ms = 400 + 1000 * i;
        observe(ms, F15_MANEUVER_RIGHT, 270);
        report.kind = F15_BG_NO_CUE;
        assert(push(ms).display.clear && !f15_background_pending(&session).revision);
    }
    pair(62000, F15_MANEUVER_LEFT, 170);
    take(62303);
    first(62400, 99, 120);
    first(62500, F15_MANEUVER_LEFT, 1501);
    first(62600, F15_MANEUVER_LEFT, 0);
    first(62700, F15_MANEUVER_LEFT, 120);
    terminated(f15_background_stop(&session, F15_READ_EOF), F15_READ_EOF);
}

static void transition(void) {
    open_feed(F15_BG_INSTRUCTION);
    first(10, F15_MANEUVER_RIGHT, 40);
    observe(309, F15_MANEUVER_RIGHT, 40);
    assert(!push(309).display.clear && !f15_background_pending(&session).revision);
    monitor(315);
    assert(!f15_background_tick(&session, 315, &watch).display.bgra);
    assert(!f15_background_pending(&session).revision); /* time alone cannot confirm */
    observe(320, F15_MANEUVER_RIGHT, 40);
    assert(!push(320).display.clear);
    take(325);
    first(400, F15_MANEUVER_UTURN_RIGHT, 270);
    observe(710, F15_MANEUVER_UTURN_RIGHT, 270);
    memset(plane, 37, sizeof plane);
    assert(push(710).display.clear && !f15_background_pending(&session).revision);
    pair(800, F15_MANEUVER_UTURN_RIGHT, 270);
    /* A new step invalidates queued pixels before any more frames. */
    ++watch.display.step;
    monitor(1110);
    assert(f15_background_tick(&session, 1110, &watch).display.clear);
    assert(!f15_background_pending(&session).revision);
    pair(1120, F15_MANEUVER_UTURN_RIGHT, 270);
    take(1424);
    /* A gap longer than the original sample lease restarts agreement. */
    first(2700, F15_MANEUVER_UTURN_RIGHT, 270);
    observe(2800, F15_MANEUVER_UTURN_RIGHT, 270);
    assert(!push(2800).display.clear && !f15_background_pending(&session).revision);
    terminated(f15_background_take(&session, 2800, &watch, f15_background_pending(&session)), F15_READ_REVOKED);
}

static void independent_card(void) {
    open_feed(F15_BG_INSTRUCTION);
    pair(10, F15_MANEUVER_LEFT, 140);
    take(315);
    /* A fresh sequence of identical bad labels still cannot authorize
       the wrong number. First mismatch withdraws the visible turn. */
    for (unsigned i = 0; i < 10; ++i) {
        const uint64_t ms = 400 + i * 320;
        observe(ms, F15_MANEUVER_LEFT, i < 2 ? 140 : 1000);
        if (i < 4) {
            /* A missing leading 1 or a missing k on a kilometre label. */
            instruction_draw(plane, STRIDE, F15_MANEUVER_LEFT, i < 2 ? 40 : 1);
        } else if (i < 6) report.direction = F15_MANEUVER_RIGHT;
        else if (i < 8) report.distance_m = 0;
        else report.direction = 0;
        assert(push(ms).display.clear && !f15_background_pending(&session).revision);
    }
    pair(3900, F15_MANEUVER_LEFT, 80);
    observe(4300, F15_MANEUVER_LEFT, 80);
    report.direction = report.distance_m = 0;
    assert(push(4300).display.clear && !f15_background_pending(&session).revision);
    pair(4400, F15_MANEUVER_LEFT, 80);
    take(4705);
    terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
}

static void black_report(uint64_t ms, uint32_t next) {
    /* A synthetic second row is deliberately outside the current turn.
       Even a perfectly recognized picture needs independent facts. */
    instruction_pen later = {plane, STRIDE, 1190, 142, 1};
    observe(ms, F15_MANEUVER_RIGHT, 40);
    instruction_black(plane, STRIDE, report.direction, report.distance_m, 42, 97, 35);
    instruction_symbol(later, next);
}

static void hidden_restart(void) {
    open_feed(F15_BG_INSTRUCTION);
    black_report(10, F15_MANEUVER_RIGHT);
    assert(push(10).display.clear && !session.ready);
    black_report(310, F15_MANEUVER_RIGHT);
    assert(!push(310).display.clear);
    memcpy(baseline, take(315).display.bgra, sizeof baseline);
    black_report(330, F15_MANEUVER_RIGHT);
    assert(!push(330).display.clear);
    const f15_background_ticket old = f15_background_pending(&session);
    assert(old.revision);
    terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
    terminated(f15_background_take(&session, 340, &watch, old), F15_READ_CLOSED);

    /* The main screen does not appear anywhere in this trace. The new
       route has the same current instruction and a different later one.
       It cannot reuse the previous ticket or the previous agreement. */
    ++watch.display.owner.generation;
    ++watch.binding;
    assert(f15_background_open(&session, 400, 21, 23, 23, watch.binding, LAYOUT, F15_BG_INSTRUCTION));
    black_report(410, F15_MANEUVER_LEFT);
    assert(push(410).display.clear && !session.ready);
    black_report(710, F15_MANEUVER_LEFT);
    assert(!push(710).display.clear);
    assert(!memcmp(baseline, take(715).display.bgra, sizeof baseline));
    black_report(740, F15_MANEUVER_LEFT);
    assert(!push(740).display.clear && session.ready);
    monitor(745);
    terminated(f15_background_take(&session, 745, &watch, old), F15_READ_REVOKED);
}

static void covered_digit(void) {
    /* A bright vertical mark can close a loop and change 15 to 16 or
       19 to 18. Repeated mismatches never qualify as a new distance. */
    for (unsigned n = 0; n < 2; ++n) {
        open_feed(F15_BG_INSTRUCTION);
        const uint32_t distance = n ? 19 : 15;
        pair(10, F15_MANEUVER_LEFT, distance);
        take(315);
        observe(330, F15_MANEUVER_LEFT, distance);
        assert(!push(330).display.clear && session.ready);
        for (uint64_t t = 350; t <= 650; t += 300) {
            observe(t, F15_MANEUVER_LEFT, distance);
            instruction_black(plane, STRIDE, report.direction, distance, 42, 97, 35);
            for (unsigned y = 35; y < 53+2*n; ++y)
                memset(plane + y*STRIDE + 121, 247, n+1);
            assert(push(t).display.clear && !session.ready);
            assert(!memcmp(session.owner.consumer.surface, blank, sizeof blank));
        }
        pair(700, F15_MANEUVER_LEFT, distance);
        take(1005);
        terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
    }
}

static void conflicting_card(void) {
    /* A dropout may hide the arrowhead of a U-turn. Two overlapping
       labels may resemble a third number. Test a perfectly legible
       wrong label too, so no change in pixel recognition can mask a
       broken comparison with the independent maneuver. */
    const uint32_t turns[] = {F15_MANEUVER_UTURN_LEFT, F15_MANEUVER_UTURN_RIGHT};
    for (unsigned side = 0; side < 2; ++side) {
        const uint32_t turn = turns[side];
        const uint32_t opposite = side ? F15_MANEUVER_LEFT : F15_MANEUVER_RIGHT;
        const uint32_t m = side ? 830 : 380;
        for (int fault = 0; fault < 4; ++fault) {
            open_feed(F15_BG_INSTRUCTION);
            pair(10, turn, m);
            take(315);
            for (uint64_t t = 350; t <= 650; t += 300) {
                observe(t, turn, m);
                instruction_black(plane, STRIDE, fault == 0 ? opposite : turn,
                                  fault == 1 ? 880 : m, 42, 97, 35);
                if (fault == 2) {
                    for (int y = 64; y < 91; ++y)
                        memset(plane + y*STRIDE + (side ? 36 : 50), 0, 27);
                }
                if (fault == 3) {
                    const instruction_pen p = {plane, STRIDE, 97, 35, 1};
                    instruction_label(p, side ? 380 : 830);
                }
                assert(push(t).display.clear && !f15_background_pending(&session).revision);
                assert(!memcmp(session.owner.consumer.surface, blank, sizeof blank));
            }
            pair(700, turn, m);
            take(1005);
            terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
        }
    }
}

static void changing_distance(uint32_t source) {
    open_feed(source);
    /* Incoming values can be fresh, correct and still change too fast
       for two equal samples. Do not invent a countdown between them. */
    for (uint32_t i = 0; i < 20; ++i)
        first(50 + i * 500, F15_MANEUVER_LEFT, 300 - i * 10);
    observe(10050, F15_MANEUVER_LEFT, 110);
    assert(!push(10050).display.clear);
    take(10055);
    terminated(f15_background_stop(&session, F15_READ_END), F15_READ_END);
}

static void layout_changes(uint32_t source) {
    /* A real display monitor can report a cold-start or wake layout
       change without changing the route, priority or destination. */
    for (unsigned point = 0; point < 3; ++point) {
        for (unsigned fault = 0; fault < 43; ++fault) {
            open_feed(source);
            pair(10, F15_MANEUVER_RIGHT, 40);
            watch.bmw.signs = F15_BMW_SIGNS_RESERVED;
            take(315);
            watch.bmw.signs = F15_BMW_VISIBLE;
            observe(350, F15_MANEUVER_RIGHT, 40);
            assert(!push(350).display.clear);
            const f15_background_ticket t = f15_background_pending(&session);
            assert(t.layout == LAYOUT && t.revision);
            observe(390, F15_MANEUVER_RIGHT, 40);
            f15_hud_protection *p = &watch.bmw;
            f15_hud_regions *r = &p->regions;
            switch (fault) {
                case 0: watch.target.epoch = 0; break;
                case 1: watch.target.epoch++; break;
                case 2: watch.target.profile++; break;
                case 3: watch.target.width = 288; break;
                case 4: watch.target.height = 148; break;
                case 5: watch.target.x = -1; break;
                case 6: watch.target.y = 1; break;
                /* The nominal bitmap can be right while the actual
                   projection obscures factory information. */
                case 7: *p = (f15_hud_protection){.observed_ms = 0}; break;
                case 8: --p->observed_ms; break;
                case 9: ++p->observed_ms; break;
                case 10: ++p->destination; break;
                case 11: ++p->layout; break;
                case 12: p->speed = 0; break;
                case 13: p->speed = F15_BMW_SIGNS_RESERVED; break;
                case 14: p->signs = 0; break;
                case 15: p->signs = 3; break;
                case 16: r->guidance.right = 0; break;
                case 17: r->speed.bottom = -1; break;
                case 18: r->signs.top = 50; break;
                case 19: r->speed.right = 1; break;
                case 20: r->signs.top = 29; break;
                case 21: r->signs.top = 29; p->signs = F15_BMW_SIGNS_RESERVED; break;
                case 22: r->guidance.left = 1; break;
                case 23: r->guidance.right--; break;
                case 24: r->guidance.top++; break;
                case 25: r->guidance.bottom--; break;
                case 26: r->speed.left--; break;
                case 27: r->signs.bottom++; break;
                case 28: r->guidance = (f15_hud_box){INT32_MIN, INT32_MIN, INT32_MAX, INT32_MAX}; break;
                case 29: r->signs = r->speed; break;
                case 30: r->signs = r->speed; p->signs = F15_BMW_SIGNS_RESERVED; break;
                /* The aggregate profile still advertises two slots and a
                   valid nominal box throughout each of these changes. */
                case 31: p->pictures[0] = (f15_hud_picture){1,0,0}; break;
                case 32: p->pictures[1] = (f15_hud_picture){2,0,0}; break;
                case 33: p->pictures[0].identity = 0; break;
                case 34: p->pictures[1].identity = 0; break;
                case 35: p->pictures[1] = p->pictures[0]; break;
                case 36: p->pictures[0].identity = 3; break;
                case 37: p->pictures[1].identity = 3; break;
                case 38: p->pictures[0].identity = 2; p->pictures[1].identity = 1; break;
                case 39: p->pictures[0].width--; break;
                case 40: p->pictures[0].height++; break;
                case 41: p->pictures[1].width++; break;
                case 42: p->pictures[1].height--; break;
            }
            if (point == 0) terminated(push(390), F15_READ_REVOKED);
            if (point == 1) terminated(f15_background_tick(&session, 390, &watch), F15_READ_REVOKED);
            if (point == 2) terminated(f15_background_take(&session, 390, &watch, t), F15_READ_REVOKED);
            assert(!session.layout);
            terminated(f15_background_take(&session, 390, &watch, t), F15_READ_CLOSED);
        }
    }
    open_feed(source);
    watch.bmw.regions.speed = (f15_hud_box){40, 0, INT32_MAX, 15};
    watch.bmw.regions.signs = (f15_hud_box){0, INT32_MIN, 30, 0};
    pair(10, F15_MANEUVER_RIGHT, 40);
    f15_background_ticket stale = f15_background_pending(&session);
    ++stale.layout;
    monitor(315);
    terminated(f15_background_take(&session, 315, &watch, stale), F15_READ_REVOKED);
    /* Reject unknown protection before interpreting the first report. */
    open_feed(source);
    observe(10, F15_MANEUVER_RIGHT, 40);
    watch.bmw.signs = 0;
    report.luma = NULL;
    terminated(push(10), F15_READ_REVOKED);

    /* Contradictory factory reservations fail even on the first read. */
    for (unsigned i = 0; i < 2; ++i) {
        open_feed(source);
        observe(10, F15_MANEUVER_RIGHT, 40);
        watch.bmw.regions.signs = (f15_hud_box){-50, 19, -29, 50};
        if (i) watch.bmw.signs = F15_BMW_SIGNS_RESERVED;
        terminated(push(10), F15_READ_REVOKED);
    }
}

static void priority_time(uint32_t source) {
    for (unsigned i = 0; i < 6; ++i) {
        open_feed(source);
        pair(10, F15_MANEUVER_RIGHT, 40);
        take(315);
        observe(350, F15_MANEUVER_RIGHT, 40);
        assert(!push(350).display.clear && session.ready);
        observe(1400, F15_MANEUVER_RIGHT, 40);
        report.owner.priority = i & 1 ? F15_MANEUVER_WARNING : F15_MANEUVER_BMW;
        if (i < 2) report.owner.priority_ms = 1500;
        if (i == 2) report.owner.route_ms = 345;
        if (i == 3) {
            report.owner.route_ms = 360;
            report.observed_ms = 361;
            report.owner.priority_ms = 362;
            monitor(1600);
        }
        terminated(push(i == 3 ? 1600 : 1400), i < 4 ? F15_READ_REVOKED :
                   (i == 4 ? F15_READ_FACTORY : F15_READ_YIELD));
    }
}

/* A separately authorized subscription can reuse the same screen,
   revision number and turn before the first picture's deadline. A
   delayed callback cannot cross that boundary. The second warning must
   revoke even the fresh picture at its final presentation check. */
static void repeat_warning(f15_background_ticket previous, unsigned sign) {
    ++watch.display.owner.generation;
    ++watch.binding;
    assert(f15_background_open(&session, 400, watch.display.owner.session,
        watch.display.owner.generation, watch.display.destination, watch.binding,
        watch.target.epoch, watch.source));
    observe(410, F15_MANEUVER_RIGHT, 40);
    report.revision = previous.revision - 1;
    assert(push(410).display.clear && !f15_background_pending(&session).revision);
    observe(710, F15_MANEUVER_RIGHT, 40);
    report.revision = previous.revision;
    assert(!push(710).display.clear);
    const f15_background_ticket current = f15_background_pending(&session);
    assert(current.revision == previous.revision && current.generation != previous.generation);
    const uint64_t deadline = take(715).display.expires_ms;
    monitor(720);
    assert(!f15_background_recheck(&session, 720, &watch, previous));
    assert(f15_background_recheck(&session, 720, &watch, current) == deadline);
    monitor(730);
    watch.bmw.signs = sign ? F15_BMW_VISIBLE : F15_BMW_SIGNS_RESERVED;
    watch.display.owner.priority = F15_MANEUVER_WARNING;
    assert(!f15_background_recheck(&session, 730, &watch, current));
    watch.display.owner.priority = F15_MANEUVER_AVAILABLE;
    monitor(740);
    assert(!f15_background_recheck(&session, 740, &watch, current));
    terminated(f15_background_tick(&session, 740, &watch), F15_READ_CLOSED);
}

/* A warning may take the guidance space in the same display sample as
   a new speed-limit sign. The newest phone sample can still be valid.
   The pending and visible cues must both yield before the next write. */
static void warning_transition(uint32_t source) {
    for (unsigned before = 0; before < 2; ++before)
        for (unsigned after = 0; after < 2; ++after)
            for (unsigned point = 0; point < 3; ++point) {
                open_feed(source);
                watch.bmw.signs = before ? F15_BMW_VISIBLE : F15_BMW_SIGNS_RESERVED;
                pair(10, F15_MANEUVER_RIGHT, 40);
                const f15_background_ticket previous = f15_background_pending(&session);
                take(315);
                observe(350, F15_MANEUVER_RIGHT, 40);
                assert(!push(350).display.clear);
                const f15_background_ticket t = f15_background_pending(&session);
                assert(t.revision && session.owner.consumer.queued_until);
                observe(370, F15_MANEUVER_RIGHT, 40);
                watch.display.owner.priority = F15_MANEUVER_WARNING;
                watch.bmw.signs = after ? F15_BMW_VISIBLE : F15_BMW_SIGNS_RESERVED;
                if (!point) terminated(push(370), F15_READ_YIELD);
                if (point == 1) terminated(f15_background_tick(&session, 370, &watch), F15_READ_YIELD);
                if (point == 2) terminated(f15_background_take(&session, 370, &watch, t), F15_READ_YIELD);
                watch.display.owner.priority = F15_MANEUVER_AVAILABLE;
                monitor(380);
                terminated(f15_background_take(&session, 380, &watch, t), F15_READ_CLOSED);
                repeat_warning(previous, before);
            }
}

/* A native owner such as a steering-wheel list claims the display.
   After a long idle, the same turn and revision can belong to a new route. */
static void media_handoff(uint32_t source) {
    const uint64_t back = 12 * 60 * 60 * 1000;
    for (unsigned delayed = 0; delayed < 2; ++delayed)
        for (unsigned fault = 0; fault < 3; ++fault) {
            open_feed(source);
            pair(10, F15_MANEUVER_RIGHT, 40);
            const f15_background_ticket old = f15_background_pending(&session);
            take(315);
            if (!delayed) {
                observe(350, F15_MANEUVER_RIGHT, 40);
                assert(!push(350).display.clear && session.ready);
            }
            monitor(370);
            watch.display.owner.priority = F15_MANEUVER_OCCUPIED;
            if (delayed) assert(!f15_background_recheck(&session, 370, &watch, old));
            else terminated(f15_background_take(&session, 370, &watch,
                            f15_background_pending(&session)), F15_READ_YIELD);

            watch.display.owner.priority = F15_MANEUVER_AVAILABLE;
            watch.display.owner.waze_guiding = 0;
            watch.bmw.signs = F15_BMW_SIGNS_RESERVED;
            monitor(380);
            terminated(f15_background_tick(&session, 380, &watch), F15_READ_CLOSED);
            monitor(back);
            terminated(f15_background_tick(&session, back, &watch), F15_READ_CLOSED);

            watch.display.owner.waze_guiding = 1;
            ++watch.display.owner.generation;
            ++watch.binding;
            assert(f15_background_open(&session, back, watch.display.owner.session,
                watch.display.owner.generation, watch.display.destination, watch.binding,
                watch.target.epoch, source));
            observe(back + 10, F15_MANEUVER_RIGHT, 40);
            report.revision = old.revision - 1;
            assert(push(back + 10).display.clear && !session.ready);
            observe(back + 310, F15_MANEUVER_RIGHT, 40);
            report.revision = old.revision;
            assert(!push(back + 310).display.clear);
            const f15_background_ticket fresh = f15_background_pending(&session);
            const uint64_t deadline = take(back + 315).display.expires_ms;
            watch.bmw.signs = F15_BMW_VISIBLE;
            monitor(back + 320);
            assert(!f15_background_recheck(&session, back + 320, &watch, old));
            assert(f15_background_recheck(&session, back + 320, &watch, fresh) == deadline);

            /* A valid phone update cannot override the display monitor. */
            observe(back + 330, F15_MANEUVER_RIGHT, 40);
            if (!fault) watch.display.owner.priority = F15_MANEUVER_WARNING;
            if (fault == 1) watch.bmw.speed = 0;
            if (fault == 2) watch.bmw.signs = 0;
            terminated(push(back + 330), fault ? F15_READ_REVOKED : F15_READ_YIELD);
        }
}

static void delayed_take(uint32_t source) {
    open_feed(source);
    pair(10, F15_MANEUVER_RIGHT, 40);
    f15_provider_result r = take(315);
    assert(r.display.expires_ms == 1506);
    memcpy(baseline, r.display.bgra, sizeof baseline);
    observe(1400, F15_MANEUVER_RIGHT, 40);
    assert(!push(1400).display.clear && f15_background_pending(&session).revision);
    monitor(1506);
    r = f15_background_tick(&session, 1506, &watch);
    assert(r.display.clear && !r.display.bgra && r.wake_ms == 2596);
    r = take(1510);
    assert(!r.display.clear && r.wake_ms == 2596);
    assert(!memcmp(baseline, r.display.bgra, sizeof baseline));
    observe(2200, F15_MANEUVER_RIGHT, 40);
    assert(!push(2200).display.clear && f15_background_pending(&session).revision);
    const f15_background_ticket t = f15_background_pending(&session);
    /* This time even the newer picture expires before its callback. */
    monitor(3396);
    assert(f15_background_tick(&session, 3396, &watch).display.clear);
    assert(!f15_background_pending(&session).revision);
    terminated(f15_background_take(&session, 3396, &watch, t), F15_READ_REVOKED);
}

static void stale_input(void) {
    for (unsigned i = 0; i < 5; ++i) {
        open_feed(F15_BG_INSTRUCTION);
        observe(100, F15_MANEUVER_LEFT, 170);
        watch.display.owner.route_ms = report.owner.route_ms;
        report.owner.priority_ms = 100;
        assert(push(100).display.clear);
        observe(110, F15_MANEUVER_LEFT, 170);
        /* Time stayed in the freshness window, but the independent
           monitor has overtaken the report or a source time repeated. */
        report.owner.route_ms = 97;
        report.observed_ms = 99;
        if (i == 0) report.owner.route_ms = 95;
        if (i == 1) report.owner.priority_ms = 99;
        if (i == 2) report.owner.route_ms = 96;
        if (i == 3) report.observed_ms = 98;
        if (i == 4) report.owner.priority_ms = 100;
        terminated(push(110), i < 2 ? F15_READ_REVOKED : F15_READ_INVALID);
    }

    for (unsigned i = 0; i < 4; ++i) {
        open_feed(F15_BG_INSTRUCTION);
        pair(100, F15_MANEUVER_RIGHT, 40);
        f15_background_ticket ticket = f15_background_pending(&session);
        if (i == 0) ++ticket.session;
        if (i == 1) ++ticket.generation;
        if (i == 2) ++ticket.destination;
        if (i == 3) ++ticket.revision;
        monitor(410);
        terminated(f15_background_take(&session, 410, &watch, ticket), F15_READ_REVOKED);
    }
}

static void rejection(void) {
    assert(!f15_background_pending(NULL).revision);
    assert(!f15_background_open(NULL, 1, 1, 1, 1, 1, LAYOUT, F15_BG_MANEUVER));
    assert(!f15_background_open(&session, 1, 1, 1, 1, 0, LAYOUT, F15_BG_MANEUVER));
    assert(!f15_background_open(&session, 1, 1, 1, 1, 1, 0, F15_BG_MANEUVER));
    assert(!f15_background_open(&session, 1, 1, 1, 1, 1, LAYOUT, F15_BG_NO_CUE));
    assert(!f15_background_open(&session, 0, 1, 1, 1, 1, LAYOUT, F15_BG_MANEUVER));
    terminated(f15_background_tick(NULL, 10, NULL), F15_READ_CLOSED);
    open_feed(F15_BG_INSTRUCTION);
    terminated(f15_background_tick(&session, 10, NULL), F15_READ_REVOKED);
    open_feed(F15_BG_MANEUVER);
    observe(10, F15_MANEUVER_LEFT, 20);
    terminated(f15_background_push(&session, 10, &watch, NULL), F15_READ_INVALID);

    /* Exercise every declaration of source, ownership and chronology
       independently. An invalid watch must never read the image. */
#define REJECT(mode,change,event) do { \
    open_feed(mode); observe(10, F15_MANEUVER_RIGHT, 40); change; \
    terminated(push(10), event); \
} while (0)
#define MON(change) REJECT(F15_BG_INSTRUCTION, change, F15_READ_REVOKED)
#define BAD(change) REJECT(F15_BG_INSTRUCTION, change, F15_READ_INVALID)
#define DATA(change) REJECT(F15_BG_MANEUVER, change, F15_READ_INVALID)
    MON(watch.binding++); MON(watch.source = F15_BG_MANEUVER);
    MON(watch.app = 0); MON(watch.units = F15_CARD_IMPERIAL);
    MON(watch.display.destination++); MON(watch.display.step = 0);
    MON(watch.display.owner.priority_ms--);
    MON(watch.width = 640); MON(watch.height = 480); MON(watch.dark = 0);
    REJECT(F15_BG_MANEUVER, watch.width++, F15_READ_REVOKED);
    REJECT(F15_BG_MANEUVER, watch.height++, F15_READ_REVOKED);
    REJECT(F15_BG_MANEUVER, watch.dark++, F15_READ_REVOKED);
    MON(watch.display.owner.session++); MON(watch.display.owner.generation++);
    MON(watch.display.owner.session++; watch.display.owner.priority = F15_MANEUVER_BMW);
    MON(report.owner.generation++; report.owner.priority = F15_MANEUVER_WARNING);
    MON(watch.display.owner.permitted = 0); MON(report.owner.waze_guiding = 0);
    MON(report.owner.priority = 99); MON(report.owner.priority_ms = 11);
    MON(report.owner.route_ms = 0); MON(watch.display.owner.route_ms = 11);
    BAD(report.binding++); BAD(report.revision = 0); BAD(report.step++);
    BAD(report.owner.route_ms = 10); BAD(report.owner.route_ms = 9);
    BAD(report.observed_ms = 10);
    BAD(report.luma = NULL); BAD(report.size = 0); BAD(report.stride--);
    BAD(report.kind = F15_BG_MANEUVER);
    BAD(report.kind = F15_BG_MANEUVER; report.luma = NULL; report.size = report.stride = 0);
    DATA(report.kind = F15_BG_INSTRUCTION);
    DATA(report.kind = 0); DATA(report.luma = plane); DATA(report.stride++);
    DATA(report.size++);
#undef DATA
#undef BAD
#undef MON
#undef REJECT
    open_feed(F15_BG_MANEUVER);
    observe(1300, F15_MANEUVER_RIGHT, 40);
    report.owner.route_ms = 100;
    terminated(push(1300), F15_READ_REVOKED);

    /* A fresh report can still have an unrepresentable expiration.
       Accept the last possible deadline, then retire even queued work
       if the paired turn owner refuses the following revision. */
    const uint64_t edge = UINT64_MAX - F15_RX_MAX_AGE_MS + 4;
    for (unsigned source = F15_BG_MANEUVER; source <= F15_BG_INSTRUCTION; ++source) {
        open_feed(source);
        pair(edge - 300, F15_MANEUVER_RIGHT, 40);
        assert(session.owner.consumer.queued_until == UINT64_MAX);
        observe(edge + 10, F15_MANEUVER_RIGHT, 40);
        terminated(push(edge + 10), F15_READ_INVALID);
    }

    for (unsigned i = 0; i < 12; ++i) {
        open_feed(F15_BG_MANEUVER);
        pair(100, F15_MANEUVER_RIGHT, 40);
        f15_background_ticket token = f15_background_pending(&session);
        monitor(410);
        if (i < 3) {
            watch.display.owner.priority = i == 0 ? F15_MANEUVER_BMW :
                i == 1 ? F15_MANEUVER_WARNING : F15_MANEUVER_OCCUPIED;
            terminated(f15_background_take(&session, 410, &watch, token),
                       i ? F15_READ_YIELD : F15_READ_FACTORY);
        } else if (i == 3 || i == 4) {
            if (i == 3) ++token.binding; else token.revision = 0;
            terminated(f15_background_take(&session, 410, &watch, token), F15_READ_REVOKED);
        } else if (i == 5) {
            watch.display.owner.route_ms = 398;
            terminated(f15_background_tick(&session, 410, &watch), F15_READ_REVOKED);
        } else if (i == 6) {
            monitor(399);
            watch.display.owner.route_ms = 399;
            terminated(f15_background_tick(&session, 399, &watch), F15_READ_REVOKED);
        } else if (i == 7) {
            watch.display.step = 2;
            assert(f15_background_tick(&session, 410, &watch).display.clear);
            watch.display.step = 1;
            terminated(f15_background_tick(&session, 410, &watch), F15_READ_REVOKED);
        } else if (i == 8) {
            observe(420, F15_MANEUVER_RIGHT, 40);
            report.revision = token.revision;
            terminated(push(420), F15_READ_INVALID);
        } else if (i == 9) {
            observe(420, F15_MANEUVER_RIGHT, 40);
            report.owner.route_ms = 395;
            terminated(push(420), F15_READ_REVOKED);
        } else if (i == 10) {
            watch.display.owner.route_ms = 400;
            terminated(f15_background_take(&session, 410, &watch, token), F15_READ_REVOKED);
        } else {
            take(410);
            terminated(f15_background_take(&session, 410, &watch, token), F15_READ_REVOKED);
        }
    }
}

int main(void) {
    pilot();
    recheck_after_take(F15_BG_MANEUVER);
    recheck_after_take(F15_BG_INSTRUCTION);
    route(F15_BG_MANEUVER);
    route(F15_BG_INSTRUCTION);
    layout_changes(F15_BG_MANEUVER);
    layout_changes(F15_BG_INSTRUCTION);
    delayed_take(F15_BG_MANEUVER);
    delayed_take(F15_BG_INSTRUCTION);
    stale_input();
    no_turn();
    transition();
    independent_card();
    hidden_restart();
    covered_digit();
    conflicting_card();
    priority_time(F15_BG_MANEUVER);
    priority_time(F15_BG_INSTRUCTION);
    warning_transition(F15_BG_MANEUVER);
    warning_transition(F15_BG_INSTRUCTION);
    media_handoff(F15_BG_MANEUVER);
    media_handoff(F15_BG_INSTRUCTION);
    changing_distance(F15_BG_INSTRUCTION);
    changing_distance(F15_BG_MANEUVER);
    rejection();
    return 0;
}
