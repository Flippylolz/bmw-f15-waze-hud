// Visible center-screen guidance and a separate, owner-supplied maneuver
// path. No screen acquisition, protocol receiver or vehicle transport.
#include "f15_card.h"
#include "f15_read_banner.hpp"
#include "f15_v6f1.hpp"
#include "f15_card_distance.hpp"
#include <algorithm>
#include <cstring>

namespace {
f15_provider_result event(uint32_t code, bool clear = false) {
    f15_provider_result result = {};
    result.display.event = code;
    result.display.clear = clear;
    return result;
}

void forget(f15_card &s) {
    s.deadline_ms = 0;
    s.direction = s.unit = s.layout = s.showing = 0;
    std::memset(s.digits, 0, sizeof s.digits);
    std::memset(s.surface, 0, sizeof s.surface);
}

bool valid(const f15_card &s, uint64_t now, const f15_card_frame &f, size_t size) {
    return f15_card_advances(&s, &f) && f.route_ms <= f.captured_ms &&
           f.captured_ms <= now && f15_rx_fresh(now, f.route_ms) &&
           f.route_ms <= UINT64_MAX - F15_RX_MAX_AGE_MS &&
           f.width == F15_CARD_WIDTH && f.height == F15_CARD_HEIGHT &&
           f.stride >= F15_CARD_STRIDE && f.stride <= F15_CARD_MAX_STRIDE &&
           size == size_t(f.stride) * f.height;
}

// Both sources have separate state and admission checks. Only the matching
// rule and drawing are shared. The same turn on a different step starts over.
f15_provider_result confirm(f15_card &s, const f15card::Reading &next, bool same_step,
                            f15_provider_result result) {
    using namespace f15card;
    // A changed distance, unit, layout or maneuver needs a fresh second
    // picture too. Never leave a previously confirmed turn underneath.
    const bool match = same_step && s.direction == next.direction && s.unit == next.unit &&
                       s.layout == next.layout && std::strcmp(s.digits, next.digits) == 0;
    if (!match) {
        if (s.showing) result = event(F15_READ_CLEAR, true);
        forget(s);
        s.direction = next.direction;
        s.unit = next.unit;
        s.layout = next.layout;
        std::memcpy(s.digits, next.digits, sizeof s.digits);
    } else if (!s.showing) {
        if (!render_v6f1(next.direction, next.exit_number, s.surface) ||
            !paint_distance(s.digits, s.unit, s.surface)) {
            forget(s);
            return event(F15_READ_CLEAR, true);
        }
        s.showing = 1;
    }
    // The independently observed route is the oldest required sample.
    // OCR and repeated calls to tick never extend it.
    result.wake_ms = s.deadline_ms = s.route_ms + F15_RX_MAX_AGE_MS;
    if (s.showing) {
        result.display = {0, F15_READ_BITMAP, 0, s.surface, s.deadline_ms};
    }
    return result;
}

f15_provider_result observe(f15_card &s, const f15_card_frame &f, const uint8_t *pixels,
                            f15_provider_result result) {
    s.route_ms = f.route_ms;
    s.captured_ms = f.captured_ms;
    f15card::Reading next = {};
    if (!f15card::read_banner(pixels, int(f.width), int(f.height), int(f.stride), next) ||
        (s.units && !f15card::matches_unit(next.unit, s.units == F15_CARD_METRIC))) {
        forget(s);
        return event(F15_READ_CLEAR, true);
    }
    return confirm(s, next, true, result);
}
}  // namespace

int f15_card_open(f15_card *s, uint64_t session) {
    if (!s) return 0;
    std::memset(s, 0, sizeof *s);
    s->session = session;
    return session != 0;
}

int f15_card_open_units(f15_card *s, uint64_t session, uint32_t units) {
    if (units != F15_CARD_METRIC && units != F15_CARD_IMPERIAL) return f15_card_open(s, 0);
    if (!f15_card_open(s, session)) return 0;
    s->units = static_cast<uint8_t>(units);
    return 1;
}

f15_provider_result f15_card_stop(f15_card *s, uint32_t reason) {
    if (!s || !s->session) return event(F15_READ_CLOSED, true);
    std::memset(s, 0, sizeof *s);
    return event(reason >= F15_READ_END && reason <= F15_READ_REVOKED ?
                 reason : uint32_t(F15_READ_INVALID), true);
}

