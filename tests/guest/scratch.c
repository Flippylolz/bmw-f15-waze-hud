/* Test-only POSIX storage for an isolated, single-writer scratch volume.
   File sync is not a claim about directory durability across power loss. */
#define _POSIX_C_SOURCE 200112L
#ifdef __linux__
#define _FILE_OFFSET_BITS 64
#endif
#include "scratch.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define REQUIRE(test) do { if (!(test)) _exit(1); } while (0)
enum kind { MARKER, PRIOR, DRAFT, SPENT };
enum { SELECTOR = 112, RECEIPT = 96 };
static struct {
    struct stat identity;
    char name[sizeof "case-0-0-1"];
} path[3];
static unsigned depth;
static int started;

/* In-memory binding only. A newly started process can inspect an existing
   marker, but can never publish one of its predecessor's abandoned drafts. */
static struct {
    pid_t writer;
    int fd, has_target, complete;
    char leaf[sizeof "draft-1-0"];
    struct stat source, target;
    unsigned char before[SELECTOR], after[SELECTOR];
} pending;

static int same(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static struct stat directory(const char *name) {
    struct stat s;
    REQUIRE(lstat(name, &s) == 0 && S_ISDIR(s.st_mode));
    REQUIRE(s.st_uid == geteuid() && (s.st_mode & 07777) == 0700);
    return s;
}

/* Check both directions of every parent/child relationship. All name
   components are from the fixed grammar below, never caller paths. */
static void check_path(void) {
    static const char *const up[] = {".", "..", "../.."};
    REQUIRE(started && getuid() && getuid() == geteuid() && getgid() == getegid());
    for (unsigned i = 0; i <= depth; ++i) {
        struct stat here = directory(up[depth - i]);
        REQUIRE(same(&here, &path[i].identity));
        if (i) {
            char child[24];
            int n = snprintf(child, sizeof child, "%s/%s", up[depth - i + 1], path[i].name);
            REQUIRE(n > 0 && n < (int)sizeof child);
            struct stat named = directory(child);
            REQUIRE(same(&named, &here));
        }
    }
}

static int trial(void) {
    return depth == 1 && !strcmp(path[1].name, "trial");
}

static void child_name(const char *s) {
    REQUIRE(s);
    if (!depth) REQUIRE(!strcmp(s, "trial") || !strcmp(s, "pilot"));
    else {
        REQUIRE(trial() && strlen(s) == 10 && !strncmp(s, "case-", 5));
        REQUIRE((s[5] == '0' || s[5] == '1') && s[6] == '-');
        REQUIRE((s[7] == '0' || s[7] == '1') && s[8] == '-' && s[9] >= '1' && s[9] <= '3');
    }
}

static enum kind file_kind(const char *s) {
    REQUIRE(s && depth && !trial());
    if (depth == 1) {
        /* F15_BG_MANEUVER = 1 and F15_BG_INSTRUCTION = 2. */
        REQUIRE(strlen(s) == 9 && !strncmp(s, "spent-", 6));
        REQUIRE((s[6] == '1' || s[6] == '2') && s[7] == '-' && s[8] >= '1' && s[8] <= '6');
        return SPENT;
    }
    if (!strcmp(s, "marker")) return MARKER;
    if (!strcmp(s, "prior")) return PRIOR;
    REQUIRE(strlen(s) == 9 && !strncmp(s, "draft-", 6));
    REQUIRE(s[6] >= '1' && s[6] <= '3' && s[7] == '-' && s[8] >= '0' && s[8] <= '3');
    return DRAFT;
}

static void regular(const struct stat *s) {
    REQUIRE(S_ISREG(s->st_mode) && (s->st_mode & 07777) == 0600 && s->st_nlink == 1);
    REQUIRE(s->st_uid == geteuid() && s->st_dev == path[0].identity.st_dev);
}

static int lookup(const char *name, struct stat *s) {
    enum kind type = file_kind(name);
    if (lstat(name, s) != 0) {
        REQUIRE(errno == ENOENT);
        return 0;
    }
    regular(s);
    off_t size = s->st_size;
    if (type == MARKER) REQUIRE(size == SELECTOR);
    if (type == PRIOR) REQUIRE(size == 32);
    if (type == DRAFT) REQUIRE(size == SELECTOR || size == SELECTOR / 2);
    if (type == SPENT) REQUIRE(size == RECEIPT || size == RECEIPT / 2);
    return 1;
}

static struct stat exact(const char *leaf, size_t size) {
    struct stat s;
    REQUIRE(lookup(leaf, &s) && size == (size_t)s.st_size);
    return s;
}

static void bound(int fd, const struct stat *expected) {
    struct stat s;
    REQUIRE(fstat(fd, &s) == 0 && same(&s, expected) && s.st_size == expected->st_size);
    regular(&s);
}

unsigned lab_count(void) {
    check_path();
    DIR *handle = opendir(".");
    REQUIRE(handle);
    ino_t seen[14]; /* marker, prior, and at most 3 * 4 draft names */
    unsigned count = 0;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(handle);
        if (!entry) {
            REQUIRE(!errno);
            break;
        }
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        struct stat s;
        if (!depth || trial()) {
            child_name(name);
            s = directory(name);
            REQUIRE(s.st_dev == path[0].identity.st_dev);
            for (unsigned i = 0; i <= depth; ++i) REQUIRE(!same(&s, &path[i].identity));
        } else REQUIRE(lookup(name, &s));
        REQUIRE(count < sizeof seen / sizeof *seen);
        for (unsigned i = 0; i < count; ++i) REQUIRE(seen[i] != s.st_ino);
        seen[count++] = s.st_ino;
    }
    REQUIRE(!closedir(handle));
    return count;
}

