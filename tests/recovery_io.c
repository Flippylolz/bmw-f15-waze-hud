/* Inject rare storage errors only in this test executable. The in-progress
   file is real, as is the previously saved record. */
#include "f15_recovery_file.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum failure { GOOD, CREATE, INSPECT, OWNER, DEST, FILE_OWNER, TEMP,
               PARTIAL, SYNC, CLOSE, MOVE, LAST };
static enum failure fault;
static int output = -1;
static int open_test(int root, const char *path, int flags, ...) {
  if (!(flags & O_CREAT)) return openat(root,path,flags);
  if (fault == TEMP) { errno = ENOSPC; return -1; }
  output = openat(root,path,flags,0600);
  return output;
}
static int close_test(int fd) {
  int rc = close(fd);
  if (fd == output) {
    output = -1;
    if (fault == CLOSE) return -1;
  }
  return rc;
}
static int mkdir_test(int dir,const char *name,mode_t mode) {
  if (fault == CREATE) { errno=EACCES; return -1; }
  return mkdirat(dir,name,mode);
}
static int inspect_test(int fd,struct stat *s) {
  if (fault==INSPECT) return -1;
  int rc=fstat(fd,s);
  if (fault==OWNER) s->st_uid^=1;
  return rc;
}
static int target_test(int fd,const char *path,struct stat *s,int flags) {
  if (fault==DEST) { errno=EACCES; return -1; }
  int rc=fstatat(fd,path,s,flags);
  if (fault==FILE_OWNER) s->st_uid^=1;
  return rc;
}
static ssize_t write_test(int fd,const void *data,size_t len) {
  return write(fd,data,fault==PARTIAL ? 3 : len);
}
static int sync_test(int fd) { return fault==SYNC ? -1 : fsync(fd); }
static int rename_test(int old_dir,const char *old_name,int new_dir,const char *new_name) {
  return fault==MOVE ? -1 : renameat(old_dir,old_name,new_dir,new_name);
}
static int format_failure;
static int format_test(char *s,size_t size,const char *fmt,...) {
  if (format_failure) return -1;
  va_list ap;
  va_start(ap,fmt);
  int rc=vsnprintf(s,size,fmt,ap);
  va_end(ap);
  return rc;
}

#ifdef snprintf
#undef snprintf
#endif
#define snprintf format_test
#define openat open_test
#define close close_test
#define mkdirat mkdir_test
#define fstat inspect_test
#define fstatat target_test
#define write write_test
#define fsync sync_test
#define renameat rename_test
#include "../src/f15_recovery_file.c"
#undef snprintf
#undef openat
#undef close
#undef mkdirat
#undef fstat
#undef fstatat
#undef write
#undef fsync
#undef renameat

int main(void) {
  f15_incident event={F15_INCIDENT_ABI,F15_AREA_CARD,F15_STAGE_OUTPUT,F15_REASON_FAILURE,10};
  char buf[320], wd[]="store-XXXXXX";
  format_failure=1;
  assert(!record(buf,sizeof buf,&event));
  format_failure=0;
  assert(!record(buf,0,&event));
  assert(!record(buf,4,&event));
  int cwd=open(".",O_RDONLY | O_DIRECTORY);
  assert(cwd>=0 && mkdtemp(wd) && !chdir(wd));
  f15_rescue desktop=f15_desktop_rescue();
  assert(desktop.save(desktop.context,&event));
  const char *last=".f15-recovery/last-incident.json";
  struct stat previous;
  assert(!stat(last,&previous));
  event.tick_ms=25;
  for (fault=CREATE; fault<LAST; ++fault) {
    assert(!desktop.save(desktop.context,&event));
    struct stat s;
    assert(!stat(last,&s) && s.st_ino==previous.st_ino && s.st_size==previous.st_size);
    assert(output==-1);
    FILE *p=fopen(last,"rb");
    assert(p && fgets(buf,sizeof buf,p) && !fclose(p));
    assert(strstr(buf,"\"tick_ms\":\"10\"")!=NULL);
  }
  fault=GOOD;
  assert(desktop.save(desktop.context,&event));
  assert(!unlink(last) && !rmdir(folder));
  assert(!fchdir(cwd) && !close(cwd) && !rmdir(wd));
  puts("Storage faults preserved the previous report without partial files.");
}
