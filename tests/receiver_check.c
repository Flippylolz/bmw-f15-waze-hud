/* Synthetic package check only. The test runner connects stdin and stdout to
   the two private pipes of one local receiver. Do not use this fake source to
   supply evidence for a live route. No images or session data go to a log. */
#define _POSIX_C_SOURCE 200809L
#include "f15_provider.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef F15_TEST_COREVIDEO
#include "f15_mac_decoder.h"
#include <CoreVideo/CVImageBuffer.h>
#include <CoreVideo/CVPixelBuffer.h>
#endif

#ifdef F15_PINNED_HMI
/* Only the separate host compatibility test supplies this observer. */
#ifdef __cplusplus
extern "C"
#endif
void f15_test_hmi(const f15_provider_result *r, uint64_t now_ms);
#endif

static f15_provider provider;
static f15_provider_result io;
static uint64_t limit, expected_expiry, visible_until;
static unsigned phase, terminal, turns, clears;
enum { START, PLANNED, READY, FIRST_TURN, CLEARED, NEXT_TURN, STOPPED };
enum { STREAM_GROUPS = 100, FRAME_MS = 100 };
enum { STREAM_READ = 64 * 1024, STREAM_WRITE = 16 * 1024, SMOKE_READ = 3079 };
/* The checker translates only these fixed codes. No route or image bytes
   are written to the diagnostic channel. */
enum {
    FAIL_EOF = 10, FAIL_HANDSHAKE = 11, FAIL_DEADLINE = 12, FAIL_IO = 13,
    FAIL_EXPIRY = 14, FAIL_PIXELS = 15, FAIL_EVENT = 16,
    FAIL_DROPPED = 17, FAIL_REVOKED = 18, FAIL_STAMP = 19,
    FAIL_LATE = 20, FAIL_VISIBILITY = 21, FAIL_WAKE = 22, FAIL_REFRESH = 23,
    FAIL_FRAME_EOF = 24, FAIL_FRAME_IO = 25, FAIL_FINISH_EOF = 26, FAIL_FINISH_IO = 27
};
static uint8_t input[64800];
static int compressed, sustained, paired, waiting_clear, finishing;

/* Two synthetic frames from paint() in tests/mac_decoder.cpp and --emit.
   Only SPS/PPS, one IDR and one P-picture. Supplemental metadata removed. */
