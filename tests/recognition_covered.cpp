// Generated Standard Dashboard cards. Default to the short regression test.
// With a seed, emit aggregate data for a wider stress run. A wrong reading
// exits 1 even if the second observation failed to confirm it.
#include "../tools/standard_drawing.hpp"
#include <kombi_defs.hpp>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
namespace fs = f15standard;
constexpr int width = 352, height = fs::distance.h;
uint8_t frame[fs::bytes];
standard_drawing::Drawing board{frame};
fs::Session session;

// Keep every draw in order. Only separable labels consume cover parameters.
uint32_t state;
bool fourCorners, checkPairs;
int pick(int n) {
    state = state * 1664525u + 1013904223u;
    return (state >> 8) % n;
}

uint8_t *pixel(int x, int y) {
    return frame + fs::imageBytes + 4 * ((fs::distance.y + y) * fs::width + fs::distance.x + x);
}

struct Strip {
    uint8_t rows[height][4 * fs::distance.w];
    Strip() {
        for (int y = 0; y < height; ++y) std::memcpy(rows[y], pixel(0, y), sizeof rows[y]);
    }
    void restore() const {
        for (int y = 0; y < height; ++y) std::memcpy(pixel(0, y), rows[y], sizeof rows[y]);
    }
    bool changed() const {
        for (int y = 0; y < height; ++y)
            if (std::memcmp(pixel(0, y), rows[y], sizeof rows[y])) return true;
        return false;
    }
};

struct Card {
    int bg, fg, shift;
    bool night, right, uTurn;
    std::string digits;

    int range() const { return night ? 255 - bg : bg; }
    int contrast(int x, int y) const { return night ? *pixel(x, y) - bg : bg - *pixel(x, y); }
    void shade(int x, int y, int c) const { std::memset(pixel(x, y), bg + (night ? c : -c), 3); }
    fs::Turn turn() const {
        if (uTurn) return right ? fs::Turn::uRight : fs::Turn::uLeft;
        return right ? fs::Turn::right : fs::Turn::left;
    }
};

// Core Text supplies independent outlines. Vary width, spacing and fractional
// placement while retaining the original trial's single-precision transforms.
void drawLabel(const Card &card, int face, int cap) {
    const CFStringRef names[] = {
        CFSTR("HelveticaNeue-Bold"), CFSTR("Arial-BoldMT"), CFSTR("Verdana-Bold"),
        CFSTR("Helvetica-Bold"), CFSTR("HelveticaNeue-Medium"), CFSTR("AvenirNext-DemiBold"),
        CFSTR("ArialMT"), CFSTR("TrebuchetMS-Bold"), CFSTR("HelveticaNeue-CondensedBold"),
        CFSTR("AvenirNext-Bold"), CFSTR("Menlo-Bold"), CFSTR("TimesNewRomanPS-BoldMT")
    };
    CTFontRef font = CTFontCreateWithName(names[face], 100, nullptr);
    assert(font);
    CFStringRef actual = CTFontCopyPostScriptName(font);
    if (!actual || !CFEqual(actual, names[face])) {
        std::fprintf(stderr, "Missing exact font at index %d. Refusing substitution.\n", face);
        std::exit(2);
    }
    CFRelease(actual);
    uint8_t mask[height][width]{};
    auto gray = CGColorSpaceCreateDeviceGray();
    auto ctx = CGBitmapContextCreate(mask, width, height, 8, width, gray, kCGImageAlphaNone);
    CGColorSpaceRelease(gray);
    assert(ctx);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetGrayFillColor(ctx, 1, 1);
    const float sy = cap / CTFontGetCapHeight(font);
    const float sx = (.74f + pick(35) / 100.f) * sy;
    const int gap = 3 + pick(6);
    const float dx = pick(100) / 100.f, dy = pick(100) / 100.f;
    int x = 0;
    for (UniChar ch : card.digits + " m") {
        if (ch == ' ') { x += 15; continue; }
        CGGlyph glyph;
        const bool present = CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1);
        assert(present);
        auto path = CTFontCreatePathForGlyph(font, glyph, nullptr);
        assert(path);
        auto box = CGPathGetPathBoundingBox(path);
        auto transform = CGAffineTransformMake(sx, 0, 0, sy, x - box.origin.x * sx + dx, 14 + dy);
        auto placed = CGPathCreateCopyByTransformingPath(path, &transform);
        assert(placed);
        CGContextAddPath(ctx, placed);
        CGContextFillPath(ctx);
        CGPathRelease(placed);
        CGPathRelease(path);
        x = int(std::round(x + box.size.width * sx)) + gap;
        assert(x < width);
    }
    CGContextRelease(ctx);
    CFRelease(font);
    for (int y = 0; y < height; ++y)
        for (int i = 0; i < width; ++i)
            board.set(fs::distance.x + 25 + card.shift + i, fs::distance.y + y, mask[y][i]);
}

