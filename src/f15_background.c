/* Keep a subscription to one independent feed across center-screen changes.
   The visual path and explicit path can never confirm each other. */
#include "f15_background.h"
#include "f15_instruction_reader.h"
#include <string.h>

int f15_background_open(f15_background *s, uint64_t now, uint64_t session,
        uint64_t generation, uint64_t destination, uint64_t binding, uint64_t layout,
        uint32_t source) {
    if (!s) return 0;
    memset(s, 0, sizeof *s);
    if (!binding || !layout || (source != F15_BG_MANEUVER && source != F15_BG_INSTRUCTION) ||
        !f15_owner_open(&s->owner, now, session, generation, destination)) return 0;
    s->binding = binding;
    s->layout = layout;
    s->source = source;
    return 1;
}

static f15_provider_result finish(f15_background *s, f15_provider_result r) {
    if (f15_read_terminal(r.display.event)) memset(s, 0, sizeof *s);
    return r;
}

f15_provider_result f15_background_stop(f15_background *s, uint32_t reason) {
    if (!s) return f15_owner_stop(NULL, reason);
    return finish(s, f15_owner_stop(&s->owner, reason));
}

/* Do not inspect a plane after a loss of authority. The paired owner
   subsequently enforces all the original observation and handoff clocks. */
static uint32_t authority(const f15_background *s, uint64_t now,
                          const f15_maneuver_status *m) {
    /* A lost or late observation still withdraws our picture. Attribute
       the handback to BMW or a warning only with a valid observation. */
    if (m->session != s->owner.consumer.session || m->generation != s->owner.consumer.generation ||
        m->route_ms < s->owner.consumer.opened_ms || m->route_ms > m->priority_ms ||
        m->priority_ms > now || now - m->route_ms >= F15_RX_MAX_AGE_MS)
        return F15_READ_REVOKED;
    if (m->priority == F15_MANEUVER_BMW) return F15_READ_FACTORY;
    if (m->priority == F15_MANEUVER_WARNING || m->priority == F15_MANEUVER_OCCUPIED)
        return F15_READ_YIELD;
    if (m->priority != F15_MANEUVER_AVAILABLE || m->permitted != 1 || m->waze_guiding != 1)
        return F15_READ_REVOKED;
    return F15_READ_NONE;
}

static int valid(f15_hud_box b) {
    return b.left < b.right && b.top < b.bottom;
}

/* Compare edges, so large or negative coordinates cannot wrap. */
static int separate(f15_hud_box a, f15_hud_box b) {
    return a.right <= b.left || b.right <= a.left ||
           a.bottom <= b.top || b.bottom <= a.top;
}

static int same(f15_hud_box a, f15_hud_box b) {
    return a.left == b.left && a.right == b.right &&
           a.top == b.top && a.bottom == b.bottom;
}

static int protected_areas(f15_background *s, uint64_t now, const f15_hud_protection *p) {
    if (p->observed_ms != now || p->destination != s->owner.consumer.destination ||
        p->layout != s->layout || p->speed != F15_BMW_VISIBLE ||
        (p->signs != F15_BMW_VISIBLE && p->signs != F15_BMW_SIGNS_RESERVED)) return 0;
    const f15_hud_regions r = p->regions;
    if (!valid(r.guidance) || !valid(r.speed) || !valid(r.signs) ||
        !separate(r.guidance, r.speed) || !separate(r.guidance, r.signs) ||
        !separate(r.speed, r.signs)) return 0;
    /* A nominal box and slot count can hide an unusable second area.
       Verify each reported surface before pinning either identity. */
    if (p->pictures[0].identity == p->pictures[1].identity) return 0;
    for (unsigned i = 0; i < 2; ++i) {
        const f15_hud_picture *area = &p->pictures[i];
        if (!area->identity || area->width != F15_READ_WIDTH ||
            area->height != F15_READ_HEIGHT) return 0;
    }
    /* A sign may come and go. The reservation must stay fixed for this
       layout, even if a monitor accidentally reuses the layout epoch. */
    if (!valid(s->regions.guidance)) {
        s->regions = r;
        s->pictures[0] = p->pictures[0].identity;
        s->pictures[1] = p->pictures[1].identity;
    }
    return s->pictures[0] == p->pictures[0].identity &&
           s->pictures[1] == p->pictures[1].identity &&
           same(r.guidance, s->regions.guidance) && same(r.speed, s->regions.speed) &&
           same(r.signs, s->regions.signs);
}

static uint32_t check(f15_background *s, uint64_t now, const f15_background_watch *w) {
    if (!s || !s->binding) return F15_READ_CLOSED;
    if (!w || w->binding != s->binding || w->source != s->source ||
        w->app != F15_RX_WAZE || w->units != F15_CARD_METRIC ||
        w->display.destination != s->owner.consumer.destination || !w->display.step ||
        w->display.step < s->owner.consumer.step || w->display.owner.priority_ms != now ||
        w->display.owner.route_ms < s->owner.consumer.route_ms || now < s->owner.consumer.clock_ms)
        return F15_READ_REVOKED;
    const uint32_t reason = authority(s, now, &w->display.owner);
    if (reason) return reason;
    const f15_background_target *t = &w->target;
    if (t->epoch != s->layout || t->profile != F15_BG_6WA_HUD ||
        t->width != F15_READ_WIDTH || t->height != F15_READ_HEIGHT || t->x || t->y)
        return F15_READ_REVOKED;
    if (!protected_areas(s, now, &w->bmw)) return F15_READ_REVOKED;
    if (s->source == F15_BG_INSTRUCTION) {
        if (w->width != F15_INSTRUCTION_WIDTH || w->height != F15_INSTRUCTION_HEIGHT ||
            w->dark != 1) return F15_READ_REVOKED;
    } else if (w->width || w->height || w->dark) return F15_READ_REVOKED;
    return F15_READ_NONE;
}

