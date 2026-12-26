// Optional macOS negative controls. Original icons and typed synthetic
// labels only. Exercise the reader before the two-picture confirmation.
#include "../tools/standard_drawing.hpp"
#include "f15_read_banner.hpp"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
using namespace cp::kombi;
using f15standard::Turn;
using f15card_test::Banner;
constexpr int width = 352, height = 68;
using Mask = std::array<uint8_t, width * height>;

// Core Text takes UTF-16 code units. All test characters fit in a single
// unit. Require an actual glyph in the requested face, with no fallback.
Mask typeset(CFStringRef face, int cap, int gap, const std::u16string &text, int decimal = 255, bool wipe = false) {
    auto font = CTFontCreateWithName(face, 100, nullptr);
    assert(font);
    auto actual = CTFontCopyPostScriptName(font);
    assert(actual && CFEqual(actual, face));
    CFRelease(actual);
    auto gray = CGColorSpaceCreateDeviceGray();
    assert(gray);
    Mask image{};
    auto context = CGBitmapContextCreate(image.data(), width, height, 8, width, gray, kCGImageAlphaNone);
    CGColorSpaceRelease(gray);
    assert(context);
    CGContextSetShouldAntialias(context, true);
    const double sy = cap / CTFontGetCapHeight(font), sx = .9 * sy;
    int x = 0;
    for (UniChar ch : text) {
        if (ch == ' ') {
            x += 15;
            continue;
        }
        CGGlyph glyph;
        assert(CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1));
        auto path = CTFontCreatePathForGlyph(font, glyph, nullptr);
        assert(path);
        auto box = CGPathGetPathBoundingBox(path);
        auto move = CGAffineTransformMake(sx, 0, 0, sy, x - box.origin.x * sx, 14);
        auto placed = CGPathCreateCopyByTransformingPath(path, &move);
        assert(placed);
        const double level = ch == '.' || ch == ',' ? decimal / 255. : 1.;
        CGContextSetGrayFillColor(context, wipe && !x ? 0. : level, 1.);
        CGContextAddPath(context, placed);
        CGContextFillPath(context);
        CGPathRelease(placed);
        CGPathRelease(path);
        x += int(std::round(box.size.width * sx)) + gap;
        assert(x < width);
    }
    CGContextRelease(context);
    CFRelease(font);
    return image;
}

struct Score {
    int frames = 0, exact = 0, wrong = 0;
    void record(bool present, bool matches) {
        ++frames;
        if (present) ++(matches ? exact : wrong);
    }
};

enum Profile { Full, Widget, Native, Dashboard };
uint8_t full[f15standard::bytes], widget[f15standard::bytes];
standard_drawing::Drawing board{full}, split{widget};
Banner native(true, false), dashboard(true, true);

struct Group {
    Score scores[4]{};
    void inspect(const char *digits = "", int unit = -1) {
        for (auto profile : {Full, Widget}) {
            const auto card = f15standard::read(profile == Full ? full : widget).card;
            scores[profile].record(card.turn != Turn::none, card.turn == Turn::right &&
                card.widget == (profile == Widget) && card.unit == unit && !strcmp(card.digits, digits));
        }
        for (auto profile : {Native, Dashboard}) {
            const auto &b = profile == Native ? native : dashboard;
            f15card::Reading card;
            const bool valid = f15card::read_banner(b.data(), b.width, b.height, b.stride, card);
            scores[profile].record(valid, card.direction == DIR_RIGHT && card.layout == (profile == Dashboard) &&
                card.unit == unit && !strcmp(card.digits, digits));
        }
    }

    int report(const char *group, bool requireControl = false) const {
        int errors = 0;
        const char *names[] = {"standard", "widget", "native_full", "native_dashboard"};
        for (auto p : {Full, Widget, Native, Dashboard}) {
            const auto &s = scores[p];
            std::printf("%s,%s,%d,%d,%d,%d\n", names[p], group, s.frames, s.exact, s.frames - s.exact - s.wrong, s.wrong);
            errors += s.wrong + !s.frames + (requireControl && !s.exact);
        }
        return errors;
    }
};

