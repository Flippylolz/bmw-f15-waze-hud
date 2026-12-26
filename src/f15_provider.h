/* One authorized source feeding a local --paired or --pixels process.
   The caller verifies the exact announcement before opening. C99 / C++98. */
#ifndef F15_PROVIDER_H
#define F15_PROVIDER_H
#include "f15_receiver_reader.h"
#include "f15_receiver_writer.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { F15_PROVIDER_MAX = 1u << 20 };

/* Each operation also advances the reader's clock. Honor display.clear first,
   even on a write. Only BITMAP publishes. If display.event is terminal, discard
   both pipes. The two borrowed spans expire on the next provider call. */
typedef struct {
    f15_read_result display;
    const uint8_t *output;  /* private bytes remaining to send, or NULL */
    size_t length;
    uint64_t wake_ms;       /* absolute timer deadline, zero on retirement */
} f15_provider_result;

/* Fixed, caller-owned storage. Treat members as private. Keep in static or
   heap storage, never on a small thread stack. Serialize every operation. */
typedef struct {
    f15_read_state reader;
    uint64_t session, route_ms, screen_ms, observed_ms, capture_ms, pending_ms;
    uint64_t plan_ms, ready_ms, picture_limit_ms;
    uint32_t mode, format, phase, ending;
    size_t offset, size;
    uint8_t record[F15_RX_HEADER + F15_PROVIDER_MAX];
} f15_provider;

/* Absolute time for the next mandatory expiry check, or zero when closed.
   The owner still handles input, writable pipes and revocations immediately. */
#ifndef __cplusplus
static
#endif
inline uint64_t f15_provider_deadline(const f15_provider *s) {
    uint64_t due;
    if (!s || !s->session) return 0;
    due = s->observed_ms;
    if (s->size && s->pending_ms < due) due = s->pending_ms;
    due += F15_RX_MAX_AGE_MS;
    if (s->reader.visible_until && s->reader.visible_until < due) due = s->reader.visible_until;
    return due;
}

/* Open once on a fresh pair of private pipes after any optional announcement.
   Use an independent, current route and observed screen. Supply one record at
   a time and wait for PLAN and READY before the first observation and picture
   respectively. A picture is copied. Input must never alias the provider. */
f15_provider_result f15_provider_open(f15_provider *, uint64_t now_ms,
        const f15_rx_route *, uint32_t mode, uint32_t format);
f15_provider_result f15_provider_observe(f15_provider *, uint64_t now_ms,
        const f15_rx_route *, const f15_rx_screen *);
f15_provider_result f15_provider_frame(f15_provider *, uint64_t now_ms,
        const f15_rx_route *, const f15_rx_frame *, const uint8_t *bytes, size_t size);

/* Call read(NULL, 0) as a timer and immediately before each nonblocking
   write. After actual progress report that positive count once. On EAGAIN
   keep draining replies. Advance by display.consumed and preserve suffixes. */
f15_provider_result f15_provider_read(f15_provider *, uint64_t now_ms,
        const uint8_t *data, size_t size);
f15_provider_result f15_provider_sent(f15_provider *, uint64_t now_ms, size_t count);

/* finish withdraws presentation immediately. Use F15_READ_END, FACTORY or
   YIELD with an observed event. A mid-write stop abandons the pipe. On lost
   authority, EOF or I/O error abort with the corresponding reader reason. */
f15_provider_result f15_provider_finish(f15_provider *, uint64_t now_ms,
        uint32_t reason, const f15_rx_sample *);
f15_provider_result f15_provider_abort(f15_provider *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
