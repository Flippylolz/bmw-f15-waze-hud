/* Final handoff of a semantic turn to a simulated consumer. Keep a single
   owned copy separate from the producer. Only take() may expose pixels. */
#include "f15_card_private.h"
#include <string.h>

static f15_provider_result withdraw(uint32_t event) {
    f15_provider_result result = {{0,event,1,NULL,0},NULL,0,0};
    return result;
}

static void erase(f15_display *d) {
    d->visible_until = d->queued_until = d->queued_at = 0;
    memset(d->surface, 0, sizeof d->surface);
}

static f15_provider_result schedule(const f15_display *d, f15_provider_result r) {
    r.display.expires_ms = d->visible_until;
    /* A queued picture is strictly newer, so the visible one expires first. */
    r.wake_ms = d->visible_until ? d->visible_until : d->queued_until;
    return r;
}

int f15_display_open(f15_display *d, uint64_t now, uint64_t session,
                     uint64_t generation, uint64_t destination) {
    if (!d) return 0;
    memset(d, 0, sizeof *d);
    if (!now || !session || !generation || !destination) return 0;
    d->clock_ms = d->opened_ms = now;
    d->session = session;
    d->generation = generation;
    d->destination = destination;
    return 1;
}

f15_provider_result f15_display_stop(f15_display *d, uint32_t reason) {
    if (!d || !d->destination) return withdraw(F15_READ_CLOSED);
    memset(d, 0, sizeof *d);
    if (reason < F15_READ_END || reason > F15_READ_REVOKED) reason = F15_READ_INVALID;
    return withdraw(reason);
}

f15_provider_result f15_display_tick(f15_display *d, uint64_t now,
                                     const f15_display_status *status) {
    f15_provider_result r = {{0,F15_READ_NONE,0,NULL,0},NULL,0,0};
    if (!d || !d->destination) return withdraw(F15_READ_CLOSED);
    if (now < d->clock_ms) return f15_display_stop(d, F15_READ_INVALID);
    d->clock_ms = now;
    if (!status || status->destination != d->destination ||
        status->owner.session != d->session || status->owner.generation != d->generation)
        return f15_display_stop(d, F15_READ_REVOKED);
    const f15_maneuver_status *m = &status->owner;
    if (m->priority == F15_MANEUVER_BMW) return f15_display_stop(d, F15_READ_FACTORY);
    if (m->priority == F15_MANEUVER_WARNING || m->priority == F15_MANEUVER_OCCUPIED)
        return f15_display_stop(d, F15_READ_YIELD);
    if (m->waze_guiding != 1 || m->permitted != 1 || m->priority != F15_MANEUVER_AVAILABLE ||
        m->route_ms < d->opened_ms || m->route_ms < d->route_ms ||
        m->priority_ms < d->priority_ms || m->route_ms > m->priority_ms || m->priority_ms > now ||
        !f15_rx_fresh(now, m->route_ms) || !status->step || status->step < d->step)
        return f15_display_stop(d, F15_READ_REVOKED);

    d->route_ms = m->route_ms;
    d->priority_ms = m->priority_ms;
    if (d->step && d->step != status->step) {
        erase(d);
        r = withdraw(F15_READ_CLEAR);
    }
    d->step = status->step;
    /* A pending frame always has a newer source timestamp than the
       visible one. Withdrawing the old picture must not renew either. */
    if (d->queued_until && now >= d->queued_until) {
        erase(d);
        r = withdraw(F15_READ_EXPIRED);
    } else if (d->visible_until && now >= d->visible_until) {
        d->visible_until = 0;
        if (!d->queued_until) erase(d);
        r = withdraw(F15_READ_EXPIRED);
    }
    return schedule(d, r);
}

f15_provider_result f15_display_offer(f15_display *d, uint64_t now,
        const f15_display_status *status, const f15_maneuver_session *feed,
        f15_display_ticket *ticket) {
    if (!ticket) return f15_display_stop(d, F15_READ_INVALID);
    memset(ticket, 0, sizeof *ticket);
    f15_provider_result r = f15_display_tick(d, now, status);
    if (f15_read_terminal(r.display.event)) return r;
    if (!feed || feed->card.session != d->session || feed->generation != d->generation ||
        feed->opened_ms < d->opened_ms || feed->step != d->step ||
        feed->route_ms > d->route_ms || feed->card.route_ms > feed->route_ms ||
        feed->card.clock_ms > d->priority_ms ||
        feed->card.route_ms <= d->last_offer_ms)
        return f15_display_stop(d, F15_READ_REVOKED);
    d->last_offer_ms = feed->card.route_ms;
    /* A changed or unconfirmed instruction erases the queued and displayed
       copies, even if an old completion is already on its way. */
    if (feed->card.showing != 1) {
        erase(d);
        return withdraw(F15_READ_CLEAR);
    }
    if (feed->card.deadline_ms <= now ||
        feed->card.deadline_ms - d->last_offer_ms != F15_RX_MAX_AGE_MS)
        return f15_display_stop(d, F15_READ_INVALID);
    memcpy(d->surface, feed->card.surface, sizeof d->surface);
    d->queued_at = now;
    d->queued_until = feed->card.deadline_ms;
    ticket->destination = d->destination;
    ticket->route_ms = d->last_offer_ms;
    ticket->session = d->session;
    ticket->generation = d->generation;
    return schedule(d, r);
}

