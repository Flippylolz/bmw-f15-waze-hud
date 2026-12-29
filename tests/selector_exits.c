/* Build twice. Each run uses a private directory and a single writer.
   An immediate child exit leaves only the last committed marker and any
   scratch file behind. This does not model power loss or disk failure. */
#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include "f15_update.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef f15_update_marker record;
static f15_update_plan plan;
static char name[64], draft[80];
static int reject, stop, reached, grant, writes;
static unsigned trials, interrupted, replays, restored;
static void checkpoint(void) {
    if (++reached == stop) _exit(80 + stop);
}

/* Full records are private, same-build test data. No persistent format is
   proposed. Only a sole writer exists in a given case. */
static int load(const char *file, record *m) {
    int fd = open(file, O_RDONLY);
    unsigned char extra;
    if (fd < 0) return 0;
    int exact = read(fd, m, sizeof *m) == (ssize_t)sizeof *m && read(fd, &extra, 1) == 0;
    assert(!close(fd));
    return exact;
}
static void create(const char *file, const record *m, int delta) {
    int fd = open(file, O_WRONLY | O_CREAT | O_EXCL, 0600);
    ssize_t size = (ssize_t)sizeof *m - (delta < 0);
    assert(fd >= 0 && write(fd, m, size) == size);
    if (delta > 0) assert(write(fd, "!", 1) == 1);
    assert(!close(fd));
}
static int equal(const char *file, const record *want) {
    record actual;
    return load(file, &actual) && f15_update_same(&actual, want);
}
static void prepare(int filled, int outcome, int cut, const char *suffix) {
    static const char hex[] = F15_CANDIDATE_SHA256;
    static const char digits[] = "0123456789abcdef";
    assert(sizeof hex == 65);
    memset(&plan, 0, sizeof plan);
    plan.before.revision = UINT64_C(0x1ffffffff);
    plan.before.phase = filled ? F15_UPDATE_STABLE : F15_UPDATE_RESTORED;
    plan.before.held_off = 1;
    plan.before.review[0] = 81;
    if (filled) { plan.before.package[31] = 33; plan.before.fallback[0] = 45; }
    plan.review[31] = (uint8_t)(111 + 3*filled + outcome);
    for (unsigned i = 0; i < 32; ++i) {
        const char *a = strchr(digits, hex[2*i]);
        const char *b = strchr(digits, hex[2*i+1]);
        assert(a && b && *a && *b);
        plan.candidate[i] = (uint8_t)(16*(a - digits) + (b - digits));
    }
    int n = snprintf(name, sizeof name, "%d-%d-%02d%s", filled, outcome, cut, suffix);
    assert(n > 0 && n < (int)sizeof name);
    n = snprintf(draft, sizeof draft, "%s.partial", name);
    assert(n > 0 && n < (int)sizeof draft);
    reject = outcome;
}
static int permitted(void *ctx, const f15_update_plan *p) {
    assert(ctx == &plan && f15_update_same(&p->before, &plan.before));
    assert(!memcmp(plan.review, p->review, 32) && !memcmp(plan.candidate, p->candidate, 32));
    return grant;
}
static int inspect(void *ctx, const f15_update_plan *p, record *out) {
    if (!permitted(ctx, p) || !load(name, out)) return 0;
    checkpoint();
    return 1;
}
static void scratch(char tmp[100], const record *next) {
    int n = snprintf(tmp, 100, "%s.%u", draft, (unsigned)next->revision);
    assert(n > 0 && n < 100);
}
static int replace(void *ctx, const f15_update_plan *p, const record *old, const record *next) {
    assert(permitted(ctx, p) && equal(name, old) && next->revision == old->revision+1);
    assert(old->held_off == 1 && next->held_off == 1);
    checkpoint();
    char tmp[100];
    scratch(tmp, next);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    const unsigned char *data = (const unsigned char *)next;
    const ssize_t half = (ssize_t)sizeof *next/2;
    assert(fd >= 0 && write(fd, data, half) == half);
    checkpoint();
    assert(write(fd, data+half, sizeof *next-half) == (ssize_t)sizeof *next-half);
    assert(!fsync(fd) && !close(fd));
    checkpoint();
    assert(!rename(tmp, name));
    ++writes;
    checkpoint();
    return 1;
}
static int ready(void *ctx, const f15_update_plan *p, const record *m) {
    assert(permitted(ctx, p) && m->held_off == 1 && equal(name, m));
    checkpoint();
    return m->revision == plan.before.revision || m->phase != (uint32_t)reject;
}
static const f15_update_host host = { &plan, inspect, replace, ready };

static record back(uint64_t revision) {
    record m = plan.before;
    m.revision = revision + 1;
    m.phase = F15_UPDATE_RESTORED;
    memcpy(m.review, plan.review, 32);
    memset(m.fallback, 0, 32);
    return m;
}
/* Independent table of durable states. Each store has four cut points.
   Only the last is after the rename. Cut zero runs to completion. */
