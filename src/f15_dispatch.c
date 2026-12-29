#include "f15_dispatch.h"
#include <string.h>

static const f15_dispatch_result closed = {F15_READ_CLOSED, 0, 0, 0};
static const f15_dispatch_frame empty = {{0, 0, 0, 0, 0, 0}, 0, 0, 0, 0};

static int enter(f15_dispatch *s) {
    if (!s) return 0;
    if (s->busy) {
        s->fault = 1; /* outer call will unwind without nested callbacks */
        return 0;
    }
    s->busy = 1;
    return 1;
}

static void retire(f15_dispatch *s, f15_dispatch_frame *slot) {
    if (!slot->ticket.revision) return;
    const f15_dispatch_frame frame = *slot;
    *slot = empty; /* even a lost acknowledgement must not cause a retry */
    if (s->host.retire(s->host.context, frame) != 1) s->fault = 1;
}

static f15_dispatch_result finish(f15_dispatch *s, uint32_t event) {
    f15_dispatch_result r = {event, 0, 0, 0};
    if (f15_read_terminal(event) || s->fault) {
        (void)f15_background_stop(&s->feed, event);
        retire(s, &s->staged);
        retire(s, &s->visible);
        if (s->fault) r.event = F15_READ_IO_ERROR;
        memset(s, 0, sizeof *s);
        return r;
    }
    r.queued = s->queued.ticket.revision != 0;
    r.visible_until = s->visible.expires_ms;
    r.wake_ms = s->wake_ms;
    /* A hidden replacement can outlive the picture still on display. */
    if (r.visible_until && r.visible_until < r.wake_ms) r.wake_ms = r.visible_until;
    s->busy = 0;
    return r;
}

int f15_dispatch_open(f15_dispatch *s, const f15_pilot_host *pilot,
        const f15_pilot_request *request, const f15_dispatch_host *host) {
    if (!enter(s)) return 0;
    if (s->host.observe || !host || !host->observe || !host->stage ||
        !host->present || !host->retire) {
        (void)finish(s, F15_READ_REVOKED);
        return 0;
    }
    s->host = *host;
    const int opened = f15_pilot_open(&s->feed, pilot, request);
    return finish(s, opened ? F15_READ_NONE : F15_READ_REVOKED).event == F15_READ_NONE;
}

static f15_dispatch_result advance(f15_dispatch *s, int push,
        const f15_background_report *report, const f15_background_ticket *ready) {
    if (!enter(s)) return closed;
    if (!s->host.observe) return finish(s, F15_READ_CLOSED);
    if (ready && !f15_dispatch_same_ticket(*ready, s->staged.ticket))
        return finish(s, F15_READ_DROPPED); /* never touch a successor */

    f15_dispatch_observation o = {.now_ms = 0};
    if (s->host.observe(s->host.context, &o) != 1 || s->fault)
        return finish(s, F15_READ_REVOKED);
    if (o.camera_idle != 1 || o.media_idle != 1) return finish(s, F15_READ_YIELD);

    if (ready) {
        /* Recheck returns only an expiry. Preserve the observed reason for
           a BMW takeover even when it first arrives at the last handoff. */
        if (o.watch.display.owner.priority != F15_MANEUVER_AVAILABLE)
            return finish(s, f15_background_tick(&s->feed, o.now_ms, &o.watch).display.event);
        if (f15_background_recheck(&s->feed, o.now_ms, &o.watch, *ready) != s->staged.expires_ms)
            return finish(s, F15_READ_REVOKED);
        if (s->host.present(s->host.context, s->staged, s->visible) != 1)
            return finish(s, F15_READ_IO_ERROR); /* either slot may still exist */
        s->visible = s->staged;
        s->staged = empty;
        return finish(s, F15_READ_BITMAP);
    }

    f15_provider_result r;
    f15_dispatch_frame next = empty;
    if (push) {
        r = f15_background_push(&s->feed, o.now_ms, &o.watch, report);
    } else {
        r = f15_background_tick(&s->feed, o.now_ms, &o.watch);
        if (f15_background_pending(&s->feed).revision && o.watch.display.owner.route_ms > s->queued_ms) {
            const uint32_t clear = r.display.clear;
            next = s->queued;
            r = f15_background_take(&s->feed, o.now_ms, &o.watch, next.ticket);
            r.display.clear |= clear;
        }
    }
    if (f15_read_terminal(r.display.event)) return finish(s, r.display.event);
    const f15_background_ticket pending = f15_background_pending(&s->feed);
    if (!pending.revision) {
        s->queued = empty;
        s->queued_ms = 0;
    } else if (push) {
        /* Only the newly confirmed original can populate these fields.
           The exclusive deadline comes from take, never a derived clock. */
        s->queued = (f15_dispatch_frame){pending, 0, report->step, report->direction, report->distance_m};
        s->queued_ms = o.now_ms;
    }
    s->wake_ms = r.wake_ms;
    if (push || r.display.clear) retire(s, &s->staged);
    if (r.display.clear || o.now_ms >= s->visible.expires_ms) retire(s, &s->visible);
    if (r.display.event != F15_READ_BITMAP || s->fault) return finish(s, r.display.event);

    s->staged = next;
    s->staged.expires_ms = r.display.expires_ms;
    const int copied = s->host.stage(s->host.context, s->staged, r.display.bgra);
    return finish(s, copied == 1 ? F15_READ_READY : F15_READ_IO_ERROR);
}

f15_dispatch_result f15_dispatch_push(f15_dispatch *s, const f15_background_report *p) {
    return advance(s, 1, p, NULL);
}

f15_dispatch_result f15_dispatch_tick(f15_dispatch *s) {
    return advance(s, 0, NULL, NULL);
}

f15_dispatch_result f15_dispatch_present(f15_dispatch *s, f15_background_ticket t) {
    return advance(s, 0, NULL, &t);
}

f15_dispatch_result f15_dispatch_stop(f15_dispatch *s, uint32_t reason) {
    if (!enter(s)) return closed;
    if (!s->host.observe) return finish(s, F15_READ_CLOSED);
    if (reason < F15_READ_END || reason > F15_READ_REVOKED) reason = F15_READ_INVALID;
    return finish(s, reason);
}
