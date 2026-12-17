/* One local, bounded failure record. This module has no network or routing path.
   A freestanding caller may supply a different sink via f15_rescue instead. */
#include "f15_recovery_file.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef F15_BUILD_ID
#define F15_BUILD_ID "unversioned"
#endif

static const char folder[] = ".f15-recovery";
static const char report[] = "last-incident.json";

static int record(char *buf, size_t capacity, const f15_incident *e) {
  static const char *const area[] = { "", "idrive", "carplay", "card", "replay" };
  static const char *const stage[] = {
    "", "dispatch", "read-settings", "submit", "read-engine", "conditions", "archive",
    "clear", "render", "clock", "setup", "source", "decode", "display", "shutdown",
    "input", "encode", "output"
  };
  static const char *const why[] = { "", "exception", "failure", "invalid", "unverified", "timeout" };
  if (!e || e->version != F15_INCIDENT_ABI ||
      !e->area || e->area >= sizeof area / sizeof *area ||
      !e->stage || e->stage >= sizeof stage / sizeof *stage ||
      !e->reason || e->reason >= sizeof why / sizeof *why) return 0;
  /* Nothing from an error message, route, model label or source path is used. */
  int n = (snprintf)(buf, capacity,
                   "{\"schema\":1,\"build\":\"" F15_BUILD_ID "\",\"unix_seconds\":%" PRIdMAX
                   ",\"area\":\"%s\",\"stage\":\"%s\",\"reason\":\"%s\",\"tick_ms\":\"%" PRIu64 "\"}\n",
                   (intmax_t)time(NULL), area[e->area], stage[e->stage], why[e->reason], e->tick_ms);
  return n > 0 && (size_t)n < capacity ? n : 0;
}

static int private_dir(const char *parent) {
  const int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
  int root = open(parent, flags);
  if (root < 0) return -1;
  int dir = -1;
  if (mkdirat(root, folder, 0700) == 0 || errno == EEXIST) {
    dir = openat(root, folder, flags);
    struct stat s;
    if (dir >= 0 && (fstat(dir, &s) || s.st_uid != geteuid() || (s.st_mode & 0077))) {
      close(dir);
      dir = -1;
    }
  }
  close(root);
  return dir;
}

static int destination_ok(int dir) {
  struct stat s;
  if (fstatat(dir, report, &s, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT;
  return S_ISREG(s.st_mode) && s.st_uid == geteuid() && s.st_nlink == 1 && !(s.st_mode & 0077);
}

/* Never truncate the previous incident. Publish only after a complete write,
   sync and close. A collision, full disk or unavailable folder fails locally. */
static int publish(int dir, const char *buf, size_t length) {
  char name[64];
  if (!destination_ok(dir)) return 0;
  for (int attempt = 0; attempt < 4; ++attempt) {
    (snprintf)(name, sizeof name, ".pending-%jd-%d", (intmax_t)getpid(), attempt);
    int fd = openat(dir, name, O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) {
      if (errno == EEXIST) continue;
      return 0;
    }
    int ok = write(fd, buf, length) == (ssize_t)length && fsync(fd) == 0;
    if (close(fd)) ok = 0;
    if (ok && renameat(dir, name, dir, report) == 0) return 1;
    unlinkat(dir, name, 0);
    return 0;
  }
  return 0;
}

int f15_rescue_file(void *context, const f15_incident *event) {
  int previous = errno;
  char buf[320];
  int length = record(buf, sizeof buf, event);
  int saved = 0;
  if (length) {
    int dir = private_dir(context ? (const char *)context : ".");
    if (dir >= 0) {
      saved = publish(dir, buf, (size_t)length);
      close(dir);
    }
  }
  errno = previous;
  return saved;
}
