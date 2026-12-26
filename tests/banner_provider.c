/* Deterministic C99 / C++98 caller. No pipes or real source required. */
#include "f15_banner_provider.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef f15_provider_result Result;
static f15_banner_provider owner;
static const uint8_t zero[sizeof owner] = {0};
static const uint64_t session = ((uint64_t)1 << 47) + 77;
static const char hello[] = "listening banner 1\n";
enum { PAD = 19, FRAME = F15_CARD_HEADER + F15_CARD_PAYLOAD };
static uint8_t source[(F15_CARD_STRIDE + PAD) * F15_CARD_HEIGHT];
static uint8_t bitmap[15 + F15_READ_BYTES];

static void ended(Result r, uint32_t event) {
    assert(r.display.event == event && r.display.clear && !r.display.bgra && !r.display.expires_ms);
    assert(!r.output && !r.length && !r.wake_ms && !f15_banner_provider_ready(&owner));
    assert(!memcmp(&owner, zero, sizeof owner));
}

static void invalid(Result r) { ended(r, F15_READ_INVALID); }
static void revoked(Result r) { ended(r, F15_READ_REVOKED); }

static Result read_bytes(uint64_t now, const uint8_t *bytes, size_t n) {
    Result r = f15_banner_provider_read(&owner, now, bytes, n);
    assert(r.wake_ms == f15_banner_provider_deadline(&owner));
    assert(r.display.consumed <= n);
    return r;
}

static Result word(uint64_t now, const char *line) {
    return read_bytes(now, (const uint8_t *)line, strlen(line));
}

static Result tick(uint64_t now) { return read_bytes(now, NULL, 0); }
static Result sent(uint64_t now, size_t n) { return f15_banner_provider_sent(&owner, now, n); }
static Result finish(uint64_t now, uint32_t why) { return f15_banner_provider_finish(&owner, now, why); }

static void start(void) {
    Result r = f15_banner_provider_open(&owner, 100, session);
    assert(r.display.event == F15_READ_NONE && !r.output && !r.length && r.wake_ms == 3100);
    assert(!f15_banner_provider_ready(&owner));
}

static void begin(void) {
    Result r;
    start();
    r = word(102, hello);
    assert(r.display.event == F15_READ_READY && r.display.consumed == sizeof hello - 1);
    assert(r.wake_ms == 3100 && f15_banner_provider_ready(&owner));
}

static f15_card_frame observation(uint64_t route, uint64_t capture) {
    const f15_card_frame f = {session, route, capture, 1, 1, 1, 1440, 540, 5760};
    return f;
}

static Result submit(uint64_t now, f15_card_frame f) {
    return f15_banner_provider_frame(&owner, now, &f, source, F15_CARD_PAYLOAD);
}

static void send_frame(uint64_t route, uint64_t capture) {
    Result r = submit(capture, observation(route, capture));
    assert(r.length == FRAME && r.output && !f15_banner_provider_ready(&owner));
    r = sent(capture, FRAME);
    assert(!r.output && !r.length && !f15_banner_provider_ready(&owner));
    assert(!memcmp(owner.record, zero, sizeof owner.record));
}

static void image(uint64_t due) {
    unsigned i;
    memcpy(bitmap, "bitmap\n", 7);
    for (i = 0; i < 8; ++i) bitmap[7 + i] = (uint8_t)(due >> (56 - i * 8));
    memset(bitmap + 15, 0xb7, F15_READ_BYTES);
}

static void clear_reply(uint64_t now) {
    Result r = word(now, "clear\n");
    assert(r.display.event == F15_READ_CLEAR && r.display.clear && r.display.consumed == 6);
    assert(f15_banner_provider_ready(&owner) && !r.display.bgra && !r.length);
}

