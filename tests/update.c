/* Inactive release selection. No loader, persistent files or system callbacks. */
#undef NDEBUG
#include "f15_update.h"
#include <assert.h>
#include <string.h>

typedef struct {
    f15_update_marker slot;
    int reads, swaps, qualifications;
    int lost_read, lost_swap, not_ready, race, wrong_read, before_change;
} fixture;

static fixture db;
static f15_update_plan plan;

static int inspect(void *context, const f15_update_plan *p, f15_update_marker *out) {
    fixture *f = context;
    assert(f == &db && p->candidate[0] == 2);
    *out = f->slot;
    if (++f->reads == f->wrong_read) out->held_off = 0;
    return f->reads == f->lost_read ? -1 : 1;
}

static int swap(void *context, const f15_update_plan *p, const f15_update_marker *from,
                const f15_update_marker *to) {
    fixture *f = context;
    assert(f == &db && to->revision == from->revision + 1);
    assert(from->held_off == 1 && to->held_off == 1 && to->review[0] == p->review[0]);
    if (++f->swaps == f->race) ++f->slot.revision; /* a different writer won */
    if (!f15_update_same(&f->slot, from)) return 0;
    if (f->swaps == f->before_change) return 2;
    f->slot = *to;
    return f->swaps == f->lost_swap ? 0 : 1;
}

static int ready(void *context, const f15_update_plan *p, const f15_update_marker *m) {
    fixture *f = context;
    assert(f == &db && f15_update_same(&f->slot, m) && !memcmp(p->review, plan.review, sizeof p->review));
    return ++f->qualifications == f->not_ready ? -1 : 1;
}

static const f15_update_host host = {&db, inspect, swap, ready};

static void reset(void) {
    memset(&db, 0, sizeof db);
    memset(&plan, 0, sizeof plan);
    db.slot.revision = 100;
    db.slot.phase = F15_UPDATE_STABLE;
    db.slot.held_off = 1;
    db.slot.package[0] = 1;
    plan.before = db.slot;
    plan.candidate[0] = 2;
    plan.review[0] = 3;
}

static void rejected(void) {
    assert(!f15_update_reviewable(NULL));
    assert(!f15_update_same(NULL, &db.slot) && !f15_update_same(&db.slot, NULL));
    assert(!f15_update_select(NULL, &plan));
    assert(!f15_update_restore(&host, NULL));
    for (int i = 0; i < 11; ++i) {
        reset();
        f15_update_host bad = host;
        if (i == 0) bad.inspect = NULL;
        if (i == 1) bad.select = NULL;
        if (i == 2) bad.ready = NULL;
        if (i == 3) plan.before.revision = 0;
        if (i == 4) plan.before.revision = UINT64_MAX - 2;
        if (i == 5) plan.before.held_off = 2;
        if (i == 6) plan.before.phase = F15_UPDATE_CHECKING;
        if (i == 7) plan.candidate[0] = 0;
        if (i == 8) plan.review[0] = 0;
        if (i == 9) plan.candidate[0] = plan.before.package[0];
        if (i == 10) plan.before.review[0] = 3;
        assert(f15_update_reviewable(&plan.before) == (i < 3 || i > 6));
        assert(f15_update_select(&bad, &plan) == F15_UPDATE_BLOCKED);
        assert(f15_update_restore(&bad, &plan) == F15_UPDATE_BLOCKED);
        assert(!db.reads && !db.swaps);
    }
    for (int i = 0; i < 6; ++i) {
        reset();
        if (i == 0) db.slot.package[31]++;
        if (i == 1) db.slot.review[31]++;
        if (i == 2) db.slot.fallback[31]++;
        if (i == 3) db.slot.phase = F15_UPDATE_RESTORED;
        if (i == 4) db.slot.held_off = 0;
        if (i == 5) db.slot.revision++;
        assert(f15_update_select(&host, &plan) == F15_UPDATE_BLOCKED);
        assert(!db.swaps && !db.qualifications);
    }
}

