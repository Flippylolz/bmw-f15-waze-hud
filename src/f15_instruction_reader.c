#include "f15_instruction_reader.h"

/* Inspect the first instruction only. The lower text, progress bar and
   any following maneuver are not inputs to recognition. */
typedef struct {
    const uint8_t *y;
    uint32_t stride;
} plane;

typedef struct {
    int x, y, w, h;
} box;

static int within(int n, int lo, int hi) {
    return n >= lo && n <= hi;
}

static int sample(plane p, int x, int y) {
    return p.y[y * p.stride + x];
}

static int ink(plane p, int x, int y) {
    return sample(p, x, y) >= 136;
}

typedef struct {
    int baseline, first_x;
    int icon_top_min, icon_top_max, icon_end;
    int dark_min, dark_max;
} placement;

/* The black card centers the icon beside two lines of text. Select by
   icon alone. Retrying another placement after a failed digit would
   make the combined first-digit window wide enough to hide a numeral. */
static const placement regular = {92, 100, 47, 60, 115, 23, 64};
static const placement compact = {60, 100, 15, 28,  83, 23, 64};
static const placement centered = {60, 92, 40, 46, 98, 0, 24};

static const placement *locate(plane p) {
    int x, y;
    for (y = 12; y <= centered.icon_top_max; ++y)
        for (x = 30; x < 88; ++x)
            if (ink(p, x, y))
                return y >= centered.icon_top_min ? &centered : &compact;
    return &regular;
}

/* Find disjoint spans of columns, retaining every mark. In particular,
   never skip over a speck that might be a punctuation mark or another
   letter of a unit. The icon is taller than the text. */
static int split(plane p, box items[6], const placement *row) {
    int x, y, n = 0, in_span = 0, unusual = 0;
    uint8_t midtone[F15_INSTRUCTION_HEIGHT] = {0};
    for (x = 0; x < 300; ++x) {
        int bottom = x < 90 ? row->icon_end : row->baseline + 6;
        int first = bottom, last = -1, depth = 0;
        for (y = 0; y < bottom; ++y) {
            int value = sample(p, x, y);
            /* A fading label can superimpose strokes of two distances.
               Allow thin antialiased edges, reject solid midtone patches. */
            depth = within(value, 80, 203) ? depth + 1 : 0;
            midtone[y] = depth >= 3 ? (uint8_t)(midtone[y] + 1) : 0;
            if (midtone[y] >= 3) return 0;
            if (value >= 136) {
                if (y < first) first = y;
                last = y;
            } else if (!within(value, row->dark_min, row->dark_max)) ++unusual;
        }
        if (last == -1) {
            in_span = 0;
        } else {
            box *b;
            if (!in_span) {
                if (n == 6) return 0;
                b = &items[n++];
                b->x = x;
                b->y = first;
                b->h = last - first + 1;
                in_span = 1;
            }
            b = &items[n-1];
            b->w = x - b->x + 1;
            if (first < b->y) {
                b->h += b->y - first;
                b->y = first;
            }
            if (last >= b->y + b->h) b->h = last - b->y + 1;
        }
    }
    /* Allow thin antialiasing and small compression errors. */
    return unusual <= 750 ? n : 0;
}

/* Four times the Euler characteristic of an 8-connected white shape.
   Each 2x2 neighbourhood contributes an outside corner (+1), an inside
   corner (-1), two inside corners on a diagonal (-2), or zero. Scan an
   extra border on every side. All boxes passed here lie within the view. */
static int topology(plane p, box b) {
    static const signed char corner[] = {
        0, 1, 1, 0, 1, 0, -2, -1, 1, -2, 0, -1, 0, -1, -1, 0
    };
    int x, y, sum = 0;
    for (y = b.y; y <= b.y + b.h; ++y) {
        int bits = 0;
        for (x = b.x; x <= b.x + b.w; ++x) {
            bits = ((bits & 3) << 2) | (ink(p, x, y-1) << 1) | ink(p, x, y);
            sum += corner[bits];
        }
    }
    return sum;
}

/* Test occupied and clear regions relative to the measured bounding box.
   The same tests apply to the horizontally reflected shape. */
typedef struct {
    uint8_t x0, x1, y0, y1, least, most;
} probe;

