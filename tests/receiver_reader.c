/* Compile as either C99 or C++98 against the same C reader. */
#include "f15_receiver_reader.h"
#include "f15_card_stream.h"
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

/* Check the C99 header independently of the linked C++ recognizer. These
   are the field values seen after a prior observation was accepted. */
static void banner_order(void) {
    static f15_card card;
    static f15_provider secondary;
    f15_card_frame f = { 4, 17, 26, 1, 1, 1, 1440, 540, 5760 };
    assert(!f15_card_deadline(NULL) && !f15_card_deadline(&card));
    assert(!f15_card_advances(NULL, &f) && !f15_card_advances(&card, NULL));
    assert(!f15_card_advances(&card, &f));
    card.session = 4;
    card.route_ms = 17;
    card.captured_ms = 25;
    card.deadline_ms = 1217;
    assert(f15_card_advances(&card, &f));
    f.session = 5;
    assert(!f15_card_advances(&card, &f));
    f.session = 4;
    f.route_ms = 16;
    assert(!f15_card_advances(&card, &f));
    f.route_ms = 18;
    f.captured_ms = 25;
    assert(!f15_card_advances(&card, &f));
    assert(f15_card_deadline(&card) == 1217 && card.route_ms == 17 && card.captured_ms == 25);
    /* A caller switching inputs must retire its secondary stream. An
       outstanding secondary write or old picture has a separate timer. */
    assert(!f15_provider_deadline(NULL) && !f15_provider_deadline(&secondary));
    secondary.session = 3;
    secondary.observed_ms = 16;
    assert(f15_provider_deadline(&secondary) == 1216);
    secondary.size = 1;
    secondary.pending_ms = 16;
    secondary.reader.visible_until = 1216;
    assert(f15_provider_deadline(&secondary) == 1216);
    secondary.pending_ms = 12;
    assert(f15_provider_deadline(&secondary) == 1212);
    secondary.reader.visible_until = 1209;
    assert(f15_provider_deadline(&secondary) == 1209);
    secondary.session = 0;
    assert(!f15_provider_deadline(&secondary) && f15_card_deadline(&card) == 1217);
}

static void bad_picture(uint64_t now, const f15_card_frame *frame) {
    f15_rx_prefix out;
    memset(&out, 0xff, sizeof out);
    assert(!f15_card_picture(&out, now, frame));
    assert(!memcmp(&out, zero, sizeof out));
}

static void banner_prefixes(void) {
    /* Literal wire bytes, including reserved fields and unused prefix tail. */
    uint8_t expected[F15_RX_OBSERVATION] = {
        'F','1','5','B',1,1,7,0,
        0x81,0xa2,0xb3,0xc4,0xd5,0xe6,0xf7,0x08,
        0x10,0x21,0x32,0x43,0x54,0x65,0x76,0x87,
        0x10,0x21,0x32,0x43,0x54,0x65,0x77,0x88,
        0x05,0xa0,0x02,0x1c,0x00,0x00,0x16,0x80
    };
    const uint32_t reasons[] = { F15_READ_END, F15_READ_FACTORY, F15_READ_YIELD, F15_READ_REVOKED };
    const uint64_t session = ((uint64_t)0x81a2b3c4u << 32) | 0xd5e6f708u;
    const uint64_t route = ((uint64_t)0x10213243u << 32) | 0x54657687u;
    const uint64_t now = route + 1199;
    const f15_card_frame valid = { session, route, route + 257, 1, 1, 1, 1440, 540, 5760 };
    f15_card_frame f;
    f15_rx_prefix out;
    size_t i;
    assert(F15_CARD_HEADER == 40 && F15_CARD_PAYLOAD == 3110400);
    memset(&out, 0xff, sizeof out);
    assert(f15_card_picture(&out, now, &valid));
    assert(out.size == 40 && out.oldest_ms == route && !memcmp(out.data, expected, sizeof expected));
    assert(!f15_card_picture(NULL, now, &valid));
    bad_picture(now, NULL);
    bad_picture(now + 1, &valid);
    bad_picture(route - 1, &valid);
    bad_picture(valid.captured_ms - 1, &valid);
    f = valid; f.session = 0; bad_picture(now, &f);
    f = valid; f.route_ms = 0; bad_picture(now, &f);
    f = valid; f.captured_ms = route - 1; bad_picture(now, &f);
    f = valid; f.waze_guiding = 0; bad_picture(now, &f);
    f = valid; f.visible = 2; bad_picture(now, &f);
    f = valid; f.permitted = 0; bad_picture(now, &f);
    f = valid; f.width--; bad_picture(now, &f);
    f = valid; f.height++; bad_picture(now, &f);
    f = valid; f.stride += 4; bad_picture(now, &f);
    f = valid; f.route_ms = f.captured_ms = ~(uint64_t)0 - 1200;
    assert(f15_card_picture(&out, f.route_ms, &f));
    ++f.captured_ms;
    ++f.route_ms;
    bad_picture(f.captured_ms, &f);

    expected[6] = 0;
    memset(expected + 16, 0, sizeof expected - 16);
    for (i = 0; i < sizeof reasons / sizeof reasons[0]; ++i) {
        memset(&out, 0xff, sizeof out);
        assert(f15_card_finish(&out, session, reasons[i]));
        expected[5] = (uint8_t)(2 + i);
        assert(out.size == 40 && !out.oldest_ms && !memcmp(out.data, expected, sizeof expected));
    }
    assert(!f15_card_finish(NULL, session, F15_READ_END));
    assert(!f15_card_finish(&out, 0, F15_READ_END) && !memcmp(&out, zero, sizeof out));
    memset(&out, 0xff, sizeof out);
    assert(!f15_card_finish(&out, session, F15_READ_EOF) && !memcmp(&out, zero, sizeof out));
}