void lab_begin(void) {
    REQUIRE(!started && getuid() && getuid() == geteuid() && getgid() == getegid());
    path[0].identity = directory(".");
    started = 1;
    (void)lab_count();
    umask(077);
    /* A supervising shell can leave either ignored or blocked across exec. */
    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_handler = SIG_DFL;
    REQUIRE(!sigemptyset(&action.sa_mask));
    REQUIRE(!sigaction(SIGCHLD, &action, NULL) && !sigaction(SIGALRM, &action, NULL));
    sigset_t unblock;
    REQUIRE(!sigemptyset(&unblock) && !sigaddset(&unblock, SIGCHLD));
    REQUIRE(!sigaddset(&unblock, SIGALRM) && !sigprocmask(SIG_UNBLOCK, &unblock, NULL));
}

void lab_enter(const char *leaf, int create) {
    check_path();
    child_name(leaf);
    REQUIRE(create == 0 || create == 1);
    if (create) REQUIRE(!mkdir(leaf, 0700));
    struct stat next = directory(leaf);
    REQUIRE(next.st_dev == path[0].identity.st_dev);
    for (unsigned i = 0; i <= depth; ++i) REQUIRE(!same(&next, &path[i].identity));
    REQUIRE(!chdir(leaf));
    path[++depth].identity = next;
    memcpy(path[depth].name, leaf, strlen(leaf) + 1);
    pending.writer = 0;
    unsigned count = lab_count();
    REQUIRE(!create || !count);
}

void lab_leave(void) {
    REQUIRE(depth);
    check_path();
    REQUIRE(!chdir(".."));
    --depth;
    pending.writer = 0;
    check_path();
    struct stat left = directory(path[depth + 1].name);
    REQUIRE(same(&left, &path[depth + 1].identity));
}

int lab_present(const char *leaf) {
    struct stat s;
    check_path();
    return lookup(leaf, &s);
}

void lab_read(const char *leaf, void *out, size_t size) {
    check_path();
    REQUIRE(out);
    struct stat source = exact(leaf, size);
    int fd = open(leaf, O_RDONLY | O_NONBLOCK);
    REQUIRE(fd >= 0);
    bound(fd, &source);
    unsigned char extra;
    REQUIRE(read(fd, out, size) == (ssize_t)size && !read(fd, &extra, 1));
    bound(fd, &source);
    REQUIRE(!close(fd));
    struct stat final = exact(leaf, size);
    REQUIRE(same(&source, &final));
}

