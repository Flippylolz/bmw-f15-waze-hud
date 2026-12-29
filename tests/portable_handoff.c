/* Build twice. Only six synthetic, same-ABI selector records cross from
   the guidance process to recovery. The final process restarts recovery
   after restoration. No plans or permissions come from either fixture. */
#undef NDEBUG
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif
#if defined(__linux__) && defined(__arm__) && !defined(F15_NATIVE_HANDOFF)
#define F15_ARM_HANDOFF 1
#include "provider_layout.h"
#include <dlfcn.h>
#include <errno.h>
#endif
#include "f15_update.h"
#include <assert.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static f15_update_marker live;
static f15_update_plan approved;
static int permitted, reads, writes, checks, lose_ack;
#ifndef F15_STAGE
static int retry, saved = -1;
#endif

static unsigned nibble(char c) {
    static const char digits[] = "0123456789abcdef";
    const char *found = strchr(digits, c);
    assert(c && found);
    return (unsigned)(found - digits);
}

static void prepare(int prior, int loss) {
    static const char digest[] = F15_CANDIDATE_SHA256;
    assert(sizeof digest == 65);
    memset(&approved, 0, sizeof approved);
    approved.before.revision = UINT64_C(0x1ffffffff);
    approved.before.held_off = 1;
    approved.before.phase = prior ? F15_UPDATE_STABLE : F15_UPDATE_RESTORED;
    if (prior) {
        approved.before.package[31] = 0x31;
        approved.before.fallback[0] = 0x42;
    }
    approved.before.review[0] = 0x53;
    approved.review[31] = (uint8_t)(0x64 + 3*prior + loss);
    for (int i = 0; i < 32; ++i)
        approved.candidate[i] = (uint8_t)(16*nibble(digest[2*i]) + nibble(digest[2*i+1]));
    permitted = reads = writes = checks = 0;
    lose_ack = loss;
}

static int authorized(void *ctx, const f15_update_plan *p) {
    return permitted && ctx == &live && f15_update_same(&approved.before, &p->before) &&
           !memcmp(p->candidate, approved.candidate, 32) && !memcmp(p->review, approved.review, 32);
}

static int inspect(void *ctx, const f15_update_plan *p, f15_update_marker *out) {
    if (!authorized(ctx, p)) return 0;
    ++reads;
    *out = live;
    return 1;
}

static int swap(void *ctx, const f15_update_plan *p, const f15_update_marker *from,
                const f15_update_marker *to) {
    if (!authorized(ctx, p) || !f15_update_same(from, &live)) return 0;
    assert(to->held_off == 1 && to->revision == live.revision + 1);
    ++writes;
    live = *to;
#ifdef F15_STAGE
    if (writes == lose_ack) return 0; /* Committed, but the reply was lost. */
#endif
    return 1;
}

static int ready(void *ctx, const f15_update_plan *p, const f15_update_marker *m) {
    assert(authorized(ctx, p) && f15_update_same(m, &live) && m->held_off == 1);
#ifndef F15_STAGE
    assert(m->phase == F15_UPDATE_RESTORED && !memcmp(m->package, approved.before.package, 32));
#endif
    ++checks;
    return 1;
}

static const f15_update_host owner = {&live, inspect, swap, ready};

