/* C99/C++98 host and 32-bit tests for an independently clocked full-duplex
   provider. No waits, sockets, real session identifiers or vehicle data. */
#include "f15_provider.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef f15_provider_result Result;
static f15_provider s;
static f15_rx_route route;
static f15_rx_screen screen;
static f15_rx_frame frame;
static uint8_t input[F15_PROVIDER_MAX], wire[F15_READ_BYTES + 15 + 6];
static const uint8_t zero[sizeof s] = {0};

static f15_rx_sample sample(uint64_t ms) {
    const f15_rx_sample observed = {7, ms, F15_RX_STREAM};
    return observed;
}

static Result word(uint64_t ms, const char *text) {
    return f15_provider_read(&s, ms, (const uint8_t *)text, strlen(text));
}

static Result tick(uint64_t ms) {
    return f15_provider_read(&s, ms, NULL, 0);
}

static void ended(Result r, uint32_t why) {
    assert(!r.output && !r.length && !r.wake_ms && r.display.clear && !r.display.bgra && !r.display.expires_ms);
    assert(r.display.event == why && f15_read_terminal(why));
    assert(!memcmp(&s, zero, sizeof s) && !f15_provider_deadline(&s));
}

static void invalid(Result r) { ended(r, F15_READ_INVALID); }
static void revoked(Result r) { ended(r, F15_READ_REVOKED); }

static void idle(Result r) {
    assert(!r.output && !r.length && r.display.event == F15_READ_NONE);
}

static void record(Result r, unsigned type, size_t size) {
    assert(r.output && r.length == size && r.display.event == F15_READ_NONE);
    assert(r.wake_ms && r.wake_ms == f15_provider_deadline(&s));
    assert(!memcmp(r.output, "F15\1", 4) && r.output[4] == type && r.output[7] == F15_RX_STREAM);
}

/* Open stamp 100, plan received at 102, screen measured at 104,
   route confirmed at 103. The first valid capture is 106. */
static void start(unsigned mode, unsigned format) {
    const f15_rx_route r = {{7, 100, F15_RX_STREAM}, F15_RX_WAZE, 1};
    const f15_rx_screen v = {{7, 104, F15_RX_STREAM}, 1, mode, 1, 1, 1, 1, 288, 150, 286, 150, 0, 0};
    const f15_rx_frame f = {{7, 106, F15_RX_STREAM}, 1, 64800};
    Result out;
    route = r;
    screen = v;
    frame = f;
    out = f15_provider_open(&s, 100, &route, mode, format);
    record(out, 1, 28);
    assert(out.output[5] == mode + (format - 1) * 2);
    assert(f15_provider_deadline(&s) == 1300);
}

static void plan(unsigned mode, unsigned format) {
    Result r;
    start(mode, format);
    r = f15_provider_sent(&s, 100, 4);
    assert(r.length == 24 && r.output[0] == 1);
    idle(f15_provider_sent(&s, 101, 24));
    r = word(101, "plan ");
    assert(r.display.consumed == 5 && !r.display.event);
    r = word(102, mode == F15_RX_FULL ? "full\n" : "normal\n");
    assert(r.display.event == (unsigned)(mode == F15_RX_FULL ? F15_READ_PLAN_FULL : F15_READ_PLAN_NORMAL));
    route.observed.ms = 103;
}

static Result observe(uint64_t now) {
    return f15_provider_observe(&s, now, &route, &screen);
}

static void live(unsigned format) {
    Result r;
    plan(format == F15_RX_I420 ? F15_RX_NORMAL : F15_RX_FULL, format);
    r = observe(104);
    record(r, 2, 44);
    assert(r.output[23] == 103);
    assert(f15_provider_deadline(&s) == 1300);
    idle(f15_provider_sent(&s, 104, 44));
    assert(f15_provider_deadline(&s) == 1303);
    r = word(105, "ready\n");
    assert(r.display.event == F15_READ_READY && r.display.consumed == 6);
}