f15_provider_result f15_background_push(f15_background *s, uint64_t now,
        const f15_background_watch *w, const f15_background_report *p) {
    uint32_t reason = check(s, now, w);
    if (reason) return f15_background_stop(s, reason);
    if (!p || p->binding != s->binding || p->revision <= s->revision ||
        p->step != w->display.step || p->owner.route_ms > w->display.owner.route_ms ||
        p->owner.route_ms > p->observed_ms || p->observed_ms > p->owner.priority_ms)
        return f15_background_stop(s, F15_READ_INVALID);
    /* The independent display monitor can overtake either source. */
    const f15_maneuver_session *feed = &s->owner.producer;
    if (p->owner.route_ms < feed->route_ms || p->owner.priority_ms < feed->priority_ms)
        return f15_background_stop(s, F15_READ_REVOKED);
    reason = authority(s, now, &p->owner);
    if (reason) return f15_background_stop(s, reason);

    f15_maneuver_sample sample = {p->owner, p->observed_ms, p->step, 0, 0};
    if (p->kind == F15_BG_INSTRUCTION && s->source == F15_BG_INSTRUCTION) {
        /* Reject repeated observations before touching their pixels. */
        if (p->owner.route_ms <= feed->card.route_ms || p->observed_ms <= feed->card.captured_ms ||
            p->owner.priority_ms <= feed->used_priority_ms)
            return f15_background_stop(s, F15_READ_INVALID);
        if (!p->luma || !p->size || p->size != f15_instruction_size(p->stride))
            return f15_background_stop(s, F15_READ_INVALID);
        /* Erasing the k in some "1 km" labels can leave exactly the
           pixels of "1 m". Even repeated reads cannot disambiguate.
           Require current independent facts for this same step. A
           mismatch is a blank, withdrawing visible and queued work. */
        f15_instruction_read(p->luma, p->size, p->stride, &sample.direction, &sample.distance_m);
        if (sample.direction != p->direction || sample.distance_m != p->distance_m) {
            sample.direction = 0;
            sample.distance_m = 0;
        }
    } else {
        if (p->luma || p->size || p->stride) return f15_background_stop(s, F15_READ_INVALID);
        if (p->kind == F15_BG_MANEUVER && s->source == F15_BG_MANEUVER) {
            sample.direction = p->direction;
            sample.distance_m = p->distance_m;
        } else if (p->kind != F15_BG_NO_CUE)
            return f15_background_stop(s, F15_READ_INVALID);
        /* NO_CUE deliberately ignores even populated planned-turn fields. */
    }

    s->ready = 0;
    s->revision = p->revision;
    f15_provider_result r = f15_owner_push(&s->owner, now, &sample, &w->display, &s->ticket);
    if (f15_read_terminal(r.display.event)) return finish(s, r);
    if (!s->ticket.session) {
        /* A new value or step, no usable reading, or an expired candidate.
           The paired owner always requires a second original observation. */
        s->candidate_ms = p->observed_ms;
    } else if (s->source == F15_BG_MANEUVER ||
               p->observed_ms - s->candidate_ms >= F15_BG_SETTLE_MS) {
        s->ready = s->revision;
    }
    return r;
}

f15_provider_result f15_background_tick(f15_background *s, uint64_t now,
                                         const f15_background_watch *w) {
    const uint32_t reason = check(s, now, w);
    if (reason) return f15_background_stop(s, reason);
    f15_provider_result r = f15_owner_tick(&s->owner, now, &w->display);
    /* Expiry of the previous visible turn can request a clear while a
       newer, independently timed update is still waiting for handoff. */
    if (!s->owner.consumer.queued_until) s->ready = 0;
    return finish(s, r);
}

f15_provider_result f15_background_take(f15_background *s, uint64_t now,
        const f15_background_watch *w, f15_background_ticket t) {
    const uint32_t reason = check(s, now, w);
    if (reason) return f15_background_stop(s, reason);
    if (t.binding != s->binding || !t.revision || s->ready != t.revision ||
        t.session != s->ticket.session || t.generation != s->ticket.generation ||
        t.destination != s->ticket.display.destination || t.layout != s->layout)
        return f15_background_stop(s, F15_READ_REVOKED);
    s->ready = 0;
    return finish(s, f15_owner_take(&s->owner, now, &w->display, s->ticket));
}

uint64_t f15_background_recheck(f15_background *s, uint64_t now,
        const f15_background_watch *w, f15_background_ticket issued) {
    /* A delayed reply belongs to exactly one submission. In particular,
       a new route can begin with exactly the same arrow and distance. */
    if (!s || !issued.revision || issued.revision != s->revision ||
        issued.binding != s->binding || issued.layout != s->layout ||
        issued.session != s->owner.consumer.session ||
        issued.generation != s->owner.consumer.generation ||
        issued.destination != s->owner.consumer.destination) return 0;
    const f15_provider_result r = f15_background_tick(s, now, w);
    /* While a replacement waits for take, tick may still report the
       previous picture's deadline. That cannot authorize a new one. */
    if (r.display.clear || s->owner.consumer.queued_until) return 0;
    return r.display.expires_ms;
}
