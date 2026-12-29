/* Recovery-only caller. Build the two observed phases directly so this
   process has no need for the candidate, its display or its selector. */
#undef NDEBUG
#if defined(__linux__) && defined(__arm__) && defined(F15_REQUIRE_D16)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include "provider_layout.h"
#include <dlfcn.h>
#include <unistd.h>
#elif defined(F15_REQUIRE_QNX)
#include "provider_layout.h"
#endif
#include "f15_update.h"
#include <assert.h>
#include <string.h>

static f15_update_marker live, expected;
static f15_update_plan plan;
static int reads, writes, loss;

static int inspect(void *ctx, const f15_update_plan *p, f15_update_marker *out) {
    assert(ctx == &live && !memcmp(p->review, plan.review, 32));
    *out = live;
    return ++reads == loss ? 0 : 1;
}

static int swap(void *ctx, const f15_update_plan *p, const f15_update_marker *from,
                const f15_update_marker *to) {
    assert(ctx == &live && f15_update_same(&p->before, &plan.before));
    assert(++writes == 1 && f15_update_same(to, &expected) && to->held_off == 1);
    /* A concurrent selection wins. A lost acknowledgement can also mean
       this restore was already committed by the authorized owner. */
    if (loss == 4) ++live.revision;
    if (!f15_update_same(from, &live)) return 0;
    live = *to;
    return loss == 5 ? 0 : 1;
}

static int qualified(void *ctx, const f15_update_plan *p, const f15_update_marker *m) {
    assert(ctx == &live && f15_update_same(m, &live) && f15_update_same(m, &expected));
    assert(!memcmp(m->package, p->before.package, 32));
    return loss == 6 ? 0 : 1;
}

static const f15_update_host owner = {&live, inspect, swap, qualified};

static void prepare(int prior, int completed) {
    reads = writes = 0;
    memset(&plan, 0, sizeof plan);
    plan.before.phase = prior ? F15_UPDATE_STABLE : F15_UPDATE_RESTORED;
    plan.before.held_off = 1;
    plan.before.revision = UINT64_MAX - 3;
    if (prior) plan.before.package[31] = 0x30;
    plan.before.review[31] = 0x40;
    plan.candidate[31] = 0x50;
    plan.review[31] = 0x60;

    live = plan.before;
    live.phase = completed ? F15_UPDATE_STABLE : F15_UPDATE_CHECKING;
    live.revision += completed ? 2 : 1;
    memcpy(live.fallback, plan.before.package, 32);
    memcpy(live.package, plan.candidate, 32);
    memcpy(live.review, plan.review, 32);

    expected = plan.before;
    expected.revision = live.revision + 1;
    expected.phase = F15_UPDATE_RESTORED;
    memcpy(expected.review, plan.review, 32);
}

static void exercise(int prior, int completed) {
    /* All 112 bytes in the wire-compatible fixture are meaningful. */
    loss = 0;
    assert(sizeof live == 112);
    for (size_t byte = 0; byte < sizeof live; ++byte) {
        prepare(prior, completed);
        ((unsigned char *)&live)[byte] ^= 1;
        assert(f15_update_restore(&owner, &plan) == F15_UPDATE_BLOCKED);
        assert(!writes && reads == 1);
    }
    for (loss = 0; loss <= 6; ++loss) {
        prepare(prior, completed);
        int result = f15_update_restore(&owner, &plan);
        assert(result == (loss ? F15_UPDATE_UNKNOWN : F15_UPDATE_BACK));
        assert(writes == (loss != 1) && live.held_off);
        if (loss != 1 && loss != 4) assert(f15_update_same(&live, &expected));
        if (writes) {
            /* No implicit retries. An explicit stale request must also
               leave the new selection intact after an ambiguous commit. */
            assert(f15_update_restore(&owner, &plan) == F15_UPDATE_BLOCKED);
            assert(writes == 1);
        }
    }
}

int main(void) {
#if defined(__linux__) && defined(__arm__) && defined(F15_REQUIRE_D16)
    assert(geteuid() == 65534 && getegid() == 65534);
    assert(access("/lib/libf15_guidance.so.1", F_OK) == -1);
    void *handle = dlopen("libf15_restore.so.1", RTLD_NOW | RTLD_NOLOAD);
    assert(handle && !dlsym(handle, "f15_dispatch_open"));
    assert(!dlsym(handle, "f15_update_select_confirmed") && dlclose(handle) == 0);
#endif
    for (int prior = 0; prior <= 1; ++prior)
        for (int completed = 0; completed <= 1; ++completed)
            exercise(prior, completed);
    return 0;
}
