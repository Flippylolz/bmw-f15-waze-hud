// Host-only conversion of a fresh capability and bitmap readback.
// No service calls. The host verifies the fitted profile and supplies
// an independent epoch for the authorized layout, including after wake.
#pragma once
#include "f15_adapter.hpp"
#include "f15_background.h"

namespace f15 {
inline f15_background_target background_target(const struct chs_caps& caps,
        const struct chs_bitmap_info& bitmap, uint32_t probed_generation,
        uint64_t verified_layout, Request mode) {
    if (!verified_layout || !probed_generation || caps.generation != probed_generation)
        return {};
    const Selection choice = negotiate(caps, bitmap, mode, true);
    if (choice.state != State::Ready) return {};
    // The F15 nominal bitmap displaces guidance only. Reject an unknown
    // footprint, extra overlap or a change to the reverse sharing rule.
    const auto& hud = caps.display[CHS_DISPLAY_HUD];
    if (bitmap.nominal_covers != (1u << CHS_AREA_GUIDANCE) ||
        hud.area[CHS_AREA_MAP].shares != (1u << CHS_AREA_GUIDANCE) ||
        hud.area[CHS_AREA_GUIDANCE].shares != (1u << CHS_AREA_MAP)) return {};
    return {verified_layout, F15_BG_6WA_HUD, bitmap.nominal.w, bitmap.nominal.h,
            bitmap.nominal.x, bitmap.nominal.y};
}
}  // namespace f15
