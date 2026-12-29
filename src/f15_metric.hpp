// Freestanding C++98. The host generates every span from the reference font.
#ifndef F15_METRIC_HPP
#define F15_METRIC_HPP

namespace f15card {
namespace metric_detail {
#include "f15_metric_data.h"

// Each span starts with a little-endian pixel offset in the 286 x 150 card.
// Intensity zero ends a span. Only full white carries a repeat count.
static inline void paint_glyph(unsigned id, unsigned char *bgra) {
    const unsigned char *p = spans + offsets[id];
    const unsigned char *end = spans + offsets[id + 1];
    while (p < end) {
        unsigned char *out = bgra + 4u * (p[0] + 256u * p[1]);
        p += 2;
        while (*p) {
            const unsigned char tone = *p++;
            unsigned count = tone == 255 ? *p++ : 1;
            do {
                out[0] = out[1] = out[2] = tone;
                out[3] = 255;
                out += 4;
            } while (--count);
        }
        ++p;
    }
}
} // namespace metric_detail

// The caller blanks the distance area. Reject malformed or out-of-range
// labels before touching the surface, even if a prefix would be valid.
static inline bool paint_metres(const char *digits, unsigned char *bgra) {
    if (!digits || !bgra || !*digits || *digits == '0') return false;
    unsigned metres = 0, length = 0;
    while (digits[length]) {
        const unsigned digit = static_cast<unsigned>(digits[length] - '0');
        if (length == 4 || digit > 9) return false;
        metres = 10 * metres + digit;
        ++length;
    }
    if (metres > 1500) return false;

    const unsigned char *ids = metric_detail::labels + 4 * (metres - 1);
    for (unsigned i = 0; i < length; ++i)
        metric_detail::paint_glyph(ids[i], bgra);
    metric_detail::paint_glyph(0, bgra); // Shared metres suffix.
    return true;
}
} // namespace f15card
#endif