void blur(int mode) {
    if (!mode) return;
    Strip before;
    const int center = mode == 1 ? 6 : 1;
    const int divisor = (center + 2) * (center + 2);
    for (int y = 1; y < height - 1; ++y) for (int x = 1; x < width - 1; ++x) {
        int sum = 0;
        for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j)
            sum += (i ? 1 : center) * (j ? 1 : center) * before.rows[y + j][4 * (x + i)];
        std::memset(pixel(x, y), sum / divisor, 3);
    }
}

struct Counts {
    int exact = 0, blank = 0, wrong = 0, confirmed = 0;
    void score(const Card &card) {
        const auto first = fs::read(frame);
        const auto &r = first.card;
        const bool absent = r.turn == fs::Turn::none;
        const bool match = r.turn == card.turn() && r.widget && !r.compact &&
                           r.unit == cp::kombi::U_M && r.digits == card.digits;
        if (absent) ++blank;
        else if (match) ++exact;
        else ++wrong;

        // Test all short controls twice and repeat any wider-run error.
        // An identical clipped digit can survive temporal confirmation.
        if (!checkPairs && (absent || match)) return;
        session.begin(100);
        session.push(205, 200, first);
        if (session.view.phase == fs::Phase::confirmed) std::exit(1);
        frame[2] ^= 1;  // Outside the symbol and distance masks.
        session.push(355, 350, fs::read(frame));
        frame[2] ^= 1;
        const bool shown = session.view.phase == fs::Phase::confirmed;
        if (absent || match) {
            if (shown != match) std::exit(1);
        } else if (shown) ++confirmed;
    }
    bool passed(int expected) const {
        return exact > 0 && !wrong && exact + blank == expected;
    }
    void print(uint32_t seed, const char *group) const {
        std::printf("%u,%s,%d,%d,%d,%d,%d\n", seed, group, exact + blank + wrong, exact, blank, wrong, confirmed);
    }
} clean, fringe, covered;
int separable = 0, lightFringes = 0;
constexpr int masksPerCard = 10;

// Derive each box from generated ink. Three solid samples define a column.
// The last column's longest continuous stroke locates the fringe control.
struct Run {
    int left, right, top, bottom, peak, length;
};
std::vector<Run> segments(const Card &card) {
    std::vector<Run> list;
    for (int x = 0; x < fs::distance.w; ++x) {
        int count = 0, top = height, bottom = -1, span = 0, peak = 0, length = 0;
        for (int y = 0; y < height; ++y) {
            if (card.contrast(x, y) <= card.range() / 2) { span = 0; continue; }
            ++count;
            top = std::min(top, y);
            bottom = y;
            if (++span > length) { length = span; peak = y - span / 2; }
        }
        if (count < 3) continue;
        if (list.empty() || list.back().right + 1 != x)
            list.push_back({x, x, top, bottom, peak, length});
        else {
            auto &r = list.back();
            r = {r.left, x, std::min(r.top, top), std::max(r.bottom, bottom), peak, length};
        }
    }
    return list;
}

void obscure(const Card &card, const Run &r) {
    const int w = r.right - r.left + 1, h = r.bottom - r.top + 1;
    const int extent = (11 + pick(60)) * w / 100;
    const int depth = (24 + pick(57)) * h / 100;
    const int slope = pick(73) - 36;
    // Original sampling doubles the lower-left case and omits lower-right.
    const int side = pick(4), retained = pick(3) == 0 ? pick(42) : 0;
    for (int j = 0; j < depth; ++j) {
        const int edge = extent + slope * (2 * j - depth) / 200;
        for (int i = 0; i < std::min(edge, w); ++i) {
            const int x = side == 3 || (fourCorners && side == 2) ? r.right - i : r.left + i;
            const int y = side == 0 || side == 3 ? r.top + j : r.bottom - j;
            card.shade(x, y, card.contrast(x, y) * retained / 100);
        }
    }
}