static const uint8_t idr[] = {
    0x00, 0x00, 0x00, 0x01, 0x27, 0x42, 0x00, 0x0c, 0xab, 0x40, 0x90, 0xaf, 0xcd, 0x37,
    0x06, 0x01, 0x06, 0x02, 0x00, 0x00, 0x00, 0x01, 0x28, 0xce, 0x3c, 0x80, 0x00, 0x00,
    0x00, 0x01, 0x25, 0xb8, 0x20, 0x1f, 0xff, 0xff, 0x87, 0xa2, 0x80, 0x00, 0x81, 0x6f,
    0xff, 0xff, 0x84, 0x10, 0xe0, 0x07, 0xc1, 0x9c, 0xc6, 0x00, 0x81, 0x64, 0xc9, 0x06,
    0xda, 0xbf, 0xff, 0x11, 0xfe, 0x08, 0x3e, 0x00, 0x84, 0x11, 0x8c, 0x70, 0x0a, 0x16,
    0x48, 0x0a, 0x37, 0x35, 0xf7, 0xbb, 0xff, 0xff, 0xe1, 0x04, 0x38, 0x1c, 0x00, 0x0b,
    0x00, 0x00, 0x80, 0x58, 0x02, 0x19, 0x7f, 0xff, 0xfc, 0x2b, 0x01, 0x68, 0x23, 0x18,
    0xe0, 0x14, 0x2c, 0x90, 0x14, 0x6e, 0x7f, 0xf0, 0x01, 0x79, 0x82, 0x70, 0x84, 0x2c,
    0x93, 0x00, 0xd5, 0xc5, 0x8f, 0x57, 0x83, 0xd0, 0x46, 0x31, 0xc0, 0x28, 0x59, 0x20,
    0x28, 0xdc, 0xfa, 0xfc, 0x9b, 0xbe, 0xfb, 0xef, 0xbe, 0xfb, 0xef, 0xbe, 0xfa, 0xdf,
    0xfc, 0x7f, 0xe1, 0xff, 0x00, 0x42, 0x08, 0xc7, 0x30, 0x05, 0x0a, 0x26, 0x05, 0x1b,
    0x9f, 0x06, 0xff, 0xf8, 0x7b, 0xf8, 0x00, 0x42, 0x01, 0x82, 0xb6, 0x64, 0x97, 0xba,
    0x48, 0x8c, 0x5d, 0x7f, 0xf1, 0xff, 0x87, 0xfc, 0x1c, 0x00, 0x0b, 0x80, 0x00, 0x80,
    0x51, 0x1e, 0xdc, 0x5f, 0xc3, 0xc2, 0x5c, 0x00, 0x21, 0x00, 0xc1, 0x5b, 0x32, 0x4b,
    0xdd, 0x24, 0x46, 0x07, 0x80, 0x0f, 0x88, 0x1b, 0x05, 0x25, 0x64, 0x9a, 0x06, 0x2e,
    0xfa, 0xee, 0xc0, 0x22, 0x00, 0x0c, 0x70, 0xb3, 0x2d, 0x97, 0x3e, 0x08, 0xa5, 0xd7,
    0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5f, 0xff, 0x1f, 0xe0, 0x82, 0x28, 0x00, 0x08,
    0x20, 0x7b, 0xef, 0xbe, 0xfb, 0xef, 0xbe, 0xfb, 0xef, 0xbe, 0xfb, 0xef, 0xbe, 0xfb,
    0xeb, 0x57, 0xdf, 0x7d, 0xf7, 0xdf, 0x7d, 0xf7, 0xdf, 0x7d, 0xf7, 0xdf, 0x7d, 0xf7,
    0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d,
    0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7,
    0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5c, 0x57,
    0x10, 0x00, 0x08, 0x05, 0x42, 0x00, 0x01, 0x30, 0xcb, 0x03, 0xc8, 0x52, 0xc3, 0xc8,
    0x52, 0xf0, 0x3a, 0x63, 0x96, 0x1d, 0x31, 0xcb, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b,
    0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x4b, 0x5d, 0x75, 0xd7,
    0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75,
    0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x5d, 0x75, 0xd7, 0x80,
};
static const uint8_t predicted[] = {
    0x00, 0x00, 0x00, 0x01, 0x21, 0xe1, 0x04, 0x3f, 0xc0, 0x2f, 0x9f, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfa, 0x1e, 0xa1, 0x1f, 0xf5, 0x50, 0x8f,
    0xf0, 0x0b, 0xea, 0xa8, 0x47, 0x00, 0xbe, 0xfd, 0x54, 0x23, 0xfe, 0xaa, 0x11, 0xff,
    0x55, 0x08, 0xff, 0xaa, 0x84, 0x7f, 0xd6, 0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6,
    0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6, 0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6,
    0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6, 0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6,
    0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6, 0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6,
    0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbf, 0xd6, 0xff, 0x5b, 0xfd, 0x6f, 0xf5, 0xbe,
};

static void check(int ok, int code) {
    if (!ok) {
        visible_until = 0;
        (void)f15_provider_abort(&provider, code == FAIL_EOF ? F15_READ_EOF : F15_READ_IO_ERROR);
        /* Report only the local test phase. Keep the provider's original
           abort reason and never log the failing fragment or destination. */
        if (phase >= READY) {
            if (code == FAIL_EOF) code = finishing ? FAIL_FINISH_EOF : FAIL_FRAME_EOF;
            else if (code == FAIL_IO) code = finishing ? FAIL_FINISH_IO : FAIL_FRAME_IO;
        }
        exit(code);
    }
}

