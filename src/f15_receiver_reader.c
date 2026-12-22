/* One trusted local pipe per instance. No reads, timers or display calls here. */
#include "f15_receiver_reader.h"
#include <string.h>

enum { PLAN, CONFIRM, EVENTS, DEADLINE, PICTURE, DISCARD };
enum { MAX_AGE_MS = 1200 };
enum { BANNER_MODE = 5 }; /* Deliberately unavailable via f15_read_open. */

static f15_read_result retire(f15_read_state *s, uint32_t event, size_t consumed) {
    f15_read_result r = { consumed, event, 1, NULL, 0 };
    if (s) memset(s, 0, sizeof *s);
    return r;
}

int f15_read_open(f15_read_state *s, uint32_t mode) {
    if (!s) return 0;
    memset(s, 0, sizeof *s);
    if (mode < 1 || mode > 4) return 0;
    s->mode = mode;
    return 1;
}

int f15_read_banner_open(f15_read_state *s) {
    if (!s) return 0;
    memset(s, 0, sizeof *s);
    s->mode = BANNER_MODE;
    s->phase = EVENTS;
    return 1;
}

f15_read_result f15_read_stop(f15_read_state *s, uint32_t reason) {
    if (!s || reason < F15_READ_EOF || reason > F15_READ_REVOKED) reason = F15_READ_INVALID;
    else if (!s->mode) reason = F15_READ_CLOSED;
    return retire(s, reason, 0);
}

/* Reject an impossible prefix immediately. The longest valid word fills
   the 12-byte prefix exactly and ends with LF, which resets used. */
static uint32_t token(f15_read_state *s, uint8_t c) {
    enum { PIXELS = 1, BANNER = 2, BOTH = PIXELS | BANNER };
    static const struct { char text[13]; uint32_t event, modes; } words[] = {
        { "plan normal\n", F15_READ_PLAN_NORMAL, PIXELS }, { "plan full\n", F15_READ_PLAN_FULL, PIXELS },
        { "ready\n", F15_READ_READY, PIXELS }, { "keyframe\n", F15_READ_KEYFRAME, PIXELS },
        { "expired\n", F15_READ_EXPIRED, BANNER }, { "revoked\n", F15_READ_REVOKED, BANNER },
        { "bitmap\n", F15_READ_BITMAP, BOTH }, { "clear\n", F15_READ_CLEAR, BOTH },
        { "end\n", F15_READ_END, BOTH }, { "factory\n", F15_READ_FACTORY, BOTH },
        { "yield\n", F15_READ_YIELD, BOTH }
    };
    const unsigned mode = s->mode == BANNER_MODE ? BANNER : PIXELS;
    size_t i;
    s->prefix[s->used++] = c;
    for (i = 0; i < sizeof words / sizeof words[0]; ++i) {
        if (!(words[i].modes & mode)) continue;
        if (memcmp(s->prefix, words[i].text, s->used)) continue;
        if (c != '\n') return F15_READ_NONE;
        s->used = 0;
        return words[i].event;
    }
    return F15_READ_INVALID;
}

static uint32_t accept(f15_read_state *s, uint32_t event) {
    if (s->phase == PLAN) {
        uint32_t plan = s->mode & 1 ? F15_READ_PLAN_NORMAL : F15_READ_PLAN_FULL;
        if (event != plan) return F15_READ_INVALID;
        s->phase = CONFIRM;
    } else if (f15_read_terminal(event)) {
        return event; /* takeover or cancellation can precede ready */
    } else if (s->phase == CONFIRM) {
        if (event != F15_READ_READY) return F15_READ_INVALID;
        s->phase = EVENTS;
    } else if (event == F15_READ_BITMAP) {
        s->phase = DEADLINE;
    } else if (event != F15_READ_CLEAR && event != F15_READ_EXPIRED &&
               !(event == F15_READ_KEYFRAME && (s->mode == 3 || s->mode == 4))) {
        return F15_READ_INVALID;
    }
    return event;
}

/* A new capture and its last observation both advance monotonically.
   Two pictures from the same observation can share a deadline. */
static int deadline(f15_read_state *s) {
    uint64_t value = 0;
    size_t i;
    for (i = 0; i < 8; ++i) value = (value << 8) | s->prefix[i];
    if (!value || value < s->incoming_until ||
        (value > s->clock_ms && value - s->clock_ms > MAX_AGE_MS)) return 0;
    s->incoming_until = value;
    s->phase = value <= s->clock_ms ? DISCARD : PICTURE;
    return 1;
}

static void erase(f15_read_state *s) {
    memset(s->surface[s->front], 0, F15_READ_BYTES);
    s->visible_until = 0;
}

f15_read_result f15_read_next(f15_read_state *s, uint64_t now, const uint8_t *data, size_t size) {
    f15_read_result r = { 0, F15_READ_NONE, 0, NULL, 0 };
    if (!s || now < s->clock_ms || (!data && size)) return retire(s, F15_READ_INVALID, 0);
    if (!s->mode) return retire(s, F15_READ_CLOSED, 0);
    s->clock_ms = now;
    if (s->visible_until && now >= s->visible_until) {
        erase(s);
        r.event = F15_READ_EXPIRED;
        r.clear = 1;
    }
    if (s->phase == PICTURE && now >= s->incoming_until) {
        memset(s->surface[1 - s->front], 0, F15_READ_BYTES);
        s->phase = DISCARD;
    }
    while (r.consumed < size) {
        if (s->phase < DEADLINE) {
            uint32_t event = token(s, data[r.consumed++]);
            if (event == F15_READ_NONE) continue;
            event = accept(s, event);
            if (f15_read_terminal(event)) return retire(s, event, r.consumed);
            if (event == F15_READ_BITMAP) continue;
            if (event == F15_READ_CLEAR || event == F15_READ_EXPIRED) {
                erase(s);
                r.clear = 1;
            }
            r.event = event;
            break;
        } else {
            const size_t need = s->phase == DEADLINE ? 8 : F15_READ_BYTES;
            size_t take = need - s->used;
            if (take > size - r.consumed) take = size - r.consumed;
            if (s->phase != DISCARD) {
                uint8_t *dst = s->phase == DEADLINE ? s->prefix : s->surface[1 - s->front];
                memcpy(dst + s->used, data + r.consumed, take);
            }
            r.consumed += take;
            s->used += take;
            if (s->used < need) break;
            s->used = 0;
            if (s->phase == DEADLINE) {
                if (!deadline(s)) return retire(s, F15_READ_INVALID, r.consumed);
                continue;
            }
            if (s->phase == DISCARD) {
                r.event = F15_READ_DROPPED;
                r.clear = 1;
            } else {
                erase(s);
                s->front = 1 - s->front;
                s->visible_until = s->incoming_until;
                r.event = F15_READ_BITMAP;
            }
            s->phase = EVENTS;
            break;
        }
    }
    r.expires_ms = s->visible_until;
    if (r.expires_ms) r.bgra = s->surface[s->front];
    return r;
}
