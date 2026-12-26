/* Incremental consumer for desktop --pixels, --paired and --banner output. C99 and C++98. */
#ifndef F15_RECEIVER_READER_H
#define F15_RECEIVER_READER_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_READ_WIDTH = 286, F15_READ_HEIGHT = 150,
    F15_READ_BYTES = F15_READ_WIDTH * F15_READ_HEIGHT * 4
};
enum {
    F15_READ_NONE, F15_READ_PLAN_NORMAL, F15_READ_PLAN_FULL, F15_READ_READY,
    F15_READ_KEYFRAME, F15_READ_BITMAP, F15_READ_CLEAR, F15_READ_EXPIRED,
    F15_READ_DROPPED,
    /* All events from END onward are terminal. */
    F15_READ_END, F15_READ_FACTORY, F15_READ_YIELD, F15_READ_EOF,
    F15_READ_IO_ERROR, F15_READ_REVOKED, F15_READ_INVALID, F15_READ_CLOSED
};

#ifndef __cplusplus
static
#endif
inline int f15_read_terminal(uint32_t event) {
    return event >= F15_READ_END;
}

typedef struct {
    size_t consumed;
    uint32_t event;
    uint32_t clear;       /* If set, erase the previous image before handling this event. */
    const uint8_t *bgra;  /* Current complete image or NULL. Borrow until the next call only. */
    uint64_t expires_ms;  /* Exclusive CLOCK_MONOTONIC deadline. Zero when no image is visible. */
} f15_read_result;

/* Caller-owned fixed storage. Treat all fields as private. Use static or
   application storage, serialize calls and never copy an active reader. */
typedef struct {
    uint64_t clock_ms, visible_until, incoming_until;
    size_t used;
    uint32_t mode, phase, front;
    uint8_t prefix[12];
    uint8_t surface[2][F15_READ_BYTES];
} f15_read_state;

/* For --pixels or --paired. Consume the selected announcement before
   the reader sees any input. --paired requires "listening paired 1\n".
   Call once per new private pipe, with the same open flag (1..4) as
   the producer. Returns 1 on success. Never reopen on queued bytes. */
int f15_read_open(f15_read_state *state, uint32_t open_flag);

/* --banner only. Consume exactly "listening banner 1\n" first, then open
   once on a fresh stream. Pass any following bytes to f15_read_next.
   No plan, ready or keyframe is valid. An unconfirmed picture clears the
   previous image. Expiry clears too, even if the local timer fired first. */
int f15_read_banner_open(f15_read_state *state);

/* Pass the current monotonic time even when the pipe is idle (NULL, 0).
   Process at most one event. Pass the unconsumed suffix to the next call
   with a fresh clock. Stop on any terminal event. Only BITMAP publishes
   new pixels. Always honor clear, even with a partial input record. */
f15_read_result f15_read_next(f15_read_state *state, uint64_t now_ms,
                              const uint8_t *data, size_t size);

/* Call immediately on EOF, I/O failure or loss of presentation authority.
   The reason must be F15_READ_EOF, F15_READ_IO_ERROR or F15_READ_REVOKED.
   Discard all unread input. A terminal result clears and erases both buffers. */
f15_read_result f15_read_stop(f15_read_state *state, uint32_t reason);

#ifdef __cplusplus
}
#endif
#endif