static uint64_t now_ms(void) {
    struct timespec t;
    check(clock_gettime(CLOCK_MONOTONIC, &t) == 0, FAIL_IO);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* Original measurements share the local monotonic clock. */
static f15_rx_sample sample(void) {
    f15_rx_sample s = { 7, now_ms(), F15_RX_STREAM };
    return s;
}

static void nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL);
    check(flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0, FAIL_IO);
}

static int retry(void) {
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
}

static void await_start(void) {
    const char *expected = paired ? "listening paired 1\n" : "listening 1\n";
    size_t i = 0;
    while (expected[i]) {
        char ch;
        struct pollfd in = { STDIN_FILENO, POLLIN, 0 };
        int ready;
        ssize_t got;
        check(now_ms() < limit, FAIL_DEADLINE);
        ready = poll(&in, 1, 50);
        if (!ready || (ready < 0 && errno == EINTR)) continue;
        check(ready > 0 && (in.revents & (POLLIN | POLLHUP)), FAIL_IO);
        got = read(in.fd, &ch, 1);
        if (got < 0 && retry()) continue;
        check(got > 0, got == 0 ? FAIL_EOF : FAIL_IO);
        check(ch == expected[i], FAIL_HANDSHAKE);
        ++i;
    }
}

static void verify_turn(f15_read_result r) {
    size_t i;
    uint32_t hash = 2166136261u;
    check(r.bgra != NULL, FAIL_PIXELS);
    check(r.expires_ms == expected_expiry, FAIL_STAMP);
    if (compressed) {
        /* Verify the precise mask independently of codec rounding. */
        for (i = 0; i < F15_READ_BYTES; i += 4) {
            size_t x = (i / 4) % F15_READ_WIDTH, y = (i / 4) / F15_READ_WIDTH;
            int bright = y >= 10 && y < 22 && ((x >= 29 && x < 37) ||
                         (x >= 91 && x < 97) || (x >= 104 && x < 109));
            check(r.bgra[i + 3] == (bright ? 255 : 0), FAIL_PIXELS);
            if (bright) check(r.bgra[i] > 190 && r.bgra[i + 1] > 190 && r.bgra[i + 2] > 190, FAIL_PIXELS);
        }
        check(now_ms() < r.expires_ms, FAIL_LATE);
        return;
    }
    /* FNV-1a regression value from the independent synthetic card test.
       Package authentication uses the external SHA-256 digests. */
    for (i = 0; i < F15_READ_BYTES; ++i) hash = (hash ^ r.bgra[i]) * 16777619u;
    check(hash == 0x1e1dd245u, FAIL_PIXELS);
    check(now_ms() < r.expires_ms, FAIL_LATE);
}

/* Observe replies as they arrive, including during writes. Never retain a
   borrowed bitmap beyond the operation that produced it. */
static void accept_result(f15_provider_result result) {
    f15_read_result d = result.display;
    int was_visible = visible_until != 0;
    if (d.clear) visible_until = 0;
    io = result;
#ifdef F15_PINNED_HMI
    f15_test_hmi(&result, now_ms());
#endif
    check((io.length != 0) == (io.output != NULL), FAIL_EVENT);
    check(d.event != F15_READ_EXPIRED, FAIL_EXPIRY);
    check(d.event != F15_READ_DROPPED, FAIL_DROPPED);
    check(d.event != F15_READ_REVOKED, FAIL_REVOKED);
    if (d.event == F15_READ_NONE) {
        check(d.expires_ms == visible_until && (d.bgra != NULL) == (visible_until != 0),
              FAIL_VISIBILITY);
        return;
    }
    if (waiting_clear) {
        check(d.event == F15_READ_CLEAR && d.clear && !d.bgra && !d.expires_ms && !was_visible, FAIL_EVENT);
        waiting_clear = 0;
        return;
    }
    if (phase == START) {
        check(d.event == (compressed ? F15_READ_PLAN_FULL : F15_READ_PLAN_NORMAL), FAIL_HANDSHAKE);
    } else if (phase == PLANNED) {
        check(d.event == F15_READ_READY, FAIL_HANDSHAKE);
    } else if (phase == READY || phase == CLEARED) {
        /* Across group boundaries a fresh turn replaces a still-visible one. */
        check(d.event == F15_READ_BITMAP && !d.clear &&
              was_visible == (phase == READY && turns != 0), FAIL_EVENT);
        verify_turn(d);
        visible_until = d.expires_ms;
        ++turns;
    } else if (phase == FIRST_TURN) {
        check(d.event == F15_READ_CLEAR && was_visible && d.clear && !d.bgra && !d.expires_ms, FAIL_EVENT);
        ++clears;
    } else {
        check(phase == NEXT_TURN && d.event == terminal && f15_read_terminal(d.event), FAIL_EVENT);
        check(d.clear && !d.bgra && !d.expires_ms && !io.length, FAIL_EVENT);
    }
    ++phase;
}

