/* One authorized source and one private --banner --announce receiver.
   Portable C99 / C++98 caller interface. No capture, I/O or display access. */
#ifndef F15_BANNER_PROVIDER_H
#define F15_BANNER_PROVIDER_H
#include "f15_card_stream.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Use heap or static storage, one serialized owner and fresh pipes per
   session. Members are private. Never copy an active session or alias
   inputs with this storage. Returned spans expire at the next call. */
typedef struct {
    f15_read_state reader;
    uint64_t session, ready_ms, route_ms, captured_ms;
    uint64_t idle_ms, sent_ms, pending_until, previous_until;
    size_t size, offset, prefix;
    uint16_t awaiting, units;
    uint32_t ending;
    uint8_t record[F15_CARD_HEADER + F15_CARD_PAYLOAD];
} f15_banner_provider;

/* Open before consuming the receiver announcement. Pass it to read()
   like any later reply. F15_READ_READY means the exact line arrived.
   Use one nonzero CLOCK_MONOTONIC millisecond epoch for all operations. */
f15_provider_result f15_banner_provider_open(f15_banner_provider *, uint64_t now_ms,
                                             uint64_t session);
/* Require the matching --banner-metric or --banner-imperial greeting.
   Reject every new route observation at or before the previous capture.
   Use the unfiltered open function only with legacy diagnostic fixtures. */
f15_provider_result f15_banner_provider_open_units(f15_banner_provider *, uint64_t now_ms,
                                                   uint64_t session, uint32_t units);
uint64_t f15_banner_provider_deadline(const f15_banner_provider *);

/* Flow control only. A free slot does not attest route, time or permission. */
#ifndef __cplusplus
static
#endif
inline int f15_banner_provider_ready(const f15_banner_provider *s) {
    return s && s->ready_ms && !s->size && !s->awaiting && !s->ending && !s->prefix;
}

/* Only submit when ready. Observe the route at or after this stream's
   Ready time and at or before capture. Provide fresh, independent declarations
   and one original BGRX image with exactly stride * height bytes. The SDK
   copies the visible part of each row. A second submission before the
   previous reply terminates the stream. Expiry is never a reply. */
f15_provider_result f15_banner_provider_frame(f15_banner_provider *, uint64_t now_ms,
        const f15_card_frame *, const uint8_t *bgrx, size_t size);

/* Apply display.clear first on every result. Only BITMAP publishes.
   Advance by display.consumed, keeping any suffix for the next read.
   Tick with read(NULL, 0) by wake_ms and before each nonblocking write.
   Call sent after every positive write with the actual byte count. */
f15_provider_result f15_banner_provider_read(f15_banner_provider *, uint64_t now_ms,
                                            const uint8_t *bytes, size_t size);
f15_provider_result f15_banner_provider_sent(f15_banner_provider *, uint64_t now_ms,
                                            size_t count);

/* Withdraw immediately. For END, FACTORY, YIELD or REVOKED, finish sends a
   terminal at a clean boundary and drains any pending reply without display.
   Mid-write or before Ready, it retires the stream. On EOF, IO_ERROR or
   lost permission abort directly. Close both pipes on any terminal event. */
f15_provider_result f15_banner_provider_finish(f15_banner_provider *, uint64_t now_ms,
                                              uint32_t reason);
f15_provider_result f15_banner_provider_abort(f15_banner_provider *, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
