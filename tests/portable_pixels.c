/* Exercise the actual dispatch API with every reviewed direction and distance.
   The native host packs the reviewed BGRA stream in portable_pixels.py. */
#if defined(__linux__) && defined(__arm__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include "provider_layout.h"
#include <dlfcn.h>
#include <unistd.h>
#endif
#define main dispatch_suite
#include "dispatch.c"
#undef main
#include <stdio.h>

enum { DIRECTIONS = 4, DISTANCES = 1500, HALF = F15_READ_WIDTH / 2, MAX_COLUMNS = 8192 };
static uint8_t columns[MAX_COLUMNS][F15_READ_HEIGHT];
static uint16_t halves[DIRECTIONS + DISTANCES][HALF];
static uint8_t expected[F15_READ_BYTES];

static unsigned read16(FILE *stream) {
    const int low = fgetc(stream);
    const int high = fgetc(stream);
    assert(low != EOF && high != EOF);
    return (unsigned)low + 256u * (unsigned)high;
}

static void load(void) {
#if defined(__linux__) && defined(__arm__)
    assert(geteuid() == 65534 && getegid() == 65534);
    void *handle = dlopen("libf15_guidance.so.1", RTLD_NOW | RTLD_NOLOAD);
    assert(handle && dlclose(handle) == 0);
    FILE *stream = fopen("/portable_pixels.bin", "rb");
#else
    FILE *stream = fopen("portable_pixels.bin", "rb");
#endif
    assert(stream);
    const unsigned count = read16(stream);
    assert(count && count <= MAX_COLUMNS);
    assert(fread(columns, sizeof columns[0], count, stream) == count);
    for (unsigned i = 0; i < DIRECTIONS + DISTANCES; ++i) {
        for (unsigned x = 0; x < HALF; ++x) {
            halves[i][x] = read16(stream);
            assert(halves[i][x] < count);
        }
    }
    assert(fgetc(stream) == EOF && !ferror(stream));
    assert(fclose(stream) == 0);
}

static void expand(unsigned page, unsigned start) {
    for (unsigned x = 0; x < HALF; ++x) {
        const uint8_t *column = columns[halves[page][x]];
        for (unsigned y = 0; y < F15_READ_HEIGHT; ++y) {
            uint8_t *p = expected + 4 * (y * F15_READ_WIDTH + start + x);
            p[0] = p[1] = p[2] = column[y];
            p[3] = column[y] ? 255 : 0;
        }
    }
}

static int compare(uint32_t source, int centered, const char *description) {
    const uint32_t directions[DIRECTIONS] = {
        F15_MANEUVER_LEFT, F15_MANEUVER_RIGHT, F15_MANEUVER_UTURN_LEFT, F15_MANEUVER_UTURN_RIGHT
    };
    reset(source);
    assert(f15_dispatch_open(&app, &pilot, &request, &host) && spent);
    for (unsigned i = 0; i < DIRECTIONS; ++i) {
        expand(i, 0);
        for (unsigned m = 1; m <= DISTANCES; ++m) {
            const unsigned step = i * DISTANCES + m;
            const uint64_t base = (step - 1) * 600u;
            observation.watch.display.step = step;
            uint32_t d = directions[i];
            assert(submit(base + 10, d, m, centered, d, m).event == F15_READ_CLEAR);
            if (!submit(base + 310, d, m, centered, d, m).queued) {
                fprintf(stderr, "%s rejected direction %u, %u m\n", description, d, m);
                return 1;
            }
            assert(tick(base + 312).event == F15_READ_READY);
            assert(show(base + 313).event == F15_READ_BITMAP);
            assert(shown.step == step && shown.direction == directions[i] && shown.distance_m == m);
            expand(DIRECTIONS + m - 1, HALF);
            if (memcmp(expected, pixels, sizeof pixels) != 0) {
                fprintf(stderr, "%s BGRA mismatch at direction %u, %u m\n", description, d, m);
                return 1;
            }
        }
    }
    ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
    assert(copies == DIRECTIONS * DISTANCES && shows == copies && retires == copies);
    printf("Dispatch matched all 6000 complete BGRA cards for %s.\n", description);
    return 0;
}

int main(void) {
    load();
    return compare(F15_BG_MANEUVER, 0, "maneuver reports") ||
           compare(F15_BG_INSTRUCTION, 0, "dark instruction images") ||
           compare(F15_BG_INSTRUCTION, 1, "centered black instruction images");
}