static Result picture(uint64_t now) {
    return f15_provider_frame(&s, now, &route, &frame, input, frame.bytes);
}

static void send_turn(void) {
    Result r;
    live(F15_RX_I420);
    memset(input, 0x37, 64800);
    record(picture(106), 3, 64828);
    memset(input, 0x8c, 64800);
    r = f15_provider_sent(&s, 107, 28);
    assert(r.length == 64800 && r.output[0] == 0x37 && r.output[64799] == 0x37);
    idle(f15_provider_sent(&s, 108, 64800));
    assert(!memcmp(s.record, zero, sizeof s.record));
}

static void pixels(uint64_t due) {
    size_t i;
    memcpy(wire, "bitmap\n", 7);
    for (i = 0; i < 8; ++i) wire[7+i] = (uint8_t)(due >> (56-i*8));
    memset(wire + 15, 173, F15_READ_BYTES);
    memcpy(wire + 15 + F15_READ_BYTES, "clear\n", 6);
}

static void streaming(void) {
    Result r;
    /* Inbound partial image, second outbound frame, inbound suffix and
       coalesced clear without waiting for a one-to-one acknowledgement. */
    send_turn();
    pixels(1303);
    r = f15_provider_read(&s, 109, wire, 107);
    assert(r.display.consumed == 107 && !r.display.event);
    frame.captured.ms = 110;
    record(picture(110), 3, 64828);
    r = f15_provider_sent(&s, 111, 4096);
    assert(r.length == 64828 - 4096);
    r = f15_provider_read(&s, 112, wire + 107, sizeof wire - 107);
    assert(r.display.event == F15_READ_BITMAP && r.display.expires_ms == 1303);
    assert(r.wake_ms == r.display.expires_ms);
    assert(!memcmp(r.display.bgra, wire + 15, F15_READ_BYTES));
    assert(r.length == 64828 - 4096 && r.display.consumed == sizeof wire - 107 - 6);
    r = f15_provider_read(&s, 113, wire + 107 + r.display.consumed, 6);
    assert(r.display.event == F15_READ_CLEAR && r.display.clear && !r.display.bgra);
    idle(f15_provider_sent(&s, 114, r.length));
    /* A silent observation refresh does not extend an existing image. */
    r = f15_provider_read(&s, 115, wire, sizeof wire - 6);
    assert(r.display.event == F15_READ_BITMAP);
    route.observed.ms = screen.observed.ms = 320;
    record(observe(320), 2, 44);
    idle(f15_provider_sent(&s, 321, 44));
    assert(f15_provider_deadline(&s) == 1303);
    assert(tick(1302).display.bgra);
    r = tick(1303);
    assert(r.display.event == F15_READ_EXPIRED && r.display.clear && !r.display.bgra);
    assert(f15_provider_deadline(&s) == 1520);
    /* Earlier capture bounds a pending write even with new observations. */
    frame.captured.ms = 250;
    record(picture(1304), 3, 64828);
    assert(f15_provider_deadline(&s) == 1450);
    assert(f15_rx_fresh(1449, frame.captured.ms) && !f15_rx_fresh(1450, frame.captured.ms));
    assert(f15_provider_sent(&s, 1449, 300).length == 64528);
    revoked(f15_provider_sent(&s, 1450, 2));

    live(F15_RX_ANNEXB);
    r = word(106, "keyframe\n");
    assert(r.display.event == F15_READ_KEYFRAME);
    frame.bytes = sizeof input;
    record(picture(107), 3, 28 + sizeof input);
    idle(f15_provider_sent(&s, 107, 28 + sizeof input));
    route.observed.ms = screen.observed.ms = 1000;
    record(observe(1000), 2, 44);
    idle(f15_provider_sent(&s, 1001, 44));
    frame.bytes = 8;
    frame.captured.ms = 900;
    record(picture(1002), 3, 36);
    idle(f15_provider_sent(&s, 1002, 36));
    pixels(2101); /* captured at 900, so 2100 was the limit */
    invalid(f15_provider_read(&s, 1003, wire, sizeof wire));
}

