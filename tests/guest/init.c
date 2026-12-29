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
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) exercise(argv[1]);
    int status;
    REQUIRE(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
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
