/* Deliberately fail local resources, with files in the disposable test tree. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

enum failure { NO_SPACE, NO_CONTEXT, NO_FILE, SHORT_WRITE, CLOSE_ERROR };
static enum failure fail;
static int attempt, stop;
static CGColorSpaceRef colour_space(CFStringRef name) {
  return fail == NO_SPACE ? NULL : CGColorSpaceCreateWithName(name);
}
static CGContextRef bitmap(void* data,size_t w,size_t h,size_t depth,size_t stride,
                           CGColorSpaceRef space,uint32_t info) {
  return fail == NO_CONTEXT ? NULL : CGBitmapContextCreate(data,w,h,depth,stride,space,info);
}
static FILE* open_file(int fd,const char* mode) {
  ++attempt;
  if (fail == NO_FILE && attempt == stop) return NULL;
  return fdopen(fd,mode);
}
static size_t write_file(const void* ptr,size_t width,size_t count,FILE* file) {
  return fwrite(ptr,width,fail==SHORT_WRITE?count-1:count,file);
}
static int close_file(FILE* file) {
  int rc=fclose(file);
  return fail==CLOSE_ERROR ? EOF : rc;
}

#define CGColorSpaceCreateWithName colour_space
#define CGBitmapContextCreate bitmap
#define fdopen open_file
#define fwrite write_file
#define fclose close_file
#define main generate
#include "../tools/fixtures.c"
#undef main
#undef fclose
#undef fwrite
#undef fdopen
#undef CGBitmapContextCreate
#undef CGColorSpaceCreateWithName

int main(void) {
  fail=NO_SPACE;
  assert(generate()==1 && !attempt);
  fail=NO_CONTEXT;
  assert(generate()==1 && !attempt);
  fail=NO_FILE;
  for(stop=1;stop<=5;stop++) {
    attempt=0;
    assert(generate()==1 && attempt==stop);
  }
  assert(make("missing/directory.bgra",0,0,"","")==2);
  fail=SHORT_WRITE;
  assert(make("short.bgra",0,0,"","")==1);
  fail=CLOSE_ERROR;
  assert(make("close.bgra",0,0,"","")==3);
  puts("Fixture generator rejected resource, open, short write and close failures.");
  return 0;
}
