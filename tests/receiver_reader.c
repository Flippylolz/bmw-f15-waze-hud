/* Compile as either C99 or C++98 against the same C reader. */
#include "f15_receiver_reader.h"
/* The optimized ARM test toolchain defines NDEBUG. Every assertion in
   this standalone test must execute, including in an optimized build. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { HEADER = 15, PACKET = HEADER + F15_READ_BYTES };
static f15_read_state state;
static const uint8_t zero[sizeof state] = { 0 };
static uint8_t first[PACKET], second[PACKET + 6];

static void build(uint8_t *p, uint64_t deadline, unsigned seed) {
    size_t i;
    memcpy(p, "bitmap\n", 7);
    for (i = 0; i < 8; ++i) p[7 + i] = (uint8_t)(deadline >> (56 - i * 8));
    for (i = HEADER; i < PACKET; ++i) p[i] = (uint8_t)(i + seed);
    memcpy(p + HEADER + 512, "\0end\nclear\n", 11); /* binary, never a command */
}

static f15_read_result line(uint64_t ms, const char *word, uint32_t event) {
    f15_read_result r = f15_read_next(&state, ms, (const uint8_t *)word, strlen(word));
    assert(r.event == event && r.consumed == strlen(word));
    return r;
}

static void ready(unsigned mode) {
    assert(f15_read_open(&state, mode));
    if (mode & 1) line(100, "plan normal\n", F15_READ_PLAN_NORMAL);
    else line(100, "plan full\n", F15_READ_PLAN_FULL);
    line(100, "ready\n", F15_READ_READY);
}

static void empty(f15_read_result r, uint32_t event) {
    assert(r.event == event && r.clear && !r.bgra && !r.expires_ms);
    assert(!memcmp(state.surface, zero, sizeof state.surface));
    if (f15_read_terminal(event)) assert(!memcmp(&state, zero, sizeof state));
}

static void picture(f15_read_result r, const uint8_t *p, uint64_t end) {
    assert(r.bgra && r.expires_ms == end && !memcmp(r.bgra, p + HEADER, F15_READ_BYTES));
}

static void splits(void) {
    size_t i;
    f15_read_result r;
    const char intro[] = "plan full\nready\nkeyframe\n";
    assert(f15_read_open(&state, 4));
    r = f15_read_next(&state, 100, (const uint8_t *)intro, sizeof intro - 1);
    assert(r.consumed == 10 && r.event == F15_READ_PLAN_FULL);
    r = f15_read_next(&state, 100, (const uint8_t *)intro + 10, sizeof intro - 11);
    assert(r.consumed == 6 && r.event == F15_READ_READY);
    line(100, intro + 16, F15_READ_KEYFRAME);
    build(first, 1300, 7);
    for (i = 0; i < PACKET; ++i) {
        r = f15_read_next(&state, 100, first + i, 1);
        assert(r.consumed == 1 && !r.clear);
        if (i + 1 < PACKET) assert(!r.bgra && !r.expires_ms && r.event == F15_READ_NONE);
    }
    assert(r.event == F15_READ_BITMAP);
    picture(r, first, 1300);
    /* A second valid picture can share the same observation deadline. */
    build(second, 1300, 29);
    memcpy(second + PACKET, "clear\n", 6);
    r = f15_read_next(&state, 105, second, PACKET - 1);
    assert(r.event == F15_READ_NONE && r.consumed == PACKET - 1);
    picture(r, first, 1300);
    r = f15_read_next(&state, 106, second + PACKET - 1, 7);
    assert(r.event == F15_READ_BITMAP && r.consumed == 1 && !r.clear);
    picture(r, second, 1300);
    empty(f15_read_next(&state, 107, second + PACKET, 6), F15_READ_CLEAR);
    empty(line(108, "end\n", F15_READ_END), F15_READ_END);
}