static void selected_units(void) {
    const char *names[] = {"listening metric 1\n", "listening imperial 1\n"};
    unsigned i;
    invalid(f15_banner_provider_open_units(NULL, 101, session, F15_CARD_METRIC));
    invalid(f15_banner_provider_open_units(&owner, 101, session, 0));
    invalid(f15_banner_provider_open_units(&owner, 101, session, 65537));
    for (i = 0; i < 2; ++i) {
        const unsigned units = i ? F15_CARD_IMPERIAL : F15_CARD_METRIC;
        size_t k;
        for (k = 1; k < strlen(names[i]); ++k) {
            Result r = f15_banner_provider_open_units(&owner, 101, session, units);
            assert(r.display.event == F15_READ_NONE);
            assert(read_bytes(102, (const uint8_t *)names[i], k).display.event == F15_READ_NONE);
            assert(!f15_banner_provider_ready(&owner));
            assert(word(103, names[i] + k).display.event == F15_READ_READY);
            send_frame(103, 105);
            clear_reply(106);
            send_frame(106, 107);
            clear_reply(108);
            revoked(submit(109, observation(107, 109)));
        }
        (void)f15_banner_provider_open_units(&owner, 101, session, units);
        invalid(word(102, names[1-i]));
        (void)f15_banner_provider_open_units(&owner, 101, session, units);
        invalid(word(102, hello));
        start();
        invalid(word(102, names[i]));
    }
}

static void setup(void) {
    const uint64_t latest = ~(uint64_t)0;
    size_t i;
    Result r;
    assert(!f15_banner_provider_ready(NULL) && !f15_banner_provider_deadline(NULL));
    invalid(f15_banner_provider_open(NULL, 100, session));
    invalid(f15_banner_provider_open(&owner, 100, 0));
    invalid(f15_banner_provider_open(&owner, 0, session));
    invalid(f15_banner_provider_open(&owner, latest - 2999, session));
    invalid(f15_banner_provider_abort(NULL, F15_READ_EOF));
    ended(f15_banner_provider_abort(&owner, F15_READ_EOF), F15_READ_CLOSED);
    revoked(f15_banner_provider_read(NULL, 100, NULL, 0));
    revoked(tick(100));
    r = f15_banner_provider_open(&owner, latest - 3000, session);
    assert(r.wake_ms == latest);
    revoked(tick(latest - 2999));
    start();
    for (i = 0; i < sizeof hello - 1; ++i) {
        r = read_bytes(100 + i, (const uint8_t *)hello + i, 1);
        assert(r.display.event == (i == sizeof hello - 2 ? F15_READ_READY : F15_READ_NONE));
        assert(r.display.consumed == 1 && r.wake_ms == 3100);
    }
    revoked(tick(101)); /* backwards */
    start();
    invalid(word(100, "listening 1\n"));
    start();
    invalid(word(100, "listening banner 1\n!"));
    start();
    invalid(read_bytes(100, NULL, 1));
    start();
    revoked(tick(3100));
    start();
    revoked(submit(101, observation(100, 101)));
    begin();
    invalid(word(102, "clear\n"));
    begin();
    invalid(sent(102, 1));
    begin();
    invalid(f15_banner_provider_abort(&owner, F15_READ_FACTORY));
}

static void reject(f15_card_frame f) {
    begin();
    revoked(submit(120, f));
}

static void evidence(void) {
    const f15_card_frame ok = observation(104, 106);
    f15_card_frame bad = ok;
    bad.session++; reject(bad);
    bad = ok; bad.visible = 0; reject(bad);
    bad = ok; bad.waze_guiding = 2; reject(bad);
    bad = ok; bad.permitted = 0; reject(bad);
    bad = ok; bad.width--; reject(bad);
    bad = ok; bad.height++; reject(bad);
    bad = ok; bad.stride--; reject(bad);
    bad = ok; bad.stride = F15_CARD_MAX_STRIDE + 1; reject(bad);
    bad = ok; bad.stride++; reject(bad); /* missing padding */
    reject(observation(0, 106));
    reject(observation(100, 101)); /* pre-announcement capture */
    reject(observation(99, 106)); /* new picture, route from before open */
    reject(observation(101, 106)); /* stale route from before Ready */
    begin();
    send_frame(102, 102); /* equal to Ready is the first eligible millisecond */
    clear_reply(103);
    ended(f15_banner_provider_abort(&owner, F15_READ_EOF), F15_READ_EOF);
    reject(observation(104, 103));
    reject(observation(104, 121));
    begin();
    revoked(f15_banner_provider_frame(&owner, 106, NULL, source, F15_CARD_PAYLOAD));
    begin();
    revoked(f15_banner_provider_frame(&owner, 106, &ok, NULL, F15_CARD_PAYLOAD));
    begin();
    revoked(submit(1304, ok));
    begin();
    send_frame(104, 106);
    clear_reply(107);
    revoked(submit(108, observation(103, 108)));
    begin();
    send_frame(104, 106);
    clear_reply(107);
    revoked(submit(108, ok));
    begin();
    send_frame(104, 106);
    revoked(submit(108, observation(107, 108))); /* still awaiting clear */
    begin();
    (void)submit(106, ok);
    revoked(submit(108, observation(107, 108))); /* first write is queued */
    revoked(submit(108, ok)); /* closed */
}

