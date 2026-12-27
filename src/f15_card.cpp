// Visible center-screen guidance. No acquisition or vehicle transport.
#include "f15_card_private.h"
#include "f15_read_banner.hpp"
#include "f15_v6f1.hpp"
#include "f15_card_distance.hpp"
#include <cstring>

using f15card::event;

// Keep the standalone C++98 renderer independent of the vendor formatting
// helpers. A change to the original vocabulary must fail this host build.
namespace f15card {
static_assert(artwork::Left == cp::kombi::DIR_LEFT && artwork::Right == cp::kombi::DIR_RIGHT &&
              artwork::ReturnLeft == cp::kombi::DIR_UTURN_LEFT &&
              artwork::ReturnRight == cp::kombi::DIR_UTURN_RIGHT, "Check turn artwork indices");
static_assert(artwork::Metres == cp::kombi::U_M && artwork::Kilometres == cp::kombi::U_KM &&
              artwork::Miles == cp::kombi::U_MI && artwork::Yards == cp::kombi::U_YD &&
              artwork::Feet == cp::kombi::U_FT, "Check distance artwork indices");
}

bool f15card::draw_turn(const Reading &next, uint8_t *surface) {
    return render_v6f1(next.direction, next.exit_number, surface) &&
           paint_distance(next.digits, next.unit, surface);
}

namespace {
bool valid(const f15_card &s, uint64_t now, const f15_card_frame &f, size_t size) {
    return f15_card_advances(&s, &f) && f.route_ms <= f.captured_ms &&
           f.captured_ms <= now && f15_rx_fresh(now, f.route_ms) &&
           f.route_ms <= UINT64_MAX - F15_RX_MAX_AGE_MS &&
           f.width == F15_CARD_WIDTH && f.height == F15_CARD_HEIGHT &&
           f.stride >= F15_CARD_STRIDE && f.stride <= F15_CARD_MAX_STRIDE &&
           size == size_t(f.stride) * f.height;
}

f15_provider_result observe(f15_card &s, const f15_card_frame &f, const uint8_t *pixels,
                            f15_provider_result result) {
    s.route_ms = f.route_ms;
    s.captured_ms = f.captured_ms;
    f15card::Reading next = {};
    if (!f15card::read_banner(pixels, int(f.width), int(f.height), int(f.stride), next) ||
        (s.units && !f15card::matches_unit(next.unit, s.units == F15_CARD_METRIC))) {
        f15_forget_card(&s);
        return event(F15_READ_CLEAR, true);
    }
    return f15card::confirm(s, next, true, result);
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
