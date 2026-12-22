/* Flow control for one authorized provider and one receiver. No I/O here. */
#include "f15_provider.h"
#include <string.h>

enum { OPENING, MEASURE, CONFIRMING, STREAMING };

static f15_provider_result stop(f15_provider *s, uint32_t reason, size_t consumed) {
    f15_provider_result result = { { consumed, reason, 1, NULL, 0 }, NULL, 0, 0 };
    if (s) memset(s, 0, sizeof *s);
    return result;
}

f15_provider_result f15_provider_abort(f15_provider *s, uint32_t reason) {
    if (!s || reason < F15_READ_EOF || reason > F15_READ_REVOKED) reason = F15_READ_INVALID;
    else if (!s->session) reason = F15_READ_CLOSED;
    return stop(s, reason, 0);
}

static f15_provider_result pending(f15_provider *s, f15_read_result display) {
    f15_provider_result result = { display, NULL, 0, f15_provider_deadline(s) };
    if (s->size) {
        result.output = s->record + s->offset;
        result.length = s->size - s->offset;
    }
    return result;
}

/* Once a timestamp is accepted, adding the fixed lease cannot wrap. */
static int current(const f15_provider *s, uint64_t now) {
    return s && s->session && now <= UINT64_MAX - F15_RX_MAX_AGE_MS &&
           now >= s->reader.clock_ms && f15_rx_fresh(now, s->observed_ms) &&
           (!s->size || f15_rx_fresh(now, s->pending_ms));
}

f15_provider_result f15_provider_read(f15_provider *s, uint64_t now,
                                      const uint8_t *bytes, size_t n) {
    f15_read_result r;
    if (!current(s, now)) return stop(s, F15_READ_REVOKED, 0);
    /* Never splice an early reply into a later handshake. During shutdown
       drain earlier in-flight replies, but never publish their images. */
    if (n && !s->ending && (s->phase == MEASURE || (s->phase != STREAMING && s->size)))
        return stop(s, F15_READ_INVALID, 0);
    r = f15_read_next(&s->reader, now, bytes, n);
    if (f15_read_terminal(r.event)) {
        if (s->size || r.event != s->ending) r.event = F15_READ_INVALID;
        return stop(s, r.event, r.consumed);
    }
    if (s->ending) {
        if (r.bgra) {
            memset(s->reader.surface, 0, sizeof s->reader.surface);
            s->reader.visible_until = 0;
        }
        r = (f15_read_result){ r.consumed, F15_READ_NONE, 0, NULL, 0 };
    } else if (r.event == F15_READ_PLAN_NORMAL || r.event == F15_READ_PLAN_FULL) {
        s->phase = MEASURE;
        s->plan_ms = now;
    } else if (r.event == F15_READ_READY) {
        s->phase = STREAMING;
        s->ready_ms = now;
    } else if (r.event == F15_READ_BITMAP && r.expires_ms > s->picture_limit_ms) {
        /* No full picture has been sent yet, or the receiver extended its life. */
        return stop(s, F15_READ_INVALID, r.consumed);
    }
    return pending(s, r);
}

static void queue(f15_provider *s, const f15_rx_prefix *p) {
    memcpy(s->record, p->data, p->size);
    s->size = p->size;
    s->pending_ms = p->oldest_ms;
}

f15_provider_result f15_provider_open(f15_provider *s, uint64_t now,
        const f15_rx_route *route, uint32_t mode, uint32_t format) {
    f15_rx_prefix p;
    if (!s || now > UINT64_MAX - F15_RX_MAX_AGE_MS || !f15_rx_open(&p, now, route, mode, format))
        return stop(s, F15_READ_INVALID, 0);
    memset(s, 0, sizeof *s);
    s->session = route->observed.session;
    s->route_ms = s->observed_ms = route->observed.ms;
    s->mode = mode;
    s->format = format;
    s->phase = OPENING;
    f15_read_open(&s->reader, p.data[5]);
    queue(s, &p);
    return f15_provider_read(s, now, NULL, 0);
}

