/* Disposable single-writer fixture. Run the four phases in order in the
   same private working directory. No mount, reboot, cleanup or startup code.
   The native and Arm tests each use their own same-ABI synthetic records. */
#ifdef F15_PORTABLE_LAB
#ifdef F15_ARM_RESTART
#error "Choose either the private scratch lab or the strict Linux Arm restart test"
#endif
#define _POSIX_C_SOURCE 200112L
#else
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef __linux__
#define _FILE_OFFSET_BITS 64
#endif
#if defined(__APPLE__) && !defined(F15_PORTABLE_LAB)
#define _DARWIN_C_SOURCE 1
#endif
#ifdef F15_ARM_RESTART
#define _GNU_SOURCE 1
#include "provider_layout.h"
#include <dlfcn.h>
#elif defined(F15_PORTABLE_LAB)
#if defined(__QNXNTO__) || defined(F15_REQUIRE_QNX) || defined(F15_REQUIRE_D16)
#include "provider_layout.h"
#endif
#include <sys/types.h>
#ifdef __QNXNTO__
#include <process.h>
#endif
#include "scratch.h"
#endif
#undef NDEBUG
#include "f15_update.h"
#include <assert.h>
#ifndef F15_PORTABLE_LAB
#include <dirent.h>
#include <fcntl.h>
#endif
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef f15_update_marker record;
enum point { COMPLETE, HALF, SYNCED, PUBLISHED };
enum phase { PREPARE, INTERRUPT, RECOVER, VERIFY };
static int notify, grant;
static unsigned reads, changes, probes, collisions;
static enum point stop;
static f15_update_plan plan;
static const unsigned char candidate[32] = {F15_CANDIDATE_BYTES};

