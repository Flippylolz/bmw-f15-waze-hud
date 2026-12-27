/* Stateless, offline reader for the separate dark Waze instruction view.
   It cannot establish the source, unit setting, freshness or permission. */
#ifndef F15_INSTRUCTION_READER_H
#define F15_INSTRUCTION_READER_H
#include "f15_card.h"
#ifdef __cplusplus
extern "C" {
#endif

enum {
    F15_INSTRUCTION_WIDTH = 1280, F15_INSTRUCTION_HEIGHT = 200,
    F15_INSTRUCTION_MAX_STRIDE = 65536
};

/* Byte count of the complete luma plane, including final row padding. */
static inline size_t f15_instruction_size(uint32_t stride) {
    if (stride < F15_INSTRUCTION_WIDTH || stride > F15_INSTRUCTION_MAX_STRIDE) return 0;
    return (size_t)stride * F15_INSTRUCTION_HEIGHT;
}

/* Only call for a current, independently confirmed metric source. Supply
   the original full-resolution 8-bit luma plane and two distinct outputs
   outside it. A match returns 1, an F15_MANEUVER_* direction and 1..1500
   whole metres. On rejection return 0 and zero every non-null output.
   Nothing is retained. A pixel match alone never authorizes presentation. */
int f15_instruction_read(const uint8_t *luma, size_t size, uint32_t stride,
                         uint32_t *direction, uint32_t *distance_m);

#ifdef __cplusplus
}
#endif
#endif
