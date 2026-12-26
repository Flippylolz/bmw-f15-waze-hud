// Local comparison backend. Pair only with the explicit maneuver owner
// and generated symbols. This fixture has no screen, route input or link.
#include "f15_turn.hpp"
#include "f15_card_distance.hpp"

namespace {
struct Band { unsigned char direction, row, start, end, tone; };
#include "turn_rows.hpp"
}

bool f15card::draw_turn(const Reading &next, uint8_t *surface) {
    if (!surface || next.unit != cp::kombi::U_M || next.exit_number) return false;
    std::memset(surface, 0, F15_READ_BYTES);
    bool drawn = false;
    for (unsigned i = 0; i < sizeof symbol_rows / sizeof *symbol_rows; ++i) {
        const Band &band = symbol_rows[i];
        if (band.direction != next.direction) continue;
        for (unsigned x = band.start; x < band.end; ++x) {
            uint8_t *p = surface + 4 * (286*band.row + x);
            p[0] = p[1] = p[2] = band.tone;
            p[3] = 255;
        }
        drawn = true;
    }
    return drawn && paint_distance(next.digits, next.unit, surface);
}
