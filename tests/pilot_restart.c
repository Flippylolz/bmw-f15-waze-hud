/* Disposable single-use supervisor fixture. The shared library provides
   the real dispatch and pilot decisions. Only this fixture owns the disk,
   simulated approvals and interruption points. No installer or autostart. */
#define _POSIX_C_SOURCE 200809L
#ifdef __linux__
#define _FILE_OFFSET_BITS 64
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#ifdef F15_ARM_RESTART
#define _GNU_SOURCE 1
#include "provider_layout.h"
#include <dlfcn.h>
#endif
#include "f15_dispatch.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Deliberately keep failure diagnostics independent of the working directory. */
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "Pilot check failed at %d\n", __LINE__); _exit(1); } } while (0)

enum phase { PARTIAL = 1, COMMITTED, READ_BACK, OPENED, WRONG_RECEIPT, RETIRED };
enum attempt { ISSUE, NO_GRANT, STALE_VERIFY };
/* Same-ABI synthetic records. No pointers, struct padding or PID-based identity. */
typedef struct {
    uint64_t trial, session, generation, destination, binding, layout, source, receipt;
    uint8_t package[32];
} record;

typedef struct {
    f15_pilot_request grant;
    record spent;
    char name[32];
    enum phase cut;
    enum attempt mode;
    unsigned verified, consumed, confirmed, conflict;
} fixture;

static int folder, notify;
static f15_dispatch app;
static const uint8_t candidate[32] = {F15_CANDIDATE_BYTES};

static void barrier(const fixture *f, enum phase at) {
    if (f->cut != at) return;
    unsigned char point = (unsigned char)at;
    CHECK(write(notify, &point, 1) == 1);
    for (;;) pause(); /* bounded by alarm if the controller disappears */
}

