/* A deterministic, independent model of the public subscription contract.
   Use generated images and explicit reports. Only compare the operation
   results and public tickets. No clock, device or private SDK state. */
#undef NDEBUG
#include "f15_background.h"
#include "instruction_drawing.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { scripts = 500, actions = 25, stride = 1280, labels = 7 };
static const unsigned direction[labels] = {
    0, F15_MANEUVER_LEFT, F15_MANEUVER_LEFT, F15_MANEUVER_RIGHT,
    F15_MANEUVER_UTURN_LEFT, F15_MANEUVER_UTURN_RIGHT, F15_MANEUVER_UTURN_RIGHT
};
static const unsigned distance[labels] = {0, 10, 40, 40, 120, 120, 80};
static uint8_t frames[labels][stride * F15_INSTRUCTION_HEIGHT];
static f15_background session;
static f15_background_watch watch;
static f15_background_ticket ticket;

typedef struct {
    uint64_t now, candidate, pending, visible, due, revision, step;
    unsigned label, count, known;
} model;

static unsigned script, action, pictures, overlaps;
static uint32_t seed = 0x985ea980u;
static unsigned sample(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static void start(model *m, unsigned source) {
    *m = (model){.now = ((uint64_t)1 << 34) + script * 1000, .step = 1};
    assert(f15_background_open(&session, m->now, script, script+10, script+20, script+30,
                               script+40, source));
    watch = (f15_background_watch){
        .display = {.owner = {script, script+10, 0, 0, 1, 1, F15_MANEUVER_AVAILABLE},
                    .destination = script+20, .step = 1},
        .binding = script+30, .source = source, .app = F15_RX_WAZE, .units = F15_CARD_METRIC,
        .target = {script+40, F15_BG_6WA_HUD, 286, 150, 0, 0},
        .bmw = {script+20, script+40, 0, {{0,0,20,20}, {25,0,40,20}, {0,-20,20,-5}},
                F15_BMW_VISIBLE, F15_BMW_VISIBLE, {{1,286,150}, {2,286,150}}}
    };
    if (source == F15_BG_INSTRUCTION) {
        watch.width = 1280;
        watch.height = 200;
        watch.dark = 1;
    }
}

static void monitor(const model *m) {
    watch.bmw.observed_ms = m->now;
    watch.bmw.signs = (m->now & 1) ? F15_BMW_VISIBLE : F15_BMW_SIGNS_RESERVED;
    watch.display.owner.route_ms = m->now - 1;
    watch.display.owner.priority_ms = m->now;
    watch.display.step = m->step;
}

static void forget(model *m) {
    m->pending = m->due = m->visible = m->candidate = 0;
    m->count = m->label = 0;
}

static void verify(const model *m, int clear, int bitmap, f15_provider_result r, unsigned op) {
    f15_background_ticket t = f15_background_pending(&session);
    if (f15_read_terminal(r.display.event) || !!r.display.clear != clear ||
        !!r.display.bgra != bitmap || (r.display.event == F15_READ_BITMAP) != bitmap ||
        r.display.expires_ms != m->visible || r.wake_ms != (m->visible ? m->visible : m->due) ||
        t.revision != m->pending || r.output || r.length ||
        (m->pending && (t.session != script || t.generation != script+10 ||
                        t.destination != script+20 || t.binding != script+30))) {
        fprintf(stderr, "Background script %u, action %u, operation %u, event %u\n",
                script, action, op, r.display.event);
        exit(1);
    }
}

static void run(model *m) {
    static const unsigned delays[] = {
        5, 6, 9, 10, 13, 16, 50, 100, 150, 299, 300, 301, 600, 900, 1195, 1196, 1197, 1200, 1201
    };
    uint64_t next = m->now + delays[sample() % (sizeof delays / sizeof *delays)];
    unsigned op = sample() % 100;
    /* Exercise the exact expiry of a candidate, a queue or its predecessor. */
    if (sample()%4 == 0 && m->visible > m->now+4) next = m->visible;
    else if (sample()%4 == 0 && m->due > m->now+4) next = m->due;
    m->now = next;
    int clear = 0, bitmap = 0;
    if (m->visible && m->now >= m->visible) {
        m->visible = 0;
        clear = 1;
        /* Let the timer run first on alternate overlaps. A clear of the
           predecessor must leave the later ticket valid. */
        if (m->due > m->now && m->pending && ++overlaps % 2) op = 24;
    }
    if (m->due && m->now >= m->due) {
        forget(m);
        clear = 1;
    }

    f15_provider_result r;
    if (op < 6) {
        /* The display monitor learns of the next step before the source. */
        ++m->step;
        forget(m);
        clear = m->known;
        monitor(m);
        r = f15_background_tick(&session, m->now, &watch);
    } else if (op < 24 && m->pending) {
        monitor(m);
        r = f15_background_take(&session, m->now, &watch, ticket);
        m->pending = 0;
        m->visible = m->due;
        bitmap = 1;
        ++pictures;
    } else if (op < 32) {
        monitor(m);
        r = f15_background_tick(&session, m->now, &watch);
    } else {
        unsigned label = m->label;
        if (op < 40) label = 0;
        else if (op < 56 || !label) label = 1 + sample() % (labels - 1);
        if (op >= 93) {
            ++m->step;
            forget(m);
            clear = 1;
        }
        monitor(m);
        f15_background_report f = {
            .owner = watch.display.owner, .binding = watch.binding, .revision = ++m->revision,
            .step = m->step, .observed_ms = m->now-2, .kind = watch.source
        };
        f.owner.route_ms = m->now - 4;
        f.owner.priority_ms = m->now - 1;
        f.direction = direction[label];
        f.distance_m = distance[label];
        if (!label && sample()%2 == 0) f.kind = F15_BG_NO_CUE;
        else if (watch.source == F15_BG_INSTRUCTION) {
            f.luma = frames[label];
            f.stride = stride;
            f.size = sizeof frames[0];
        }
        if (!label || label != m->label) {
            forget(m);
            clear = 1;
        }
        if (label) {
            if (!m->count) m->candidate = f.observed_ms;
            m->label = label;
            ++m->count;
            m->due = f.owner.route_ms + 1200;
            if (m->count >= 2 && (watch.source == F15_BG_MANEUVER ||
                                  f.observed_ms - m->candidate >= 300))
                m->pending = f.revision;
        }
        r = f15_background_push(&session, m->now, &watch, &f);
        ticket = f15_background_pending(&session);
    }
    m->known = 1;
    verify(m, clear, bitmap, r, op);
}

/* Retire the feed from its final candidate, queue or visible state. */
static void veto(model *m) {
    unsigned fault = sample() % 12;
    m->now += 5;
    monitor(m);
    switch (fault) {
    case 0: ++watch.display.owner.session; break;
    case 1: ++watch.display.owner.generation; break;
    case 2: watch.display.owner.waze_guiding = 0; break;
    case 3: watch.display.owner.permitted = 0; break;
    case 4: watch.display.owner.priority = F15_MANEUVER_WARNING; break;
    case 5: watch.display.owner.priority = F15_MANEUVER_BMW; break;
    case 6: watch.display.owner.priority = F15_MANEUVER_OCCUPIED; break;
    case 7: ++watch.display.destination; break;
    case 8: ++watch.binding; break;
    case 9: watch.app = 0; break;
    case 10: watch.units = F15_CARD_IMPERIAL; break;
    case 11: watch.display.owner.route_ms = m->now - 1200; break;
    }
    f15_provider_result r = m->pending && sample()%2 ?
        f15_background_take(&session, m->now, &watch, ticket) :
        f15_background_tick(&session, m->now, &watch);
    unsigned reason = fault == 5 ? F15_READ_FACTORY :
                      fault == 4 || fault == 6 ? F15_READ_YIELD : F15_READ_REVOKED;
    assert(r.display.event == reason && r.display.clear && !r.display.bgra);
    assert(!r.display.expires_ms && !r.wake_ms && !f15_background_pending(&session).revision);
    assert(f15_background_stop(&session, F15_READ_END).display.event == F15_READ_CLOSED);
}

/* Independent 64-bit intersection lengths, including the two limits
   of the signed coordinate type. A zero length means touching only. */
static int intersects(f15_hud_box a, f15_hud_box b) {
    const int64_t x = a.left > b.left ? a.left : b.left;
    const int64_t y = a.top > b.top ? a.top : b.top;
    return (a.right < b.right ? a.right : b.right) - x > 0 &&
           (a.bottom < b.bottom ? a.bottom : b.bottom) - y > 0;
}

static void protection_model(void) {
    static const int32_t edges[] = {INT32_MIN,-3,-2,-1,0,1,2,3,INT32_MAX};
    enum { count = sizeof edges / sizeof edges[0] };
    unsigned accepted = 0, rejected = 0, factory_conflicts = 0;
    for (unsigned path = 0; path < 2; ++path)
    for (unsigned reserved = 0; reserved < 2; ++reserved)
    for (unsigned area = 0; area < 3; ++area)
    for (unsigned k = 0; k < count*count*count*count; ++k) {
        model m;
        ++script;
        start(&m, path ? F15_BG_INSTRUCTION : F15_BG_MANEUVER);
        m.now += reserved ? 2 : 1;
        monitor(&m);
        f15_hud_regions r = {{-1,-1,1,1}, {-3,-1,-1,1}, {1,-1,3,1}};
        f15_hud_box *boxes[] = {&r.guidance, &r.speed, &r.signs};
        const f15_hud_box b = {
            edges[k%count], edges[k/count%count],
            edges[k/count/count%count], edges[k/count/count/count]
        };
        *boxes[area] = b;
        watch.bmw.regions = r;
        int ok = intersects(b,b) && !intersects(r.guidance,r.speed) &&
                 !intersects(r.guidance,r.signs);
        if (ok && intersects(r.speed,r.signs)) {
            ++factory_conflicts;
            ok = 0;
        }
        const f15_provider_result t = f15_background_tick(&session, m.now, &watch);
        assert(!t.display.bgra && !t.wake_ms && !f15_background_pending(&session).revision);
        if (ok) {
            assert(t.display.event == F15_READ_NONE && !t.display.clear);
            assert(f15_background_stop(&session, F15_READ_END).display.clear);
            ++accepted;
        } else {
            assert(t.display.event == F15_READ_REVOKED && t.display.clear);
            assert(f15_background_stop(&session, F15_READ_END).display.event == F15_READ_CLOSED);
            ++rejected;
        }
    }
    assert(accepted == 7008 && rejected == 71724 && factory_conflicts == 960);
    printf("BMW protection. %u layouts, %u accepted, %u rejected including %u speed/sign overlaps.\n",
           accepted+rejected, accepted, rejected, factory_conflicts);
}

/* Only the first four entries can describe one picture. Cross every
   ordered pair so an empty area next to a full one fails either way. */
static void picture_model(void) {
    static const f15_hud_picture choices[] = {
        {1,286,150}, {2,286,150}, {42,286,150}, {UINT32_MAX,286,150},
        {0,286,150}, {3,0,0}, {3,0,150}, {3,286,0},
        {3,250,116}, {3,150,286}, {3,285,150}, {3,287,150},
        {3,286,149}, {3,286,151}, {3,UINT32_MAX,UINT32_MAX},
        {3,65536u+286,65536u+150}  /* truncation would look valid */
    };
    enum { count = sizeof choices / sizeof choices[0] };
    unsigned accepted = 0, rejected = 0;
    for (unsigned path = 0; path < 2; ++path)
    for (unsigned i = 0; i < count; ++i)
    for (unsigned j = 0; j < count; ++j) {
        model m;
        ++script;
        start(&m, path ? F15_BG_INSTRUCTION : F15_BG_MANEUVER);
        ++m.now;
        monitor(&m);
        watch.bmw.pictures[0] = choices[i];
        watch.bmw.pictures[1] = choices[j];
        const int ok = i < 4 && j < 4 && i != j;
        const f15_provider_result r = f15_background_tick(&session, m.now, &watch);
        assert(r.display.event == (ok ? F15_READ_NONE : F15_READ_REVOKED));
        assert(r.display.clear == !ok && !r.display.bgra && !r.wake_ms);
        assert(!f15_background_pending(&session).revision);
        assert(f15_background_stop(&session, F15_READ_END).display.event ==
               (ok ? F15_READ_END : F15_READ_CLOSED));
        if (ok) ++accepted;
        else ++rejected;
    }
    assert(accepted == 24 && rejected == 488);
    printf("Picture pairs. %u initial checks, %u accepted, %u rejected.\n",
           accepted+rejected, accepted, rejected);
}

int main(void) {
    model m;
    for (unsigned i = 1; i < labels; ++i)
        instruction_draw(frames[i], stride, direction[i], distance[i]);
    for (script = 1; script <= scripts; ++script) {
        start(&m, script%2 ? F15_BG_INSTRUCTION : F15_BG_MANEUVER);
        for (action = 1; action <= actions; ++action) run(&m);
        veto(&m);
    }
    assert(pictures && overlaps);
    printf("Background model. %u operations, %u handoffs, %u overlapping expiries, %u vetoes.\n",
           scripts * actions, pictures, overlaps, scripts);
    protection_model();
    picture_model();
    return 0;
}
