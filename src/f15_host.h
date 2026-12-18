/* C99 / C++98 caller interface to the portable ID6 host. See docs/NATIVE_HOST.md. */
#ifndef F15_HOST_H
#define F15_HOST_H
#include <stddef.h>
#include <stdint.h>
#include "f15_rescue.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { F15_HOST_ABI=2, F15_REPORT_MAX=32, F15_HOST_BYTES=16384 };
enum { F15_BOOTMOD3=111, F15_ENGINE_CODES=102 };
enum { F15_READ_SETTINGS=1, F15_CHANGE_SETTINGS=2, F15_READ_ENGINE=4, F15_CLEAR_ENGINE=8 };
enum { F15_REFRESH=1, F15_CONFIRM_CONTROL, F15_CANCEL_CONTROL, F15_REPAIR_CONFIRMED, F15_CANCEL_CLEAR };

/* Choice n uses bit 1u << n. Zero is unknown and bit zero stays clear. */
enum {
  F15_UNKNOWN, F15_AUTO, F15_OPEN, F15_CLOSED,
  F15_MAP1, F15_MAP2, F15_MAP3, F15_MAP4, F15_SOUND_OFF, F15_SOUND_ON,
  F15_BURBLE_OFF, F15_BURBLE_4, F15_BURBLE_8, F15_BURBLE_12
};
enum { F15_POSITION_UNKNOWN, F15_POSITION_OPEN, F15_POSITION_CLOSED };
enum { F15_DTC_UNKNOWN, F15_DTC_STORED, F15_DTC_PENDING, F15_DTC_PERMANENT };
enum { F15_REPORT_FAILED, F15_REPORT_COMPLETE, F15_REPORT_PARTIAL,
       F15_REPORT_UNSUPPORTED, F15_REPORT_UNAVAILABLE };

enum {
  F15_CONTROL_UNAVAILABLE, F15_CONTROL_READY, F15_CONTROL_UNSUPPORTED,
  F15_CONTROL_MISSING, F15_CONTROL_LOCKED, F15_CONTROL_PENDING,
  F15_CONTROL_ACCEPTED, F15_CONTROL_VERIFIED, F15_CONTROL_FAILED,
  F15_CONTROL_STALE, F15_CONTROL_CANCELLED, F15_CONTROL_UNCHANGED
};
enum {
  F15_ENGINE_IDLE, F15_ENGINE_READY, F15_ENGINE_EMPTY, F15_ENGINE_PARTIAL,
  F15_ENGINE_UNSUPPORTED, F15_ENGINE_UNAVAILABLE, F15_ENGINE_FAILED,
  F15_ENGINE_INELIGIBLE, F15_ENGINE_UNSAFE, F15_ENGINE_REPAIR_REQUIRED,
  F15_ENGINE_ARCHIVE_FAILED, F15_ENGINE_CONFIRM, F15_ENGINE_CANCELLED,
  F15_ENGINE_STALE, F15_ENGINE_CLEAR_FAILED, F15_ENGINE_UNVERIFIED,
  F15_ENGINE_REMAINING, F15_ENGINE_VERIFIED
};

typedef struct {
  uint64_t session, sequence, captured_ms, profile;
  uint32_t parked, ignition_on, engine_off, supported;
  uint32_t flap, map, sound, burble, position;
} f15_settings;

typedef struct {
  uint64_t session, sequence, ticket;
  uint32_t choice;
} f15_change;

typedef struct {
  uint64_t session, ticket;
  uint32_t accepted;
} f15_reply;

typedef struct {
  char code[7], description[128];
  uint32_t kind, status;
} f15_fault;

typedef struct {
  uint64_t session, revision;
  uint32_t count, imported;
  f15_fault rows[F15_REPORT_MAX];
} f15_report;

typedef struct {
  uint64_t session;
  uint32_t parked, ignition_on, engine_off, clear_supported;
} f15_conditions;

/* Synchronous callbacks. Boolean results must equal 1 for success.
   read_engine instead returns a F15_REPORT_* quality. */
typedef struct {
  uint32_t abi, size, access;
  void *context;
  int (*read_settings)(void *, uint64_t now_ms, f15_settings *);
  int (*submit)(void *, const f15_change *, f15_reply *);
  uint32_t (*read_engine)(void *, f15_report *);
  int (*conditions)(void *, f15_conditions *);
  int (*archive)(void *, const f15_report *);
  int (*clear_eligible)(void *, const f15_report *);
  f15_rescue rescue; /* Optional. No raw data or exception text is passed. */
} f15_config;

static inline f15_config f15_config_init(void) {
  const f15_config denied={F15_HOST_ABI, sizeof(f15_config), 0, 0, 0, 0, 0, 0, 0, 0, {0,0}};
  return denied;
}

/* Place at a fixed address. Initialize with F15_HOST_INIT before first open.
   The fields are private. Never copy or move an open host. */
typedef struct {
  void *instance;
  union {
    unsigned char bytes[F15_HOST_BYTES];
    uint64_t alignment;
    void (*function_alignment)(void);
  } storage;
} f15_host;
#define F15_HOST_INIT {0, {{0}}}

typedef struct {
  uint32_t app, state, page, supported;
  uint32_t can_refresh, can_control, can_read, can_clear;
  uint32_t control_ticket, clear_ticket, report_id;
  uint32_t control_status, choice, flap, map, sound, burble, position;
  uint32_t engine_status, quality, count, imported;
} f15_status;

typedef void (*f15_update)(void *context, uint32_t model, const char *text);

/* Parse already captured engine-code text only. Returns F15_REPORT_*.
   The result is always marked imported and has no live session or revision. */
uint32_t f15_decode_deck(const char *text, size_t length, f15_report *);

/* All calls on a host must be serialized. A nonzero event result concerns
   local dispatch only. Read f15_host_view for the actual operation status. */
int f15_host_open(f15_host *, const f15_config *);
int f15_host_close(f15_host *);
/* Both outputs required. Returns 1 if an incident exists. F15_REASON_EXCEPTION
   means quarantined. Only this query and close are then available. */
int f15_host_incident(f15_host *, f15_incident *out, uint32_t *saved);
int f15_host_tick(f15_host *, uint64_t now_ms);
int f15_host_disconnect(f15_host *);
int f15_host_back(f15_host *);
/* Dedicated display host. Allow only zero access or the selected app's read
   bit. First successful show binds the host to that app until close. Valid
   pages are 111/100,102,103,104 and 102/101. Visibility never reads data.
   Back drops displayed data but retains sample high-water marks. A new
   show is required before any explicit read. Disconnect retires settings. */
int f15_host_show_readonly(f15_host *, uint32_t app, uint32_t state, uint64_t now_ms);
int f15_host_enabled(f15_host *, uint32_t app, uint32_t state, uint32_t action);
int f15_host_action(f15_host *, uint32_t app, uint32_t state, uint32_t action,
                    uint64_t now_ms, uint32_t captured_clear_ticket);
int f15_host_prompt(f15_host *, uint32_t prompt, uint32_t captured_value, uint64_t now_ms);
int f15_host_view(f15_host *, f15_status *);
int f15_host_report(f15_host *, f15_report *);
int f15_host_render(f15_host *, void *context, f15_update);

#ifdef __cplusplus
}
#endif
#endif
