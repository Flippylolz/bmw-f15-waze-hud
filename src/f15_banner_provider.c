/* Flow control for a single visible-banner source. No source discovery,
   screen capture, device access or display calls. */
#include "f15_banner_provider.h"
#include <string.h>

enum { IDLE_MS = 3000 };

static f15_provider_result retire(f15_banner_provider *s, uint32_t reason, size_t consumed) {
    f15_provider_result result = { { consumed, reason, 1, NULL, 0 }, NULL, 0, 0 };
    if (s) memset(s, 0, sizeof *s);
    return result;
}

f15_provider_result f15_banner_provider_abort(f15_banner_provider *s, uint32_t reason) {
    return retire(s, f15_read_stop(s ? &s->reader : NULL, reason).event, 0);
}

static uint64_t limit(const f15_banner_provider *s) {
    if (s->pending_until && s->pending_until < s->idle_ms) return s->pending_until;
    return s->idle_ms;
}

uint64_t f15_banner_provider_deadline(const f15_banner_provider *s) {
    uint64_t due;
    if (!s) return 0;
    due = limit(s);
    if (s->reader.visible_until && s->reader.visible_until < due) return s->reader.visible_until;
    return due;
}

static int current(const f15_banner_provider *s, uint64_t now) {
    return s && s->session && now >= s->reader.clock_ms &&
           now <= ~(uint64_t)0 - IDLE_MS && now < limit(s);
}

static f15_provider_result pending(f15_banner_provider *s, f15_read_result display) {
    f15_provider_result r = { display, NULL, 0, f15_banner_provider_deadline(s) };
    if (s->size) {
        r.output = s->record + s->offset;
        r.length = s->size - s->offset;
    }
    return r;
}

f15_provider_result f15_banner_provider_open(f15_banner_provider *s, uint64_t now,
                                             uint64_t session) {
    if (!s || !session || !now || now > ~(uint64_t)0 - IDLE_MS)
        return retire(s, F15_READ_INVALID, 0);
    memset(s, 0, sizeof *s);
    s->session = session;
    s->idle_ms = now + IDLE_MS;
    f15_read_banner_open(&s->reader);
    return pending(s, f15_read_next(&s->reader, now, NULL, 0));
}

f15_provider_result f15_banner_provider_open_units(f15_banner_provider *s, uint64_t now,
                                                   uint64_t session, uint32_t units) {
    f15_provider_result result;
    if (units != F15_CARD_METRIC && units != F15_CARD_IMPERIAL) return retire(s, F15_READ_INVALID, 0);
    result = f15_banner_provider_open(s, now, session);
    if (result.display.event == F15_READ_NONE) s->units = (uint16_t)units;
    return result;
}

f15_provider_result f15_banner_provider_frame(f15_banner_provider *s, uint64_t now,
        const f15_card_frame *f, const uint8_t *pixels, size_t n) {
    f15_card_frame packed;
    f15_rx_prefix header;
    size_t i;
    if (!current(s, now) || !f15_banner_provider_ready(s) || !f || !pixels ||
        f->session != s->session || f->route_ms < s->route_ms ||
        (s->units && f->route_ms <= s->captured_ms) ||
        f->route_ms < s->ready_ms || f->captured_ms <= s->captured_ms ||
        f->stride < F15_CARD_STRIDE || f->stride > F15_CARD_MAX_STRIDE ||
        n != (size_t)f->stride * F15_CARD_HEIGHT) return retire(s, F15_READ_REVOKED, 0);
    packed = *f;
    packed.stride = F15_CARD_STRIDE;
    if (!f15_card_picture(&header, now, &packed)) return retire(s, F15_READ_REVOKED, 0);
    memcpy(s->record, header.data, header.size);
    for (i = 0; i < F15_CARD_HEIGHT; ++i)
        memcpy(s->record + header.size + i * F15_CARD_STRIDE, pixels + i * f->stride, F15_CARD_STRIDE);
    s->size = header.size + F15_CARD_PAYLOAD;
    s->route_ms = f->route_ms;
    s->captured_ms = f->captured_ms;
    s->pending_until = header.oldest_ms + F15_RX_MAX_AGE_MS;
    return pending(s, f15_read_next(&s->reader, now, NULL, 0));
}

f15_provider_result f15_banner_provider_sent(f15_banner_provider *s, uint64_t now, size_t n) {
    if (!current(s, now)) return retire(s, F15_READ_REVOKED, 0);
    if (!n || n > s->size - s->offset) return retire(s, F15_READ_INVALID, 0);
    s->offset += n;
    if (s->offset == s->size) {
        if (!s->ending) {
            s->awaiting = 1;
            s->sent_ms = now;
            s->idle_ms = now + IDLE_MS;
        }
        memset(s->record, 0, s->size);
        s->size = s->offset = 0;
    }
    return pending(s, f15_read_next(&s->reader, now, NULL, 0));
}

