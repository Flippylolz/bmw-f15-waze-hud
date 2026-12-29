/* Exercise only the public C API and original synthetic drawings. */
#undef NDEBUG
#include "instruction_drawing.h"
#include <assert.h>
#include <stdio.h>

enum {
    width = F15_INSTRUCTION_WIDTH, height = F15_INSTRUCTION_HEIGHT,
    bytes = width * height
};
static uint8_t view[F15_INSTRUCTION_MAX_STRIDE * height], prior[bytes];

static void expect(uint32_t stride, uint32_t turn, uint32_t distance) {
    uint32_t d = 99, m = 9999;
    int ok = f15_instruction_read(view, (size_t)stride*height, stride, &d, &m);
    assert(ok == (int)(turn != 0));
    assert(d == turn && m == distance);
}

static void reject(void) {
    expect(width, 0, 0);
}

static void draw(uint32_t distance) {
    instruction_draw(view, width, F15_MANEUVER_LEFT, distance);
}

static void centered(uint32_t turn, uint32_t distance, int top, int x, int y) {
    instruction_black(view, width, turn, distance, top, x, y);
}

static void patch(int x, int y, int w, int h, int color) {
    int row;
    for (row = y; row < y+h; ++row) memset(view + width*row+x, color, w);
}

static void arguments(void) {
    uint32_t d = 99, m = 9999;
    const uint32_t strides[] = {width+17, F15_INSTRUCTION_MAX_STRIDE};
    unsigned i;
    assert(f15_instruction_size(width-1) == 0);
    assert(f15_instruction_size(width) == bytes);
    assert(f15_instruction_size(F15_INSTRUCTION_MAX_STRIDE+1) == 0);
    draw(430);
    assert(!f15_instruction_read(view, bytes, width, NULL, &m) && m == 0);
    assert(!f15_instruction_read(view, bytes, width, &d, NULL) && d == 0);
    d = 99;
    assert(!f15_instruction_read(view, bytes, width, &d, &d) && d == 0);
    assert(!f15_instruction_read(NULL, bytes, width, &d, &m));
    assert(!f15_instruction_read(view, bytes-1, width, &d, &m));
    assert(!f15_instruction_read(view, bytes+1, width, &d, &m));
    assert(!f15_instruction_read(view, bytes-height, width-1, &d, &m));
    assert(!f15_instruction_read(view, 0, 0, &d, &m));
    assert(!f15_instruction_read(view, bytes, UINT32_MAX, &d, &m));
    for (i = 0; i < sizeof strides / sizeof strides[0]; ++i) {
        uint32_t stride = strides[i], row;
        assert(f15_instruction_size(stride) == (size_t)stride*height);
        instruction_draw(view, stride, F15_MANEUVER_UTURN_RIGHT, 1500);
        for (row = 0; row < height; ++row)
            memset(view + row*stride+width, 255, stride-width);
        expect(stride, F15_MANEUVER_UTURN_RIGHT, 1500);
    }
}

static void positive(void) {
    const uint32_t turns[] = {F15_MANEUVER_LEFT, F15_MANEUVER_RIGHT,
                             F15_MANEUVER_UTURN_LEFT, F15_MANEUVER_UTURN_RIGHT};
    unsigned n, m, i;
    for (n = 0; n < sizeof turns / sizeof turns[0]; ++n) {
        for (m = 1; m <= 1500; ++m) {
            centered(turns[n], m, 42, 97, 35);
            expect(width, turns[n], m);
            instruction_draw(view, width, turns[n], m);
            expect(width, turns[n], m);
        }
        /* Compact placement, video range, street and later row. */
        memmove(view, view+32*width, bytes-32*width);
        for (i = 0; i < bytes; ++i) view[i] = view[i] == 37 ? 48 : 235;
        patch(105, 70, 260, 21, 195);
        patch(0, 134, width, 15, 235);
        memcpy(prior, view, bytes);
        expect(width, turns[n], 1500);
        assert(!memcmp(prior, view, bytes));
    }
}