/* Compare floor(100*count/area) to [least, most] without a runtime
   divide. The upper bound is exclusive at most+1. A zero-area probe
   therefore fails, too. The box checks below limit count <= area <=
   50*56 and most <= 100, so every product fits in a 32-bit int. */
static int compare_ink(int count, int area, int least, int most) {
    if (100*count < least*area) return -1;
    if (100*count >= (most+1)*area) return 1;
    return 0;
}

static int pattern(plane p, box b, int flip, const probe *rule) {
    for (; rule->x1; ++rule) {
        int l = rule->x0*b.w/100, r = rule->x1*b.w/100;
        int t = rule->y0*b.h/100, d = rule->y1*b.h/100;
        int x, y, count = 0;
        for (y = t; y < d; ++y)
            for (x = l; x < r; ++x)
                count += ink(p, b.x + (flip ? b.w-1-x : x), b.y + y);
        if (compare_ink(count, (r-l)*(d-t), rule->least, rule->most)) return 0;
    }
    return 1;
}

/* At the same columns the arrowhead must extend above AND below
   the straight arm. The top of a damaged U can otherwise look like
   the arm of an ordinary turn pointing in the opposite direction. */
static int both_wings(plane p, box b, int flip) {
    int x, y, top = b.h, bottom = 0, count = 0;
    /* A notch at a single column must not manufacture a wing. Use
       the full height of the arm across the band beyond the head. */
    for (x = b.w*45/100; x < b.w*60/100; ++x) {
        int col = b.x + (flip ? b.w-1-x : x), thickness = 0;
        for (y = 0; y < b.h; ++y) {
            if (!ink(p, col, b.y+y)) continue;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
            ++thickness;
        }
        if (thickness < 3) return 0;
    }
    /* A broad notch can truncate a U's arm across that whole band.
       Both wings also have to protrude beyond the outermost tip. */
    for (y = 0; y < b.h; ++y) {
        if (!ink(p, b.x + (flip ? b.w-1 : 0), b.y+y)) continue;
        if (y < top) top = y;
        if (y > bottom) bottom = y;
    }
    for (x = 0; x < b.w/2; ++x) {
        int col = b.x + (flip ? b.w-1-x : x);
        int above = 0, below = 0;
        for (y = 0; y < top-1; ++y) above |= ink(p, col, b.y+y);
        for (y = bottom+2; y < b.h; ++y) below |= ink(p, col, b.y+y);
        count += above & below;
    }
    return count >= 3;
}

static int symbol(plane p, box b, const placement *row) {
    static const probe bend[] = {
        /* Front point, two wings, horizontal arm and vertical stem. */
        {0,10,14,42,10,100}, {20,52,0,16,6,100}, {15,52,28,58,8,100},
        {37,69,16,42,26,100}, {69,100,31,59,25,100},
        {71,100,56,80,30,100}, {71,100,81,98,25,100},
        {0,15,0,13,0,10}, {59,100,0,13,0,12},
        {0,60,66,100,0,3}, {0,14,48,100,0,5}, {0,0,0,0,0,0}
    };
    static const probe hook[] = {
        /* Top arc, separated legs, widening head and downward point. */
        {35,81,0,18,22,100}, {12,47,19,41,20,100}, {70,100,20,43,20,100},
        {14,48,38,57,25,100}, {72,100,49,73,30,100},
        {0,12,48,80,5,100}, {43,63,48,80,6,100}, {16,52,70,89,13,100},
        {73,100,81,98,24,100}, {0,13,0,37,0,12},
        {48,68,31,50,0,9}, {0,13,86,100,0,8}, {0,0,0,0,0,0}
    };
    /* A second centered U-turn has a short, inward-curving entry.
       Demand ink at its inward tip. A missing straight leg alone
       must never qualify. Check both wings and the downward point. */
    static const probe curved_entry[] = {
        {36,80,0,16,30,100}, {9,50,18,42,19,100}, {76,100,20,43,32,100},
        {17,40,44,69,41,100}, {93,100,30,40,50,100}, {66,78,30,40,0,0},
        {67,78,52,60,8,90}, {93,100,52,60,0,0},
        {0,11,71,82,18,100}, {42,55,71,82,18,100}, {18,36,89,100,27,100},
        {0,12,0,65,0,0}, {44,66,33,66,0,0}, {59,100,64,100,0,0},
        {0,12,92,100,0,0}, {42,58,92,100,0,0}, {0,0,0,0,0,0}
    };
    int flip, matches = 0, candidate = 0;
    if (!within(b.x, 30, 43) || !within(b.y, row->icon_top_min, row->icon_top_max) ||
        !within(b.w, 34, 50) || !within(b.h, 40, 56) || topology(p, b) != 4) return 0;
    if (row == &centered && (!within(b.h, 45, 52) || !within(b.y + b.h, 87, 96)))
        return 0;
    for (flip = 0; flip < 2; ++flip) {
        if (pattern(p, b, flip, bend) && both_wings(p, b, flip)) {
            candidate = flip ? F15_MANEUVER_RIGHT : F15_MANEUVER_LEFT;
            ++matches;
        }
        if (pattern(p, b, flip, hook) ||
            (row == &centered && pattern(p, b, flip, curved_entry))) {
            candidate = flip ? F15_MANEUVER_UTURN_RIGHT : F15_MANEUVER_UTURN_LEFT;
            ++matches;
        }
    }
    return matches == 1 ? candidate : 0;
}