static void rejects(void) {
    unsigned i;
    assert(!f15_provider_deadline(NULL));
    invalid(f15_provider_open(NULL, 1, NULL, 1, 1));
    invalid(f15_provider_open(&s, UINT64_MAX, &route, 1, 1));
    invalid(f15_provider_open(&s, 100, NULL, 1, 1));
    invalid(f15_provider_abort(NULL, F15_READ_EOF));
    invalid(f15_provider_abort(&s, F15_READ_END));
    invalid(f15_provider_abort(&s, F15_READ_INVALID));
    ended(f15_provider_abort(&s, F15_READ_EOF), F15_READ_CLOSED);
    revoked(f15_provider_read(NULL, 1, NULL, 0));
    revoked(tick(101));
    start(1, 1);
    invalid(f15_provider_sent(&s, 100, 0));
    start(1, 1);
    invalid(f15_provider_sent(&s, 100, 29));
    start(1, 1);
    invalid(word(101, "p"));
    start(1, 1);
    revoked(observe(104));
    start(1, 1);
    revoked(tick(UINT64_MAX));
    start(1, 1);
    idle(f15_provider_sent(&s, 101, 28));
    invalid(word(102, "plan full\n"));
    plan(1, 1);
    invalid(word(103, "ready\n"));
    plan(1, 1);
    record(observe(104), 2, 44);
    invalid(word(105, "ready\n"));
    plan(1, 1);
    revoked(picture(106));
    revoked(observe(106));
    live(1);
    revoked(tick(104));
    live(1);
    revoked(tick(1303));
    live(1);
    revoked(f15_provider_observe(&s, 110, NULL, &screen));
    live(1);
    route.observed.session++;
    revoked(observe(110));
    live(1);
    route.observed.ms--;
    revoked(observe(110));
    live(1);
    screen.observed.ms--;
    revoked(observe(110));
    live(1);
    route.guiding = 0;
    revoked(observe(110));
    plan(1, 1);
    screen.observed.ms = 101;
    revoked(observe(104));
    for (i = 0; i < 10; ++i) {
        plan(1, 1);
        switch (i) {
            case 0: screen.mode = 2; break;
            case 1: screen.view = 0; break;
            case 2: screen.dark = 0; break;
            case 3: screen.destination = 0; break;
            case 4: screen.input_w++; break;
            case 5: screen.input_h++; break;
            case 6: screen.output_w++; break;
            case 7: screen.output_h++; break;
            case 8: screen.x--; break;
            case 9: screen.y++; break;
        }
        revoked(observe(104));
    }
    live(1);
    frame.captured.ms = 105;
    revoked(picture(106));
    live(1);
    revoked(f15_provider_frame(&s, 106, &route, &frame, NULL, frame.bytes));
    live(1);
    revoked(f15_provider_frame(&s, 106, &route, &frame, input, 10));
    live(1);
    frame.captured.session++;
    revoked(picture(106));
    live(2);
    frame.bytes = 3;
    revoked(picture(106));
    live(1);
    record(picture(106), 3, 64828);
    revoked(picture(107));
    send_turn();
    revoked(picture(109));
    send_turn();
    frame.captured.ms = 109;
    record(picture(109), 3, 64828);
    idle(f15_provider_sent(&s, 110, 64828));
    revoked(tick(1303)); /* sending fresh pictures never refreshes the screen */
    live(1);
    route.observed.ms = screen.observed.ms = 1301;
    record(observe(1301), 2, 44);
    assert(f15_provider_sent(&s, 1302, 43).length == 1);
    revoked(f15_provider_sent(&s, 1303, 1)); /* late final byte */
    live(1);
    pixels(1303);
    invalid(f15_provider_read(&s, 110, wire, sizeof wire - 6)); /* no completed picture */
}