f15_provider_result f15_display_take(f15_display *d, uint64_t now,
        const f15_display_status *status, f15_display_ticket ticket) {
    f15_provider_result r = f15_display_tick(d, now, status);
    if (f15_read_terminal(r.display.event)) return r;
    if (!d->queued_until || ticket.destination != d->destination ||
        ticket.session != d->session || ticket.generation != d->generation ||
        ticket.route_ms != d->last_offer_ms || d->route_ms <= d->queued_at ||
        d->priority_ms != now)
        return f15_display_stop(d, F15_READ_REVOKED);
    d->visible_until = d->queued_until;
    d->queued_until = d->queued_at = 0;
    r.display.event = F15_READ_BITMAP;
    r.display.bgra = d->surface;
    return schedule(d, r);
}

uint64_t f15_display_retire_at(const f15_provider_result *r,
                              uint64_t now, uint32_t reserve) {
    if (!r || r->display.event != F15_READ_BITMAP || !r->display.bgra ||
        r->display.consumed || r->length || r->output || !now || !reserve ||
        r->wake_ms != r->display.expires_ms || r->wake_ms <= now) return 0;
    const uint64_t remaining = r->wake_ms - now;
    if (remaining > F15_RX_MAX_AGE_MS || reserve >= remaining) return 0;
    /* Absolute time can only move earlier. Never add to a caller clock. */
    return r->wake_ms - reserve;
}

/* The paired interface owns both endpoints. A terminal result from either
   side discards all local evidence, including pixels awaiting handoff. */
static f15_provider_result retire_owner(f15_owner *o, uint32_t reason) {
    memset(o, 0, sizeof *o);
    return withdraw(reason);
}

int f15_owner_open(f15_owner *o, uint64_t now, uint64_t session,
                   uint64_t generation, uint64_t destination) {
    if (!o) return 0;
    if (!f15_display_open(&o->consumer, now, session, generation, destination) ||
        !f15_maneuver_open(&o->producer, now, session, generation)) {
        memset(o, 0, sizeof *o);
        return 0;
    }
    return 1;
}

f15_provider_result f15_owner_stop(f15_owner *o, uint32_t reason) {
    if (!o) return withdraw(F15_READ_CLOSED);
    return retire_owner(o, f15_display_stop(&o->consumer, reason).display.event);
}

static f15_provider_result paired(f15_owner *o, uint64_t now,
        const f15_display_status *status, f15_provider_result r) {
    if (f15_read_terminal(r.display.event)) return retire_owner(o, r.display.event);
    f15_maneuver_session *p = &o->producer;
    const f15_display *d = &o->consumer;
    /* A step change can arrive at the monitor first. The consumer cleared
       its queue. Drop even an unconfirmed sample, but keep the observation
       and priority clocks. A new step does not start a new session. */
    if (r.display.event == F15_READ_CLEAR && p->step && p->step != d->step) {
        f15_forget_card(&p->card);
        p->step = d->step;
    }
    /* Both clocks must see the latest independent monitor before another
       sample can confirm. Only the consumer's validated result can publish. */
    f15_provider_result source = f15_maneuver_tick(p, now, &status->owner);
    if (f15_read_terminal(source.display.event)) return retire_owner(o, source.display.event);
    const uint64_t latest = d->queued_until ? d->queued_until : d->visible_until;
    if (latest && (p->card.showing != 1 || p->step != d->step ||
        p->card.route_ms != d->last_offer_ms || p->card.deadline_ms != latest))
        return retire_owner(o, F15_READ_REVOKED);
    if (source.display.clear) return source;
    if (!r.wake_ms) r.wake_ms = source.wake_ms; /* unconfirmed first sample */
    return r;
}

f15_provider_result f15_owner_push(f15_owner *o, uint64_t now,
        const f15_maneuver_sample *sample, const f15_display_status *status,
        f15_owner_ticket *ticket) {
    if (!ticket) return f15_owner_stop(o, F15_READ_INVALID);
    memset(ticket, 0, sizeof *ticket);
    if (!o) return withdraw(F15_READ_CLOSED);
    f15_provider_result r = f15_maneuver_push(&o->producer, now, sample);
    f15_display_ticket pending = {0,0,0,0};
    if (!f15_read_terminal(r.display.event))
        r = f15_display_offer(&o->consumer, now, status, &o->producer, &pending);
    r = paired(o, now, status, r);
    if (o->consumer.queued_until) {
        ticket->session = pending.session;
        ticket->generation = pending.generation;
        ticket->display.destination = pending.destination;
        ticket->display.route_ms = pending.route_ms;
    }
    return r;
}

f15_provider_result f15_owner_tick(f15_owner *o, uint64_t now,
                                    const f15_display_status *status) {
    if (!o) return withdraw(F15_READ_CLOSED);
    return paired(o, now, status, f15_display_tick(&o->consumer, now, status));
}

f15_provider_result f15_owner_take(f15_owner *o, uint64_t now,
        const f15_display_status *status, f15_owner_ticket ticket) {
    if (!o) return withdraw(F15_READ_CLOSED);
    const f15_display_ticket pending = {ticket.display.destination, ticket.display.route_ms,
                                        ticket.session, ticket.generation};
    return paired(o, now, status, f15_display_take(&o->consumer, now, status, pending));
}
