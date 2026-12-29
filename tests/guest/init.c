/* PID 1 for the disposable Arm Linux test VM. Built separately from the kits.
   One synthetic disk, no host shares and one unprivileged process per boot. */
#if !defined(__linux__) || !defined(__arm__)
#error This test init is only for the 32-bit Arm Linux ramdisk
#endif
#define _GNU_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static void fail(int line) {
    dprintf(STDERR_FILENO, "LAB_FAILURE line=%d errno=%d\n", line, errno);
    _exit(80);
}
#define REQUIRE(ok) do { if (!(ok)) fail(__LINE__); } while (0)

static void drivers(void) {
    REQUIRE(mount("devtmpfs", "/dev", "devtmpfs", MS_NOSUID | MS_NOEXEC, NULL) == 0);
    for (unsigned i = 0; i < 32; ++i) {
        char path[32];
        REQUIRE(snprintf(path, sizeof path, "/drivers/%u", i) > 0);
        int fd = open(path, O_RDONLY | O_NOFOLLOW);
        if (fd < 0 && i && errno == ENOENT) return;
        REQUIRE(fd >= 0);
        REQUIRE(syscall(SYS_finit_module, fd, "", 0) == 0);
        REQUIRE(close(fd) == 0);
    }
    fail(__LINE__);
}

static void scratch(void) {
    /* Only the lab writer creates this sentinel after formatting the image.
       Check it before attempting any write or filesystem mount. */
    static const char tag[] = "F15-DISPOSABLE-ARM-LAB-v1";
    char seen[sizeof tag];
    int fd = -1;
    struct stat st;
    for (int i = 0; i < 100 && fd < 0; ++i) {
        fd = open("/dev/vda", O_RDONLY | O_NOFOLLOW);
        if (fd < 0) usleep(10000);
    }
    REQUIRE(fd >= 0 && fstat(fd, &st) == 0 && S_ISBLK(st.st_mode));
    REQUIRE(read(fd, seen, sizeof seen) == sizeof seen && !memcmp(tag, seen, sizeof seen));
    REQUIRE(close(fd) == 0);
    REQUIRE(mount("/dev/vda", "/state", "ext4", MS_NOSUID | MS_NOEXEC | MS_NODEV, "errors=remount-ro") == 0);
    if (mkdir("/state/run", 0700) == 0) {
        REQUIRE(chown("/state/run", 65534, 65534) == 0);
    } else {
        REQUIRE(errno == EEXIST);
    }
    REQUIRE(lstat("/state/run", &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 07777) == 0700);
    REQUIRE(st.st_uid == 65534 && st.st_gid == 65534);
}

#ifdef F15_CACHE_TEST
/* Only PID 1 uses this separate two-page control. O_DIRECT bypasses the
   guest page cache. The test backend decides what survives a VM cut. */
static const char cache_path[] = "/state/cache.test";
static const char baseline[] = "F15:A:00", saved[] = "F15:S:19", unsynced[] = "F15:W:23";
static char page[4096] __attribute__((aligned(4096)));

static void cache_write(int fd, off_t offset, const char *pattern) {
    for (size_t i = 0; i < sizeof page; ++i) page[i] = pattern[i % 8];
    REQUIRE(pwrite(fd, page, sizeof page, offset) == (ssize_t)sizeof page);
}

static void cache_read(int fd, off_t offset, const char *pattern) {
    memset(page, 0, sizeof page);
    REQUIRE(pread(fd, page, sizeof page, offset) == (ssize_t)sizeof page);
    for (size_t i = 0; i < sizeof page; ++i) REQUIRE(page[i] == pattern[i % 8]);
}

static void cache_file(int fd, off_t size) {
    struct stat s, name, volume;
    REQUIRE(fd >= 0 && !fstat(fd, &s) && !lstat(cache_path, &name) && !stat("/state", &volume));
    REQUIRE(S_ISREG(s.st_mode) && (s.st_mode & 07777) == 0600 && s.st_uid == 0 && s.st_nlink == 1);
    REQUIRE(s.st_size == size && s.st_dev == volume.st_dev);
    REQUIRE(s.st_dev == name.st_dev && s.st_ino == name.st_ino);
}