static void centered_layout(void) {
    const uint32_t turn = F15_MANEUVER_RIGHT;
    instruction_pen next = {view, width, 1190, 142, 1};
    int i;
    /* Vary icon and text origins separately. Only the top cue counts. */
    for (int top = 40; top <= 46; ++top)
        for (int x = 95; x <= 100; ++x)
            for (int y = 33; y <= 37; ++y) {
                centered(turn, 40, top, x, y);
                patch(96, 70, 260, 21, 195);
                patch(0, 132, width, 2, 148);
                instruction_symbol(next, F15_MANEUVER_LEFT);
                expect(width, turn, 40);
            }
    patch(0, 0, 300, 66, 0);
    reject();

    /* Video black, bright ink, thin antialiasing and small luma noise. */
    centered(turn, 40, 41, 98, 34);
    for (i = 0; i < bytes-1; ++i) {
        int edge = view[i+1] && !view[i];
        view[i] = view[i] ? 235 : (uint8_t)(edge ? 72 : 12 + i%9);
    }
    memcpy(prior, view, bytes);
    expect(width, turn, 40);
    assert(!memcmp(prior, view, bytes));

    centered(turn, 40, 42, 97, 35);
    for (i = 0; i < bytes; ++i) if (!view[i]) view[i] = 37;
    reject(); /* centered icon on the wrong background */
    centered(turn, 40, 22, 104, 34);
    reject(); /* black background on the old compact geometry */
    centered(turn, 40, 39, 97, 35);
    reject();
    centered(turn, 40, 47, 97, 35);
    reject();
    centered(turn, 40, 42, 104, 35);
    reject(); /* never try the old text origin after a failed read */
    centered(turn, 40, 42, 97, 35);
    patch(30, 86, 58, 12, 0);
    reject(); /* cropped stem */
    centered(turn, 40, 40, 97, 35);
    patch(30, 86, 58, 12, 0);
    reject(); /* plausible height, but the stem ends too high */

    centered(turn, 40, 42, 97, 35);
    patch(119, 58, 1, 4, 247);
    reject(); /* decimal */
    centered(turn, 40, 42, 97, 35);
    patch(186, 42, 4, 4, 247);
    patch(186, 50, 4, 12, 247);
    reject(); /* mi */
    centered(turn, 870, 42, 97, 35);
    patch(97, 43, 9, 9, 0);
    reject(); /* 870 must never become 370 */
    centered(turn, 110, 42, 97, 35);
    memcpy(prior, view, bytes);
    centered(turn, 100, 42, 97, 35);
    for (i = 0; i < bytes; ++i) view[i] = (uint8_t)((view[i]+prior[i])/2);
    reject();
}

static void short_head(void) {
    static const signed char arm[] = {12,9, 27,9, 34,12, 37,19, 37,45, -1};
    instruction_pen p = {view, width, 36, 54, 1};
    int x, y;
    draw(307);
    patch(36, 54, 42, 50, 37);
    instruction_path(p, 4, arm);
    for (x = 0; x <= 15; ++x)
        for (y = 9 - 9*x/15; y <= 9 + 9*x/15; ++y)
            instruction_point(p, x, y);
    expect(width, F15_MANEUVER_LEFT, 307);
    patch(36, 68, 20, 6, 37);
    reject();
    centered(F15_MANEUVER_LEFT, 40, 42, 98, 34);
    patch(58, 52, 1, 9, 0);
    patch(58, 56, 1, 1, 247);
    reject();
    centered(F15_MANEUVER_LEFT, 40, 42, 98, 34);
    patch(36, 45, 1, 12, 247); /* tip extends above the crossbar */
    reject();
}

/* Preserve the original integer percentage at each threshold. Grow
   connected strokes without changing the box or number of holes. */
