/* Original, deterministic line drawings for the offline tests. */
#ifndef INSTRUCTION_DRAWING_H
#define INSTRUCTION_DRAWING_H
#include "f15_instruction_reader.h"
#include <string.h>

typedef struct {
    uint8_t *base;
    uint32_t stride;
    int x, y, step;
} instruction_pen;

static inline void instruction_point(instruction_pen p, int x, int y) {
    p.base[(p.y + y) * p.stride + p.x + p.step * x] = 247;
}

/* Move a round pen along the straight segments between pairs of points. */
static inline void instruction_path(instruction_pen p, int radius, const signed char *xy) {
    int a, b;
    for (; xy[2] >= 0; xy += 2) {
        int dx = xy[2] - xy[0], dy = xy[3] - xy[1];
        int n = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        int i;
        if (!n) n = 1;
        for (i = 0; i <= n; ++i) {
            int x = (n * xy[0] + i * dx + n / 2) / n;
            int y = (n * xy[1] + i * dy + n / 2) / n;
            for (b = -radius; b <= radius; ++b)
                for (a = -radius; a <= radius; ++a)
                    if (a*a + b*b <= radius*radius + 1) instruction_point(p, x+a, y+b);
        }
    }
}

static inline void instruction_symbol(instruction_pen p, uint32_t direction) {
    static const signed char bend[] = {13,14, 28,14, 33,15, 36,18, 37,23, 37,45, -1};
    static const signed char hook[] = {11,31, 11,16, 12,11, 15,7, 19,5, 23,4,
                                       27,5, 31,7, 34,11, 35,16, 35,44, -1};
    int u = direction == F15_MANEUVER_UTURN_LEFT || direction == F15_MANEUVER_UTURN_RIGHT;
    int x, y;
    if (!u && direction != F15_MANEUVER_LEFT && direction != F15_MANEUVER_RIGHT) return;
    if (direction == F15_MANEUVER_RIGHT || direction == F15_MANEUVER_UTURN_RIGHT) {
        p.x += u ? 39 : 41;
        p.step = -1;
    }
    instruction_path(p, 4, u ? hook : bend);
    if (u) {
        for (x = 0; x <= 22; ++x)
            for (y = 29; y <= 44 - (x > 11 ? x-11 : 11-x)*15/11; ++y)
                instruction_point(p, x, y);
    } else {
        for (x = 0; x <= 17; ++x)
            for (y = 14 - 14*x/17; y <= 14 + 14*x/17; ++y)
                instruction_point(p, x, y);
    }
}

static inline void instruction_digit(instruction_pen p, unsigned digit) {
    static const signed char paths[10][43] = {
        {10,2, 6,3, 3,7, 2,12, 2,15, 3,20, 6,23, 10,24, 14,23, 17,20, 18,15,
         18,11, 17,7, 14,3, 10,2, -1},
        {2,7, 9,2, 9,24, -1},
        {2,7, 5,3, 9,2, 13,3, 16,6, 16,10, 14,13, 2,24, 16,24, -1},
        {2,6, 5,3, 10,2, 14,3, 16,6, 16,9, 14,12, 9,13, 14,13, 17,16, 17,20,
         14,23, 10,24, 5,23, 2,20, -1},
        {14,24, 14,2, 13,2, 2,17, 18,17, -1},
        {15,2, 4,2, 3,12, 8,10, 12,10, 16,13, 17,16, 16,21, 13,23, 9,24, 5,23, 2,20, -1},
        {16,5, 13,3, 10,2, 6,3, 3,7, 2,13, 3,19, 6,23, 10,24, 14,23, 17,20,
         18,16, 16,13, 12,11, 8,11, 3,14, -1},
        {2,2, 16,2, 6,24, -1},
        {10,13, 5,11, 3,8, 4,5, 7,3, 10,2, 14,3, 17,6, 17,9, 15,11, 10,13, 5,14,
         2,17, 2,20, 5,23, 10,24, 15,23, 18,20, 18,17, 15,14, 10,13, -1},
        {4,21, 7,23, 10,24, 14,23, 17,19, 18,13, 17,7, 14,3, 10,2, 6,3, 3,6, 2,10,
         4,13, 8,15, 12,15, 17,12, -1}
    };
    if (digit == 1) p.x += 4;
    instruction_path(p, 2, paths[digit]);
}

static inline void instruction_metres(instruction_pen p) {
    static const signed char left[] = {2,2, 2,17, 2,8, 4,4, 8,2, 11,3, 14,6, 14,17, -1};
    static const signed char right[] = {14,8, 16,4, 20,2, 23,3, 26,6, 26,17, -1};
    instruction_path(p, 2, left);
    instruction_path(p, 2, right);
}

static inline void instruction_label(instruction_pen p, uint32_t metres) {
    uint32_t divider = 1;
    while (metres / divider >= 10) divider *= 10;
    do {
        instruction_digit(p, metres / divider % 10);
        p.x += 24;
        divider /= 10;
    } while (divider);
    p.x += 8;
    p.y += 7;
    instruction_metres(p);
}

static inline void instruction_black(uint8_t *luma, uint32_t stride,
        uint32_t direction, uint32_t metres, int top, int x, int y) {
    instruction_pen p = {luma, stride, 36, top, 1};
    memset(luma, 0, (size_t)stride * F15_INSTRUCTION_HEIGHT);
    instruction_symbol(p, direction);
    p.x = x;
    p.y = y;
    instruction_label(p, metres);
}

static inline void instruction_draw(uint8_t *luma, uint32_t stride,
                                    uint32_t direction, uint32_t metres) {
    instruction_pen p = {luma, stride, 36, 54, 1};
    memset(luma, 37, (size_t)stride * F15_INSTRUCTION_HEIGHT);
    instruction_symbol(p, direction);
    p.x = 104;
    p.y = 66;
    instruction_label(p, metres);
}
#endif
