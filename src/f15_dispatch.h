/* Supervised, serialized application callbacks for an independent Waze feed.
   The host owns the monitor, display service, event loop and expiry timer. */
#ifndef F15_DISPATCH_H
#define F15_DISPATCH_H
#include "f15_pilot.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t now_ms;
    f15_background_watch watch;
    uint32_t camera_idle, media_idle; /* exactly 1 when each is known idle */
} f15_dispatch_observation;

typedef struct {
    f15_background_ticket ticket;
    uint64_t expires_ms; /* exclusive, including time spent copying and waiting */
    /* Exact original fields for this accepted picture. No independent grant
       to display, convert or renew them outside the same submission. */
    uint64_t step;
    uint32_t direction, distance_m;
} f15_dispatch_frame;

/* Match a completion to its issued ticket. Equality cannot authorize display. */
static inline int f15_dispatch_same_ticket(f15_background_ticket a, f15_background_ticket b) {
    return a.revision && a.revision == b.revision && a.session == b.session &&
           a.generation == b.generation && a.destination == b.destination &&
           a.binding == b.binding && a.layout == b.layout;
}

/* All callbacks return exactly 1 on success. Never reenter or retain pointers.
   observe checks continuing supervision and reads the actual route, priority,
   camera, BMW media selector and protected windshield areas on one clock.
   stage copies F15_READ_BYTES synchronously into a hidden, expiring slot.
   Notify the host loop when ready. Never present on a timer or automatically.
   present must atomically revalidate ownership, priority and the deadline,
   show only next, and retire prior if still ours (zero revision means none).
   Treat an already expired and absent prior as retired.
   retire cancels only the exact frame, including an uncertain submission.
   Already absent is success. Never write to a reassigned or shared surface.
   The independent service must enforce cancellation and original expiry
   even if the caller hangs. No callback may renew, replay or retry work. */
typedef struct {
    void *context;
    int (*observe)(void *, f15_dispatch_observation *);
    int (*stage)(void *, f15_dispatch_frame next, const uint8_t *bgra);
    int (*present)(void *, f15_dispatch_frame next, f15_dispatch_frame prior);
    int (*retire)(void *, f15_dispatch_frame);
} f15_dispatch_host;

/* READY means a private copy was staged. BITMAP means present succeeded.
   DROPPED is a stale completion. A terminal event ends the trial. IO_ERROR
   includes an unconfirmed retirement. Use the independent supervisor then.
   queued requests another tick as soon as a new route observation arrives.
   wake_ms is the next absolute deadline, zero if no timer is needed. */
typedef struct {
    uint32_t event, queued;
    uint64_t wake_ms, visible_until;
} f15_dispatch_result;

/* Private, zeroed, fixed-address heap or static storage. No concurrent
   access. Drain callbacks before freeing the host or reusing storage. */
typedef struct {
    f15_background feed;
    f15_dispatch_host host;
    f15_dispatch_frame queued, staged, visible;
    uint64_t queued_ms, wake_ms;
    int busy, fault;
} f15_dispatch;

/* One fresh manual request. A duplicate open stops the local trial and
   requests retirement. On zero, stay off and have the independent service
   verify withdrawal. A failed start can still consume an authorization. */
int f15_dispatch_open(f15_dispatch *, const f15_pilot_host *,
        const f15_pilot_request *, const f15_dispatch_host *);
f15_dispatch_result f15_dispatch_push(f15_dispatch *, const f15_background_report *);
/* Tick on ALL monitor changes, after enqueue and by wake_ms even on silence. */
f15_dispatch_result f15_dispatch_tick(f15_dispatch *);
/* Report readiness with the original stage ticket after stage returns.
   Report a failed copy, disconnect, reroute or cancellation via stop. */
f15_dispatch_result f15_dispatch_present(f15_dispatch *, f15_background_ticket);
f15_dispatch_result f15_dispatch_stop(f15_dispatch *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