static void exercise(int fd) {
#ifdef F15_STAGE
    f15_update_confirmation confirmation;
    memset(&confirmation, 0xa5, sizeof confirmation);
    live = approved.before;
    permitted = 1;
    int result = f15_update_select_confirmed(&owner, &approved, &confirmation);
    assert(result == (lose_ack ? F15_UPDATE_UNKNOWN : F15_UPDATE_HELD));
    assert(writes == (lose_ack == 1 ? 1 : 2) && checks == (lose_ack ? lose_ack : 3));
    assert(f15_update_matches(&confirmation, &approved, &live, approved.candidate) == !lose_ack);
    if (lose_ack) {
        const unsigned char empty[sizeof confirmation] = {0};
        assert(!memcmp(&confirmation, empty, sizeof confirmation));
    }
    assert(write(fd, &live, sizeof live) == (ssize_t)sizeof live);
#else
    f15_update_marker expected = approved.before;
    expected.revision += lose_ack == 1 ? 2u : 3u;
    expected.phase = F15_UPDATE_RESTORED;
    memcpy(expected.review, approved.review, 32);
    memset(expected.fallback, 0, 32);
    assert(read(fd, &live, sizeof live) == (ssize_t)sizeof live);
    if (retry) {
        /* Even with separate permission, the original plan is now stale. */
        assert(f15_update_same(&live, &expected));
        permitted = 1;
        assert(f15_update_restore(&owner, &approved) == F15_UPDATE_BLOCKED);
        assert(reads == 1 && !writes && !checks && f15_update_same(&live, &expected));
        return;
    }
    assert(live.phase == (lose_ack == 1 ? F15_UPDATE_CHECKING : F15_UPDATE_STABLE));
    assert(live.revision == approved.before.revision + (lose_ack == 1 ? 1u : 2u));
    assert(live.held_off == 1 && !memcmp(live.package, approved.candidate, 32));
    assert(!memcmp(live.review, approved.review, 32) && !memcmp(live.fallback, approved.before.package, 32));
    /* A matching record alone must never authorize the new process. */
    assert(f15_update_restore(&owner, &approved) == F15_UPDATE_UNKNOWN);
    assert(!writes && !checks);
    permitted = 1;
    assert(f15_update_restore(&owner, &approved) == F15_UPDATE_BACK);
    assert(f15_update_same(&live, &expected));
    if (saved >= 0) assert(write(saved, &live, sizeof live) == (ssize_t)sizeof live);
    assert(f15_update_restore(&owner, &approved) == F15_UPDATE_BLOCKED);
    assert(writes == 1 && checks == 1 && f15_update_same(&live, &expected));
#endif
}

int main(int argc, char **argv) {
    assert(sizeof live == 112);
#ifndef F15_STAGE
    retry = argc == 2 && !strcmp(argv[1], "--retry");
    assert(argc == 1 || retry);
    if (!retry) {
        saved = open("restored.bin", O_WRONLY | O_CREAT | O_EXCL, 0600);
        assert(saved >= 0);
    }
#else
    (void)argv;
    assert(argc == 1);
#endif
#ifdef F15_ARM_HANDOFF
    assert(geteuid() == 65534 && getegid() == 65534);
#ifdef F15_STAGE
    void *handle = dlopen("libf15_guidance.so.1", RTLD_NOW | RTLD_NOLOAD);
    assert(handle && dlsym(handle, "f15_update_select_confirmed"));
#else
    assert(access("/lib/libf15_guidance.so.1", F_OK) == -1 && errno == ENOENT);
    if (retry) assert(access("handoff.bin", F_OK) == -1 && errno == ENOENT);
    assert(!dlopen("libf15_guidance.so.1", RTLD_NOW | RTLD_NOLOAD));
    void *handle = dlopen("libf15_restore.so.1", RTLD_NOW | RTLD_NOLOAD);
    assert(handle && !dlsym(handle, "f15_update_select_confirmed"));
#endif
    assert(dlclose(handle) == 0);
#endif
#ifdef F15_STAGE
    int fd = open("handoff.bin", O_WRONLY | O_CREAT | O_EXCL, 0600);
#else
    int fd = open(retry ? "restored.bin" : "handoff.bin", O_RDONLY | O_NOFOLLOW);
#endif
    assert(fd >= 0);
    for (int prior = 0; prior <= 1; ++prior)
        for (int loss = 0; loss <= 2; ++loss) {
            prepare(prior, loss);
            exercise(fd);
        }
#ifndef F15_STAGE
    unsigned char extra;
    assert(read(fd, &extra, 1) == 0);
    if (saved >= 0) assert(close(saved) == 0);
#endif
    assert(close(fd) == 0);
    return 0;
}