static void banner_events(void) {
    const char *ends[] = { "end\n", "factory\n", "yield\n", "revoked\n" };
    const uint32_t reasons[] = { F15_READ_END, F15_READ_FACTORY, F15_READ_YIELD, F15_READ_REVOKED };
    const char *wrong[] = { "plan normal\n", "plan full\n", "ready\n", "keyframe\n", "listening banner 1\n" };
    size_t i;
    f15_read_result r;
    assert(!f15_read_banner_open(NULL));
    assert(f15_read_banner_open(&state));
    empty(line(100, "clear\n", F15_READ_CLEAR), F15_READ_CLEAR);
    empty(line(101, "expired\n", F15_READ_EXPIRED), F15_READ_EXPIRED);
    build(first, 1300, 11);
    memcpy(first + HEADER + 32, "expired\nrevoked\n", 16);
    r = f15_read_next(&state, 102, first, HEADER - 1);
    assert(r.consumed == HEADER - 1 && r.event == F15_READ_NONE && !r.bgra);
    r = f15_read_next(&state, 103, first + HEADER - 1, PACKET - HEADER + 1);
    assert(r.event == F15_READ_BITMAP && r.consumed == PACKET - HEADER + 1);
    picture(r, first, 1300);
    picture(line(104, "expi", F15_READ_NONE), first, 1300);
    r = f15_read_next(&state, 105, (const uint8_t *)"red\nclear\n", 10);
    assert(r.consumed == 4);
    empty(r, F15_READ_EXPIRED);
    empty(line(106, "clear\n", F15_READ_CLEAR), F15_READ_CLEAR);
    picture(f15_read_next(&state, 107, first, PACKET), first, 1300);
    empty(f15_read_next(&state, 1300, NULL, 0), F15_READ_EXPIRED);
    empty(line(1301, "expired\n", F15_READ_EXPIRED), F15_READ_EXPIRED);
    empty(line(1302, "revoked\n", F15_READ_REVOKED), F15_READ_REVOKED);

    for (i = 0; i < sizeof ends / sizeof ends[0]; ++i) {
        assert(f15_read_banner_open(&state));
        picture(f15_read_next(&state, 150, first, PACKET), first, 1300);
        empty(line(151, ends[i], reasons[i]), reasons[i]);
        empty(f15_read_next(&state, 152, first, PACKET), F15_READ_CLOSED);
    }
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; ++i) {
        assert(f15_read_banner_open(&state));
        picture(f15_read_next(&state, 150, first, PACKET), first, 1300);
        r = f15_read_next(&state, 151, (const uint8_t *)wrong[i], strlen(wrong[i]));
        assert(r.consumed == (i == 2 ? 3u : 1u));
        empty(r, F15_READ_INVALID);
    }
    for (i = 1; i <= 4; ++i) {
        ready((unsigned)i);
        if (i >= 3) line(100, "keyframe\n", F15_READ_KEYFRAME);
        r = f15_read_next(&state, 101, (const uint8_t *)"expired\n", 8);
        assert(r.consumed == 2);
        empty(r, F15_READ_INVALID);
        ready((unsigned)i);
        r = f15_read_next(&state, 101, (const uint8_t *)"revoked\n", 8);
        assert(r.consumed == 3);
        empty(r, F15_READ_INVALID);
    }
}

int main(void) {
    splits();
    deadlines();
    cancellation();
    invalid();
    banner_order();
    banner_prefixes();
    banner_events();
    puts("Pixel and banner readers passed. Prefixes, BGRA, deadlines and revocation verified.");
    return 0;
}