#ifndef F15_PORTABLE_LAB
static int folder;
static int directory(int parent, const char *path, int create) {
    if (create) assert(!mkdirat(parent, path, 0700) && !fsync(parent));
    int fd = openat(parent, path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    struct stat st;
    assert(fd >= 0 && !fstat(fd, &st) && st.st_uid == geteuid() && !(st.st_mode & 077));
    return fd;
}
#endif

static int create_record(const char *name) {
#ifdef F15_PORTABLE_LAB
    return lab_create(name);
#else
    return openat(folder, name, O_WRONLY | O_CREAT | O_EXCL, 0600);
#endif
}

static void flush_record(int fd, const char *name, const void *intended, size_t count) {
#ifdef F15_PORTABLE_LAB
    lab_flush(fd, name, intended, count);
#else
    (void)intended;
    (void)name;
    (void)count;
    assert(!fsync(fd));
#endif
}

static void check_bytes(const char *name, const void *expected, size_t count) {
    unsigned char data[sizeof(record) + 1];
#ifdef F15_PORTABLE_LAB
    assert(count <= sizeof(record));
    lab_read(name, data, count);
#else
    int fd = openat(folder, name, O_RDONLY | O_NOFOLLOW);
    struct stat st;
    assert(fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_nlink == 1);
    assert(st.st_size == (off_t)count);
    assert(count <= sizeof(record) && read(fd, data, sizeof data) == (ssize_t)count);
    assert(!close(fd));
#endif
    assert(!memcmp(expected, data, count));
}

#ifdef F15_STAGE
static void seed(const char *name, const void *bytes, size_t count) {
    int fd = create_record(name);
    assert(fd >= 0 && write(fd, bytes, count) == (ssize_t)count);
    flush_record(fd, name, bytes, count);
    assert(!close(fd));
#ifndef F15_PORTABLE_LAB
    assert(!fsync(folder));
#endif
}
#endif

static void predecessor(void) {
    /* A synthetic retention sentinel, never a package to be executed. */
    if (plan.before.package[31])
        check_bytes("prior", plan.before.package, sizeof plan.before.package);
    else {
#ifdef F15_PORTABLE_LAB
        assert(!lab_present("prior"));
#else
        assert(faccessat(folder, "prior", F_OK, 0) == -1 && errno == ENOENT);
#endif
    }
}

static record read_marker(void) {
    record value;
#ifdef F15_PORTABLE_LAB
    lab_read("marker", &value, sizeof value);
#else
    unsigned char extra;
    int fd = openat(folder, "marker", O_RDONLY | O_NOFOLLOW);
    assert(fd >= 0 && read(fd, &value, sizeof value) == (ssize_t)sizeof value);
    assert(!read(fd, &extra, 1) && !close(fd));
#endif
    assert(value.held_off == 1);
    return value;
}

static void draft_name(char buf[40], const record *next, unsigned attempt) {
    int n = snprintf(buf, 40, "draft-%u-%u",
                     (unsigned)(next->revision - plan.before.revision), attempt);
    assert(n > 0 && n < 40);
}

static void barrier(const record *next, enum point at) {
#ifdef F15_STAGE
    if (next->phase != F15_UPDATE_STABLE) return; /* finish CHECKING first */
#else
    assert(next->phase == F15_UPDATE_RESTORED);
#endif
    if (stop != at) return;
    /* Each draft was flushed before this barrier. Only the strict
       fixture additionally requires directory synchronization. */
    unsigned char signal = (unsigned char)at;
#ifndef F15_PORTABLE_LAB
    assert(!fsync(folder));
#endif
    assert(write(notify, &signal, 1) == 1);
    for (;;) pause(); /* Only the test parent terminates this child. */
}

static void authorized(void *ctx, const f15_update_plan *p) {
    assert(ctx == &plan && f15_update_same(&p->before, &plan.before));
    assert(!memcmp(p->review, plan.review, 32) && !memcmp(p->candidate, candidate, 32));
}

static int inspect(void *ctx, const f15_update_plan *p, record *out) {
    authorized(ctx, p);
    ++reads;
    if (!grant) return 0;
    *out = read_marker();
    return 1;
}

static int replace(void *ctx, const f15_update_plan *p, const record *old, const record *next) {
    authorized(ctx, p);
    record live = read_marker();
    assert(grant && f15_update_same(old, &live) && next->held_off == 1);
    assert(next->revision == live.revision + 1);
    predecessor();
    /* Every new process tries exactly the same names, starting at zero.
       An interrupted selection and its reversal can share the next revision. */
    int fd;
    char name[40];
    for (unsigned attempt = 0; ; ++attempt) {
        assert(attempt < 4);
        draft_name(name, next, attempt);
        fd = create_record(name);
        if (fd >= 0) {
            assert(attempt == collisions);
            break;
        }
        assert(errno == EEXIST);
    }
    const unsigned char *data = (const unsigned char *)next;
    const ssize_t half = (ssize_t)sizeof *next / 2;
    assert(write(fd, data, half) == half);
    flush_record(fd, name, data, (size_t)half);
    barrier(next, HALF);
    assert(write(fd, data + half, half) == half);
    flush_record(fd, name, data, sizeof *next);
    assert(!close(fd));
    barrier(next, SYNCED);
#ifdef F15_PORTABLE_LAB
    lab_publish(name, "marker", sizeof *next);
#else
    assert(!renameat(folder, name, folder, "marker") && !fsync(folder));
#endif
    ++changes;
    barrier(next, PUBLISHED);
    return 1;
}

static int ready(void *ctx, const f15_update_plan *p, const record *value) {
    authorized(ctx, p);
    assert(grant && value->held_off == 1);
    check_bytes("marker", value, sizeof *value);
    predecessor();
    ++probes;
    return 1;
}

static const f15_update_host owner = {&plan, inspect, replace, ready};

static void request(enum point cut, unsigned occupied, int expected) {
    int pipefd[2];
    assert(!pipe(pipefd));
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        /* Bound a wait even if the process supervising the cut disappears. */
        assert(signal(SIGALRM, SIG_DFL) != SIG_ERR);
        alarm(60);
        assert(!close(pipefd[0]));
        notify = pipefd[1];
        stop = cut;
        collisions = occupied;
        grant = expected != F15_UPDATE_UNKNOWN;
#ifdef F15_STAGE
        f15_update_confirmation confirmation;
        (void)f15_update_select_confirmed(&owner, &plan, &confirmation);
        /* The second selection write must reach the requested barrier. */
        _exit(1);
#else
        int result = f15_update_restore(&owner, &plan);
        assert(!cut && result == expected);
        assert(changes == (result == F15_UPDATE_BACK) && probes == changes);
        assert(reads == (changes ? 3u : 1u));
        _exit(0);
#endif
    }
    assert(!close(pipefd[1]));
    if (cut) {
        unsigned char reached;
        assert(read(pipefd[0], &reached, 1) == 1 && reached == cut);
        assert(!kill(pid, SIGKILL));
    }
    int status;
    assert(!close(pipefd[0]) && waitpid(pid, &status, 0) == pid);
    if (cut) assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
    else assert(WIFEXITED(status) && !WEXITSTATUS(status));
}