static void copy_and_confirm(void) {
    /* Compare each row to the tightly packed equivalent. Mutating the
       source after submit must not change any partial write. */
    const uint8_t expected[] = {
        'F','1','5','B',1,1,7,0, 0,0,128,0,0,0,0,77,
        0,0,0,0,0,0,0,104, 0,0,0,0,0,0,0,105,
        5,160,2,28,0,0,22,128
    };
    f15_card_frame frame = observation(104, 105);
    Result r;
    size_t row;
    frame.stride += PAD;
    for (row = 0; row < F15_CARD_HEIGHT; ++row) {
        memset(source + row * frame.stride, (int)row, F15_CARD_STRIDE);
        memset(source + row * frame.stride + F15_CARD_STRIDE, 0xcd, PAD);
    }
    begin();
    r = f15_banner_provider_frame(&owner, 106, &frame, source, sizeof source);
    assert(r.length == FRAME && r.wake_ms == 1304 && !memcmp(r.output, expected, sizeof expected));
    for (row = 0; row < F15_CARD_HEIGHT; ++row)
        assert(!memcmp(r.output + 40 + row * F15_CARD_STRIDE, source + row * frame.stride, F15_CARD_STRIDE));
    memset(source, 0, sizeof source);
    r = sent(106, 39);
    assert(r.length == FRAME - 39 && r.output[0] == 128);
    r = tick(107);
    assert(r.length == FRAME - 39 && r.output[1 + F15_CARD_STRIDE] == 1);
    r = sent(107, FRAME - 40);
    assert(r.length == 1 && r.output[0] == (uint8_t)539);
    r = sent(108, 1);
    assert(!r.output && r.wake_ms == 1304 && !f15_banner_provider_ready(&owner));
    assert(!word(109, "cle").display.event);
    assert(word(109, "ar\n").display.event == F15_READ_CLEAR);
    send_frame(104, 111); /* another capture, same observation deadline */
    image(1304);
    for (row = 0; row < 16; ++row) {
        r = read_bytes(112, bitmap + row, 1);
        assert(!r.display.event && !r.display.bgra && !f15_banner_provider_ready(&owner));
    }
    r = read_bytes(113, bitmap + 16, sizeof bitmap - 16);
    assert(r.display.event == F15_READ_BITMAP && !r.display.clear && r.display.expires_ms == 1304);
    assert(!memcmp(r.display.bgra, bitmap + 15, F15_READ_BYTES) && r.wake_ms == 1304);
    assert(tick(1303).display.bgra);
    r = tick(1304);
    assert(r.display.event == F15_READ_EXPIRED && r.display.clear && !r.display.bgra);
    assert(r.wake_ms == 3111);
    assert(word(1305, "expired\n").display.event == F15_READ_EXPIRED);
    assert(f15_banner_provider_ready(&owner));
    revoked(tick(3111));
}

static void first(void) {
    begin();
    send_frame(104, 106);
    clear_reply(107);
}

static void visible(void) {
    first();
    send_frame(110, 111);
    image(1310);
    assert(read_bytes(112, bitmap, sizeof bitmap).display.event == F15_READ_BITMAP);
}