/* Before a complete write only asynchronous expiry can be arriving. Bind
   a split prefix to that word so it cannot turn into a later response. */
static int allowed(f15_banner_provider *s, const uint8_t *data, size_t n) {
    static const char expired[] = "expired\n";
    size_t left = sizeof expired - 1 - s->prefix;
    if (!s->prefix && (s->awaiting || (s->ending && !s->size))) return 1;
    if (n > left) n = left;
    if (!s->previous_until || memcmp(data, expired + s->prefix, n)) return 0;
    s->prefix = n == left ? 0 : s->prefix + n;
    return 1;
}

static void withdraw(f15_banner_provider *s) {
    s->reader.visible_until = 0;
    memset(s->reader.surface, 0, sizeof s->reader.surface);
}

f15_provider_result f15_banner_provider_read(f15_banner_provider *s, uint64_t now,
                                             const uint8_t *bytes, size_t n) {
    f15_read_result tick, r;
    if (!current(s, now)) return retire(s, F15_READ_REVOKED, 0);
    /* A local clock expiry can coincide with any partial or complete reply. */
    tick = f15_read_next(&s->reader, now, NULL, 0);
    if (!n) return pending(s, tick);
    if (!bytes) return retire(s, F15_READ_INVALID, 0);
    if (!s->ready_ms) {
        const char *hello = s->units == F15_CARD_METRIC ? "listening metric 1\n" :
                            s->units == F15_CARD_IMPERIAL ? "listening imperial 1\n" : "listening banner 1\n";
        size_t length = strlen(hello);
        if (n > length - s->prefix || memcmp(bytes, hello + s->prefix, n))
            return retire(s, F15_READ_INVALID, 0);
        tick.consumed = n;
        s->prefix += n;
        if (s->prefix == length) {
            s->ready_ms = now;
            s->prefix = 0;
            tick.event = F15_READ_READY;
        }
        return pending(s, tick);
    }
    if (!allowed(s, bytes, n)) return retire(s, F15_READ_INVALID, 0);
    r = f15_read_next(&s->reader, now, bytes, n);
    if (f15_read_terminal(r.event)) {
        if (s->size || s->awaiting || r.event != s->ending || r.consumed != n)
            r.event = F15_READ_INVALID;
        return retire(s, r.event, r.consumed);
    }
    if (r.event == F15_READ_CLEAR || r.event == F15_READ_BITMAP) {
        /* A first picture cannot confirm itself. Its observation must still
           be fresh at the next full write. A reply echoes the exact lease. */
        if (!s->awaiting || (r.event == F15_READ_BITMAP &&
                (r.expires_ms != s->pending_until || s->sent_ms >= s->previous_until)))
            return retire(s, F15_READ_INVALID, r.consumed);
        s->awaiting = 0;
        s->previous_until = s->pending_until;
        s->pending_until = 0;
    } else if (r.event == F15_READ_EXPIRED) {
        if (!s->previous_until || now < s->previous_until)
            return retire(s, F15_READ_INVALID, r.consumed);
        s->previous_until = 0;
    } else if (r.event != F15_READ_NONE) {
        return retire(s, F15_READ_INVALID, r.consumed);
    }
    /* A suffix is valid only if a fully transmitted request is still owed
       a reply. Never admit a new picture ahead of unsolicited bytes. */
    if (r.consumed < n && !s->awaiting && (!s->ending || s->size))
        return retire(s, F15_READ_INVALID, r.consumed);
    if (s->ending) {
        const f15_read_result suppressed = { r.consumed, F15_READ_NONE, 0, NULL, 0 };
        if (r.bgra) withdraw(s);
        r = suppressed;
    } else if (tick.clear) {
        r.clear = 1;
        if (r.event == F15_READ_NONE) r.event = F15_READ_EXPIRED;
    }
    return pending(s, r);
}

f15_provider_result f15_banner_provider_finish(f15_banner_provider *s, uint64_t now,
                                               uint32_t reason) {
    f15_rx_prefix header;
    f15_read_result clear = { 0, F15_READ_NONE, 1, NULL, 0 };
    if (!current(s, now) || !s->ready_ms || s->ending || s->offset)
        return retire(s, F15_READ_REVOKED, 0);
    if (!f15_card_finish(&header, s->session, reason)) return retire(s, F15_READ_INVALID, 0);
    (void)f15_read_next(&s->reader, now, NULL, 0);
    withdraw(s);
    if (s->size) {
        /* No byte sent, so a queued picture can be discarded atomically. */
        memset(s->record, 0, s->size);
        s->pending_until = 0;
    }
    s->ending = reason;
    if (s->idle_ms > now + F15_RX_MAX_AGE_MS) s->idle_ms = now + F15_RX_MAX_AGE_MS;
    memcpy(s->record, header.data, header.size);
    s->size = header.size;
    return pending(s, clear);
}
