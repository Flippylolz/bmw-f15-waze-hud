// Window pixels can establish a repeatable visual match, never route ownership.
#include "f15_visual_review.h"
#include "f15_read_banner.hpp"
#include "f15_v6f1.hpp"
#include "f15_card_distance.hpp"
#include <cstring>

namespace {
f15_visual_result clear_candidate(f15_visual_review *s, f15_visual_status status) {
    if (s) {
        // Keep both time watermarks even after an error or expiry.
        s->status = status;
        s->expires_ms = 0;
        s->direction = s->layout = s->unit = 0;
        std::memset(s->digits, 0, sizeof s->digits);
        std::memset(s->surface, 0, sizeof s->surface);
    }
    f15_visual_result result = {};
    result.status = status;
    return result;
}

bool advance(f15_visual_review *s, uint64_t now) {
    if (!s || !now || now < s->clock_ms) return false;
    s->clock_ms = now;
    if (s->expires_ms && now >= s->expires_ms) clear_candidate(s, F15_VISUAL_EXPIRED);
    return true;
}

f15_visual_result current(f15_visual_review &s) {
    f15_visual_result result = {};
    result.status = s.status;
    result.expires_ms = s.expires_ms;
    result.checked_ms = s.clock_ms;
    if (s.status == F15_VISUAL_READY) {
        result.bgra = s.surface;
        switch (s.direction) {
        case cp::kombi::DIR_LEFT:        result.direction = F15_VISUAL_LEFT; break;
        case cp::kombi::DIR_RIGHT:       result.direction = F15_VISUAL_RIGHT; break;
        case cp::kombi::DIR_UTURN_LEFT:  result.direction = F15_VISUAL_UTURN_LEFT; break;
        case cp::kombi::DIR_UTURN_RIGHT: result.direction = F15_VISUAL_UTURN_RIGHT; break;
        default: return clear_candidate(&s, F15_VISUAL_ERROR);
        }
        result.layout = s.layout;
        std::memcpy(result.digits, s.digits, sizeof result.digits);
        std::strncpy(result.unit, cp::kombi::unitName(s.unit), sizeof result.unit - 1);
    }
    return result;
}
} // namespace

void f15_visual_reset(f15_visual_review *s) {
    if (s) std::memset(s, 0, sizeof *s);
}

void f15_visual_begin(f15_visual_review *s, int metric) {
    if (!s) return;
    f15_visual_reset(s);
    s->check_units = 1;
    s->metric = metric;
}

f15_visual_result f15_visual_tick(f15_visual_review *s, uint64_t now) {
    if (!advance(s, now)) return clear_candidate(s, F15_VISUAL_INVALID);
    return current(*s);
}

f15_visual_result f15_visual_push(f15_visual_review *s, uint64_t now,
                                  uint64_t displayed, const uint8_t *bgrx, size_t size) {
    if (!advance(s, now) || !bgrx || size != F15_VISUAL_BYTES || !displayed ||
        displayed > now || displayed > UINT64_MAX - F15_VISUAL_AGE_MS)
        return clear_candidate(s, F15_VISUAL_INVALID);
    if (displayed == s->displayed_ms) return current(*s);
    if (displayed < s->displayed_ms || now - displayed >= F15_VISUAL_AGE_MS)
        return clear_candidate(s, F15_VISUAL_STALE);
    s->displayed_ms = displayed;
    try {
        f15card::Reading next = {};
        if (!f15card::read_banner(bgrx, F15_VISUAL_WIDTH, F15_VISUAL_HEIGHT, F15_VISUAL_WIDTH * 4, next))
            return clear_candidate(s, F15_VISUAL_BLANK);
        if (s->check_units && !f15card::matches_unit(next.unit, s->metric))
            return clear_candidate(s, F15_VISUAL_UNIT_CONFLICT);
        if (s->direction != next.direction || s->layout != next.layout || s->unit != next.unit ||
            std::memcmp(s->digits, next.digits, sizeof s->digits)) {
            clear_candidate(s, F15_VISUAL_WAITING);
            s->direction = next.direction;
            s->layout = next.layout;
            s->unit = next.unit;
            std::memcpy(s->digits, next.digits, sizeof s->digits);
        } else if (s->status == F15_VISUAL_WAITING) {
            if (!f15card::render_v6f1(next.direction, next.exit_number, s->surface) ||
                !f15card::paint_distance(next.digits, next.unit, s->surface))
                return clear_candidate(s, F15_VISUAL_ERROR);
            s->status = F15_VISUAL_READY;
        }
        s->expires_ms = displayed + F15_VISUAL_AGE_MS;
        return current(*s);
    } catch (...) {
        return clear_candidate(s, F15_VISUAL_ERROR);
    }
}