void trial(int index) {
    Card c{};
    const int cap = 33 + pick(20);
    c.bg = 158 + pick(98);
    c.fg = pick(56);
    c.night = pick(2);
    if (c.night) { c.bg = pick(65); c.fg = 203 + pick(53); }
    if (fourCorners) {
        c.digits = {char('1' + pick(9)), char('0' + pick(10))};
    } else {
        c.digits = {char("359086"[pick(6)]), char("0359086"[pick(7)])};
        if (c.digits[0] == '0') c.digits[0] = '8';
        if (c.digits[0] == c.digits[1]) c.digits[1] = '0';
    }
    if (index % 3 == 1 && c.digits.find('0') == std::string::npos) c.digits += '0';
    c.shift = pick(7) - 3;
    c.right = pick(2);
    c.uTurn = pick(2);

    std::memset(frame, 0, sizeof frame);
    if (c.uTurn) board.returnTurn(c.right);
    else board.line(c.right, false);
    drawLabel(c, index % 12, cap);
    board.toWidget();
    board.tint(c.bg, c.fg);
    board.mapBackground(c.night);
    board.make(c.right ? -1 : 1, 501, 348, 0, c.night);
    blur(pick(3));
    clean.score(c);

    const auto runs = segments(c);
    if (runs.size() != c.digits.size() + 1) return;  // One extra glyph for m.
    ++separable;
    const Strip original;
    const auto &last = runs[c.digits.size() - 1];
    if (c.bg >= 164 && last.length >= 3) {
        ++lightFringes;
        for (int y = 0; y < height; ++y) {
            const int d = std::abs(y - last.peak);
            c.shade(last.right + 1, y, std::max(0, c.bg * 35 / 100 - 7 * d));
            c.shade(last.right + 2, y, std::max(0, c.bg * 19 / 100 - 4 * d));
            c.shade(last.right + 3, y, std::max(0, c.bg / 10 + 2 - d));
            c.shade(last.right + 4, y, std::max(0, c.bg / 10 - 6 - d));
        }
        fringe.score(c);
        original.restore();
    }
    bool changed = false;
    for (int i = 0; i < masksPerCard; ++i) {
        obscure(c, runs[pick(int(c.digits.size()))]);
        if (checkPairs && !changed) changed = original.changed();
        covered.score(c);
        original.restore();
    }
    if (checkPairs && !changed) {
        std::fprintf(stderr, "Generated card %d: masks left the entire label unchanged\n", index);
        std::exit(1);
    }
}
} // namespace

int main(int argc, char **argv) {
    uint32_t seed = 0;
    int cards = 5400;
    // Revisit generated cards whose clipped 2, 9, 4, 8 or slashed 0 once
    // looked like a 7, 3, 1, 6 or 9. Start at the PRNG state before each
    // label. This regenerates all ten masks, including each failure, without
    // relying on exact font segmentation in thousands of earlier cards.
    if (argc == 1) {
        struct Regression { uint32_t before; int index; bool corners; bool slashed = false; };
        const Regression examples[] = {
            {2617403528u, 4699, true}, {1079622556u, 2368, true},
            {1255175867u, 2737, true}, {3390902305u, 3423, true},
            {673616133u, 5098, true, true}, {1899995891u, 5268, true},
            {721217866u, 2314, true, true}, {3457472429u, 1741, true},
            {2988294101u, 1488, false}, {2742011998u, 3984, false}
        };
        cards = int(sizeof examples / sizeof *examples);
        checkPairs = true;
        for (const auto &example : examples) {
            fourCorners = example.corners;
            state = example.before;
            const int prior = clean.exact, priorSegments = separable, priorBlanks = covered.blank;
            trial(example.index);
            // A clean slashed zero itself can be withheld.
            if ((!example.slashed && clean.exact == prior) || priorSegments == separable) {
                std::fprintf(stderr, "Generated card %d (font index %d, state %u): %s\n",
                             example.index, example.index % 12, example.before,
                             priorSegments == separable ? "glyphs did not separate" :
                                                          "required clean label not recognized");
                return 1;
            }
            // Naturally unreadable controls cannot supply the evidence
            // that obscuring a previously readable number suppresses it.
            if (clean.exact > prior && covered.blank == priorBlanks) {
                std::fprintf(stderr, "Generated card %d: no damaged variant was withheld\n", example.index);
                return 1;
            }
        }
    } else {
        fourCorners = argc == 3 && !std::strcmp(argv[2], "--four-corners");
        if ((argc != 2 && !fourCorners) || std::strspn(argv[1], "0123456789") != std::strlen(argv[1]))
            return 2;
        const auto n = std::strtoull(argv[1], nullptr, 10);
        if (!n || n > UINT32_MAX) return 2;
        state = seed = uint32_t(n);
        for (int i = 0; i < cards; ++i) trial(i);
    }
    std::puts("seed,group,frames,exact,blank,wrong,wrong_confirmed");
    clean.print(seed, "clean");
    fringe.print(seed, "fringe");
    covered.print(seed, "covered");
    // The three night cases have no light fringe. Require all separable
    // labels and every daylight fringe in the short regression.
    if (!clean.passed(cards) || !fringe.passed(lightFringes) ||
        !covered.passed(separable * masksPerCard) || !covered.blank) return 1;
    if (!seed && (separable != cards || lightFringes != cards - 3)) return 1;
    return 0;
}