static Result finish(uint32_t reason, uint64_t ms) {
    f15_rx_sample event = sample(ms);
    return f15_provider_finish(&s, 115, reason, &event);
}

static void shutdown(void) {
    static const char *replies[] = {"end\n", "factory\n", "yield\n"};
    uint32_t i;
    Result r;
    for (i = 0; i < 3; ++i) {
        send_turn();
        pixels(1303);
        r = f15_provider_read(&s, 110, wire, sizeof wire - 6);
        assert(r.display.bgra);
        r = f15_provider_read(&s, 112, wire, 107);
        assert(r.display.bgra && r.display.consumed == 107);
        r = finish(F15_READ_END + i, 115);
        record(r, i + 4, 28);
        assert(!r.display.bgra && r.display.clear && !r.display.expires_ms);
        assert(f15_provider_deadline(&s) == 1315);
        /* A complete stale bitmap can still be in the incoming pipe while
           a cancellation is being sent. No subsequent call may expose it. */
        r = f15_provider_read(&s, 116, wire + 107, sizeof wire - 107);
        assert(!r.display.event && !r.display.bgra && !r.display.expires_ms);
        assert(r.display.consumed == sizeof wire - 107 - 6);
        r = f15_provider_sent(&s, 116, 1);
        assert(r.length == 27 && !r.display.bgra && !r.display.expires_ms);
        idle(f15_provider_sent(&s, 117, 27));
        idle(word(118, "clear\n"));
        r = word(119, replies[i]);
        assert(r.display.consumed == strlen(replies[i]));
        ended(r, F15_READ_END + i);
        revoked(tick(120));
    }
    for (i = F15_READ_EOF; i <= F15_READ_REVOKED; ++i) {
        send_turn();
        assert(f15_provider_read(&s, 110, wire, sizeof wire - 6).display.bgra);
        ended(f15_provider_abort(&s, i), i);
    }
    live(1);
    invalid(word(106, "factory\n"));
    live(1);
    invalid(finish(F15_READ_EOF, 115));
    live(1);
    revoked(finish(F15_READ_END, 116));
    live(1);
    revoked(f15_provider_finish(&s, 115, F15_READ_END, NULL));
    live(1);
    route.observed.session++;
    revoked(f15_provider_finish(&s, 115, F15_READ_FACTORY, &route.observed));
    live(1);
    record(picture(106), 3, 64828);
    assert(f15_provider_sent(&s, 107, 41).length == 64787);
    revoked(finish(F15_READ_FACTORY, 115));
    revoked(finish(F15_READ_END, 115));
    live(1);
    record(finish(F15_READ_YIELD, 115), 6, 28);
    revoked(finish(F15_READ_YIELD, 115));
    live(1);
    record(finish(F15_READ_END, 115), 4, 28);
    invalid(word(116, "end\n"));
    live(1);
    record(finish(F15_READ_END, 115), 4, 28);
    idle(f15_provider_sent(&s, 116, 28));
    invalid(word(117, "factory\n"));
    plan(1, 1);
    assert(finish(F15_READ_END, 115).display.clear);
    idle(f15_provider_sent(&s, 116, 28));
    ended(word(117, "end\n"), F15_READ_END);
    live(1);
    record(finish(F15_READ_END, 115), 4, 28);
    revoked(observe(116));

    /* A new source on fresh pipes gets no previous pixels or state. */
    route.observed.session = 9;
    route.observed.ms = 211;
    r = f15_provider_open(&s, 211, &route, 1, 1);
    record(r, 1, 28);
    assert(r.output[15] == 9 && !r.display.bgra && !r.display.expires_ms);
    idle(f15_provider_sent(&s, 211, 28));
    revoked(f15_provider_observe(&s, 212, &route, &screen));
}

int main(void) {
    streaming();
    rejects();
    shutdown();
    puts("Provider passed: independent evidence, partial I/O, deadline, withdrawal and reconnect.");
    return 0;
}