f15_provider_result f15_provider_sent(f15_provider *s, uint64_t now, size_t count) {
    if (!current(s, now)) return stop(s, F15_READ_REVOKED, 0);
    if (!count || count > s->size - s->offset) return stop(s, F15_READ_INVALID, 0);
    s->offset += count;
    if (s->offset == s->size) {
        /* Enqueued observations cannot renew the previous lease. The
           receiver must have been sent the entire record first. */
        if (s->record[4] == 2) s->observed_ms = s->pending_ms;
        if (s->record[4] == 3) {
            uint64_t oldest = s->capture_ms < s->observed_ms ? s->capture_ms : s->observed_ms;
            s->picture_limit_ms = oldest + F15_RX_MAX_AGE_MS;
        }
        memset(s->record, 0, s->size);
        s->size = s->offset = 0;
    }
    return f15_provider_read(s, now, NULL, 0);
}

/* Validate both evidence clocks separately, before the writer reduces
   them to a single oldest timestamp in the version 1 wire format. */
static int source(const f15_provider *s, uint64_t now, const f15_rx_route *route) {
    return current(s, now) && !s->ending && !s->size && route &&
           route->observed.session == s->session && route->observed.ms >= s->route_ms;
}

f15_provider_result f15_provider_observe(f15_provider *s, uint64_t now,
        const f15_rx_route *route, const f15_rx_screen *screen) {
    f15_rx_prefix p;
    if (!source(s, now, route) || (s->phase != MEASURE && s->phase != STREAMING) ||
        !f15_rx_observe(&p, now, route, screen) || p.oldest_ms < s->plan_ms ||
        screen->observed.ms < s->screen_ms || screen->mode != s->mode ||
        screen->view != 1 || screen->dark != 1 || screen->destination != 1 ||
        screen->input_w != 288 || screen->input_h != 150 ||
        screen->output_w != F15_READ_WIDTH || screen->output_h != F15_READ_HEIGHT ||
        screen->x || screen->y) return stop(s, F15_READ_REVOKED, 0);
    if (s->phase == MEASURE) s->phase = CONFIRMING;
    s->route_ms = route->observed.ms;
    s->screen_ms = screen->observed.ms;
    queue(s, &p);
    return pending(s, f15_read_next(&s->reader, now, NULL, 0));
}

f15_provider_result f15_provider_frame(f15_provider *s, uint64_t now,
        const f15_rx_route *route, const f15_rx_frame *frame, const uint8_t *bytes, size_t n) {
    f15_rx_prefix p;
    if (!source(s, now, route) || s->phase != STREAMING || !bytes ||
        !(s->format == F15_RX_I420 ? f15_rx_i420(&p, now, route, frame)
                                   : f15_rx_annexb(&p, now, route, frame)) ||
        n != frame->bytes || frame->captured.ms <= s->ready_ms ||
        frame->captured.ms <= s->capture_ms) return stop(s, F15_READ_REVOKED, 0);
    s->route_ms = route->observed.ms;
    s->capture_ms = frame->captured.ms;
    queue(s, &p);
    memcpy(s->record + p.size, bytes, n);
    s->size += n;
    return pending(s, f15_read_next(&s->reader, now, NULL, 0));
}

f15_provider_result f15_provider_finish(f15_provider *s, uint64_t now,
        uint32_t reason, const f15_rx_sample *event) {
    f15_rx_prefix p;
    int ok;
    f15_read_result clear = { 0, F15_READ_NONE, 1, NULL, 0 };
    if (!current(s, now) || s->ending || s->size || !event || event->session != s->session)
        return stop(s, F15_READ_REVOKED, 0);
    if (reason == F15_READ_END) ok = f15_rx_end(&p, now, event);
    else if (reason == F15_READ_FACTORY) ok = f15_rx_factory(&p, now, event);
    else if (reason == F15_READ_YIELD) ok = f15_rx_yield(&p, now, event);
    else return stop(s, F15_READ_INVALID, 0);
    if (!ok) return stop(s, F15_READ_REVOKED, 0);
    s->ending = reason;
    /* Drop local authority before any terminal bytes reach the pipe. */
    (void)f15_read_next(&s->reader, now, NULL, 0);
    memset(s->reader.surface, 0, sizeof s->reader.surface);
    s->reader.visible_until = 0;
    s->observed_ms = event->ms;
    queue(s, &p);
    return pending(s, clear);
}
