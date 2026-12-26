// Desktop replay only. The caller supplies both complete images and all
// observation evidence. No capture, device discovery or vehicle output.
#include "f15_card.h"
#include "f15_card_png.hpp"
#include "f15_recovery_file.h"
#include "banner_fixture.hpp"
#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>

namespace {
using f15png::Bytes;
constexpr size_t frame_size = F15_CARD_STRIDE * F15_CARD_HEIGHT;

int failed(const f15_incident& incident) {
    const int saved = f15_rescue_save({nullptr, f15_rescue_file}, &incident);
    std::fprintf(stderr, "Card replay failed. %s\n", saved ?
                 "Saved .f15-recovery/last-incident.json" : "Recovery log unavailable.");
    return 1;
}

int rejected() {
    std::fputs("Expected --version, --self-test, --demo or --pair[-metric|-imperial] [--supervised] with valid offline input.\n", stderr);
    return 2;
}

int write_all(f15_incident& incident, const void* data, size_t size) {
    incident.stage = F15_STAGE_OUTPUT;
    if (std::fwrite(data, 1, size, stdout) != size || std::fflush(stdout))
        return failed(incident);
    return 0;
}

uint64_t big_endian(const uint8_t* p) {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value = value * 256 + p[i];
    return value;
}

struct Pair {
    uint64_t session, route1, capture1, route2, capture2;
    const uint8_t *first, *second;
};

// Only the generated 100 m fixture must light both areas.
bool white(const Bytes& pixels, int left, int right) {
    for (int y = 20; y < 120; ++y)
        for (int x = left; x < right; ++x)
            if (!std::memcmp(&pixels[4 * (y * F15_READ_WIDTH + x)], "\xff\xff\xff\xff", 4))
                return true;
    return false;
}

enum class Mode { Pair, Supervised, Demo, SelfTest };

int replay(const Pair& pair, Mode mode, f15_incident& incident, uint32_t units = 0) {
    incident.stage = F15_STAGE_SETUP;
    std::unique_ptr<f15_card> state(new f15_card{});
    Bytes pixels(F15_READ_BYTES);
    const int opened = units ? f15_card_open_units(state.get(), pair.session, units)
                             : f15_card_open(state.get(), pair.session);
    if (!opened) return rejected();

    // Replay the original monotonic capture times. The SDK checks route age,
    // route <= capture, clock ordering, geometry and two-frame agreement.
    incident.stage = F15_STAGE_RENDER;
    auto push = [&](uint64_t route, uint64_t capture, const uint8_t* image) {
        const f15_card_frame frame{pair.session, route, capture, 1, 1, 1,
                                   F15_CARD_WIDTH, F15_CARD_HEIGHT, F15_CARD_STRIDE};
        return f15_card_push(state.get(), capture, &frame, image, frame_size).display;
    };
    const auto first = push(pair.route1, pair.capture1, pair.first);
    if (first.event == F15_READ_INVALID) return rejected();
    if ((first.event != F15_READ_NONE && first.event != F15_READ_CLEAR) || first.bgra)
        return failed(incident);
    const auto second = push(pair.route2, pair.capture2, pair.second);
    if (second.event == F15_READ_INVALID) return rejected();
    const bool match = second.event == F15_READ_BITMAP;
    if (match) {
        if (first.event != F15_READ_NONE || !second.bgra || second.expires_ms <= pair.capture2)
            return failed(incident);
        // SDK storage expires at stop. Never encode or persist the source.
        std::memcpy(pixels.data(), second.bgra, pixels.size());
    } else if (second.bgra || (second.event != F15_READ_NONE &&
               second.event != F15_READ_CLEAR && second.event != F15_READ_EXPIRED)) {
        return failed(incident);
    }
    incident.stage = F15_STAGE_SHUTDOWN;
    const auto end = f15_card_stop(state.get(), F15_READ_END).display;
    if (end.event != F15_READ_END || !end.clear || end.bgra) return failed(incident);

    incident.stage = F15_STAGE_RENDER;
    const bool generated = mode == Mode::Demo || mode == Mode::SelfTest;
    if (generated && (!match || !white(pixels, 40, 140) || !white(pixels, 140, F15_READ_WIDTH)))
        return failed(incident);
    // Let a supervisor distinguish an intentional empty result from a child
    // that quit with status zero before writing a picture.
    if (!match) return mode == Mode::Supervised ? 3 : 0;
    incident.stage = F15_STAGE_ENCODE;
    Bytes png;
    if (!f15png::preview(pixels, F15_READ_WIDTH, F15_READ_HEIGHT, png)) return failed(incident);
    if (mode == Mode::SelfTest) {
        const char passed[] = "F15 card passed.\n";
        return write_all(incident, passed, sizeof passed - 1);
    }
    return write_all(incident, png.data(), png.size());
}

int run(int argc, char** argv, f15_incident& incident) {
    if (argc != 2 && argc != 3) return rejected();
    const uint32_t units = !std::strcmp(argv[1], "--pair-metric") ? F15_CARD_METRIC :
                           !std::strcmp(argv[1], "--pair-imperial") ? F15_CARD_IMPERIAL : 0;
    const bool pair = units || !std::strcmp(argv[1], "--pair");
    const bool supervised = argc == 3 && pair && !std::strcmp(argv[2], "--supervised");
    if (argc != 2 && !supervised) return rejected();
    if (!std::strcmp(argv[1], "--version")) {
        const char version[] = "f15-card 1 " F15_BUILD_ID " macOS bench\n";
        return write_all(incident, version, sizeof version - 1);
    }
    const bool self_test = !std::strcmp(argv[1], "--self-test");
    if (!self_test && isatty(STDOUT_FILENO)) return rejected();
    if (self_test || !std::strcmp(argv[1], "--demo")) {
        const f15card_test::Banner banner;
        return replay({1, 100, 100, 200, 200, banner.data(), banner.data()},
                      self_test ? Mode::SelfTest : Mode::Demo, incident);
    }
    if (!pair || isatty(STDIN_FILENO)) return rejected();

    incident.stage = F15_STAGE_INPUT;
    // F15W, version 1, active Waze + visible + permitted, reserved zero.
    constexpr uint8_t prefix[] = {'F', '1', '5', 'W', 1, 7, 0, 0};
    constexpr size_t header = 48;
    Bytes input(header + 2 * frame_size);
    const bool complete = std::fread(input.data(), 1, input.size(), stdin) == input.size() &&
                          std::fgetc(stdin) == EOF;
    if (std::ferror(stdin)) return failed(incident);
    const auto* p = input.data();
    if (!complete || std::memcmp(p, prefix, sizeof prefix)) return rejected();
    return replay({big_endian(p + 8), big_endian(p + 16), big_endian(p + 24),
                   big_endian(p + 32), big_endian(p + 40), p + header, p + header + frame_size},
                  supervised ? Mode::Supervised : Mode::Pair, incident, units);
}
} // namespace

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    f15_incident incident{F15_INCIDENT_ABI, F15_AREA_CARD, F15_STAGE_SETUP, F15_REASON_FAILURE, 0};
    try {
        return run(argc, argv, incident);
    } catch (...) {
        incident.reason = F15_REASON_EXCEPTION;
        return failed(incident);
    }
}
