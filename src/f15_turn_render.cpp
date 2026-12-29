// Portable renderer for paired, explicit turns. Link in place of f15_card.cpp.
// The host checks the entire atlas and every complete picture independently.
#include "f15_turn.hpp"
#include "f15_turn_rows.hpp"
#include <string.h>
#ifdef F15_FREESTANDING
#include "f15_metric.hpp"
#else
#include "f15_card_distance.hpp"
#endif

namespace {
// The checked-in runs and shared lettering require this exact stride.
typedef char SurfaceSizeCheck[F15_READ_WIDTH == 286 && F15_READ_HEIGHT == 150 ? 1 : -1];

template <size_t N>
void paint_symbol(uint8_t *surface, const f15card::artwork::Band (&bands)[N], bool mirror) {
    for (size_t i = 0; i < N; ++i) {
        const f15card::artwork::Band &b = bands[i];
        memset(surface + 4 * (F15_READ_WIDTH * b.row + b.x(mirror)),
                    255, 4 * (b.end - b.start));
    }
}
}

bool f15card::draw_turn(const Reading &next, uint8_t *surface) {
    if (!surface || next.unit != artwork::Metres || next.exit_number) return false;
    memset(surface, 0, F15_READ_BYTES);
    switch (next.direction) {
    case artwork::Left: case artwork::Right:
        paint_symbol(surface, artwork::turn, next.direction == artwork::Left);
        break;
    case artwork::ReturnLeft: case artwork::ReturnRight:
        paint_symbol(surface, artwork::uturn, next.direction == artwork::ReturnLeft);
        break;
    default:
        return false;
    }
#ifdef F15_FREESTANDING
    return paint_metres(next.digits, surface);
#else
    return paint_distance(next.digits, next.unit, surface);
#endif
}