static void deadlines(void) {
    f15_read_result r;
    ready(1);
    build(first, 500, 7);
    build(second, 1000, 29);
    picture(f15_read_next(&state, 105, first, PACKET), first, 500);
    picture(f15_read_next(&state, 110, second, PACKET - 4), first, 500);
    picture(f15_read_next(&state, 499, NULL, 0), first, 500);
    r = f15_read_next(&state, 500, NULL, 0);
    assert(r.event == F15_READ_EXPIRED && r.clear && !r.bgra && !r.expires_ms);
    picture(f15_read_next(&state, 501, second + PACKET - 4, 4), second, 1000);
    /* A stalled replacement expires too. Drain the exact remaining
       bytes so a new valid turn can start without replaying the old one. */
    picture(f15_read_next(&state, 700, second, PACKET - 1), second, 1000);
    empty(f15_read_next(&state, 1000, NULL, 0), F15_READ_EXPIRED);
    empty(f15_read_next(&state, 1001, second + PACKET - 1, 1), F15_READ_DROPPED);
    empty(f15_read_next(&state, 1002, second, PACKET), F15_READ_DROPPED);
    build(first, 1800, 11);
    picture(f15_read_next(&state, 1100, first, PACKET), first, 1800);
    build(second, 2000, 45);
    r = f15_read_next(&state, 1800, second, PACKET);
    assert(r.event == F15_READ_BITMAP && r.clear);
    picture(r, second, 2000);
    empty(line(1800, "factory\n", F15_READ_FACTORY), F15_READ_FACTORY);
    ready(2);
    build(first, ~(uint64_t)0, 51);
    picture(f15_read_next(&state, ~(uint64_t)0 - 1, first, PACKET), first, ~(uint64_t)0);
    empty(f15_read_next(&state, ~(uint64_t)0, NULL, 0), F15_READ_EXPIRED);
    empty(line(~(uint64_t)0, "yield\n", F15_READ_YIELD), F15_READ_YIELD);
}

static void cancellation(void) {
    const size_t cuts[] = { 0, 3, 10, HEADER, PACKET - 1, PACKET };
    uint32_t why;
    size_t i;
    build(first, 1400, 6);
    for (why = F15_READ_EOF; why <= F15_READ_REVOKED; ++why) {
        for (i = 0; i < sizeof cuts / sizeof cuts[0]; ++i) {
            ready(3);
            picture(f15_read_next(&state, 240, first, PACKET), first, 1400);
            f15_read_next(&state, 250, first, cuts[i]);
            empty(f15_read_stop(&state, why), why);
            empty(f15_read_next(&state, 260, first, PACKET), F15_READ_CLOSED);
            empty(f15_read_stop(&state, why), F15_READ_CLOSED);
        }
    }
    assert(f15_read_open(&state, 2));
    line(0, "plan full\n", F15_READ_PLAN_FULL);
    empty(line(0, "factory\n", F15_READ_FACTORY), F15_READ_FACTORY);
}

static void invalid(void) {
    f15_read_result r;
    assert(!f15_read_open(NULL, 1) && !f15_read_open(&state, 0) && !f15_read_open(&state, 5));
    empty(f15_read_next(NULL, 0, NULL, 0), F15_READ_INVALID);
    empty(f15_read_stop(NULL, F15_READ_EOF), F15_READ_INVALID);
    empty(f15_read_stop(&state, F15_READ_END), F15_READ_INVALID);
    empty(f15_read_stop(&state, F15_READ_CLOSED), F15_READ_INVALID);
    assert(f15_read_open(&state, 2));
    empty(line(100, "plan normal\n", F15_READ_INVALID), F15_READ_INVALID);
    assert(f15_read_open(&state, 1));
    line(100, "plan normal\n", F15_READ_PLAN_NORMAL);
    empty(line(101, "bitmap\n", F15_READ_INVALID), F15_READ_INVALID);
    ready(1);
    empty(line(101, "keyframe\n", F15_READ_INVALID), F15_READ_INVALID);
    ready(4);
    empty(line(101, "ready\n", F15_READ_INVALID), F15_READ_INVALID);
    ready(4);
    empty(f15_read_next(&state, 100, NULL, 1), F15_READ_INVALID);
    ready(1);
    build(first, 0, 71);
    empty(f15_read_next(&state, 100, first, HEADER), F15_READ_INVALID);
    ready(1);
    build(first, 1301, 71);
    empty(f15_read_next(&state, 100, first, HEADER), F15_READ_INVALID);
    ready(1);
    picture(f15_read_next(&state, 200, first, PACKET), first, 1301);
    build(second, 1300, 75);
    empty(f15_read_next(&state, 201, second, HEADER), F15_READ_INVALID);
    ready(1);
    picture(f15_read_next(&state, 300, first, PACKET), first, 1301);
    empty(f15_read_next(&state, 299, NULL, 0), F15_READ_INVALID);
    ready(1);
    picture(f15_read_next(&state, 300, first, PACKET), first, 1301);
    r = f15_read_next(&state, 300, (const uint8_t *)"plan normalX\n", 13);
    assert(r.consumed == 12);
    empty(r, F15_READ_INVALID);
    ready(2);
    r = f15_read_next(&state, 300, (const uint8_t *)"end\nbitmap\n", 11);
    assert(r.consumed == 4);
    empty(r, F15_READ_END);
}

int main(void) {
    splits();
    deadlines();
    cancellation();
    invalid();
    puts("Pixel reader passed. Exact BGRA, splits, deadlines, clear, takeover and revocation verified.");
    return 0;
}
