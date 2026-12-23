// Opt-in Apple Standard simulator review. These types never cross into the
// route provider. Only full-screen Waze cards provide maneuver distances.
#pragma once
#include "f15_visual_review.h"

namespace f15standard {
constexpr int windowWidth = 1520, windowHeight = 1416;
constexpr int originX = 20, originY = 124;
constexpr int width = 832, height = 656, bytes = width * height * 4;
constexpr int controlsShift = 154, mapOffset = 220;
constexpr uint64_t duration = 30000;

inline bool matches(uint32_t w, uint32_t h, double scale) {
    return w == windowWidth && h == windowHeight && scale == 2;
}

struct Box {
    int x, y, w, h;
};
constexpr Box primary{218, 50, 128, 112};
constexpr Box distance{344, 75, 442, 68};
constexpr Box secondary{740, 290, 80, 62};
constexpr Box mapArea{392, mapOffset + 128, 218, 306};
constexpr Box lower(Box b) {
    return {b.x, b.y + controlsShift, b.w, b.h};
}

enum class Turn { none, left, right };
enum class Trace { absent, leftJog, rightJog, ambiguous };
enum class Tone { unknown, light, dark };
struct Card {
    Turn turn = Turn::none, then = Turn::none;
    char digits[6] = {};
    int unit = 0;
};
struct Reading {
    Card card{};
    Trace map = Trace::absent;
    Tone tone = Tone::unknown;
};

enum class Phase { empty, checking, confirmed, history, map, oldMap, ended, error };
struct Display {
    Phase phase = Phase::empty;
    Turn lastTurn = Turn::none, then = Turn::none;
    Trace shape = Trace::absent;
    Tone tone = Tone::unknown;
    uint64_t seenAt = 0;
    f15_visual_result full{};
};

struct Session {
    uint64_t start = 0, clock = 0, last = 0, expires = 0;
    uint64_t turnAt = 0, mapAt = 0;
    Turn turn = Turn::none;
    Trace map = Trace::absent;
    Reading previous{};
    Display view{};
    unsigned checked = 0, matches = 0, shapes = 0, expired = 0;
    uint8_t surface[F15_VISUAL_PREVIEW_BYTES] = {};

    void begin(uint64_t now);
    void clear();
    void end(Phase reason = Phase::ended);
    void push(uint64_t now, uint64_t captured, const Reading &reading);
    void tick(uint64_t now);

  private:
    void withdraw();
    void remember();
    void fullScreen(const Card &card);
    void dashboard(Trace trace);
};

// The sample adapter validates the window size and fills just the rectangles
// above. No map labels, text from other apps or window names are transcribed.
Reading read(const uint8_t (&pixels)[bytes]);
} // namespace f15standard