static void ink_thresholds(void) {
    int n, i;
    for (n = 0; n <= 17; ++n) {
        draw(10);
        patch(53, 82, 1, 5, 247);
        patch(53, 87, 1, n, 247); /* under the lower wing */
        if (100*n/(25*17) <= 3) expect(width, F15_MANEUVER_LEFT, 10);
        else reject();
    }
    for (n = 9; n <= 45; ++n) {
        draw(10);
        patch(65, 94, 13, 10, 37);
        patch(73, 94, 1, 10, 247); /* last stem pixel is outside the probe */
        for (i = 9; i < n; ++i) patch(73+i/9, 94+i%9, 1, 1, 247);
        if (100*n/(13*9) >= 25) expect(width, F15_MANEUVER_LEFT, 10);
        else reject();
    }
    for (n = 0; n <= 12; ++n) {
        draw(10);
        patch(117, 89, 3, 4, 37); /* lower right cell of the 1 */
        for (i = 0; i < n; ++i) patch(117+i%3, 89+i/3, 1, 1, 247);
        if (100*n/12 >= 23) expect(width, F15_MANEUVER_LEFT, 10);
        else reject();
    }
    for (n = 0; n <= 16; ++n) {
        draw(10);
        patch(132, 77, 4, 1, 247); /* extend into the center of the 0 */
        for (i = 0; i < n; ++i) patch(136+i%4, 77+i/4, 1, 1, 247);
        if (100*n/16 <= 28) expect(width, F15_MANEUVER_LEFT, 10);
        else reject();
    }
}

static void invalid_view(void) {
    instruction_pen low = {view, width, 36, 61, 1};
    int i;
    memset(view, 37, bytes);
    reject();
    memset(view, 255, bytes);
    reject();
    instruction_draw(view, width, 0, 360);
    reject();
    draw(1);
    for (i = 0; i < bytes; ++i) if (view[i] == 37) view[i] = 0;
    reject();
    draw(1);
    patch(109, 72, 5, 6, 143); /* midtones in a transition */
    reject();
    draw(99);
    patch(0, 0, 90, 130, 37); /* only the distance */
    reject();
    draw(99);
    patch(100, 0, 200, 130, 37); /* only the turn */
    reject();
    draw(99);
    patch(35, 54, 45, 50, 247); /* solid block */
    reject();
    draw(99);
    patch(25, 68, 15, 4, 247); /* unrecognized location */
    reject();
    draw(99);
    patch(36, 46, 42, 12, 247); /* wrong top */
    reject();
    draw(99);
    patch(30, 0, 60, 115, 37);
    instruction_symbol(low, F15_MANEUVER_LEFT);
    reject(); /* lower than the regular icon band */
    draw(99);
    patch(36, 72, 21, 36, 37); /* missing wing */
    reject();
    draw(99);
    patch(36, 85, 42, 22, 37); /* cropped stem */
    reject();
    draw(99);
    patch(36, 54, 42, 50, 37);
    patch(36, 54, 31, 50, 247); /* narrow mark */
    reject();
    draw(99);
    patch(73, 82, 2, 2, 37); /* damaged stem */
    reject();
}

