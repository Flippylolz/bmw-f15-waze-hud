/* Minimal incident records. No text pointers, raw payloads or vehicle IDs. */
#ifndef F15_RESCUE_H
#define F15_RESCUE_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { F15_INCIDENT_ABI=1 };
enum { F15_AREA_IDRIVE=1, F15_AREA_CARPLAY, F15_AREA_CARD, F15_AREA_REPLAY };
enum {
  F15_STAGE_DISPATCH=1, F15_STAGE_READ_SETTINGS, F15_STAGE_SUBMIT,
  F15_STAGE_READ_ENGINE, F15_STAGE_CONDITIONS, F15_STAGE_ARCHIVE,
  F15_STAGE_CLEAR, F15_STAGE_RENDER, F15_STAGE_CLOCK, F15_STAGE_SETUP,
  F15_STAGE_SOURCE, F15_STAGE_DECODE, F15_STAGE_DISPLAY, F15_STAGE_SHUTDOWN,
  F15_STAGE_INPUT, F15_STAGE_ENCODE, F15_STAGE_OUTPUT
};
enum {
  F15_REASON_EXCEPTION=1, F15_REASON_FAILURE, F15_REASON_INVALID,
  F15_REASON_UNVERIFIED, F15_REASON_TIMEOUT
};
typedef struct {
  uint32_t version, area, stage, reason;
  uint64_t tick_ms;
} f15_incident;

/* Copy synchronously. Success means this record was saved. */
typedef int (*f15_rescue_sink)(void *context, const f15_incident *event);
typedef struct {
  void *context;
  f15_rescue_sink save;
} f15_rescue;

#ifdef __cplusplus
}
/* C++ callers also isolate a sink that throws during exception handling. */
inline int f15_rescue_save(f15_rescue target, const f15_incident *event) {
  if (!target.save || !event) return 0;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
  try {
#endif
    return target.save(target.context, event) == 1;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
  } catch (...) {
    return 0;
  }
#endif
}

#endif
#endif