void putText(const Mask &mask) {
    for (int j = 0; j < height; ++j)
        for (int i = 0; i < width; ++i) {
            const int v = mask[width * j + i];
            const int at = 4 * (832 * (75 + j) + 369 + i);
            std::memset(full + at, v, 3);
            std::memset(widget + f15standard::imageBytes + at, v, 3);
            std::memset(native.data() + (12 + 28 + j) * native.stride + 4 * (122 + 118 + i), v, 3);
            std::memset(dashboard.data() + (19 + 28 + j) * dashboard.stride + 4 * (880 + 118 + i), 255 - v, 3);
        }
}

struct Sample {
    const char16_t *text;
    const char *expected;
    int unit;
};

int labels() {
    Group cyrillic, other, controls, decimals, clipped, leading;
    const Sample good[] = {{u"120 m", "120", U_M}, {u"12 km", "12", U_KM}, {u"120 mi", "120", U_MI},
                           {u"130 yd", "130", U_YD}, {u"130 ft", "130", U_FT}, {u"1.0 km", "1.0", U_KM},
                           {u"0.3 km", "0.3", U_KM}, {u"1,2 km", "1.2", U_KM}};
    const Sample fractional[] = {{u"1.2 km", "1.2", U_KM}, {u"1,2 km", "1.2", U_KM},
                                 {u"1.8 mi", "1.8", U_MI}, {u"3.5 km", "3.5", U_KM},
                                 {u"1.0 km", "1.0", U_KM}, {u"13.1 km", "13.1", U_KM}};
    for (auto face : {CFSTR("HelveticaNeue-Bold"), CFSTR("Arial-BoldMT"), CFSTR("Verdana-Bold")})
        for (int cap : {28, 32, 36, 44, 48}) {
            for (int gap : {1, 2, 5}) {
                for (auto s : good) {
                    putText(typeset(face, cap, gap, s.text));
                    controls.inspect(s.expected, s.unit);
                }
                for (auto s : {u"1 м", u"10 м", u"120 м", u"350 м", u"1 км", u"10 км", u"1,2 км",
                               u"1.2 км", u"130 км", u"1 кm", u"1 kм", u"100 М", u"120 КМ"}) {
                    putText(typeset(face, cap, gap, s));
                    cyrillic.inspect();
                }
                for (auto s : {u"120 ml", u"120 min", u"120 nm", u"130 mph", u"120 km/h", u"120 mg",
                               u"120 am", u"1.2 m", u"1,2 m", u"120 mil", u"130 mt", u"130 mm"}) {
                    putText(typeset(face, cap, gap, s));
                    other.inspect();
                }
                for (auto s : fractional)
                    for (int level : {0, 8, 72, 112}) {
                        putText(typeset(face, cap, gap, s.text, level));
                        decimals.inspect(s.expected, s.unit);
                    }
                for (auto s : {u"120 m", u"130 m", u"120 km", u"120 yd", u"130 ft", u"1100 m"}) {
                    putText(typeset(face, cap, gap, s, 255, true));
                    leading.inspect();
                }
            }
            // A stripe can leave characters legible. Accept only the
            // original label or a blank. Complete i loss is reported in
            // the separate indistinguishable controls of recognition_matrix.
            for (auto s : good) {
                if (s.unit == U_MI) continue;
                const auto clean = typeset(face, cap, 5, s.text);
                for (bool vertical : {false, true})
                    for (int start : {0, 11, 23, 36, 49, 55})
                        for (int extent : {8, 17}) {
                            auto damaged = clean;
                            for (int y = 0; y < height; ++y)
                                for (int x = 0; x < width; ++x) {
                                    const int p = vertical ? x : y;
                                    if (p >= start && p < start + extent) damaged[y * width + x] = 0;
                                }
                            putText(damaged);
                            clipped.inspect(s.expected, s.unit);
                        }
            }
        }
    return controls.report("controls", true) + cyrillic.report("cyrillic") + other.report("unsupported_units") +
           decimals.report("faded_decimal") + clipped.report("stripe") + leading.report("lost_digit");
}