f15_provider_result f15_card_tick(f15_card *s, uint64_t now) {
    if (!s || !s->session) return event(F15_READ_CLOSED, true);
    if (!now || now < s->clock_ms) return f15_card_stop(s, F15_READ_INVALID);
    s->clock_ms = now;
    if (s->deadline_ms && now >= s->deadline_ms) {
        forget(*s);
        return event(F15_READ_EXPIRED, true);
    }
    auto result = event(F15_READ_NONE);
    result.wake_ms = s->deadline_ms;
    if (s->showing) result.display.expires_ms = s->deadline_ms;
    return result;
}

f15_provider_result f15_card_push(f15_card *s, uint64_t now, const f15_card_frame *f,
                                  const uint8_t *bgrx, size_t size) {
    auto result = f15_card_tick(s, now);
    if (f15_read_terminal(result.display.event)) return result;
    if (!f || !bgrx || !valid(*s, now, *f, size))
        return f15_card_stop(s, F15_READ_INVALID);
    if (f->permitted != 1 || f->waze_guiding != 1 || f->visible != 1)
        return f15_card_stop(s, F15_READ_REVOKED);
    try {
        return observe(*s, *f, bgrx, result);
    } catch (...) {
        // Allocation or renderer errors must never escape across the C ABI.
        return f15_card_stop(s, F15_READ_IO_ERROR);
    }
}

int f15_maneuver_open(f15_maneuver_session *s, uint64_t now, uint64_t session,
                      uint64_t generation) {
    if (!s) return 0;
    std::memset(s, 0, sizeof *s);
    if (!now || now > UINT64_MAX - F15_RX_MAX_AGE_MS || !session || !generation) return 0;
    s->card.session = session;
    s->generation = generation;
    s->opened_ms = s->card.clock_ms = now;
    return 1;
}

f15_provider_result f15_maneuver_stop(f15_maneuver_session *s, uint32_t reason) {
    if (!s) return event(F15_READ_CLOSED, true);
    const auto result = f15_card_stop(&s->card, reason);
    std::memset(s, 0, sizeof *s);
    return result;
}

f15_provider_result f15_maneuver_tick(f15_maneuver_session *s, uint64_t now,
                                      const f15_maneuver_status *status) {
    if (!s) return event(F15_READ_CLOSED, true);
    const auto result = f15_card_tick(&s->card, now);
    if (f15_read_terminal(result.display.event)) {
        std::memset(s, 0, sizeof *s);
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
    const auto result = f15_maneuver_tick(s, now, &sample->status);
    if (f15_read_terminal(result.display.event)) return result;
    auto &card = s->card;
    if (s->route_ms <= card.route_ms || sample->observed_ms <= card.captured_ms ||
        s->priority_ms <= s->used_priority_ms || s->route_ms > sample->observed_ms ||
        sample->observed_ms > s->priority_ms || s->route_ms > UINT64_MAX - F15_RX_MAX_AGE_MS ||
        !sample->step || sample->step < s->step)
        return f15_maneuver_stop(s, F15_READ_INVALID);
    const bool same_step = sample->step == s->step;
    s->step = sample->step;
    card.route_ms = s->route_ms;
    card.captured_ms = sample->observed_ms;
    s->used_priority_ms = s->priority_ms;
    f15card::Reading next = {};
    switch (sample->direction) {
    case F15_MANEUVER_LEFT: next.direction = cp::kombi::DIR_LEFT; break;
    case F15_MANEUVER_RIGHT: next.direction = cp::kombi::DIR_RIGHT; break;
    case F15_MANEUVER_UTURN_LEFT: next.direction = cp::kombi::DIR_UTURN_LEFT; break;
    case F15_MANEUVER_UTURN_RIGHT: next.direction = cp::kombi::DIR_UTURN_RIGHT; break;
    default: break;
    }
    if (!next.direction || !sample->distance_m || sample->distance_m > 1500) {
        forget(card);
        return event(F15_READ_CLEAR, true);
    }

    // Exact integer metres only. No rounding, geometry or fallback to OCR.
    next.unit = cp::kombi::U_M;
    unsigned n = 0;
    for (unsigned m = sample->distance_m; m; m /= 10) next.digits[n++] = char('0' + m % 10);
    std::reverse(next.digits, next.digits + n);
    return confirm(card, next, same_step, result);
}
