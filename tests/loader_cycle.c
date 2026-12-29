/* Isolated ABI regression test for two specific, locally built F15 bench objects.
 * No vehicle access, application discovery, durable storage or startup flow.
 * Test fixtures supply synthetic reports and an in-memory suspended selector. */
#if defined(__linux__) && defined(__arm__) && !defined(F15_REQUIRE_QNX)
#define _GNU_SOURCE 1
#elif !defined(__QNXNTO__) || !defined(F15_REQUIRE_QNX) || !defined(_QNX_SOURCE)
#error "Use the configured Arm Linux or QNX provider bench compiler"
#endif
#undef NDEBUG
#if !defined(F15_REQUIRE_D16)
#error "Arm bench profile required"
#endif
#include "provider_layout.h"
#include "f15_dispatch.h"
#include "f15_update.h"
#include <assert.h>
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Fixed files in the supervisor's private, previously verified test tree.
 * Use absolute paths throughout. Neither object is linked into this client. */
static char guidance_path[1024], restore_path[1024];
static void paths(void) {
    char dir[960];
    assert(getcwd(dir, sizeof dir) == dir && dir[0] == '/');
#ifdef F15_REQUIRE_QNX
    assert(dir[1]); /* provider test directory only */
#else
    if (!dir[1]) dir[0] = 0; /* scratch filesystem root */
#endif
    int count = snprintf(guidance_path, sizeof guidance_path, "%s/lib/libf15_guidance.so.1", dir);
    assert(count > 0 && (size_t)count < sizeof guidance_path);
    count = snprintf(restore_path, sizeof restore_path, "%s/lib/libf15_restore.so.1", dir);
    assert(count > 0 && (size_t)count < sizeof restore_path);
}
#define COMMON(F) F(f15_update_same) F(f15_update_restore)
#define FULL(F) F(f15_update_select_confirmed) F(f15_update_matches) \
    F(f15_dispatch_open) F(f15_dispatch_push) F(f15_dispatch_tick) \
    F(f15_dispatch_present) F(f15_dispatch_stop)
#define SLOT(name) __typeof__(&name) name;
struct api { COMMON(SLOT) FULL(SLOT) };
static struct api table;

