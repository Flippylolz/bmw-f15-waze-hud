/* POSIX desktop persistence. The host chooses a private local working folder. */
#ifndef F15_RECOVERY_FILE_H
#define F15_RECOVERY_FILE_H
#include "f15_rescue.h"

#ifdef __cplusplus
extern "C" {
#endif

/* NULL uses the working directory. Otherwise context points to an existing
   trusted parent directory path, valid for the duration of this call.
   Only the fixed subdirectory .f15-recovery/ and its last-incident.json
   are used. Returns 1 after the complete file has been published. */
int f15_rescue_file(void *context, const f15_incident *event);

#ifdef __cplusplus
}
/* Convenient default for applications launched in a trusted working folder. */
inline f15_rescue f15_desktop_rescue(void) {
  const f15_rescue sink={0,f15_rescue_file};
  return sink;
}
#else
/* Standard C99 compound literal for a matching caller-side initializer. */
#define f15_desktop_rescue() ((f15_rescue){0, f15_rescue_file})
#endif
#endif
