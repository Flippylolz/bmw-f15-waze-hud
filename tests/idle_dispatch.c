/* Synthetic cold start, withdrawal and late display callbacks. The declarations
   in dispatch.c provide the same supervisor and two private test slots as the
   portable client. No center display, BMW hardware or real clock is involved. */
#define main dispatch_suite
#include "dispatch.c"
#undef main
#include <stdio.h>

static unsigned idle, repeats, fresh, stale, yields;

/* Keep original observation time distinct from transport time. */
static f15_background_report left(uint64_t ms) {
    f15_background_report r = {.binding = request.binding};
    r.owner = observation.watch.display.owner;
    r.owner.route_ms = ms - 4;
    r.owner.priority_ms = ms - 1;
    r.observed_ms = ms - 2;
    r.revision = ms + 100;
    r.step = observation.watch.display.step;
    r.kind = request.source;
    r.direction = F15_MANEUVER_LEFT;
    r.distance_m = 170;
    if (r.kind == F15_BG_INSTRUCTION) {
        r.stride = F15_INSTRUCTION_WIDTH;
        instruction_draw(plane, r.stride, r.direction, r.distance_m);
        r.luma = plane;
        r.size = sizeof plane;
    }
    return r;
}

static void start(uint32_t source) {
    reset(source);
    assert(f15_dispatch_open(&app, &pilot, &request, &host) && spent);
}

/* A display becoming ready late, or asking again, cannot authorize a left
   arrow without an active route from both independent observations. */
static void no_route(uint32_t source, unsigned missing) {
    for (unsigned i = 0; i <= 60; ++i) {
        const uint64_t ms = 100 + i * 1000;
        start(source);
        clock_at(ms);
        f15_background_report r = left(ms);
        if (missing & 1u) observation.watch.display.owner.waze_guiding = 0;
        if (missing & 2u) r.owner.waze_guiding = 0;
        ended(f15_dispatch_push(&app, &r), F15_READ_REVOKED);
        assert(turn(ms + 300, F15_MANEUVER_LEFT, 170).event == F15_READ_CLOSED);
        assert(!copies && !shows && !retires);
        ++idle;
    }
}

static f15_background_report stage_left(uint32_t source) {
    start(source);
    assert(turn(10, F15_MANEUVER_LEFT, 170).event == F15_READ_CLEAR);
    clock_at(310);
    f15_background_report r = left(310);
    assert(f15_dispatch_push(&app, &r).queued);
    assert(tick(312).event == F15_READ_READY && copies == 1 && !shows);
    assert(hidden.direction == F15_MANEUVER_LEFT && hidden.distance_m == 170);
    return r;
}

static void canceled(uint32_t source, unsigned visible_first) {
    const f15_background_report r = stage_left(source);
    const f15_background_ticket ticket = hidden.ticket;
    if (visible_first) assert(show(313).event == F15_READ_BITMAP);
    observation.watch.display.owner.waze_guiding = 0;
    ended(tick(330), F15_READ_REVOKED);
    for (unsigned i = 0; i <= 60; ++i) {
        clock_at(400 + i * 1000);
        assert(f15_dispatch_push(&app, &r).event == F15_READ_CLOSED);
        assert(f15_dispatch_present(&app, ticket).event == F15_READ_CLOSED);
        assert(copies == 1 && shows == (int)visible_first && retires == 1);
        ++repeats;
    }

    /* A fresh supervisor grants a different session and binding. A late
       completion for the old slot must neither show nor cancel the new one. */
    reset(source);
    request.session = ++observation.watch.display.owner.session;
    request.binding = ++observation.watch.binding;
    assert(f15_dispatch_open(&app, &pilot, &request, &host) && spent);
    assert(push(62010, 40).event == F15_READ_CLEAR && !copies);
    assert(push(62310, 40).queued && tick(62312).event == F15_READ_READY);
    const f15_background_ticket current = hidden.ticket;
    clock_at(62313);
    assert(f15_dispatch_present(&app, ticket).event == F15_READ_DROPPED);
    assert(f15_dispatch_same_ticket(current, hidden.ticket) && !shows && !retires);
    assert(show(62314).event == F15_READ_BITMAP && shows == 1);
    assert(shown.direction == F15_MANEUVER_RIGHT && shown.distance_m == 40);
    assert(shown.expires_ms == 62306 + F15_RX_MAX_AGE_MS);
    ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
    ++fresh;
}

static void repeat_after_second(uint32_t source, int new_revision) {
    f15_background_report r = stage_left(source);
    assert(show(313).event == F15_READ_BITMAP);
    clock_at(1310);
    if (new_revision) ++r.revision;
    ended(f15_dispatch_push(&app, &r), new_revision ? F15_READ_REVOKED : F15_READ_INVALID);
    assert(copies == 1 && shows == 1 && retires == 1);
    ++stale;
}

static void return_to_bmw(uint32_t source, unsigned loss) {
    (void)stage_left(source);
    if (loss == 1) observation.watch.bmw.speed = 0;
    if (loss == 2) observation.watch.bmw.signs = 0;
    if (loss == 3) observation.watch.display.owner.priority = F15_MANEUVER_BMW;
    ended(show(313), loss == 3 ? F15_READ_FACTORY : F15_READ_REVOKED);
    assert(copies == 1 && !shows && retires == 1);
    ++yields;
}

int main(void) {
    const uint32_t sources[] = {F15_BG_MANEUVER, F15_BG_INSTRUCTION};
    for (unsigned j = 0; j < 2; ++j) {
        const uint32_t source = sources[j];
        for (unsigned i = 1; i <= 3; ++i) {
            no_route(source, i);
            return_to_bmw(source, i);
        }
        canceled(source, 0);
        canceled(source, 1);
        repeat_after_second(source, 0);
        repeat_after_second(source, 1);
    }
    assert(idle == 366 && repeats == 244 && fresh == 4 && stale == 4 && yields == 6);
    printf("IDLE_DISPATCH_PASS idle=%u repeats=%u restarts=%u stale=%u bmw=%u simulated=1\n",
           idle, repeats, fresh, stale, yields);
    return 0;
}
