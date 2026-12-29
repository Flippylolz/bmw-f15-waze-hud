#include "f15_update.h"
#include <string.h>

/* Identities are public content hashes. Never compare struct padding. */
static const uint8_t absent[32] = {0};

int f15_update_same(const f15_update_marker *a, const f15_update_marker *b) {
    return a && b && a->revision == b->revision && a->phase == b->phase &&
           a->held_off == b->held_off && !memcmp(a->package, b->package, 32) &&
           !memcmp(a->review, b->review, 32) && !memcmp(a->fallback, b->fallback, 32);
}

static int admissible(const f15_update_plan *p) {
    return p && f15_update_reviewable(&p->before) &&
           memcmp(p->candidate, absent, 32) && memcmp(p->review, absent, 32) &&
           memcmp(p->candidate, p->before.package, 32) && memcmp(p->review, p->before.review, 32);
}

static int suitable(const f15_update_host *h, const f15_update_plan *p) {
    return h && h->inspect && h->select && h->ready && admissible(p);
}

static f15_update_marker next(const f15_update_plan *p, uint32_t phase) {
    f15_update_marker m = p->before;
    m.revision += phase == F15_UPDATE_CHECKING ? 1 : 2;
    m.phase = phase;
    memcpy(m.fallback, p->before.package, 32);
    memcpy(m.review, p->review, 32);
    memcpy(m.package, p->candidate, 32);
    return m;
}

static int observed(const f15_update_host *h, const f15_update_plan *p,
                    const f15_update_marker *expected) {
    f15_update_marker live = {.revision = 0};
    return h->inspect(h->context, p, &live) == 1 && f15_update_same(&live, expected);
}

static int change(const f15_update_host *h, const f15_update_plan *p,
                  const f15_update_marker *from, const f15_update_marker *to) {
    /* A lost acknowledgement could also mean another operator won.
       Never repeat the swap or undo someone else's selection. */
    return h->select(h->context, p, from, to) == 1 && observed(h, p, to);
}

static int restore(const f15_update_host *h, const f15_update_plan *p,
                   const f15_update_marker *from) {
    f15_update_marker back = p->before;
    back.phase = F15_UPDATE_RESTORED;
    back.revision = from->revision + 1;
    memcpy(back.review, p->review, 32);
    /* Only the prior package has a retention guarantee after restoration. */
    memset(back.fallback, 0, 32);
    if (!change(h, p, from, &back) || h->ready(h->context, p, &back) != 1 ||
        !observed(h, p, &back)) return F15_UPDATE_UNKNOWN;
    return F15_UPDATE_BACK;
}

static int choose(const f15_update_host *host, const f15_update_plan *plan,
                  f15_update_confirmation *out) {
    if (!suitable(host, plan)) return F15_UPDATE_BLOCKED;
    const f15_update_plan p = *plan;
    const f15_update_host h = *host;
    const f15_update_marker checking = next(&p, F15_UPDATE_CHECKING);
    const f15_update_marker held = next(&p, F15_UPDATE_STABLE);
    if (!observed(&h, &p, &p.before) || h.ready(h.context, &p, &p.before) != 1)
        return F15_UPDATE_BLOCKED;
    if (!change(&h, &p, &p.before, &checking)) return F15_UPDATE_UNKNOWN;
    if (h.ready(h.context, &p, &checking) != 1) return restore(&h, &p, &checking);
    if (!change(&h, &p, &checking, &held)) return F15_UPDATE_UNKNOWN;
    if (h.ready(h.context, &p, &held) != 1) return restore(&h, &p, &held);
    if (!observed(&h, &p, &held)) return F15_UPDATE_UNKNOWN;
    if (out) {
        out->plan = p;
        out->held = held;
    }
    return F15_UPDATE_HELD;
}

int f15_update_select(const f15_update_host *host, const f15_update_plan *plan) {
    return choose(host, plan, NULL);
}

int f15_update_select_confirmed(const f15_update_host *host, const f15_update_plan *plan,
                                f15_update_confirmation *out) {
    if (!out) return F15_UPDATE_BLOCKED;
    memset(out, 0, sizeof *out);
    return choose(host, plan, out);
}

int f15_update_matches(const f15_update_confirmation *c, const f15_update_plan *p,
                       const f15_update_marker *live, const uint8_t package[32]) {
    if (!c || !package || !admissible(p)) return 0;
    const f15_update_marker held = next(p, F15_UPDATE_STABLE);
    return f15_update_same(&c->plan.before, &p->before) &&
           !memcmp(c->plan.review, p->review, 32) &&
           !memcmp(c->plan.candidate, p->candidate, 32) &&
           !memcmp(package, p->candidate, 32) &&
           f15_update_same(&c->held, &held) && f15_update_same(live, &held);
}

int f15_update_restore(const f15_update_host *host, const f15_update_plan *plan) {
    if (!suitable(host, plan)) return F15_UPDATE_BLOCKED;
    const f15_update_plan p = *plan;
    const f15_update_host h = *host;
    const f15_update_marker checking = next(&p, F15_UPDATE_CHECKING);
    const f15_update_marker held = next(&p, F15_UPDATE_STABLE);
    f15_update_marker live = {.revision = 0};
    if (h.inspect(h.context, &p, &live) != 1) return F15_UPDATE_UNKNOWN;
    if (!f15_update_same(&live, &checking) && !f15_update_same(&live, &held))
        return F15_UPDATE_BLOCKED;
    return restore(&h, &p, &live);
}