static void curved_turns(void) {
    /* Draw the curve and tip independently of the reader's probes. */
    static const signed char path[] = {
        10,35, 10,15, 11,11, 15,6, 21,3, 26,3, 31,6,
        34,10, 35,16, 34,20, 30,25, -1
    };
    for (int right = 0; right < 2; ++right) {
        const uint32_t turn = right ? F15_MANEUVER_UTURN_RIGHT : F15_MANEUVER_UTURN_LEFT;
        const instruction_pen p = {view, width, right ? 74 : 36, 42, right ? -1 : 1};
        centered(0, 120, 42, 98, 34);
        instruction_path(p, 3, path);
        for (int y = 34; y <= 46; ++y)
            for (int x = 0; x <= 20; ++x)
                if (12 * (x < 10 ? 10-x : x-10) <= 10 * (46-y))
                    instruction_point(p, x, y);
        expect(width, turn, 120);
        memcpy(prior, view, bytes);
        /* Remove the inward bend, an arrow wing or the tip. */
        for (int i = 0; i < 3; ++i) {
            memcpy(view, prior, bytes);
            if (!i) patch(right ? 39 : 62, 63, 12, 11, 0);
            if (i == 1) patch(right ? 53 : 51, 74, 7, 9, 0);
            if (i == 2) patch(36, 82, 40, 9, 0);
            reject();
        }
        centered(turn, 120, 42, 98, 34);
        patch(right ? 35 : 62, 71, 16, 25, 0); /* clipped straight entry */
        reject();
        /* A widened straight leg can reach inward. It has no curve. */
        for (int stop = 65; stop <= 70; ++stop) {
            centered(turn, 120, 42, 98, 34);
            patch(right ? 36 : 62, 58, 14, 36, 0);
            patch(right ? 36 : 66, 58, 10, stop-58, 247);
            reject();
        }
        /* With one corner covered, the arch and remaining leg
           must not turn into an ordinary arrow in the other direction. */
        for (int cut = 14; cut <= 16; ++cut) {
            centered(turn, 120, 42, 98, 34);
            patch(right ? 36 : 36+cut, 64, 40-cut, 27, 0);
            reject();
        }
        centered(turn, 120, 42, 98, 34);
        patch(right ? 36 : 48, 60, right ? 23 : 29, 31, 0);
        patch(right ? 55 : 51, 42, 4, 6, 0);
        reject();
        centered(turn, 120, 42, 98, 34);
        patch(right ? 36 : 49, 60, 27, 31, 0);
        patch(right ? 54 : 52, 42, 6, 6, 0);
        reject();
    }
}

static void inset_three(int x, int y, int background) {
    static const signed char path[] = {
        3,5, 6,3, 10,2, 14,3, 16,6, 14,7, 13,10, 13,12, 9,13, 14,13,
        17,16, 17,17, 16,18, 16,20, 14,22, 10,23, 5,22, 2,20, -1
    };
    const instruction_pen p = {view, width, x, y, 1};
    patch(x, y, 22, 27, background);
    instruction_path(p, 2, path);
}

static void inset_numbers(void) {
    const uint32_t turn = F15_MANEUVER_RIGHT;
    centered(turn, 1330, 42, 97, 35);
    inset_three(121, 35, 0);
    inset_three(145, 35, 0);
    expect(width, turn, 1330);
    centered(turn, 370, 42, 98, 35);
    inset_three(98, 35, 0);
    expect(width, turn, 370);
    memcpy(prior, view, bytes);
    memcpy(view + 34*width+98, view + 35*width+98, 20); /* taller bowl */
    reject();
    /* Different width, height, missing waist, missing lower curve. */
    const int damage[][4] = {{19,0,1,26}, {0,0,20,1}, {16,10,1,1},
                             {19,17,1,1}, {14,19,1,2}};
    for (unsigned i = 0; i < sizeof damage / sizeof damage[0]; ++i) {
        const int *d = damage[i];
        memcpy(view, prior, bytes);
        patch(98+d[0], 35+d[1], d[2], d[3], 0);
        reject();
    }
    draw(370);
    inset_three(104, 66, 37);
    reject();
    centered(turn, 870, 42, 98, 35);
    expect(width, turn, 870);
    patch(98, 35, 21, 1, 0);
    patch(118, 35, 1, 27, 0);
    reject(); /* clipped top and outer edge leave a crowded lower loop */
    /* Exercise two separate occlusions on an intact 20 by 26 eight. */
    static const signed char eight[] = {
        10,12, 5,11, 3,8, 4,5, 7,3, 10,2, 14,3, 16,6, 16,9, 14,11, 10,12,
        4,12, 2,14, 2,21, 4,23, 15,23, 17,21, 17,14, 15,12, 10,12, -1
    };
    const instruction_pen p = {view, width, 98, 35, 1};
    patch(98, 35, 21, 27, 0);
    instruction_path(p, 2, eight);
    expect(width, turn, 870);
    memcpy(prior, view, bytes);
    for (int first = 5; first <= 9; ++first)
        for (int second = 5; second <= 9; ++second) {
            memcpy(view, prior, bytes);
            patch(98, 42, first, 5, 0);
            patch(98, 47, second, 7, 0);
            reject();
        }
}

