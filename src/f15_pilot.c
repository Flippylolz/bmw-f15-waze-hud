#include "f15_pilot.h"

int f15_pilot_open(f15_background *s, const f15_pilot_host *host,
                   const f15_pilot_request *proposal) {
    if (!s) return 0;
    if (s->binding) {
        (void)f15_background_stop(s, F15_READ_REVOKED);
        return 0;
    }
    if (!host || !proposal || !host->verify || !host->consume || !host->confirm) return 0;
    /* Keep a single scope and host across the callbacks. */
    const f15_pilot_host h = *host;
    const f15_pilot_request q = *proposal;
    if (!q.trial || !q.session || !q.generation || !q.destination || !q.binding || !q.layout ||
        (q.source != F15_BG_MANEUVER && q.source != F15_BG_INSTRUCTION)) return 0;
    uint8_t present = 0;
    for (size_t i = 0; i < sizeof q.package; ++i) present |= q.package[i];
    if (!present || h.verify(h.context, &q) != 1) return 0;

    /* Only the winner can proceed. A missing or ambiguous acknowledgement
       never triggers a retry, repair, rearm or a speculative open. */
    uint64_t receipt = 0;
    f15_pilot_readback saved = {.receipt = 0};
    if (h.consume(h.context, &q, &receipt) != 1 || !receipt ||
        h.confirm(h.context, &saved) != 1 || saved.receipt != receipt ||
        !saved.now_ms || !f15_pilot_same_request(&q, &saved.request)) return 0;
    return f15_background_open(s, saved.now_ms, q.session, q.generation,
                               q.destination, q.binding, q.layout, q.source);
}