static record read_spent(const fixture *f, size_t count) {
    record saved = {0};
    struct stat st;
    int fd = openat(folder, f->name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    CHECK(fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_nlink == 1);
    CHECK(st.st_uid == geteuid() && (st.st_mode & 0777) == 0600 && st.st_size == (off_t)count);
    CHECK(read(fd, &saved, sizeof saved) == (ssize_t)count && !close(fd));
    CHECK(!memcmp(&saved, &f->spent, count));
    return saved;
}

static int verify(void *context, const f15_pilot_request *q) {
    fixture *f = context;
    CHECK(!f->verified++ && !f->consumed && !f->confirmed);
    /* A delayed successful preliminary check must still lose at consume. */
    return f->mode != NO_GRANT && f15_pilot_same_request(&f->grant, q);
}

static int consume(void *context, const f15_pilot_request *q, uint64_t *receipt) {
    fixture *f = context;
    CHECK(f->verified == 1 && !f->consumed++ && !f->confirmed && !*receipt);
    CHECK(f15_pilot_same_request(&f->grant, q));
    /* Any existing reservation, including a torn file, closes this scope.
       Only an explicit first run can create one. Never replace or repair. */
    struct stat st;
    if (!fstatat(folder, f->name, &st, AT_SYMLINK_NOFOLLOW)) {
        ++f->conflict;
        return 0;
    }
    CHECK(errno == ENOENT && f->mode == ISSUE);
    int fd = openat(folder, f->name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    CHECK(fd >= 0);
    const unsigned char *data = (const unsigned char *)&f->spent;
    const ssize_t half = sizeof(record) / 2;
    CHECK(write(fd, data, half) == half && !fsync(fd) && !fsync(folder));
    barrier(f, PARTIAL);
    CHECK(write(fd, data + half, half) == half && !fsync(fd) && !close(fd) && !fsync(folder));
    barrier(f, COMMITTED);
    *receipt = f->spent.receipt;
    return 1;
}

static int confirm(void *context, f15_pilot_readback *out) {
    fixture *f = context;
    CHECK(f->mode == ISSUE && f->consumed == 1 && !f->confirmed++);
    const record r = read_spent(f, sizeof r);
    out->request = (f15_pilot_request){r.trial, r.session, r.generation, r.destination,
                                       r.binding, r.layout, (uint32_t)r.source, {0}};
    memcpy(out->request.package, r.package, 32);
    out->receipt = r.receipt + (f->cut == WRONG_RECEIPT);
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC, &t));
    out->now_ms = (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
    CHECK(out->now_ms);
    barrier(f, READ_BACK);
    return 1;
}

/* Neither opening nor replaying an authorization may operate a display. */
static int observe(void *ctx, f15_dispatch_observation *o) {
    (void)ctx; (void)o; _exit(2);
}
static int stage(void *ctx, f15_dispatch_frame frame, const uint8_t *pixels) {
    (void)ctx; (void)frame; (void)pixels; _exit(2);
}
static int show(void *ctx, f15_dispatch_frame next, f15_dispatch_frame prior) {
    (void)ctx; (void)next; (void)prior; _exit(2);
}
static int retire(void *ctx, f15_dispatch_frame frame) {
    (void)ctx; (void)frame; _exit(2);
}
static const f15_dispatch_host host = {NULL, observe, stage, show, retire};

static void attempt(fixture f, enum attempt mode, int changed) {
    f15_pilot_request q = f.grant;
    const f15_pilot_host h = {&f, verify, consume, confirm};
    f.mode = mode;
    if (changed) q.package[31] ^= 1;
    int opened = f15_dispatch_open(&app, &h, &q, &host);
    CHECK(f.verified == 1 && f.consumed == (unsigned)(mode != NO_GRANT && !changed));
    CHECK(f.conflict == (unsigned)(mode == STALE_VERIFY && !changed));
    CHECK(f.confirmed == (unsigned)(mode == ISSUE));
    CHECK(opened == (mode == ISSUE && f.cut != WRONG_RECEIPT));
    if (opened) {
        CHECK(app.feed.binding == q.binding && app.feed.source == q.source && !app.queued.ticket.revision);
        barrier(&f, OPENED);
        CHECK(f15_dispatch_stop(&app, F15_READ_END).event == F15_READ_END);
    }
    CHECK(!app.feed.binding && !app.visible.ticket.revision && !app.staged.ticket.revision);
    CHECK(f15_dispatch_tick(&app).event == F15_READ_CLOSED);
    CHECK(f15_dispatch_push(&app, NULL).event == F15_READ_CLOSED);
    CHECK(f15_dispatch_present(&app, (f15_background_ticket){0}).event == F15_READ_CLOSED);
    CHECK(f15_dispatch_stop(&app, F15_READ_END).event == F15_READ_CLOSED);
}

static void issue(const fixture *f) {
    int channel[2];
    CHECK(!pipe(channel));
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (!pid) {
        alarm(20);
        CHECK(!close(channel[0]));
        notify = channel[1];
        attempt(*f, ISSUE, 0);
        _exit(0);
    }
    CHECK(!close(channel[1]));
    const int interrupted = f->cut <= OPENED;
    if (interrupted) {
        unsigned char point;
        CHECK(read(channel[0], &point, 1) == 1 && point == f->cut);
        CHECK(!kill(pid, SIGKILL));
    }
    int status;
    CHECK(!close(channel[0]) && waitpid(pid, &status, 0) == pid);
    if (interrupted) CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
    else CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
}

static void exercise(unsigned source, enum phase cut, int first) {
    const uint64_t id = UINT64_C(0x100000000) + 10 * source + cut;
    fixture f = {.cut = cut};
    f.grant = (f15_pilot_request){id, id+100, id+200, id+300, id+400, id+500, source, {0}};
    memcpy(f.grant.package, candidate, 32);
    f.spent = (record){id, id+100, id+200, id+300, id+400, id+500, source, id+600, {0}};
    memcpy(f.spent.package, candidate, 32);
    int n = snprintf(f.name, sizeof f.name, "spent-%u-%u", source, (unsigned)cut);
    CHECK(n > 0 && n < (int)sizeof f.name);
    if (first) issue(&f);
    const size_t count = cut == PARTIAL ? sizeof(record)/2 : sizeof(record);
    (void)read_spent(&f, count);
    attempt(f, NO_GRANT, 0);
    attempt(f, STALE_VERIFY, 1);
    attempt(f, STALE_VERIFY, 0);
    (void)read_spent(&f, count);
}

int main(int argc, char **argv) {
    CHECK(argc == 2 && sizeof(record) == 96);
    const int first = !strcmp(argv[1], "consume");
    CHECK(first || !strcmp(argv[1], "replay"));
#ifdef F15_ARM_RESTART
    CHECK(getuid() == 65534 && geteuid() == getuid());
    void *handle = dlopen("libf15_guidance.so.1", RTLD_NOW | RTLD_NOLOAD);
    CHECK(handle && !dlclose(handle));
#endif
    alarm(60);
    umask(077);
    const int root = open(".", O_RDONLY | O_DIRECTORY);
    struct stat st;
    CHECK(root >= 0 && !fstat(root, &st) && st.st_uid == geteuid() && (st.st_mode & 0777) == 0700);
    if (first) CHECK(!mkdirat(root, "pilot", 0700) && !fsync(root));
    folder = openat(root, "pilot", O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    CHECK(folder >= 0 && !fstat(folder, &st) && st.st_uid == geteuid() && (st.st_mode & 0777) == 0700);
    CHECK(!close(root));
    for (unsigned source = F15_BG_MANEUVER; source <= F15_BG_INSTRUCTION; ++source)
        for (enum phase cut = PARTIAL; cut <= RETIRED; ++cut) exercise(source, cut, first);
    DIR *dir = fdopendir(folder);
    CHECK(dir);
    struct dirent *entry;
    unsigned count = 0;
    errno = 0;
    while ((entry = readdir(dir)))
        if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, "..")) ++count;
    CHECK(!errno && !closedir(dir) && count == 12);
    puts(first ? "PILOT_CONSUME_PASS" : "PILOT_REPLAY_PASS");
    return 0;
}