static void invalid_label(void) {
    instruction_pen p = {view, width, 104, 66, 1};
    draw(0);
    reject();
    draw(1501);
    reject();
    draw(10000);
    reject();
    draw(UINT32_MAX);
    reject();
    draw(10);
    patch(104, 66, 24, 27, 37);
    instruction_digit(p, 0); /* leading zero */
    reject();
    draw(111);
    patch(124, 89, 3, 4, 247); /* decimal separator */
    reject();
    draw(111);
    patch(100, 66, 24, 27, 37); /* erased first digit */
    reject();
    draw(111);
    patch(128, 66, 24, 27, 37); /* erased middle digit */
    reject();
    draw(111);
    patch(152, 66, 24, 27, 37); /* erased final digit */
    reject();
    draw(12);
    patch(104, 85, 24, 8, 37); /* wrong first baseline */
    reject();
    draw(12);
    patch(128, 85, 24, 8, 37); /* baseline mismatch */
    reject();
    draw(11);
    patch(128, 66, 24, 3, 37); /* height mismatch */
    reject();
    draw(55);
    patch(104, 66, 21, 27, 247); /* unrecognizable first digit */
    reject();
    draw(55);
    patch(104, 66, 21, 6, 37); /* missing top */
    reject();
    draw(55);
    patch(104, 66, 21, 27, 37);
    patch(109, 66, 5, 27, 247); /* plain bar */
    reject();
}

static unsigned erase_each(uint32_t m, int x, int top, int background) {
    unsigned cases = 0;
    for (; m; m /= 10, x += 24) {
        uint8_t saved[27][24];
        for (int y = 0; y < 27; ++y)
            memcpy(saved[y], view + width*(top+y)+x, 24);
        patch(x, top, 24, 27, background);
        reject();
        for (int y = 0; y < 27; ++y)
            memcpy(view + width*(top+y)+x, saved[y], 24);
        ++cases;
    }
    return cases;
}

static void erased_numerals(void) {
    unsigned cases = 0, black_cases = 0;
    for (uint32_t m = 1; m <= 1500; ++m) {
        draw(m);
        cases += erase_each(m, 104, 66, 37);
        centered(F15_MANEUVER_LEFT, m, 42, 97, 35);
        black_cases += erase_each(m, 97, 35, 0);
    }
    assert(cases == 4893 && black_cases == 4893);

    /* Two reduced independent failures. A 140 m row starting too
       far left and its truncated version must both stay blank. */
    instruction_pen p = {view, width, 36, 54, 1};
    memset(view, 37, bytes);
    instruction_symbol(p, F15_MANEUVER_LEFT);
    p.y = 66;
    p.x = 91; instruction_digit(p, 1);
    p.x = 110; instruction_digit(p, 4);
    p.x = 135; instruction_digit(p, 0);
    p.x = 165; p.y = 73; instruction_metres(p);
    reject();
    patch(95, 66, 12, 27, 37);
    reject();

    /* A tightly set 41 m must never become 4 m. */
    patch(90, 66, 110, 30, 37);
    p.y = 66;
    p.x = 103; instruction_digit(p, 4);
    p.x = 122; instruction_digit(p, 1);
    p.x = 144; p.y = 73; instruction_metres(p);
    expect(width, F15_MANEUVER_LEFT, 41);
    patch(126, 66, 12, 27, 37);
    reject();

    /* The second digit would be legal at the older text origin. */
    centered(F15_MANEUVER_LEFT, 40, 42, 105, 35);
    p.x = 88; p.y = 35; instruction_digit(p, 1);
    expect(width, F15_MANEUVER_LEFT, 140);
    patch(92, 35, 12, 27, 0);
    reject();
}