/* Keep all references private to this process and each role. */
#define RESOLVE(name) do { \
    (void)dlerror(); \
    void *slot = dlsym(handle, #name); Dl_info info; \
    assert(!dlerror() && slot && sizeof table.name == sizeof slot); \
    assert(dladdr(slot, &info) && info.dli_fname); \
    assert(!strcmp(info.dli_fname, rescue ? restore_path : guidance_path)); \
    assert(info.dli_sname && !strcmp(info.dli_sname, #name)); \
    memcpy(&table.name, &slot, sizeof slot); \
} while (0);
static void missing(void *handle, const char *name) {
    (void)dlerror();
    assert(dlsym(handle, name) == NULL && dlerror() != NULL);
}
#define ABSENT(name) missing(handle, #name);
#define PRIVATE(name) missing(RTLD_DEFAULT, #name);
static void empty(void) {
    assert(!dlopen(guidance_path, RTLD_NOLOAD | RTLD_NOW | RTLD_LOCAL));
    assert(!dlopen(restore_path, RTLD_NOLOAD | RTLD_NOW | RTLD_LOCAL));
    COMMON(PRIVATE) FULL(PRIVATE)
}
static void *load_pair_member(int rescue) {
    empty();
    void *handle = dlopen(rescue ? restore_path : guidance_path, RTLD_NOW | RTLD_LOCAL);
    assert(handle);
    /* A loader that never reports residency must fail the positive control.
       Balance this extra reference separately from the lifecycle close. */
    void *probe = dlopen(rescue ? restore_path : guidance_path, RTLD_NOLOAD | RTLD_NOW | RTLD_LOCAL);
    assert(probe);
    (void)dlerror();
    void *entry = dlsym(probe, "f15_update_same");
    assert(entry && !dlerror() && entry == dlsym(handle, "f15_update_same") && !dlerror());
    assert(!dlclose(probe));
    COMMON(RESOLVE)
    if (rescue) { FULL(ABSENT) }
    else { FULL(RESOLVE) }
    COMMON(PRIVATE) FULL(PRIVATE)
    return handle;
}
static void drop_member(void *handle) {
    static const struct api cleared;
    table = cleared;
    assert(!dlclose(handle));
    empty();
}

/* Exercise the complete existing dispatch fixture via this table only. */
#define f15_dispatch_open table.f15_dispatch_open
#define f15_dispatch_push table.f15_dispatch_push
#define f15_dispatch_tick table.f15_dispatch_tick
#define f15_dispatch_present table.f15_dispatch_present
#define f15_dispatch_stop table.f15_dispatch_stop
#define main dispatch_replay
#include "dispatch.c"
#undef main
#undef f15_dispatch_open
#undef f15_dispatch_push
#undef f15_dispatch_tick
#undef f15_dispatch_present
#undef f15_dispatch_stop

struct mock {
    f15_update_marker record;
    unsigned allowed, fail, writes, probes, denied;
};
static int snapshot(void *p, const f15_update_plan *plan, f15_update_marker *out) {
    struct mock *m = p;
    assert(plan && m->record.held_off == 1);
    if (!m->allowed) {
        ++m->denied;
        return 0;
    }
    *out = m->record;
    return 1;
}
static int replace(void *p, const f15_update_plan *plan, const f15_update_marker *before,
                   const f15_update_marker *after) {
    struct mock *m = p;
    assert(plan && m->allowed && after->held_off == 1);
    assert(table.f15_update_same(before, &m->record));
    assert(after->revision == before->revision + 1);
    m->record = *after;
    return ++m->writes != m->fail;
}
static int qualify(void *p, const f15_update_plan *plan, const f15_update_marker *state) {
    struct mock *m = p;
    assert(m->allowed && table.f15_update_same(state, &m->record));
    assert(plan && state->held_off == 1);
    ++m->probes;
    return 1;
}

static void pair(unsigned previous, unsigned loss, unsigned round) {
    struct mock m;
    memset(&m, 0, sizeof m);
    const f15_update_host owner = {&m, snapshot, replace, qualify};
    f15_update_plan plan;
    memset(&plan, 0, sizeof plan);
    f15_update_confirmation confirmation;
    m.allowed = 1;
    m.fail = loss;
    plan.before.held_off = 1;
    plan.before.revision = UINT64_C(0x100000000) + round;
    plan.before.phase = previous ? F15_UPDATE_STABLE : F15_UPDATE_RESTORED;
    if (previous) { plan.before.package[0] = 37; plan.before.fallback[8] = 19; }
    plan.before.review[6] = 26;
    plan.review[31] = (uint8_t)(40 + 6 * round + 3 * previous + loss);
    const unsigned char expected[32] = { CANDIDATE };
    memcpy(plan.candidate, expected, 32);
    m.record = plan.before;
    void *guidance = load_pair_member(0);
    /* Selection and the independent dispatch simulation are distinct exercises.
       There is no optional package start in this model. */
    assert(dispatch_replay() == 0);
    assert(!shown.ticket.revision && !hidden.ticket.revision && !app.queued.step);
    int status = table.f15_update_select_confirmed(&owner, &plan, &confirmation);
    assert(status == (loss ? F15_UPDATE_UNKNOWN : F15_UPDATE_HELD));
    assert(table.f15_update_matches(&confirmation, &plan, &m.record, expected) == !loss);
    assert(m.record.phase == (loss == 1 ? F15_UPDATE_CHECKING : F15_UPDATE_STABLE));
    assert(m.writes == (loss == 1 ? 1u : 2u));
    assert(!memcmp(m.record.package, expected, 32));
    assert(m.record.held_off == 1);
    drop_member(guidance);
    unsigned changes = m.writes;
    m.fail = m.probes = m.allowed = 0;
    void *recovery = load_pair_member(1);
    assert(table.f15_update_restore(&owner, &plan) == F15_UPDATE_UNKNOWN);
    assert(m.denied == 1 && m.writes == changes && m.probes == 0);
    m.allowed = 1;
    assert(table.f15_update_restore(&owner, &plan) == F15_UPDATE_BACK);
    assert(m.denied == 1 && m.writes == changes + 1 && m.probes == 1);
    f15_update_marker wanted = plan.before;
    wanted.revision += changes + 1;
    wanted.phase = F15_UPDATE_RESTORED;
    memset(wanted.fallback, 0, 32);
    memcpy(wanted.review, plan.review, 32);
    assert(table.f15_update_same(&m.record, &wanted));
    assert(!memcmp(&m.record, &wanted, sizeof wanted));
    drop_member(recovery);
    recovery = load_pair_member(1);
    assert(table.f15_update_restore(&owner, &plan) == F15_UPDATE_BLOCKED);
    assert(m.denied == 1 && m.writes == changes + 1 && m.probes == 1);
    assert(!memcmp(&m.record, &wanted, sizeof wanted));
    drop_member(recovery);
}
int main(int argc, char **argv) {
#ifdef F15_REQUIRE_QNX
    assert(getuid() != 0 && geteuid() == getuid() && getgid() != 0 && getegid() == getgid());
#else
    assert(geteuid() == 65534 && getegid() == 65534);
#endif
    paths();
    assert(sizeof(f15_update_marker) == 112);
    empty();
    if (argc > 1) {
        /* Negative fixture has no optional files in this scratch root. */
        assert(argc == 2 && !strcmp(argv[1], "empty"));
        assert(access(guidance_path, F_OK) == -1 && errno == ENOENT);
        assert(access(restore_path, F_OK) == -1 && errno == ENOENT);
        assert(!dlopen(guidance_path, RTLD_NOW | RTLD_LOCAL));
        assert(!dlopen(restore_path, RTLD_NOW | RTLD_LOCAL));
        empty();
        puts("EMPTY_ROOT_PASS no load-time dependency");
        return 0;
    }
    for (unsigned round = 0; round < 6; ++round)
        for (unsigned previous = 0; previous <= 1; ++previous)
            for (unsigned loss = 0; loss < 3; ++loss)
                pair(previous, loss, round);
    puts("LIFECYCLE_PASS 36 dispatch suites, 36 restores, 36 denied, 36 stale, 108 resident probes, 108 close checks");
    return 0;
}
