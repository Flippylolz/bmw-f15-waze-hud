/* Disposable single-writer storage probe. Give publish a fresh, private
   scratch cwd and inspect the same cwd after a separate boot. This tests
   observable filesystem behavior, not crash safety or a vehicle installer.
   The caller must exclude concurrent writers throughout both operations. */
#define _POSIX_C_SOURCE 200112L
#if defined(F15_REQUIRE_QNX)
#if !defined(__QNXNTO__) || !defined(_QNX_SOURCE) || !defined(_FILE_OFFSET_BITS) || _FILE_OFFSET_BITS != 64
#error "Use the matching QNX SDK with the same file APIs as the scratch callers"
#endif
#endif
#ifdef __linux__
#define _FILE_OFFSET_BITS 64
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define REQUIRE(test) do { if (!(test)) _exit(1); } while (0)
static const char lab[] = "storage-lab";
static const char active[] = "record";
static const char draft[] = "draft";
static const char first[] = "F15 storage fixture before replacement\n";
static const char second[] = "F15 storage fixture after\n";
static struct stat directory;

static int same(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static struct stat private_dir(const char *name) {
    struct stat s;
    REQUIRE(lstat(name, &s) == 0 && S_ISDIR(s.st_mode));
    REQUIRE(s.st_uid == geteuid() && (s.st_mode & 07777) == 0700);
    return s;
}

/* Require an empty directory or exactly the specified entries. */
static void inventory(const char *one, const char *two) {
    DIR *handle = opendir(".");
    REQUIRE(handle != NULL);
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(handle);
        if (!entry) {
            REQUIRE(errno == 0);
            break;
        }
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        if (one && !strcmp(name, one)) one = NULL;
        else if (two && !strcmp(name, two)) two = NULL;
        else _exit(1);
    }
    REQUIRE(!one && !two && closedir(handle) == 0);
}

static void fence_directory(void) {
#ifdef __linux__
    /* Extra Linux evidence. Other systems need only writable file fsync. */
    int fd = open(".", O_RDONLY);
    struct stat s;
    REQUIRE(fd >= 0 && fstat(fd, &s) == 0 && S_ISDIR(s.st_mode));
    REQUIRE(fsync(fd) == 0 && close(fd) == 0);
#endif
}

static void enter_lab(int publish) {
    REQUIRE(getuid() != 0 && getuid() == geteuid() && getgid() == getegid());
    struct stat parent = private_dir(".");
    if (publish) {
        inventory(NULL, NULL);
        umask(077);
        REQUIRE(mkdir(lab, 0700) == 0);
        REQUIRE(mkdir(lab, 0700) == -1 && errno == EEXIST);
        fence_directory();
    }
    inventory(lab, NULL);
    directory = private_dir(lab);
    REQUIRE(directory.st_dev == parent.st_dev && !same(&directory, &parent));
    REQUIRE(chdir(lab) == 0);
    struct stat here = private_dir(".");
    REQUIRE(same(&directory, &here));
}

static void regular(const struct stat *s, size_t size) {
    REQUIRE(S_ISREG(s->st_mode) && (s->st_mode & 07777) == 0600);
    REQUIRE(s->st_uid == geteuid() && s->st_dev == directory.st_dev);
    REQUIRE(s->st_size == (off_t)size);
}

static struct stat named(const char *name, size_t size) {
    struct stat s;
    REQUIRE(lstat(name, &s) == 0 && s.st_nlink == 1);
    regular(&s, size);
    return s;
}

static void bound(int fd, const struct stat *expected, size_t size) {
    struct stat s;
    REQUIRE(fstat(fd, &s) == 0 && s.st_nlink == 1 && same(&s, expected));
    regular(&s, size);
}

static struct stat create(const char *name, const char *bytes) {
    const int flags = O_CREAT | O_EXCL | O_WRONLY;
    int fd = open(name, flags, 0600);
    REQUIRE(fd >= 0);
    struct stat empty = named(name, 0);
    bound(fd, &empty, 0);
    size_t size = strlen(bytes);
    REQUIRE(write(fd, bytes, size) == (ssize_t)size && fsync(fd) == 0);
    bound(fd, &empty, size);
    REQUIRE(close(fd) == 0);
    fence_directory();
    REQUIRE(open(name, flags, 0600) == -1 && errno == EEXIST);
    struct stat stored = named(name, size);
    REQUIRE(same(&empty, &stored));
    return stored;
}

static void read_back(int fd, const char *expected) {
    char data[sizeof first + sizeof second];
    size_t size = strlen(expected);
    REQUIRE(read(fd, data, sizeof data) == (ssize_t)size);
    REQUIRE(!memcmp(data, expected, size) && read(fd, data, 1) == 0);
}

static int reader(const char *name, const char *bytes, const struct stat *expected) {
    struct stat s = named(name, strlen(bytes));
    REQUIRE(!expected || same(&s, expected));
    int fd = open(name, O_RDONLY | O_NONBLOCK);
    REQUIRE(fd >= 0);
    bound(fd, &s, strlen(bytes));
    read_back(fd, bytes);
    return fd;
}

static void publish(void) {
    inventory(NULL, NULL);
    struct stat before = create(active, first);
    int old = reader(active, first, &before);
    struct stat next = create(draft, second);
    REQUIRE(!same(&before, &next));
    REQUIRE(close(reader(draft, second, &next)) == 0);
    inventory(active, draft);
    struct stat current = named(active, strlen(first));
    REQUIRE(same(&before, &current));
    REQUIRE(rename(draft, active) == 0);
    /* Checkpoint the replacement through its new name as well as the
       previous draft name. Reopen for writing without truncation. */
    current = named(active, strlen(second));
    REQUIRE(same(&next, &current));
    int published = open(active, O_WRONLY | O_NONBLOCK);
    REQUIRE(published >= 0);
    bound(published, &next, strlen(second));
    REQUIRE(fsync(published) == 0 && close(published) == 0);
    fence_directory();
    struct stat s;
    REQUIRE(lstat(draft, &s) == -1 && errno == ENOENT);
    REQUIRE(close(reader(active, second, &next)) == 0);
    /* A reader already holding the previous object must still see it. */
    REQUIRE(fstat(old, &s) == 0 && same(&s, &before));
    regular(&s, strlen(first));
    REQUIRE(lseek(old, 0, SEEK_SET) == 0);
    read_back(old, first);
    REQUIRE(close(old) == 0);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    int writing = !strcmp(argv[1], "publish");
    REQUIRE(writing || !strcmp(argv[1], "inspect"));
    enter_lab(writing);
    if (writing) publish();
    inventory(active, NULL);
    REQUIRE(close(reader(active, second, NULL)) == 0);
    const char *pass = writing ? "STORAGE_PUBLISH_PASS\n" : "STORAGE_INSPECT_PASS\n";
    REQUIRE(write(STDOUT_FILENO, pass, strlen(pass)) == (ssize_t)strlen(pass));
    return 0;
}
