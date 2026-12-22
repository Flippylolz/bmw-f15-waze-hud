// macOS-only fault injection at the CLI boundary. Start with the real
// recognizer, renderer and fixture. Mutate one result or I/O operation.
#include "f15_card.h"
#include "f15_recovery_file.h"
#include <cassert>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <vector>
#include <zlib.h>

namespace {
enum Fault {
    None, EarlyImage, EarlyPointer, EarlyClear, InvalidEvent, NoImage,
    LatePointer, NoPointer, Stale, NoArrow, NoDistance, BadEnd, NoClear,
    EndPointer, Compression, Exception
};
Fault fault;
int tty = -1;
int fake_isatty(int fd) { return tty == fd; }
FILE *input_file, *output_file;
int fail_read(void*, char*, int) { errno = EIO; return -1; }
int fail_write(void*, const char*, int) { errno = ENOSPC; return -1; }
int fake_compress(Bytef* dst, uLongf* len, const Bytef* src, uLong size, int level) {
    if (fault == Exception) throw 42;
    return fault == Compression ? Z_MEM_ERROR : compress2(dst, len, src, size, level);
}

unsigned saves;
f15_incident saved;
int record(void* context, const f15_incident* event) {
    assert(!context && event && event->version == F15_INCIDENT_ABI);
    assert(event->area == F15_AREA_CARD && event->tick_ms == 0);
    ++saves;
    saved = *event;
    return fault != Exception;
}

uint8_t altered[F15_READ_BYTES];
f15_provider_result fake_push(f15_card* card, uint64_t now, const f15_card_frame* frame,
                              const uint8_t* src, size_t size) {
    auto result = f15_card_push(card, now, frame, src, size);
    auto& d = result.display;
    if (d.event == F15_READ_NONE) {
        if (fault == EarlyImage) d.event = F15_READ_BITMAP;
        if (fault == EarlyPointer) d.bgra = altered;
        if (fault == EarlyClear) d.event = F15_READ_CLEAR;
    } else {
        assert(d.event == F15_READ_BITMAP && d.bgra);
        if (fault == InvalidEvent) d = {0, F15_READ_IO_ERROR, 1, nullptr, 0};
        if (fault == NoImage) d = {0, F15_READ_CLEAR, 1, nullptr, 0};
        if (fault == LatePointer) d.event = F15_READ_NONE;
        if (fault == NoPointer) d.bgra = nullptr;
        if (fault == Stale) d.expires_ms = now;
        if (fault == NoArrow || fault == NoDistance) {
            std::memcpy(altered, d.bgra, sizeof altered);
            for (int y = 0; y < F15_READ_HEIGHT; ++y) {
                auto* row = altered + 4 * y * F15_READ_WIDTH;
                if (fault == NoArrow) std::memset(row, 0, 4 * 140);
                else std::memset(row + 4 * 140, 0, 4 * (F15_READ_WIDTH - 140));
            }
            d.bgra = altered;
        }
    }
    return result;
}

f15_provider_result fake_stop(f15_card* card, uint32_t reason) {
    auto result = f15_card_stop(card, reason);
    if (fault == BadEnd) result.display.event = F15_READ_INVALID;
    if (fault == NoClear) result.display.clear = 0;
    if (fault == EndPointer) result.display.bgra = altered;
    return result;
}
} // namespace

#undef stdin
#undef stdout
#define stdin input_file
#define stdout output_file
#define isatty fake_isatty
#define compress2 fake_compress
#define f15_rescue_file record
#define f15_card_push fake_push
#define f15_card_stop fake_stop
#define main waze_card_main
#include "../tools/waze_card.cpp"
#undef main
#undef f15_card_stop
#undef f15_card_push
#undef f15_rescue_file
#undef compress2
#undef isatty
#undef stdout
#undef stdin

int main() {
    const uint8_t bytes[] = {0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10};
    assert(big_endian(bytes) == UINT64_C(0xfedcba9876543210));
    char name[] = "f15-card", pair[] = "--pair", check[] = "--self-test";
    char* args[] = {name, pair, nullptr};
    for (int fd : {STDIN_FILENO, STDOUT_FILENO}) {
        tty = fd;
        assert(waze_card_main(2, args) == 2);
    }
    tty = -1;
    assert(!saves);
    auto expect = [&](Fault mode, uint32_t stage, bool buffered = false) {
        fault = mode;
        std::vector<char> buf(8192);
        input_file = funopen(nullptr, fail_read, nullptr, nullptr, nullptr);
        output_file = funopen(nullptr, nullptr, fail_write, nullptr, nullptr);
        assert(input_file && output_file);
        assert(!setvbuf(output_file, buf.data(), buffered ? _IOFBF : _IONBF, buf.size()));
        saves = 0;
        assert(waze_card_main(2, args) == 1);
        assert(saves == 1 && saved.stage == stage);
        assert(saved.reason == unsigned(mode == Exception ? F15_REASON_EXCEPTION : F15_REASON_FAILURE));
        std::fclose(input_file);
        std::fclose(output_file);
    };
    expect(None, F15_STAGE_INPUT);
    args[1] = check;
    for (Fault mode : {EarlyImage, EarlyPointer, EarlyClear, InvalidEvent, NoImage,
                       LatePointer, NoPointer, Stale, NoArrow, NoDistance})
        expect(mode, F15_STAGE_RENDER);
    for (Fault mode : {BadEnd, NoClear, EndPointer}) expect(mode, F15_STAGE_SHUTDOWN);
    expect(Compression, F15_STAGE_ENCODE);
    expect(Exception, F15_STAGE_ENCODE);
    expect(None, F15_STAGE_OUTPUT);
    expect(None, F15_STAGE_OUTPUT, true);
    std::puts("Card replay rejected bad SDK results, terminal streams, I/O and PNG failures.");
}