/* The unit has two shoulders and three distinct legs. An extra token
   after the m, a tall letter before it, or a joined km must all fail. */
static int metres(plane p, box b) {
    static const probe shoulders[] = {
        {15,38,0,28,24,100}, {58,85,0,28,24,100},
        {0,19,45,95,33,100}, {41,60,45,95,33,100}, {81,100,45,95,33,100},
        {21,37,50,100,0,20}, {63,79,50,100,0,20}, {0,0,0,0,0,0}
    };
    int x, y;
    if (!within(b.w, 21, 34) || !within(b.h, 16, 23) || topology(p, b) != 4 ||
        !pattern(p, b, 0, shoulders)) return 0;
    for (y = b.y + b.h/2; y < b.y + b.h-1; ++y) {
        int runs = 0, prev = 0;
        for (x = b.x; x < b.x+b.w; ++x) {
            int now = ink(p, x, y);
            runs += now > prev;
            prev = now;
        }
        if (runs != 3) return 0;
    }
    return 1;
}

/* For each digit, constrain the topology and selected regions on a 5 by 7
   grid. '#' requires a stroke, '.' a gap and spaces are unconstrained.
   Do not guess the closest match when no set of conditions holds. */
static int digit(plane p, box b, const placement *row) {
    static const probe outer_arm[] = {
        {0,8,10,37,8,100}, {0,0,0,0,0,0}
    };
    /* If the upper arm stops short, require the centered 20 by 26
       form's narrow waist and the full outer curve of the lower bowl. */
    static const probe inset_arm[] = {
        {0,16,10,37,8,100}, {0,50,42,46,0,0},
        {60,81,42,46,75,100}, {81,86,42,46,75,100},
        {96,100,66,70,75,100}, {70,80,70,85,90,100}, {0,0,0,0,0,0}
    };
    /* Inline the probes, including a zero sentinel, so every rule stays
       read-only without any loader relocations. */
    static const struct {
        int narrow, low, high;
        char regions[36];
        probe detail[6];
    } rules[] = {
        {0, 0, 0, " ### " "#   #" "# . #" "# . #" "# . #" "#   #" " ### ",
         {{0,12,39,61,72,100}, {88,100,39,61,72,100}, {0,0,0,0,0,0}}},
        {1, 4, 4, "   ##" "## ##" "   ##" ".. ##" ".. ##" ".. ##" ".. ##",
         {{0,0,0,0,0,0}}},
        {0, 4, 4, " ### " "#   #" "  . #" ".  # " ". #  " " #   " "#####",
         {{78,100,61,75,0,18}, {0,100,92,100,70,100}, {0,0,0,0,0,0}}},
        /* A partly covered 8 can resemble a 3. Require both the
           opening down to the lower arm and the middle bar. */
        {0, 4, 4, " ### " "#   #" "  . #" ". ## " " .  #" "#   #" " ### ",
         {{0,12,66,81,8,100}, {90,100,41,53,0,23},
           {25,44,39,58,8,100}, {42,67,44,55,65,100},
           {0,39,34,68,0,0},
           {0,0,0,0,0,0}}},
        {0, 0, 4, ".  # " ".  # " "   # " " # # " "#### " "   # " ".. # ",
         {{0,0,0,0,0,0}}},
        {0, 4, 4, " ### " " #   " "#   ." " ### " " .  #" "#   #" " ### ",
         {{23,39,0,7,70,100}, {0,0,0,0,0,0}}},
        {0, 0, 0, " ### " "#    " "#   ." "###  " "# . #" "#   #" " ### ",
         {{0,12,39,61,72,100}, {0,0,0,0,0,0}}},
        {0, 4, 4, "#####" "    #" ".. # " "..   " ".   ." ". # ." ".# ..",
         {{0,0,0,0,0,0}}},
        /* A 3 over an 8 can leave two holes. Require the lower
           opening to be mostly clear. */
        {0,-4,-4, " ### " "#   #" "#   #" " ### " "#   #" "#   #" " ### ",
         {{20,80,65,85,0,32}, {0,0,0,0,0,0}}},
        {0, 0, 0, " ### " "#   #" "# . #" "  ###" ".   #" "    #" " ### ",
         {{88,100,39,61,72,100}, {0,0,0,0,0,0}}}
    };
    int shape, i, j, matches = 0, candidate = -1;
    signed char cells[35];
    if (!within(b.w, 11, 24) || !within(b.h, 23, 31)) return -1;
    shape = topology(p, b);
    for (j = 0; j < 35; ++j) {
        int x, y, l = j%5*b.w/5, r = (j%5+1)*b.w/5;
        int t = j/5*b.h/7, d = (j/5+1)*b.h/7;
        int count = 0;
        for (y = t; y < d; ++y)
            for (x = l; x < r; ++x)
                count += ink(p, b.x+x, b.y+y);
        /* 23 through 28 percent can satisfy either a stroke or a gap. */
        cells[j] = (signed char)compare_ink(count, (r-l)*(d-t), 23, 28);
    }
    for (i = 0; i < 10; ++i) {
        if (rules[i].narrow != (b.w*100 < b.h*54)) continue;
        if (!within(shape, rules[i].low, rules[i].high)) continue;
        for (j = 0; j < 35; ++j) {
            int c = rules[i].regions[j];
            if (c == '#' && cells[j] < 0) break;
            if (c == '.' && cells[j] > 0) break;
        }
        if (j != 35 || !pattern(p, b, 0, rules[i].detail)) continue;
        if (i == 3 && !pattern(p, b, 0, outer_arm) &&
            (row != &centered || b.w != 20 || b.h != 26 ||
             !pattern(p, b, 0, inset_arm))) continue;
        candidate = i;
        ++matches;
    }
    return matches == 1 ? candidate : -1;
}