static record expected(int cut) {
    record m = plan.before;
    if (cut && cut < 6) return m;
    memcpy(m.review, plan.review, 32);
    memcpy(m.fallback, plan.before.package, 32);
    memcpy(m.package, plan.candidate, 32);
    m.phase = F15_UPDATE_CHECKING;
    ++m.revision;
    if (cut && cut < 12) return m;
    if (reject == F15_UPDATE_CHECKING) return back(m.revision);
    m.phase = F15_UPDATE_STABLE;
    ++m.revision;
    if (reject == F15_UPDATE_STABLE && (!cut || cut >= 18)) return back(m.revision);
    return m;
}

static void child(int point, int allow, int result) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        stop = point; reached = writes = 0; grant = allow;
#ifdef F15_STAGE
        f15_update_confirmation confirmation;
        int rc = f15_update_select_confirmed(&host, &plan, &confirmation);
        record m;
        assert(load(name, &m) && m.held_off == 1);
        assert(f15_update_matches(&confirmation, &plan, &m, plan.candidate) ==
               (rc == F15_UPDATE_HELD));
#else
        int rc = f15_update_restore(&host, &plan);
        assert(writes == (rc == F15_UPDATE_BACK));
#endif
        assert(!point && rc == result);
        _exit(0);
    }
    int status;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status));
    assert(WEXITSTATUS(status) == (point ? 80+point : 0));
    ++trials;
    if (point) ++interrupted;
    else if (result == F15_UPDATE_BLOCKED) ++replays;
    else if (result == F15_UPDATE_BACK) ++restored;
}
#ifndef F15_STAGE
static int changed(const record *m) {
    return m->revision > plan.before.revision && m->phase != F15_UPDATE_RESTORED;
}
static void finish(const record *state) {
    assert(equal(name, state));
    child(0, 0, F15_UPDATE_UNKNOWN);
    assert(equal(name, state));
    record want = *state;
    if (changed(state)) {
        child(0, 1, F15_UPDATE_BACK);
        want = back(state->revision);
        assert(equal(name, &want));
    }
    /* A saved marker cannot be used to manufacture a success receipt. */
    child(0, 1, F15_UPDATE_BLOCKED);
    assert(equal(name, &want) && want.held_off == 1);
}
static void failure_cases(int filled) {
    for (int kind=0; kind<3; ++kind) {
        prepare(filled, 0, kind, "-damaged");
        record m = expected(6);
        if (kind) create(name, &m, kind == 1 ? -1 : 1);
        char orphan[100];
        scratch(orphan, &m);
        create(orphan, &m, 0);
        child(0, 1, F15_UPDATE_UNKNOWN);
        struct stat st;
        assert(equal(orphan, &m) && !equal(name, &m));
        if (kind) assert(!stat(name, &st) && st.st_size == (off_t)sizeof m + (kind==1?-1:1));
        else assert(stat(name, &st) < 0);
    }
    for (int phase=1; phase<=2; ++phase) {
        for (int i=1; i<=8; ++i) {
            prepare(filled, 0, 10*phase+i, "-interrupted");
            record pending = expected(phase == 1 ? 12 : 6);
            create(name, &pending, 0);
            child(i, 1, 0);
            record after = i < 5 ? pending : back(pending.revision);
            /* A new independent request must not reuse a torn scratch file. */
            assert(equal(name, &after));
            assert(strlen(draft)+6 < sizeof draft);
            strcat(draft, ".fresh");
            finish(&after);
        }
    }
}
#endif

int main(void) {
    assert(sizeof(record) == 112);
#ifdef F15_STAGE
    assert(!mkdir("trial",0700) && !chdir("trial"));
#else
    assert(!mkdir("rescue",0700) && !chdir("rescue"));
#endif
    for (int filled=0; filled<=1; ++filled) {
        for (int mode=0; mode<=2; ++mode) {
            const int last = mode == F15_UPDATE_STABLE ? 21 : 15;
            for (int i=0; i<=last; ++i) {
                prepare(filled,mode,i,"");
                record want = expected(i);
#ifdef F15_STAGE
                create(name, &plan.before, 0);
                child(i, 1, mode ? F15_UPDATE_BACK : F15_UPDATE_HELD);
                assert(equal(name, &want));
#else
                char original[86];
                int n=snprintf(original,sizeof original,"../trial/%s",name);
                record m;
                assert(n>0 && n<(int)sizeof original && load(original,&m));
                assert(f15_update_same(&m,&want));
                create(name,&m,0);
                finish(&want);
                assert(equal(original, &want));
#endif
            }
        }
#ifndef F15_STAGE
        failure_cases(filled);
#endif
    }
#ifdef F15_STAGE
    assert(trials == 108 && interrupted == 102 && restored == 4 && !replays);
#else
    assert(trials == 392 && interrupted == 32 && restored == 74 && replays == 140);
#endif
    printf("Isolated cases passed. Processes %u, forced exits %u, acknowledged reversals %u, stale requests blocked %u.\n",
           trials, interrupted, restored, replays);
    return 0;
}