static void receive_chunk(void) {
    /* A full bitmap still spans at least three reads. Drain more per wake
       during sustained playback while keeping the smoke test fragmented. */
    static uint8_t bytes[STREAM_READ];
    size_t pos = 0;
    ssize_t n = read(STDIN_FILENO, bytes, sustained ? sizeof bytes : SMOKE_READ);
    if (n < 0 && retry()) return;
    check(n > 0, n == 0 ? FAIL_EOF : FAIL_IO);
    while (pos < (size_t)n) {
        check(phase != STOPPED, FAIL_EVENT);
        accept_result(f15_provider_read(&provider, now_ms(), bytes + pos, (size_t)n - pos));
        check(io.display.consumed && io.display.consumed <= (size_t)n - pos, FAIL_EVENT);
        pos += io.display.consumed;
    }
}

/* Drain one record, processing replies in parallel. Some records produce no
   reply. Wait only for explicit milestones and distinct capture ticks. */
static void pump(unsigned goal, uint64_t after) {
    while (io.length || waiting_clear || phase < goal || now_ms() <= after) {
        struct pollfd fds[2] = { { STDIN_FILENO, POLLIN, 0 }, { -1, POLLOUT, 0 } };
        int ready, timeout = 10;
        uint64_t now = now_ms();
        check(phase != STOPPED, FAIL_EVENT);
        check(now < limit, FAIL_DEADLINE);
        accept_result(f15_provider_read(&provider, now, NULL, 0));
        if (io.length) fds[1].fd = STDOUT_FILENO;
        if (now <= after && after - now < (uint64_t)timeout) timeout = (int)(after - now) + 1;
        check(io.wake_ms > now, FAIL_WAKE);
        if (io.wake_ms - now < (uint64_t)timeout) timeout = (int)(io.wake_ms - now);
        ready = poll(fds, 2, timeout);
        if (!ready || (ready < 0 && errno == EINTR)) continue;
        check(ready > 0, FAIL_IO);
        if (fds[0].revents) receive_chunk();
        if (phase == STOPPED || !fds[1].revents) continue;
        check(fds[1].revents & POLLOUT, FAIL_IO);
        accept_result(f15_provider_read(&provider, now_ms(), NULL, 0));
        check(io.length && io.output, FAIL_EVENT);
        {
            /* Smoke tests split even small records. Both modes advance only
               by the count actually accepted by the nonblocking pipe. */
            size_t cap = sustained ? STREAM_WRITE : (io.length > 509 ? 509 : 13);
            size_t chunk = io.length < cap ? io.length : cap;
            ssize_t sent = write(STDOUT_FILENO, io.output, chunk);
            if (sent < 0 && retry()) continue;
            check(sent > 0, FAIL_IO);
            accept_result(f15_provider_sent(&provider, now_ms(), (size_t)sent));
        }
    }
}

static uint64_t earlier(uint64_t a, uint64_t b) {
    return a < b ? a : b;
}

