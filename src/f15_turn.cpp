// Common clock, agreement and explicit guidance. Keep the owner
// independent of pixel extraction and exception handling.
#include "f15_turn.hpp"
#include "f15_card_private.h"
#include <string.h>

namespace {
// Unsigned conversion yields the maximum even on a C++98 library
// without a numeric_limits specialization for the C99 64-bit type.
const uint64_t latest = uint64_t(-1) - F15_RX_MAX_AGE_MS;
}

namespace f15card {
// Both sources have separate state and admission checks. Only the matching
// rule and drawing are shared. The same turn on a different step starts over.
f15_provider_result confirm(f15_card &s, const Reading &next, bool same_step,
                            f15_provider_result result) {
    // A changed distance, unit, layout or maneuver needs a fresh second
    // picture too. Never leave a previously confirmed turn underneath.
    const bool match = same_step && s.direction == next.direction && s.unit == next.unit &&
                       s.layout == next.layout && strcmp(s.digits, next.digits) == 0;
    if (!match) {
        if (s.showing) result = event(F15_READ_CLEAR, true);
        f15_forget_card(&s);
        s.direction = next.direction;
        s.unit = next.unit;
        s.layout = next.layout;
        memcpy(s.digits, next.digits, sizeof s.digits);
    } else if (!s.showing) {
        if (!draw_turn(next, s.surface)) {
            f15_forget_card(&s);
            return event(F15_READ_CLEAR, true);
        }
        s.showing = 1;
    }
    // The independently observed route is the oldest required sample.
    // OCR and repeated calls to tick never extend it.
    result.wake_ms = s.deadline_ms = s.route_ms + F15_RX_MAX_AGE_MS;
    if (s.showing) {
        const f15_read_result shown = {0, F15_READ_BITMAP, 0, s.surface, s.deadline_ms};
        result.display = shown;
    }
    return result;
}

} // namespace f15card

using f15card::event;

f15_provider_result f15_card_stop(f15_card *s, uint32_t reason) {
    if (!s || !s->session) return event(F15_READ_CLOSED, true);
    memset(s, 0, sizeof *s);
    return event(reason >= F15_READ_END && reason <= F15_READ_REVOKED ?
                 reason : uint32_t(F15_READ_INVALID), true);
}

f15_provider_result f15_card_tick(f15_card *s, uint64_t now) {
    if (!s || !s->session) return event(F15_READ_CLOSED, true);
    if (!now || now < s->clock_ms) return f15_card_stop(s, F15_READ_INVALID);
    s->clock_ms = now;
    if (s->deadline_ms && now >= s->deadline_ms) {
        f15_forget_card(s);
        return event(F15_READ_EXPIRED, true);
    }
    f15_provider_result result = event(F15_READ_NONE);
    result.wake_ms = s->deadline_ms;
    if (s->showing) result.display.expires_ms = s->deadline_ms;
    return result;
}

int f15_maneuver_open(f15_maneuver_session *s, uint64_t now, uint64_t session,
                      uint64_t generation) {
    if (!s) return 0;
    memset(s, 0, sizeof *s);
    if (!now || now > latest || !session || !generation) return 0;
    s->card.session = session;
    s->generation = generation;
    s->opened_ms = s->card.clock_ms = now;
    return 1;
}

f15_provider_result f15_maneuver_stop(f15_maneuver_session *s, uint32_t reason) {
    if (!s) return event(F15_READ_CLOSED, true);
    const f15_provider_result result = f15_card_stop(&s->card, reason);
    memset(s, 0, sizeof *s);
    return result;
}

f15_provider_result f15_maneuver_tick(f15_maneuver_session *s, uint64_t now,
                                      const f15_maneuver_status *status) {
    if (!s) return event(F15_READ_CLOSED, true);
    const f15_provider_result result = f15_card_tick(&s->card, now);
    if (f15_read_terminal(result.display.event)) {
        memset(s, 0, sizeof *s);
        return result;
    }
    if (!status || status->session != s->card.session || status->generation != s->generation)
        return f15_maneuver_stop(s, F15_READ_REVOKED);
    // Handback is immediate, even between maneuvers or during a feed stall.
    if (status->priority == F15_MANEUVER_BMW) return f15_maneuver_stop(s, F15_READ_FACTORY);
    if (status->priority == F15_MANEUVER_WARNING || status->priority == F15_MANEUVER_OCCUPIED)
        return f15_maneuver_stop(s, F15_READ_YIELD);
    if (status->priority != F15_MANEUVER_AVAILABLE || status->waze_guiding != 1 ||
        status->permitted != 1 || status->route_ms < s->opened_ms || status->priority_ms < s->opened_ms ||
        status->route_ms < s->route_ms || status->priority_ms < s->priority_ms ||
        !f15_rx_fresh(now, status->route_ms) || !f15_rx_fresh(now, status->priority_ms))
        return f15_maneuver_stop(s, F15_READ_REVOKED);
    // Monitor observations can veto queued work, never confirm it or move
    // an existing picture's expiry. Keep their clocks separate from samples.
    s->route_ms = status->route_ms;
    s->priority_ms = status->priority_ms;
    return result;
}

f15_provider_result f15_maneuver_push(f15_maneuver_session *s, uint64_t now,
                                      const f15_maneuver_sample *sample) {
    if (!s || !sample) return f15_maneuver_stop(s, F15_READ_INVALID);
    const f15_provider_result result = f15_maneuver_tick(s, now, &sample->status);
    if (f15_read_terminal(result.display.event)) return result;
    f15_card &card = s->card;
    if (s->route_ms <= card.route_ms || sample->observed_ms <= card.captured_ms ||
        s->priority_ms <= s->used_priority_ms || s->route_ms > sample->observed_ms ||
        sample->observed_ms > s->priority_ms || s->route_ms > latest ||
        !sample->step || sample->step < s->step)
        return f15_maneuver_stop(s, F15_READ_INVALID);
    const bool same_step = sample->step == s->step;
    s->step = sample->step;
    card.route_ms = s->route_ms;
    card.captured_ms = sample->observed_ms;
    s->used_priority_ms = s->priority_ms;
    f15card::Reading next = f15card::Reading();
    switch (sample->direction) {
    case F15_MANEUVER_LEFT: next.direction = f15card::artwork::Left; break;
    case F15_MANEUVER_RIGHT: next.direction = f15card::artwork::Right; break;
    case F15_MANEUVER_UTURN_LEFT: next.direction = f15card::artwork::ReturnLeft; break;
    case F15_MANEUVER_UTURN_RIGHT: next.direction = f15card::artwork::ReturnRight; break;
    default: break;
    }
    if (!next.direction || !sample->distance_m || sample->distance_m > 1500) {
        f15_forget_card(&card);
        return event(F15_READ_CLEAR, true);
    }

    // Exact integer metres only. No rounding, geometry or fallback to OCR.
    next.unit = f15card::artwork::Metres;
    unsigned n = 0;
    for (unsigned m = sample->distance_m; m; m /= 10) next.digits[n++] = char('0' + m % 10);
    for (unsigned i = 0; i < n / 2; ++i) {
        const char tmp = next.digits[i];
        next.digits[i] = next.digits[n - 1 - i];
        next.digits[n - 1 - i] = tmp;
    }
    return f15card::confirm(card, next, same_step, result);
}
