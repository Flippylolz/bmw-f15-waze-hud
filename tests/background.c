/* A center screen is deliberately missing from this client. Input comes
   from the independent source, even while another app is in front. */
#undef NDEBUG
#include "f15_background.h"
#include "instruction_drawing.h"
#include <assert.h>
#include <string.h>

enum { STRIDE = 1296, FEED = 71 };
static f15_background session;
static f15_background_watch watch;
static f15_background_report report;
static uint8_t plane[STRIDE * F15_INSTRUCTION_HEIGHT];
static uint8_t baseline[F15_READ_BYTES], blank[F15_READ_BYTES];

static void open_feed(uint32_t source) {
    assert(f15_background_open(&session, 1, 21, 22, 23, FEED, source));
    assert(!f15_background_pending(&session).revision);
    memset(&watch, 0, sizeof watch);
    watch.binding = FEED;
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
    report.binding = FEED;
    report.revision = ms + 100;
    report.kind = watch.source;
    if (watch.source == F15_BG_MANEUVER) {
        report.direction = direction;
        report.distance_m = metres;
    } else {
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
    assert(!f15_background_open(NULL, 1, 1, 1, 1, 1, F15_BG_MANEUVER));
    assert(!f15_background_open(&session, 1, 1, 1, 1, 0, F15_BG_MANEUVER));
    assert(!f15_background_open(&session, 1, 1, 1, 1, 1, F15_BG_NO_CUE));
    assert(!f15_background_open(&session, 0, 1, 1, 1, 1, F15_BG_MANEUVER));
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
    BAD(report.direction++); BAD(report.distance_m++);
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
    route(F15_BG_MANEUVER);
    route(F15_BG_INSTRUCTION);
    delayed_take(F15_BG_MANEUVER);
    delayed_take(F15_BG_INSTRUCTION);
    stale_input();
    no_turn();
    transition();
    rejection();
    return 0;
}