static uint64_t observe(f15_rx_route *route) {
    f15_rx_screen screen = { {0, 0, 0}, 1, F15_RX_NORMAL, 1, 1, 1, 1, 288, 150, 286, 150, 0, 0 };
    if (compressed) screen.mode = F15_RX_FULL;
    route->observed = sample();
    screen.observed = sample();
    accept_result(f15_provider_observe(&provider, now_ms(), route, &screen));
    return earlier(route->observed.ms, screen.observed.ms);
}

static const uint8_t *paint(int turn, f15_rx_frame *frame) {
    unsigned row;
    frame->feed = F15_RX_SECONDARY;
    if (compressed) {
        frame->bytes = turn ? sizeof idr : sizeof predicted;
        return turn ? idr : predicted;
    }
    memset(input, 160, 43200);
    memset(input + 43200, 128, 21600);
    if (turn) {
        memset(input, 0, 40 * 288);
        for (row = 10; row < 22; ++row) {
            memset(input + row * 288 + 30, 208, 8);
            memset(input + row * 288 + 92, 208, 6);
            memset(input + row * 288 + 105, 208, 5);
        }
    }
    frame->bytes = sizeof input;
    return input;
}

#ifdef F15_TEST_COREVIDEO
/* Synthesize the same test card in a native, two-plane CoreVideo buffer.
   The bottom color patch exercises both chroma channels below the banner.
   The original capture clock and session must survive the conversion. */
static const uint8_t *native_picture(void) {
    static f15_mac_i420 packed;
    CVPixelBufferRef pb = NULL;
    size_t r, c, ys, pitch;
    uint8_t *y, *uv;
    check(CVPixelBufferCreate(NULL, 288, 150, kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,
                              NULL, &pb) == 0 && pb, FAIL_PIXELS);
    CVBufferSetAttachment(pb, kCVImageBufferYCbCrMatrixKey,
                          kCVImageBufferYCbCrMatrix_ITU_R_601_4, kCVAttachmentMode_ShouldPropagate);
    check(CVPixelBufferLockBaseAddress(pb, 0) == 0, FAIL_PIXELS);
    y = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    uv = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
    ys = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
    pitch = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
    check(y && uv && ys >= 288 && pitch >= 288, FAIL_PIXELS);
    for (r = 0; r < 150; ++r) memcpy(y + r * ys, input + r * 288, 288);
    for (r = 0; r < 75; ++r) {
        for (c = 0; c < 144; ++c) {
            size_t i = r * 144 + c;
            uv[r * pitch + 2 * c] = input[43200 + i] = r > 60 ? 90 : 128;
            uv[r * pitch + 2 * c + 1] = input[54000 + i] = r > 60 ? 170 : 128;
        }
    }
    check(CVPixelBufferUnlockBaseAddress(pb, 0) == 0, FAIL_PIXELS);
    check(f15_mac_pack_nv12(pb, &packed) == 1, FAIL_PIXELS);
    CVPixelBufferRelease(pb);
    check(sizeof packed.bytes == sizeof input && !memcmp(packed.bytes, input, sizeof input), FAIL_PIXELS);
    return packed.bytes;
}
#endif

static void picture(f15_rx_route *route, int turn, int refresh) {
    f15_rx_frame f;
    const uint8_t *bytes = paint(turn, &f);
    uint64_t observed = route->observed.ms;
    f.captured = sample();
#ifdef F15_TEST_COREVIDEO
    if (terminal == F15_READ_END) bytes = native_picture();
#endif
    /* The second turn was captured just before a silent refresh. It must
       expire on capture time even though the next observation is newer. */
    if (refresh) {
        pump(CLEARED, f.captured.ms);
        observed = observe(route);
        check(observed > f.captured.ms, FAIL_REFRESH);
        pump(CLEARED, 0);
    }
    if (turn) expected_expiry = earlier(observed, f.captured.ms) + F15_RX_MAX_AGE_MS;
    accept_result(f15_provider_frame(&provider, now_ms(), route, &f, bytes, f.bytes));
    pump(READY, f.captured.ms);
}

