/* Private output for simulator files and test fixtures on POSIX hosts. */
#pragma once
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

/* Set permissions at creation time, even under a permissive umask. Avoid
   a process-wide umask change and refuse symlinks in the final component. */
static inline FILE *f15_open_private(const char *path, int append)
{
  const int flags = O_WRONLY | O_CREAT | O_NOFOLLOW | (append ? O_APPEND : O_TRUNC);
  int fd = open(path, flags, 0600);
  FILE *fp;
  if (fd < 0) return NULL;
  fp = fdopen(fd, append ? "a" : "w");
  if (!fp) close(fd);
  return fp;
}