// Draw a notched saved-place ribbon, roundabouts, direction signs and
// pins directly from primitives. Each has an otherwise readable distance.
enum Symbol { Ribbon, Hollow, BookmarkRing, Pin, Round, Clipped, Fork, Straight, Diagonal, Stop };
bool ink(Symbol symbol, double x, double y) {
    const double ax = std::abs(x), ay = std::abs(y), radius = std::hypot(x, y);
    const bool stem = ax <= 3 && y >= 9 && y <= 31;
    const bool ring = radius >= 10 && radius <= 15;
    const bool ribbon = ax < 18 && y >= -27 && y <= 11 + ax * .7;
    const bool arrow = (x > 12 && x <= 26 && ay < 3) || (x >= 22 && x <= 33 && ay <= 33 - x);
    switch (symbol) {
    case Ribbon: return ribbon;
    case Hollow: return ribbon && (ax > 13 || y < -22 || y > 6 + ax * .7);
    case BookmarkRing: return ring || stem || (ribbon && y <= -9);
    case Pin: return std::abs(std::hypot(x, y + 9) - 13.) <= 6 || (y >= 0 && ax <= 17 - y * .62);
    case Round: return ring || stem || arrow;
    case Clipped: return (ring || stem || arrow) && x >= -4;
    case Fork: return stem || (y <= 12 && std::abs(ax + (y - 10) * .63) < 4 && y >= -27);
    case Straight: return (ax <= 4 && ay <= 26) || (y < -12 && ax <= (y + 31) * .7);
    case Diagonal: return std::abs(x + y) <= 5 && ay < 28;
    case Stop: return radius <= 26 && !(ax <= 18 && ay <= 4);
    }
    return false;
}

int symbols() {
    Group icons, ordinary;
    putText(typeset(CFSTR("HelveticaNeue-Bold"), 44, 5, u"120 m"));
    // Keep the text and all four backgrounds fixed for these negatives.
    // First prove that the ordinary arrows yield a readable 120 m.
    ordinary.inspect("120", U_M);
    for (const auto &s : ordinary.scores) assert(s.exact == 1);
    for (auto symbol : {Ribbon, Hollow, BookmarkRing, Pin, Round, Clipped, Fork, Straight, Diagonal, Stop})
        for (int side : {-1, 1})
            for (double scale : {.85, 1., 1.1})
                for (int level : {208, 255}) {
                    for (int y = 0; y < 112; ++y)
                        for (int x = 0; x < 128; ++x) {
                            const int v = ink(symbol, side * (x - 64) / (1.3 * scale), (y - 56) / (1.3 * scale))
                                              ? level : 0;
                            const int at = 4 * (832 * (50 + y) + 218 + x);
                            std::memset(full + at, v, 3);
                            std::memset(widget + f15standard::imageBytes + at, v, 3);
                        }
                    for (int y = 18; y < 96; ++y)
                        for (int x = 14; x < 104; ++x) {
                            const int v = ink(symbol, side * (x - 58) / scale, (y - 56) / scale) ? level : 0;
                            std::memset(native.data() + (12 + y) * native.stride + 4 * (122 + x), v, 3);
                            std::memset(dashboard.data() + (19 + y) * dashboard.stride + 4 * (880 + x), 255 - v, 3);
                        }
                    icons.inspect();
                }
    return icons.report("unsupported_symbols");
}

int overlap() {
    Group mixed;
    for (bool first : {false, true})
        for (bool second : {false, true})
            for (int offset : {0, 154}) {
                std::memset(full, 0, sizeof full);
                std::memset(widget, 0, sizeof widget);
                board.line(first, false);
                board.line(second, false, 0, 0, 0, 154);
                split.line(second, false);
                split.toWidget();
                split.mapBackground(true);
                split.make(-1, 501, 348, 0, true);
                split.line(first, false, 0, 0, 0, offset);
                native.paint(first, false);
                native.paint(second, true);
                dashboard.paint(first, true);
                dashboard.paint(second, false);
                const auto mask = typeset(CFSTR("HelveticaNeue-Bold"), 44, 5, u"120 m");
                putText(mask);
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x) {
                        board.set(x + 369, y + 229, mask[width * y + x]);
                        split.set(x + 369, y + 75 + offset, mask[width * y + x]);
                    }
                mixed.inspect();
            }
    return mixed.report("overlap");
}