static void check_state(enum phase phase, enum point cut, unsigned lost,
                        const record *stable, const record *pending, const record *restored) {
    int done = phase >= RECOVER || (phase == INTERRUPT && lost);
    check_bytes("marker", done ? restored : pending, sizeof *pending);
    predecessor();
    unsigned occupied = cut != PUBLISHED;
    char draft[40];
    if (occupied) {
        draft_name(draft, stable, 0);
        check_bytes(draft, stable, cut == HALF ? sizeof *stable / 2 : sizeof *stable);
    }
    if (phase >= INTERRUPT) {
        draft_name(draft, restored, occupied);
        check_bytes(draft, restored, sizeof *restored / 2);
        draft_name(draft, restored, occupied + 1);
        check_bytes(draft, restored, sizeof *restored);
    }
#ifdef F15_PORTABLE_LAB
    const unsigned count = lab_count();
#else
    DIR *dir = fdopendir(openat(folder, ".", O_RDONLY | O_DIRECTORY));
    assert(dir);
    unsigned count = 0;
    struct dirent *entry;
    errno = 0;
    while ((entry = readdir(dir)))
        if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, "..")) ++count;
    assert(!errno && !closedir(dir));
#endif
    assert(count == 1 + !!plan.before.package[31] + occupied + 2 * (phase >= INTERRUPT));
}

static void exercise(enum phase phase, unsigned filled, enum point cut, unsigned lost) {
    memset(&plan, 0, sizeof plan);
    /* A first selection has no prior review or package. An upgrade crosses
       the low-word rollover and keeps its nonempty predecessor intact. */
    plan.before.revision = filled ? UINT64_C(0x1ffffffff) : 1;
    plan.before.phase = F15_UPDATE_STABLE;
    plan.before.held_off = 1;
    if (filled) {
        plan.before.review[0] = 77;
        plan.before.package[31] = 33;
        plan.before.fallback[0] = 45;
    }
    plan.review[31] = (uint8_t)(6*filled + 3*lost + cut);
    memcpy(plan.candidate, candidate, 32);

    /* Independent expectations for the exact published and orphan bytes. */
    record stable = plan.before;
    stable.phase = F15_UPDATE_STABLE;
    stable.revision += 2;
    memcpy(stable.package, candidate, 32);
    memcpy(stable.review, plan.review, 32);
    memcpy(stable.fallback, plan.before.package, 32);
    record pending = stable;
    unsigned occupied = cut != PUBLISHED;
    if (occupied) {
        pending.phase = F15_UPDATE_CHECKING;
        --pending.revision;
    }
    record restored = plan.before;
    restored.revision = pending.revision + 1;
    restored.phase = F15_UPDATE_RESTORED;
    memset(restored.fallback, 0, 32);
    memcpy(restored.review, plan.review, 32);
#ifdef F15_STAGE
    seed("marker", &plan.before, sizeof plan.before);
    if (filled) seed("prior", plan.before.package, 32);
    request(cut, 0, F15_UPDATE_HELD);
#else
    check_state((enum phase)(phase - 1), cut, lost, &stable, &pending, &restored);
    request(COMPLETE, 0, F15_UPDATE_UNKNOWN); /* new boot has no grant */
    if (phase == INTERRUPT) {
        request(HALF, occupied, F15_UPDATE_BACK);
        check_bytes("marker", &pending, sizeof pending);
        request(SYNCED, occupied + 1, F15_UPDATE_BACK);
        check_bytes("marker", &pending, sizeof pending);
        if (lost) request(PUBLISHED, occupied + 2, F15_UPDATE_BACK);
    } else {
        int done = phase == VERIFY || lost;
        request(COMPLETE, occupied + 2, done ? F15_UPDATE_BLOCKED : F15_UPDATE_BACK);
        request(COMPLETE, 0, F15_UPDATE_BLOCKED);
    }
#endif
    check_state(phase, cut, lost, &stable, &pending, &restored);
}