static void timing(void) {
    Result r;
    const f15_card_frame f = observation(104, 106);
    begin();
    (void)submit(106, f);
    invalid(sent(107, 0));
    begin();
    (void)submit(106, f);
    invalid(sent(107, FRAME + 1));
    begin();
    (void)submit(106, f);
    (void)sent(1303, FRAME - 1);
    revoked(sent(1304, 1));
    begin();
    send_frame(104, 106);
    revoked(word(1304, "clear\n"));
    begin();
    r = submit(3099, observation(3098, 3099));
    assert(r.wake_ms == 3100);
    revoked(sent(3100, FRAME));
    begin();
    send_frame(3098, 3099);
    clear_reply(3100);
    assert(tick(3100).wake_ms == 6099);
    ended(f15_banner_provider_abort(&owner, F15_READ_EOF), F15_READ_EOF);

    /* The timer fires independently, including in the middle of a write,
       a bitmap payload or the very call that delivers its replacement. */
    visible();
    r = submit(1308, observation(1307, 1308));
    assert(r.wake_ms == 1310 && r.display.bgra);
    r = sent(1310, 7);
    assert(r.display.event == F15_READ_EXPIRED && r.display.clear && r.length == FRAME - 7);
    assert(r.wake_ms == 2507);
    ended(f15_banner_provider_abort(&owner, F15_READ_IO_ERROR), F15_READ_IO_ERROR);
    visible();
    r = submit(121, observation(110, 121));
    assert(r.display.bgra && r.display.expires_ms == r.wake_ms && r.wake_ms == 1310);
    revoked(tick(1310)); /* queued and visible share an exclusive deadline */
    visible();
    send_frame(120, 121);
    image(1320);
    r = read_bytes(1310, bitmap, 17);
    assert(r.display.event == F15_READ_EXPIRED && r.display.clear && !r.display.bgra);
    r = read_bytes(1311, bitmap + 17, sizeof bitmap - 17);
    assert(r.display.event == F15_READ_BITMAP && !r.display.clear && r.display.expires_ms == 1320);
    ended(f15_banner_provider_abort(&owner, F15_READ_REVOKED), F15_READ_REVOKED);
    visible();
    send_frame(120, 121);
    image(1320);
    r = read_bytes(1310, bitmap, sizeof bitmap);
    assert(r.display.event == F15_READ_BITMAP && r.display.clear && r.display.expires_ms == 1320);
    revoked(tick(3121));
}

static void replies(void) {
    Result r;
    begin();
    send_frame(104, 106);
    image(1304);
    invalid(read_bytes(107, bitmap, sizeof bitmap)); /* no prior observation */
    first();
    send_frame(110, 111);
    image(1311);
    invalid(read_bytes(115, bitmap, sizeof bitmap)); /* extended */
    first();
    send_frame(110, 111);
    image(1309);
    invalid(read_bytes(115, bitmap, sizeof bitmap)); /* wrong request */
    first();
    send_frame(110, 111);
    image(113);
    invalid(read_bytes(115, bitmap, sizeof bitmap)); /* stale */
    first();
    send_frame(1304, 1305);
    image(2504);
    invalid(read_bytes(1306, bitmap, sizeof bitmap)); /* previous cue expired */
    first();
    (void)submit(1300, observation(1298, 1300));
    (void)sent(1301, FRAME - 1);
    (void)sent(1304, 1);
    image(2498);
    invalid(read_bytes(1305, bitmap, sizeof bitmap)); /* write crossed expiry */
    begin();
    send_frame(104, 106);
    invalid(word(108, "ready\n"));
    begin();
    send_frame(104, 106);
    invalid(word(108, "expired\n"));
    first();
    invalid(word(1303, "expired\n")); /* early */
    first();
    assert(word(1304, "expired\n").display.event == F15_READ_EXPIRED);
    invalid(word(1304, "expired\n")); /* duplicated */
    begin();
    send_frame(104, 106);
    invalid(word(107, "clear\nclear\n")); /* no request for a second ack */
    first();
    (void)submit(110, observation(109, 110));
    invalid(word(111, "bi")); /* no early prefix */
    first();
    invalid(word(111, "clear\n"));

    /* An async expiry can straddle the last outbound write. A coalesced
       clear remains the only receipt that admits another picture. */
    first();
    (void)submit(1300, observation(1298, 1300));
    r = word(1304, "exp");
    assert(r.length == FRAME && !r.display.event);
    (void)sent(1305, FRAME);
    r = word(1306, "ired\nclear\n");
    assert(r.display.event == F15_READ_EXPIRED && r.display.consumed == 5 && r.wake_ms == 2498);
    assert(!f15_banner_provider_ready(&owner));
    clear_reply(1306);
    assert(!word(2498, "e").display.event && !f15_banner_provider_ready(&owner));
    (void)finish(2498, F15_READ_END);
    (void)sent(2498, 40);
    invalid(word(2498, "nd\n")); /* expiry prefix cannot become a terminal */
    first();
    send_frame(1303, 1304);
    r = word(1305, "expired\nclear\n");
    assert(r.display.event == F15_READ_EXPIRED && r.display.consumed == 8);
    assert(!f15_banner_provider_ready(&owner));
    clear_reply(1305);
    invalid(word(1306, "bitmap\n"));
}

