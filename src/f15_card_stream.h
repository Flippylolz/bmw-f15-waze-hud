/* C99 / C++98 record builders for a private desktop --banner stream.
   This interface never obtains a frame, reads a clock or opens a device. */
#ifndef F15_CARD_STREAM_H
#define F15_CARD_STREAM_H
#include "f15_card.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_CARD_HEADER = 40,
    F15_CARD_PAYLOAD = F15_CARD_STRIDE * F15_CARD_HEIGHT
};

#ifndef __cplusplus
static
#endif
inline void f15_card_stream_put(uint8_t *dst, unsigned count, uint64_t value) {
    while (count) {
        dst[--count] = (uint8_t)value;
        value >>= 8;
    }
}

#ifndef __cplusplus
static
#endif
inline int f15_card_stream_clear(f15_rx_prefix *out) {
    size_t i;
    if (!out) return 0;
    for (i = 0; i < sizeof *out; ++i) ((unsigned char *)out)[i] = 0;
    return 1;
}

#ifndef __cplusplus
static
#endif
inline void f15_card_stream_header(f15_rx_prefix *out, uint64_t session, uint8_t type) {
    uint8_t *p = out->data;
    p[0] = 'F'; p[1] = '1'; p[2] = '5'; p[3] = 'B';
    p[4] = 1;
    p[5] = type;
    f15_card_stream_put(p + 8, 8, session);
    out->size = F15_CARD_HEADER;
}

/* Return 1 only for a complete prefix. Failure clears the supplied output.
   Input and output must not alias. Send out->size bytes and exactly one
   packed BGRX payload. Keep both immutable and recheck oldest_ms before
   every partial write. Drop the stream if an incomplete picture expires. */
#ifndef __cplusplus
static
#endif
inline int f15_card_picture(f15_rx_prefix *out, uint64_t now_ms, const f15_card_frame *frame) {
    if (!f15_card_stream_clear(out) || !frame || !frame->session ||
        frame->waze_guiding != 1 || frame->visible != 1 || frame->permitted != 1 ||
        frame->width != F15_CARD_WIDTH || frame->height != F15_CARD_HEIGHT ||
        frame->stride != F15_CARD_STRIDE || !f15_rx_fresh(now_ms, frame->route_ms) ||
        frame->route_ms > frame->captured_ms || frame->captured_ms > now_ms ||
        frame->route_ms > ~(uint64_t)0 - F15_RX_MAX_AGE_MS) return 0;
    f15_card_stream_header(out, frame->session, 1);
    out->data[6] = 7;
    f15_card_stream_put(out->data + 16, 8, frame->route_ms);
    f15_card_stream_put(out->data + 24, 8, frame->captured_ms);
    f15_card_stream_put(out->data + 32, 2, frame->width);
    f15_card_stream_put(out->data + 34, 2, frame->height);
    f15_card_stream_put(out->data + 36, 4, frame->stride);
    out->oldest_ms = frame->route_ms;
    return 1;
}

/* Terminals are immediate, with no age, image or evidence. Never queue
   one behind a partial picture. Close and discard that stream instead. */
#ifndef __cplusplus
static
#endif
inline int f15_card_finish(f15_rx_prefix *out, uint64_t session, uint32_t reason) {
    uint8_t type;
    if (!f15_card_stream_clear(out) || !session) return 0;
    switch (reason) {
    case F15_READ_END:     type = 2; break;
    case F15_READ_FACTORY: type = 3; break;
    case F15_READ_YIELD:   type = 4; break;
    case F15_READ_REVOKED: type = 5; break;
    default: return 0;
    }
    f15_card_stream_header(out, session, type);
    return 1;
}

#ifdef __cplusplus
}
#endif
#endif
