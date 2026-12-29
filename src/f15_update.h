/* Application selector for an independent, authorized two-slot supervisor.
   No file paths, firmware, automatic activation, vehicle or startup APIs. */
#ifndef F15_UPDATE_H
#define F15_UPDATE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_UPDATE_STABLE = 1,      /* selected but inactive, before or after a review */
    F15_UPDATE_CHECKING = 2,    /* suspended. Only explicit restoration after interruption */
    F15_UPDATE_RESTORED = 3     /* previous selection, still suspended */
};

typedef struct {
    uint64_t revision;          /* provider's nonzero monotone selector revision */
    uint32_t phase, held_off;   /* held_off must be 1 throughout, no trial in progress */
    uint8_t package[32];        /* SHA-256, all zero for no optional package */
    uint8_t review[32];         /* identity of the last change record */
    uint8_t fallback[32];       /* retained previous slot for this selection */
} f15_update_marker;

/* Mechanical precondition for preparing a new review. This leaves room for
   checking, selection and a possible rollback. It never grants authority. */
static inline int f15_update_reviewable(const f15_update_marker *m) {
    return m && m->revision && m->revision <= (uint64_t)-1 - 3u && m->held_off == 1 &&
           (m->phase == F15_UPDATE_STABLE || m->phase == F15_UPDATE_RESTORED);
}

typedef struct {
    f15_update_marker before;   /* exact prior selector, including version and suspension */
    uint8_t candidate[32];      /* SHA-256 of the separately verified, inactive package */
    uint8_t review[32];         /* SHA-256 of a new, independently approved change list */
} f15_update_plan;

/* Supervisor-owned record of a positively acknowledged, qualified selection.
   Keep the authenticated record separate from the durable selector. A
   STABLE marker alone cannot say whether the final readback completed.
   This plain data conveys no authority. Never reconstruct it at startup. */
typedef struct {
    f15_update_plan plan;
    f15_update_marker held;
} f15_update_confirmation;

enum {
    F15_UPDATE_BLOCKED = 0,     /* no selector change requested by this call */
    F15_UPDATE_HELD = 1,        /* checked, selected and off. No permission to start */
    F15_UPDATE_BACK = 2,        /* independently observed return to the prior selection */
    F15_UPDATE_UNKNOWN = 3      /* preserve both slots and reconcile with the supervisor */
};

/* Return exactly 1 for success. Calls are synchronous. No reentry, retries
   or borrowed pointers after return. Provider verifies the authenticated
   plan, operator scope, suspended state, protected factory operation and
   retention of the verified previous slot independently of the app.
   inspect returns a fresh authoritative readback even if the app failed.
   select is a durable atomic compare-and-swap of the COMPLETE expected
   marker under the same authorization. Reject a changed baseline, active
   trial, dependency change or lost supervision. Preserve the user's off
   setting, startup policy and all original components. Never load a slot.
   ready checks dependencies and contents for the selection in question
   without starting it. For a restored empty slot, verify factory control.
   Restoration must remain possible when candidate services are missing. */
typedef struct {
    void *context;
    int (*inspect)(void *, const f15_update_plan *, f15_update_marker *);
    int (*select)(void *, const f15_update_plan *, const f15_update_marker *expected,
                  const f15_update_marker *desired);
    int (*ready)(void *, const f15_update_plan *, const f15_update_marker *);
} f15_update_host;

int f15_update_same(const f15_update_marker *, const f15_update_marker *);
/* Entry only after separate authorization and staging in an inactive slot.
   Automatic restoration is limited to an acknowledged selection, exact
   readback and failed qualification within this same authorized operation. */
int f15_update_select(const f15_update_host *, const f15_update_plan *);
/* Use this variant before a separate manual trial. Caller supplies an
   exclusive output. Every result except HELD clears that output. The host
   must invalidate any previous confirmation before attempting selection. */
int f15_update_select_confirmed(const f15_update_host *, const f15_update_plan *,
                                f15_update_confirmation *out);
/* Compare the independent confirmation to the approved plan, authoritative
   readback and all bytes of the requested package. Recheck under the same
   lock as trial consumption. This never approves or starts a trial. */
int f15_update_matches(const f15_update_confirmation *, const f15_update_plan *,
                       const f15_update_marker *live, const uint8_t package[32]);
/* Separate supervised request, with the original plan and review digest.
   Recognizes only this plan's exact pending or completed selection.
   Never forward-resume an interrupted change. */
int f15_update_restore(const f15_update_host *, const f15_update_plan *);

#ifdef __cplusplus
}
#endif
#endif