int f15_instruction_read(const uint8_t *luma, size_t size, uint32_t stride,
                         uint32_t *direction, uint32_t *distance_m) {
    plane p = {luma, stride};
    box items[6];
    const placement *row;
    int i, n, turn, end, value = 0;
    if (direction) *direction = 0;
    if (distance_m) *distance_m = 0;
    if (!direction || !distance_m || direction == distance_m || !luma ||
        !size || size != f15_instruction_size(stride)) return 0;
    row = locate(p);
    n = split(p, items, row);
    if (n < 3) return 0;
    turn = symbol(p, items[0], row);
    /* A full numeral must not fit in the slack of any accepted row.
       An 11 px numeral and a separating column move the first glyph
       at least 12 px. A missing middle one leaves >=13 px between
       digits. A missing last one leaves >=18 px before the unit.
       This only covers erasure from a supported, fixed layout. */
    if (!turn || !within(items[1].x - row->first_x, 0, items[1].w <= 13 ? 11 : 9)) return 0;
    end = items[1].y + items[1].h;
    if (!within(end - row->baseline, -4, 5)) return 0;
    for (i = 1; i < n; ++i) {
        box b = items[i];
        int gap = b.x - items[i-1].x - items[i-1].w;
        if (!within(b.y+b.h-end, -2, 2)) return 0;
        if (i == n-1) {
            if (!within(gap, 6, 17) || !metres(p, b)) return 0;
        } else {
            int d = digit(p, b, row);
            if (d < 0 || (i == 1 && d == 0)) return 0;
            if (i > 1 && (gap > 12 || !within(b.h-items[1].h, -2, 2))) return 0;
            value = 10*value + d;
        }
    }
    if (value > 1500) return 0;
    *direction = (uint32_t)turn;
    *distance_m = (uint32_t)value;
    return 1;
}