static void cache_sync_dir(void) {
    int fd = open("/state", O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    REQUIRE(fd >= 0 && !fsync(fd) && !close(fd));
}

static int cache_prepare(void) {
    int fd = open(cache_path, O_DIRECT | O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    cache_file(fd, 0);
    cache_write(fd, 0, baseline);
    cache_write(fd, sizeof page, baseline);
    REQUIRE(!fsync(fd));
    cache_sync_dir();
    cache_file(fd, 2 * sizeof page);
    cache_read(fd, 0, baseline);
    cache_read(fd, sizeof page, baseline);
    cache_write(fd, 0, saved);
    REQUIRE(!fsync(fd));
    return fd;
}

static void cache_visible(int fd) {
    cache_file(fd, 2 * sizeof page);
    cache_write(fd, sizeof page, unsynced);
    cache_read(fd, 0, saved);
    cache_read(fd, sizeof page, unsynced);
    /* No further storage fence or close before the supervisor kills QEMU. */
    REQUIRE(puts("LAB_CACHE_VISIBLE") >= 0 && !fflush(stdout));
}

static void cache_inspect(void) {
    int fd = open(cache_path, O_DIRECT | O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    cache_file(fd, 2 * sizeof page);
    cache_read(fd, 0, saved);
    cache_read(fd, sizeof page, baseline);
    REQUIRE(!close(fd) && !unlink(cache_path));
    cache_sync_dir();
    REQUIRE(puts("LAB_CACHE_LOST") >= 0 && !fflush(stdout));
}
#endif

static void exercise(const char *phase) {
    REQUIRE(setgroups(0, NULL) == 0 && setgid(65534) == 0 && setuid(65534) == 0);
    REQUIRE(geteuid() == 65534 && getegid() == 65534);
    REQUIRE(prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0);
    REQUIRE(chdir("/state/run") == 0);
    umask(077);
    if (!strncmp(phase, "storage-", 8))
        execl("/storage-test", "storage-test", phase + 8, (char *)NULL);
    else if (!strcmp(phase, "prepare"))
        execl("/select-restart", "select-restart", phase, (char *)NULL);
    else if (!strcmp(phase, "interrupt") || !strcmp(phase, "recover") || !strcmp(phase, "verify"))
        execl("/restore-restart", "restore-restart", phase, (char *)NULL);
    else if (!strcmp(phase, "consume") || !strcmp(phase, "replay"))
        execl("/pilot-restart", "pilot-restart", phase, (char *)NULL);
    else if (!strncmp(phase, "space-", 6))
        execl("/usr/bin/python3.11", "/usr/bin/python3.11", "-I", "-B",
              "/tests/guest/pressure.py", phase + 6, (char *)NULL);
    else if (!strncmp(phase, "power-", 6))
        execl("/usr/bin/python3.11", "/usr/bin/python3.11", "-I", "-B",
              "/tests/guest/power.py", "guest", phase + 6, (char *)NULL);
    else
        execl("/usr/bin/python3.11", "/usr/bin/python3.11", "-I", "-B",
              "/tests/bench_restart.py", phase, (char *)NULL);
    fail(__LINE__);
}

int main(int argc, char **argv) {
    if (getpid() != 1 || getuid() != 0 || argc != 2 || access("/f15-lab", F_OK)) return 81;
    drivers();
    scratch();
    puts("LAB_MOUNTED");
    fflush(stdout);
#ifdef F15_CACHE_TEST
    int cache = !strcmp(argv[1], "storage-publish") ? cache_prepare() : -1;
#endif
    pid_t pid = fork();
    REQUIRE(pid >= 0);
#ifdef F15_CACHE_TEST
    if (pid == 0 && cache >= 0) REQUIRE(!close(cache));
#endif
    if (pid == 0) exercise(argv[1]);
    int status;
    REQUIRE(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
#ifdef F15_CACHE_TEST
    if (cache >= 0) cache_visible(cache);
    else if (!strcmp(argv[1], "storage-inspect")) cache_inspect();
#endif
    if (!strcmp(argv[1], "verify") || !strcmp(argv[1], "space-verify")) {
        REQUIRE(umount("/state") == 0);
        puts("LAB_UNMOUNTED");
    } else {
        /* No sync or clean shutdown. The supervisor cuts power to this VM. */
        puts("LAB_CUT_READY");
    }
    fflush(stdout);
    for (;;) pause();
}