static void back(uint64_t revision) {
    assert(db.slot.phase == F15_UPDATE_RESTORED && db.slot.held_off == 1);
    assert(db.slot.revision == revision);
    assert(!memcmp(db.slot.package, plan.before.package, 32));
    assert(!memcmp(db.slot.review, plan.review, 32));
    const int count = db.swaps;
    assert(f15_update_select(&host, &plan) == F15_UPDATE_BLOCKED);
    assert(f15_update_restore(&host, &plan) == F15_UPDATE_BLOCKED);
    assert(count == db.swaps); /* no blind second attempt */
}

static void lifecycle(void) {
    for (int empty = 0; empty < 2; ++empty) {
        reset();
        if (empty) plan.before.package[0] = db.slot.package[0] = 0;
        assert(f15_update_select(&host, &plan) == F15_UPDATE_HELD);
        assert(db.slot.held_off == 1 && db.slot.phase == F15_UPDATE_STABLE && db.slot.revision == 102);
        assert(!memcmp(db.slot.package, plan.candidate, 32));
        assert(!memcmp(db.slot.fallback, plan.before.package, 32));
        assert(db.reads == 4 && db.swaps == 2 && db.qualifications == 3);
        assert(f15_update_select(&host, &plan) == F15_UPDATE_BLOCKED);
        f15_update_plan different = plan;
        different.before.package[31] ^= 1;
        assert(f15_update_restore(&host, &different) == F15_UPDATE_BLOCKED);
        assert(f15_update_restore(&host, &plan) == F15_UPDATE_BACK);
        back(103);
        /* A fresh review can retry the same candidate from a restored baseline.
           Neither the stale review nor the earlier restore can move the slot. */
        const f15_update_plan old = plan;
        plan.before = db.slot;
        assert(f15_update_reviewable(&db.slot));
        assert(f15_update_select(&host, &plan) == F15_UPDATE_BLOCKED);
        plan.review[0] = 4;
        assert(f15_update_select(&host, &plan) == F15_UPDATE_HELD);
        assert(db.slot.revision == 105 && db.slot.review[0] == 4 && db.slot.held_off == 1);
        assert(f15_update_restore(&host, &old) == F15_UPDATE_BLOCKED);
        assert(f15_update_restore(&host, &plan) == F15_UPDATE_BACK);
        back(106);
    }
    reset();
    plan.before.revision = db.slot.revision = UINT64_MAX - 3;
    assert(f15_update_select(&host, &plan) == F15_UPDATE_HELD);
    assert(f15_update_restore(&host, &plan) == F15_UPDATE_BACK);
    back(UINT64_MAX);

    /* Missing previous dependencies block selection. Candidate service loss
       before or after selection restores the exact inactive predecessor. */
    for (int stage = 1; stage <= 3; ++stage) {
        reset();
        db.not_ready = stage;
        const int result = f15_update_select(&host, &plan);
        if (stage == 1) assert(result == F15_UPDATE_BLOCKED && !db.swaps);
        else {
            assert(result == F15_UPDATE_BACK && db.swaps == stage);
            back(100 + (uint64_t)stage);
        }
    }
}

static void interruption(void) {
    for (int at = 1; at <= 4; ++at) {
        for (int changed = 0; changed < 2; ++changed) {
            reset();
            if (changed) db.wrong_read = at;
            else db.lost_read = at;
            const int result = f15_update_select(&host, &plan);
            assert(result == (at == 1 ? F15_UPDATE_BLOCKED : F15_UPDATE_UNKNOWN));
            assert(db.swaps == (at == 1 ? 0 : at == 2 ? 1 : 2));
            if (at != 1) assert(f15_update_restore(&host, &plan) == F15_UPDATE_BACK);
        }
    }
    for (int at = 1; at <= 2; ++at) {
        reset();
        db.lost_swap = at;
        assert(f15_update_select(&host, &plan) == F15_UPDATE_UNKNOWN && db.swaps == at);
        assert(db.slot.phase == (at == 1 ? F15_UPDATE_CHECKING : F15_UPDATE_STABLE));
        assert(f15_update_restore(&host, &plan) == F15_UPDATE_BACK);
        back(101 + (uint64_t)at);

        reset();
        db.race = at;
        assert(f15_update_select(&host, &plan) == F15_UPDATE_UNKNOWN);
        assert(f15_update_restore(&host, &plan) == F15_UPDATE_BLOCKED && db.swaps == at);
    }
    reset();
    db.not_ready = 3;
    db.before_change = 3;
    assert(f15_update_select(&host, &plan) == F15_UPDATE_UNKNOWN && db.swaps == 3);
    assert(db.slot.phase == F15_UPDATE_STABLE && db.slot.held_off == 1);

    for (int fault = 1; fault <= 6; ++fault) {
        reset();
        assert(f15_update_select(&host, &plan) == F15_UPDATE_HELD);
        if (fault == 1) db.lost_read = 5;
        if (fault == 2) db.lost_swap = 3;
        if (fault == 3) db.lost_read = 6;
        if (fault == 4) db.not_ready = 4;
        if (fault == 5) db.wrong_read = 7;
        if (fault == 6) db.race = 3;
        assert(f15_update_restore(&host, &plan) == F15_UPDATE_UNKNOWN);
        assert(db.swaps == (fault == 1 ? 2 : 3) && db.slot.held_off == 1);
    }
}