// Score against the source text before a stripe obscures it. Keep the
// unfiltered challenge separate from the passing negative controls. A
// completely removed i can leave a picture identical to a genuine m.
int occlusion(bool knownFamily) {
    using f15standard::Units;
    Score score;
    int withheld = 0, hidden = 0, identical = 0;
    auto simulate = [&](Units family, std::initializer_list<Sample> route) {
        for (auto face : {CFSTR("HelveticaNeue-Bold"), CFSTR("Arial-BoldMT"), CFSTR("Verdana-Bold")})
            for (int cap : {40, 46})
                for (auto s : route) {
                    auto clean = typeset(face, cap, 5, s.text);
                    Mask metres{};
                    if (s.unit == U_MI) {
                        auto text = std::u16string(s.text);
                        text.pop_back(); // Comparison only. Never sent to the reader.
                        metres = typeset(face, cap, 5, text);
                    }
                    for (bool vertical : {false, true})
                        for (int size : {3, 8, 13, 16, 24})
                            for (int start = 4; start < (vertical ? 180 : 60); start += 4) {
                                Mask masked = clean;
                                for (int y = 0; y < height; ++y)
                                    for (int x = 0; x < width; ++x) {
                                        const int p = vertical ? x : y;
                                        auto &v = masked[y * width + x];
                                        if (p >= start && p < start + size) v = 0;
                                        board.set(x + 369, y + 75, v);
                                    }
                                const auto card = f15standard::read(full).card;
                                bool present = card.turn != Turn::none;
                                if (knownFamily && present && !f15standard::accepts(family, card.unit)) {
                                    ++withheld;
                                    present = false;
                                }
                                const bool exact = card.turn == Turn::right && card.unit == s.unit &&
                                                   !strcmp(card.digits, s.expected);
                                score.record(present, exact);
                                if (present && !exact && s.unit == U_MI && card.unit == U_M) {
                                    bool visible = false;
                                    for (size_t i = 0; i < masked.size(); ++i)
                                        visible |= masked[i] > metres[i];
                                    hidden += !visible;
                                    identical += masked == metres;
                                }
                            }
                }
    };
    // The test operator sets one unit family for the entire simulated
    // route. No individual expected label or map pixel sets that input.
    simulate(Units::metric, {{u"130 m", "130", U_M}, {u"180 m", "180", U_M}, {u"160 m", "160", U_M},
                             {u"190 m", "190", U_M}, {u"800 m", "800", U_M}, {u"120 m", "120", U_M},
                             {u"120 km", "120", U_KM}, {u"1.2 km", "1.2", U_KM}, {u"2.4 km", "2.4", U_KM}});
    simulate(Units::imperial, {{u"120 mi", "120", U_MI}, {u"1.3 mi", "1.3", U_MI},
                               {u"430 ft", "430", U_FT}, {u"760 yd", "760", U_YD}});
    std::puts("mode,frames,exact,blank,wrong,wrong_without_visible_i,identical_to_metres,filtered");
    std::printf("%s,%d,%d,%d,%d,%d,%d,%d\n", knownFamily ? "known_family" : "unfiltered",
                score.frames, score.exact, score.frames - score.exact - score.wrong, score.wrong,
                hidden, identical, withheld);
    return score.frames != 22620 || !score.exact || score.wrong != 0;
}
} // namespace

int main(int argc, char **argv) {
    board.line(true, false);
    if (argc == 2 && !strcmp(argv[1], "--occlusion")) return occlusion(false);
    if (argc == 3 && !strcmp(argv[1], "--occlusion") && !strcmp(argv[2], "--known-family"))
        return occlusion(true);
    if (argc != 1) {
        std::fputs("Usage: recognition_negatives [--occlusion [--known-family]]\n", stderr);
        return 2;
    }
    split.line(true, false);
    split.toWidget();
    split.mapBackground(true);
    split.make(-1, 501, 348, 0, true);
    std::puts("layout,group,frames,exact,blank,wrong");
    int errors = labels();
    errors += symbols();
    errors += overlap();
    return errors != 0;
}