/* The paired pipe requires a new route and screen observation after the
   preceding capture. Only the second equal picture can publish. */
static void check_pair(f15_rx_route *route) {
    (void)observe(route);
    pump(READY, 0);
    waiting_clear = 1;
    picture(route, 1, 0);
    (void)observe(route);
    pump(READY, 0);
    picture(route, 1, 0);
}

/* A missed pacing tick must not leave the first bitmap in the pipe while
   this thread prepares the blank CoreVideo frame. Wait for the reply AND
   the scheduled tick, keeping the original clock and receiver deadlines. */
static void before_stream_blank(uint64_t due) {
    pump(FIRST_TURN, due);
    check(phase == FIRST_TURN && visible_until && !io.length, FAIL_EVENT);
    check(now_ms() < visible_until, FAIL_LATE);
}

int main(int argc, char **argv) {
    f15_rx_sample end;
    f15_rx_route route = { {0, 0, 0}, F15_RX_WAZE, 1 };
    uint64_t due;
    unsigned group, groups, period;
    check(argc == 2 || (argc == 3 && strcmp(argv[2], "stream") == 0), FAIL_EVENT);
    sustained = argc == 3;
    groups = sustained ? STREAM_GROUPS : 1;
    period = sustained ? FRAME_MS : 0;
    paired = !sustained && strcmp(argv[1], "paired") == 0;
    if (paired) terminal = F15_READ_YIELD;
    else if (strcmp(argv[1], "factory") == 0) terminal = F15_READ_FACTORY;
    else if (strcmp(argv[1], "yield") == 0) terminal = F15_READ_YIELD;
    else {
        check(strcmp(argv[1], "end") == 0, FAIL_EVENT);
        terminal = F15_READ_END;
    }
    compressed = terminal == F15_READ_FACTORY;
    check(signal(SIGPIPE, SIG_IGN) != SIG_ERR, FAIL_IO);
    limit = now_ms() + 6000 + 3 * groups * period;
    nonblocking(STDIN_FILENO);
    nonblocking(STDOUT_FILENO);
    await_start();
    route.observed = sample();
    accept_result(f15_provider_open(&provider, now_ms(), &route, compressed ? F15_RX_FULL : F15_RX_NORMAL,
                                    compressed ? F15_RX_ANNEXB : F15_RX_I420));
    pump(PLANNED, 0);
    (void)observe(&route);
    pump(READY, 0);
    /* One handshake, then either a short smoke test or 300 timed pictures.
       Pace against absolute deadlines to avoid accumulating decoder latency.
       Only the schedule is synthetic. Capture timestamps use the real clock. */
    due = now_ms();
    for (group = 0; group < groups; ++group) {
        if (group) phase = READY;
        due += period;
        pump(READY, due);
        if (paired) check_pair(&route);
        else picture(&route, 1, 0);
        if (period) {
            due += period;
            before_stream_blank(due);
        }
        if (paired) {
            pump(FIRST_TURN, 0);
            (void)observe(&route);
            pump(FIRST_TURN, 0);
        }
        picture(&route, 0, 0);
        due += period;
        pump(CLEARED, period ? due : 0);
        /* The I420 smoke test adds a silent blank. Never repeat a dependent P-picture. */
        if (!period && !compressed && !paired) picture(&route, 0, 0);
        if (paired) check_pair(&route);
        else picture(&route, 1, 1);
        pump(NEXT_TURN, 0);
        check(visible_until && !io.length, FAIL_EVENT);
    }
    check(turns == groups * 2 && clears == groups, FAIL_EVENT);
    end = sample();
    accept_result(f15_provider_finish(&provider, now_ms(), terminal, &end));
    check(io.display.clear && !visible_until && !io.display.bgra && !io.display.expires_ms && io.length, FAIL_EVENT);
    finishing = 1;
    pump(STOPPED, 0);
    return 0;
}