static void invalid_unit(void) {
    static const signed char k[] = {2,2, 2,24, 2,17, 13,9, 4,16, 14,24, -1};
    instruction_pen p = {view, width, 136, 66, 1};
    draw(1);
    patch(136, 73, 29, 20, 37); /* no unit */
    reject();
    draw(1);
    patch(169, 73, 4, 4, 247);
    patch(169, 81, 4, 12, 247); /* mi */
    reject();
    draw(1);
    patch(136, 73, 29, 20, 37);
    instruction_path(p, 2, k);
    p.x = 156;
    p.y = 73;
    instruction_metres(p); /* km */
    reject();
    draw(1);
    patch(136, 73, 29, 5, 37); /* cropped shoulders */
    reject();
    draw(1);
    patch(150, 73, 15, 20, 37); /* n */
    reject();
    draw(1);
    patch(137, 82, 1, 1, 37); /* hole in a leg */
    reject();
    draw(1);
    patch(140, 84, 6, 7, 247); /* thickened leg */
    reject();
    draw(1);
    patch(144, 75, 1, 9, 247); /* extra leg */
    reject();
    centered(F15_MANEUVER_LEFT, 1, 42, 97, 35);
    patch(129, 42, 29, 20, 0);
    reject(); /* missing unit */
    p.x = 129; p.y = 35; instruction_path(p, 2, k);
    p.x = 149; p.y = 42; instruction_metres(p);
    reject(); /* km on black */
}

static void transitions(void) {
    /* A bright union of two distances can resemble 880. Keep the
       clean label, withdraw both aligned and displaced overlays. */
    centered(F15_MANEUVER_RIGHT, 880, 42, 97, 35);
    expect(width, F15_MANEUVER_RIGHT, 880);
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
            const instruction_pen p = {view, width, 97+dx, 35+dy, 1};
            centered(F15_MANEUVER_RIGHT, 380, 42, 97, 35);
            instruction_label(p, 830);
            reject();
        }
    /* Regression masks across the middle of an 8 and the sides of
       curved digits. Allow a correct read or a blank, never a substitution. */
    const int masks[][5] = {
        {8,4,3,7,13}, {8,0,9,5,11}, {8,0,6,7,13}, {8,0,7,7,15},
        {8,0,10,12,12}, {9,0,6,9,11}, {6,0,10,7,9}, {3,0,0,1,22},
        {3,1,5,1,1}, {8,0,8,7,10}, {8,0,12,19,6}, {8,0,9,8,8},
        {8,0,8,8,8}, {8,4,7,3,15}, {8,8,10,4,4}
    };
    unsigned i;
    for (i = 0; i < sizeof masks / sizeof masks[0]; ++i) {
        const int *test = masks[i];
        uint32_t d, m, expected = 10 + test[0];
        draw(expected);
        patch(128+test[1], 66+test[2], test[3], test[4], 37);
        if (f15_instruction_read(view, bytes, width, &d, &m))
            assert(d == F15_MANEUVER_LEFT && m == expected);
        else assert(!d && !m);
    }
    /* A damaged 870 must never turn into 370. An inset upper arm
       relative to the lower arm is also ambiguous. */
    draw(870);
    patch(104, 74, 9, 9, 37);
    reject();
    draw(870);
    patch(105, 75, 8, 10, 37);
    reject();
    draw(370);
    patch(104, 66, 1, 13, 37);
    reject();
    draw(110);
    memcpy(prior, view, bytes);
    draw(100);
    for (i = 0; i < bytes; ++i) view[i] = (uint8_t)((view[i]+prior[i])/2);
    reject();
}

int main(void) {
    arguments();
    positive();
    centered_layout();
    curved_turns();
    inset_numbers();
    short_head();
    ink_thresholds();
    invalid_view();
    invalid_label();
    erased_numerals();
    invalid_unit();
    transitions();
    puts("Instruction reader passed 12,000 turns and distances, 9,786 numeral erasures, three layouts and negative controls.");
    return 0;
}