int main(int argc, char **argv) {
    assert(argc == 2 && sizeof(record) == 112);
    enum phase phase;
#ifdef F15_STAGE
    assert(!strcmp(argv[1], "prepare"));
    phase = PREPARE;
#else
    if (!strcmp(argv[1], "interrupt")) phase = INTERRUPT;
    else if (!strcmp(argv[1], "recover")) phase = RECOVER;
    else {
        assert(!strcmp(argv[1], "verify"));
        phase = VERIFY;
    }
#endif
#ifdef F15_ARM_RESTART
    assert(getuid() != 0 && getuid() == geteuid());
#ifdef F15_STAGE
    const char *mine = "libf15_guidance.so.1", *other = "/lib/libf15_restore.so.1";
#else
    const char *mine = "libf15_restore.so.1", *other = "/lib/libf15_guidance.so.1";
#endif
    assert(access(other, F_OK) == -1 && errno == ENOENT);
    assert(!dlopen(other + 5, RTLD_NOW | RTLD_NOLOAD));
    void *handle = dlopen(mine, RTLD_NOW | RTLD_NOLOAD);
    assert(handle && !dlclose(handle));
#endif
    umask(077);
#ifdef F15_PORTABLE_LAB
    lab_begin();
    alarm(60);
    lab_verify_pilot(candidate, phase != PREPARE);
    lab_enter("trial", phase == PREPARE);
#else
    int root = open(".", O_RDONLY | O_DIRECTORY);
    assert(root >= 0);
    int trial = directory(root, "trial", phase == PREPARE);
#endif
    for (unsigned filled = 0; filled <= 1; ++filled)
        for (unsigned lost = 0; lost <= 1; ++lost)
            for (enum point cut = HALF; cut <= PUBLISHED; ++cut) {
                char path[16];
                int n = snprintf(path, sizeof path, "case-%u-%u-%u", filled, lost, (unsigned)cut);
                assert(n > 0 && n < (int)sizeof path);
#ifdef F15_PORTABLE_LAB
                lab_enter(path, phase == PREPARE);
#else
                folder = directory(trial, path, phase == PREPARE);
#endif
                exercise(phase, filled, cut, lost);
#ifdef F15_PORTABLE_LAB
                lab_leave();
#else
                assert(!close(folder));
#endif
            }
#ifdef F15_PORTABLE_LAB
    assert(lab_count() == 12);
    lab_leave();
    lab_verify_pilot(candidate, 1);
    fputs("SCRATCH_", stdout);
#else
    assert(!close(trial) && !close(root));
#endif
    const char *markers[] = {"RESTART_PREPARE_PASS", "RESTART_INTERRUPT_PASS",
                             "RESTART_RECOVER_PASS", "RESTART_VERIFY_PASS"};
    puts(markers[phase]);
    return 0;
}
