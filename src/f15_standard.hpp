// Opt-in Apple Standard simulator review. These types never cross into the
// route provider. Only an explicit turn card can supply a distance.
#pragma once
#include "f15_visual_review.h"

namespace f15standard {
constexpr int windowWidth = 1520, windowHeight = 1416;
constexpr int originX = 20, originY = 124;
constexpr int width = 832, height = 656, imageBytes = width * height * 4;
// In the compact Dashboard the same turn card sits 75 native pixels
// higher. Keep the two symbol masks separate. Only a unique symbol
// unlocks a distance mask, always at that symbol's own position.
constexpr int widgetX = 648, widgetY = 80, widgetHeight = 164;
constexpr int compactY = 5, compactHeight = 112;
constexpr int compactOffset = imageBytes + width * widgetHeight * 4;
constexpr int bytes = compactOffset + width * compactHeight * 4;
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
constexpr Box compactIcon{primary.x, 0, primary.w, primary.h};
constexpr Box compactLine{distance.x, distance.y - primary.y, distance.w, distance.h};
constexpr Box secondary{740, 290, 80, 62};
constexpr Box mapArea{392, mapOffset + 128, 218, 306};
static_assert(distance.x + distance.w + widgetX <= 1480 && distance.y + distance.h <= widgetHeight &&
              primary.y + primary.h <= widgetHeight && widgetHeight + widgetY <= 888, "Widget extent");
static_assert(compactY >= 0 && compactY < widgetY && compactIcon.h <= compactHeight &&
              compactLine.y >= 0 && compactLine.y + compactLine.h <= compactHeight, "Compact extent");
constexpr Box lower(Box b) {
    return {b.x, b.y + controlsShift, b.w, b.h};
}

enum class Turn { none, left, right, uLeft, uRight };
enum class Widget { none, regular, compact, conflict };
struct WidgetMatch {
    Widget position;
    Turn turn;
};
// Both symbol rectangles must already be copied into a Standard scratch buffer.
WidgetMatch widgetMatch(const uint8_t *pixels);
enum class Trace { absent, leftJog, rightJog, ambiguous };
enum class Tone { unknown, light, dark };
// Selected from Waze's own setting before each Mac test. Pixels cannot
// distinguish a completely erased "i" in "mi" from a genuine "m".
enum class Units { metric, imperial };
bool accepts(Units family, int unit);
struct Card {
    Turn turn = Turn::none, then = Turn::none;
    char digits[6] = {};
    int unit = 0;
    bool widget = false, compact = false;
};
struct Reading {
    Card card{};
    Trace map = Trace::absent;
    Tone tone = Tone::unknown;
    // Withdrawal only. This visual hint can never assert a route event.
    bool idleLayout = false;
};

enum class Phase { empty, checking, confirmed, history, map, oldMap, ended, error, late, unitConflict, idleLayout };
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
    unsigned checked = 0, matches = 0, widgets = 0, shapes = 0, expired = 0;
    uint8_t surface[F15_VISUAL_PREVIEW_BYTES] = {};

    void begin(uint64_t now);
    void clear();
    void end(Phase reason = Phase::ended);
    void push(uint64_t now, uint64_t captured, const Reading &reading);
    void tick(uint64_t now);

  private:
    void withdraw();
    void remember();
    void observeCard(const Card &card);
    void dashboard(Trace trace);
};

// The sample adapter validates the window size and fills just the rectangles
// above. No map labels, text from other apps or window names are transcribed.
Reading read(const uint8_t (&pixels)[bytes]);
} // namespace f15standard