void lab_verify_pilot(const unsigned char candidate[32], int has_trial) {
    REQUIRE(!depth && (has_trial == 0 || has_trial == 1));
    REQUIRE(lab_count() == 1u + (unsigned)has_trial);
    lab_enter("pilot", 0);
    REQUIRE(lab_count() == 12);
    /* Independent of the pilot program and its struct layout. These records
       use the same ABI on each boot of one disposable machine. */
    for (unsigned source = 1; source <= 2; ++source) {
        for (unsigned cut = 1; cut <= 6; ++cut) {
            uint64_t id = UINT64_C(0x100000000) + 10 * source + cut;
            const uint64_t fields[] = {id, id+100, id+200, id+300, id+400, id+500, source, id+600};
            unsigned char expected[RECEIPT], raw[RECEIPT];
            char leaf[sizeof "spent-1-1"];
            int n = snprintf(leaf, sizeof leaf, "spent-%u-%u", source, cut);
            REQUIRE(n == (int)sizeof leaf - 1 && sizeof fields + 32 == sizeof expected);
            memcpy(expected, fields, sizeof fields);
            memcpy(expected + sizeof fields, candidate, 32);
            size_t size = cut == 1 ? RECEIPT / 2 : RECEIPT;
            lab_read(leaf, raw, size);
            REQUIRE(!memcmp(raw, expected, size));
        }
    }
    lab_leave();
}

int lab_create(const char *leaf) {
    check_path();
    enum kind type = file_kind(leaf);
    struct stat target;
    unsigned char before[SELECTOR];
    int has_target = type == DRAFT && lookup("marker", &target);
    if (has_target) lab_read("marker", before, SELECTOR);
    int fd = open(leaf, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        /* The first, CHECKING write is never an interrupted fixture. */
        REQUIRE(errno == EEXIST && type == DRAFT && leaf[6] != '1' && lab_present(leaf));
        errno = EEXIST;
        return -1;
    }
    struct stat s;
    REQUIRE(!lstat(leaf, &s) && !s.st_size);
    regular(&s);
    bound(fd, &s);
    if (type == DRAFT) {
        pending.writer = getpid();
        pending.fd = fd;
        pending.source = s;
        pending.complete = 0;
        memcpy(pending.leaf, leaf, strlen(leaf) + 1);
        pending.has_target = has_target;
        if (has_target) {
            pending.target = target;
            memcpy(pending.before, before, SELECTOR);
        }
    }
    return fd;
}

void lab_flush(int fd, const char *leaf, const void *intended, size_t size) {
    check_path();
    struct stat s = exact(leaf, size);
    int flags = fcntl(fd, F_GETFL);
    REQUIRE(flags >= 0 && ((flags & O_ACCMODE) == O_WRONLY || (flags & O_ACCMODE) == O_RDWR));
    int draft = file_kind(leaf) == DRAFT;
    if (draft) {
        REQUIRE(pending.writer == getpid() && fd == pending.fd && !strcmp(leaf, pending.leaf));
        REQUIRE(same(&pending.source, &s));
    }
    bound(fd, &s);
    REQUIRE(!fsync(fd));
    bound(fd, &s);
    struct stat final = exact(leaf, size);
    REQUIRE(same(&s, &final));
    unsigned char seen[SELECTOR];
    REQUIRE(intended && size <= sizeof seen);
    lab_read(leaf, seen, size);
    REQUIRE(!memcmp(seen, intended, size));
    if (draft) {
        pending.complete = size == SELECTOR;
        if (pending.complete) memcpy(pending.after, intended, SELECTOR);
    }
}

void lab_publish(const char *draft, const char *marker, size_t size) {
    check_path();
    REQUIRE(file_kind(draft) == DRAFT && file_kind(marker) == MARKER && size == SELECTOR);
    REQUIRE(pending.writer == getpid() && pending.complete && pending.has_target);
    REQUIRE(!strcmp(pending.leaf, draft));
    struct stat source = exact(draft, size), target = exact(marker, size);
    REQUIRE(same(&source, &pending.source) && same(&target, &pending.target));
    REQUIRE(!same(&source, &target));
    unsigned char bytes[SELECTOR];
    lab_read(draft, bytes, size);
    REQUIRE(!memcmp(bytes, pending.after, size));
    lab_read(marker, bytes, size);
    REQUIRE(!memcmp(bytes, pending.before, size));
    pending.writer = 0;
    REQUIRE(!rename(draft, marker) && !lab_present(draft));
    struct stat published = exact(marker, size);
    REQUIRE(same(&published, &source));
    int fd = open(marker, O_WRONLY | O_NONBLOCK);
    REQUIRE(fd >= 0);
    bound(fd, &published);
    lab_flush(fd, marker, pending.after, size);
    REQUIRE(!close(fd));
    lab_read(marker, bytes, size);
    REQUIRE(!memcmp(bytes, pending.after, size));
}
