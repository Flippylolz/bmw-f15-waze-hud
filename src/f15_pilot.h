/* Explicit, supervised, single-use start for one background subscription. */
#ifndef F15_PILOT_H
#define F15_PILOT_H
#include "f15_background.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Public identities only. The host independently authenticates the
   package, its SHA-256 digest and the live request to run this trial. */
typedef struct {
    uint64_t trial, session, generation, destination, binding, layout;
    uint32_t source;
    uint8_t package[32];
} f15_pilot_request;

/* Compare the complete scope without depending on structure padding.
   Equality alone grants no permission. */
static inline int f15_pilot_same_request(const f15_pilot_request *a,
                                         const f15_pilot_request *b) {
    if (!a || !b || a->trial != b->trial || a->session != b->session ||
        a->generation != b->generation || a->destination != b->destination ||
        a->binding != b->binding || a->layout != b->layout || a->source != b->source) return 0;
    for (size_t i = 0; i < sizeof a->package; ++i)
        if (a->package[i] != b->package[i]) return 0;
    return 1;
}

typedef struct {
    f15_pilot_request request;
    uint64_t receipt, now_ms;
} f15_pilot_readback;

/* Trusted supervisor callbacks. Exactly 1 means success.
   verify authenticates pinned code and the current manual authorization.
   consume rechecks under exclusive control and durably spends the trial
   in one atomic step. Only the winner gets a fresh nonzero receipt.
   confirm independently reads back the committed record for this caller,
   checks continued supervision and supplies current monotonic time.
   No callback may start work, reenter the session or restore a trial. */
typedef struct {
    void *context;
    int (*verify)(void *, const f15_pilot_request *);
    int (*consume)(void *, const f15_pilot_request *, uint64_t *receipt);
    int (*confirm)(void *, f15_pilot_readback *);
} f15_pilot_host;

/* Use zeroed, fixed-address storage. Serialize all access. A duplicate
   attempt closes any live subscription. On zero, clear optional output
   and yield to the factory display. Never retry automatically. */
int f15_pilot_open(f15_background *, const f15_pilot_host *, const f15_pilot_request *);

#ifdef __cplusplus
}
#endif
#endif
