// Private values shared by the visible reader and explicit turn source.
#ifndef F15_TURN_HPP
#define F15_TURN_HPP
#include "f15_card.h"

namespace f15card {
struct Reading {
    int direction, exit_number, unit, distance_m, layout;
    char digits[6];
};

// The renderer is supplied at link time. No host routing, permissions
// or transport decisions belong to it.
bool draw_turn(const Reading &next, uint8_t *surface);

inline f15_provider_result event(uint32_t code, bool clear = false) {
    f15_provider_result result = {};
    result.display.event = code;
    result.display.clear = clear;
    return result;
}

f15_provider_result confirm(f15_card &s, const Reading &next, bool same_step,
                            f15_provider_result result);
}

#endif