static void handback(void) {
    static const char *const replies[] = {"end\n", "factory\n", "yield\n", "revoked\n"};
    static const unsigned reasons[] = {F15_READ_END, F15_READ_FACTORY, F15_READ_YIELD, F15_READ_REVOKED};
    Result r;
    unsigned i;
    start();
    revoked(finish(100, F15_READ_END));
    begin();
    invalid(finish(104, F15_READ_INVALID));
    begin();
    revoked(finish(3100, F15_READ_END));
    begin();
    (void)submit(106, observation(104, 106));
    (void)sent(107, 1);
    revoked(finish(108, F15_READ_FACTORY));
    begin();
    (void)finish(104, F15_READ_END);
    revoked(finish(105, F15_READ_END));
    for (i = 0; i < 4; ++i) {
        visible();
        (void)submit(120, observation(118, 120));
        r = finish(121, reasons[i]);
        assert(!r.display.event && r.display.clear && !r.display.bgra && r.wake_ms == 1321);
        assert(r.length == 40 && r.output[5] == i + 2 && !memcmp(r.output + 16, zero, 24));
        assert(!memcmp(owner.record + 40, zero, F15_CARD_PAYLOAD));
        assert(!memcmp(owner.reader.surface, zero, sizeof owner.reader.surface));
        (void)sent(122, 34);
        (void)sent(123, 6);
        assert(!f15_banner_provider_ready(&owner));
        ended(word(124, replies[i]), reasons[i]);
    }
    begin();
    (void)finish(3099, F15_READ_END);
    assert(tick(3099).wake_ms == 3100);
    revoked(tick(3100));
    begin();
    (void)finish(105, F15_READ_END);
    invalid(word(106, "end\n")); /* unsent */
    begin();
    (void)finish(105, F15_READ_END);
    (void)sent(106, 40);
    invalid(word(107, "yield\n"));
    begin();
    (void)finish(105, F15_READ_END);
    (void)sent(106, 40);
    invalid(word(107, "end\nend\n"));
    begin();
    (void)finish(105, F15_READ_END);
    (void)sent(106, 40);
    invalid(word(107, "clear\n"));
    begin();
    send_frame(104, 105);
    (void)finish(106, F15_READ_REVOKED);
    (void)sent(106, 40);
    invalid(word(107, "revoked\n")); /* skipped ack */
    begin();
    send_frame(104, 105);
    (void)finish(106, F15_READ_END);
    invalid(word(107, "end\n"));
    begin();
    send_frame(104, 105);
    (void)finish(106, F15_READ_END);
    invalid(word(107, "clear\nend\n")); /* terminal is still queued */
    begin();
    send_frame(104, 105);
    (void)finish(106, F15_READ_END);
    (void)sent(107, 40);
    r = word(108, "clear\nend\n");
    assert(r.display.consumed == 6 && !r.display.event && !r.display.bgra);
    ended(word(108, "end\n"), F15_READ_END);

    /* Handback mid-reply withdraws locally and drains without publication. */
    visible();
    send_frame(120, 121);
    image(1320);
    assert(read_bytes(122, bitmap, 109).display.bgra);
    r = finish(123, F15_READ_FACTORY);
    assert(r.display.clear && !r.display.bgra && r.length == 40 && r.wake_ms == 1320);
    r = read_bytes(124, bitmap + 109, sizeof bitmap - 109);
    assert(!r.display.event && !r.display.bgra && !r.display.expires_ms && r.length == 40);
    assert(!memcmp(owner.reader.surface, zero, sizeof owner.reader.surface));
    (void)sent(125, 40);
    assert(!word(126, "fac").display.event);
    ended(word(127, "tory\n"), F15_READ_FACTORY);
}

int main(void) {
    setup();
    selected_units();
    evidence();
    copy_and_confirm();
    timing();
    replies();
    handback();
    puts("Banner provider passed. Packed rows, fragmented replies, deadlines and immediate handback.");
    return 0;
}