static void confirmation(void) {
    f15_update_confirmation c;
    reset();
    assert(f15_update_select_confirmed(&host, &plan, NULL) == F15_UPDATE_BLOCKED);
    assert(!db.reads && !db.swaps);
    assert(f15_update_select_confirmed(&host, &plan, &c) == F15_UPDATE_HELD);
    const f15_update_marker stable = db.slot;
    assert(f15_update_matches(&c, &plan, &stable, plan.candidate));
    assert(!f15_update_matches(NULL, &plan, &stable, plan.candidate));
    assert(!f15_update_matches(&c, NULL, &stable, plan.candidate));
    assert(!f15_update_matches(&c, &plan, NULL, plan.candidate));
    assert(!f15_update_matches(&c, &plan, &stable, NULL));
    for (int i = 0; i < 32; ++i) {
        f15_update_confirmation wrong = c;
        wrong.plan.before.review[i] ^= 1;
        assert(!f15_update_matches(&wrong, &plan, &stable, plan.candidate));
        wrong = c;
        wrong.plan.review[i] ^= 1;
        assert(!f15_update_matches(&wrong, &plan, &stable, plan.candidate));
        wrong = c;
        wrong.plan.candidate[i] ^= 1;
        assert(!f15_update_matches(&wrong, &plan, &stable, plan.candidate));
        assert(!f15_update_matches(&c, &plan, &stable, wrong.plan.candidate));
        wrong = c;
        wrong.held.fallback[i] ^= 1;
        assert(!f15_update_matches(&wrong, &plan, &stable, plan.candidate));
        assert(!f15_update_matches(&c, &plan, &wrong.held, plan.candidate));
    }
    f15_update_plan wrong = plan;
    wrong.review[31] ^= 1;
    assert(f15_update_restore(&host, &wrong) == F15_UPDATE_BLOCKED);
    assert(f15_update_restore(&host, &plan) == F15_UPDATE_BACK);
    assert(!f15_update_matches(&c, &plan, &db.slot, plan.candidate));

    /* Seed each independent case with a prior success. A stale reusable
       output must also be invalid if the exact same marker is observed. */
    const f15_update_confirmation prior = c;
    for (int fault = 1; fault <= 6; ++fault) {
        reset();
        c = prior;
        if (fault == 1) db.lost_read = 1;
        if (fault == 2) db.lost_swap = 1;
        if (fault == 3) db.lost_swap = 2;
        if (fault == 4) db.not_ready = 3;
        if (fault == 5) db.wrong_read = 4;
        if (fault == 6) db.lost_read = 4;
        int result = f15_update_select_confirmed(&host, &plan, &c);
        assert(result == (fault == 1 ? F15_UPDATE_BLOCKED :
                          fault == 4 ? F15_UPDATE_BACK : F15_UPDATE_UNKNOWN));
        if (fault == 3 || fault >= 5) assert(f15_update_same(&db.slot, &stable));
        assert(!f15_update_matches(&c, &plan, &stable, plan.candidate));
        assert(!f15_update_matches(&c, &plan, &db.slot, plan.candidate));
    }
}

int main(void) {
    confirmation();
    rejected();
    lifecycle();
    interruption();
    return 0;
}
