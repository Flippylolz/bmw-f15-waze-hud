// Host-only conversion of a fresh capability and bitmap readback.
// No service calls. The host verifies the fitted profile and supplies
// an independent epoch for the authorized layout, including after wake.
// This only populates watch.target. Capabilities cannot establish
// watch.bmw, including the two individual picture measurements and the
// actual speed and sign reservations.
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
    // The nominal bitmap displaces guidance only. Check both directions
    // of the sharing relation. An absent side area cannot claim the map.
    const auto& hud = caps.display[CHS_DISPLAY_HUD];
    const auto& map = hud.area[CHS_AREA_MAP];
    const auto& guide = hud.area[CHS_AREA_GUIDANCE];
    const auto& side = hud.area[CHS_AREA_SIDE];
    if (hud.installed != 1 || hud.allowed != 1 || hud.available != 1 || hud.either_or ||
        bitmap.supported != 1 || bitmap.replaces != 1 || bitmap.transparency != 1 ||
        bitmap.x_min > 0 || bitmap.y_min > 0 || bitmap.x_max < 0 || bitmap.y_max < 0)
        return {};
    if (map.owner[0] || guide.owner[0] || side.owner[0] || side.owner_level != 255 ||
        side.installed || side.allowed || side.available || side.shares) return {};
    if (map.installed != CHS_KIND_BITMAP || map.allowed != CHS_KIND_BITMAP ||
        map.available != CHS_KIND_BITMAP || guide.installed != CHS_KIND_DRAWING ||
        guide.allowed != CHS_KIND_DRAWING || guide.available != CHS_KIND_DRAWING)
        return {};
    if (bitmap.nominal_covers != (1u << CHS_AREA_GUIDANCE) ||
        map.shares != (1u << CHS_AREA_GUIDANCE) ||
        guide.shares != (1u << CHS_AREA_MAP)) return {};
    return {verified_layout, F15_BG_6WA_HUD, bitmap.nominal.w, bitmap.nominal.h,
            bitmap.nominal.x, bitmap.nominal.y};
}
}  // namespace f15
