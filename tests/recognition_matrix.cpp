// Optional macOS holdouts. Only locally installed typefaces and generated
// symbols. Write aggregate CSV to stdout, never a bitmap or a recognized label.
// Compile with f15_standard.cpp and the flags used by tests/standard.cpp.
#define main allHoldouts
#include "banner_holdout.cpp"
#undef main
#include "../tools/standard_drawing.hpp"
#include <array>

namespace {
using Bitmap = std::array<unsigned char, width * height>;
using f15standard::Turn;
using namespace cp::kombi;

struct Score {
    int samples = 0, correct = 0, wrong = 0;
    void record(bool valid, bool match) {
        ++samples;
        if (valid) (match ? correct : wrong)++;
    }
    void report(const char *layout, const char *test) const {
        std::printf("%s,%s,%d,%d,%d,%d\n", layout, test, samples, correct,
                    samples - correct - wrong, wrong);
    }
};

struct Sheet {
    static uint8_t standard[f15standard::bytes];
    standard_drawing::Drawing board{standard};
    Banner full{true, false}, split{true, true};
    Score ordinary, native, dashboard;

    void place(const Bitmap &mask, const Bitmap *tinted = nullptr) {
        // A colored suffix has readable strokes but can fall outside the
        // OCR's grayscale mask. Reject the label if it would lose the i.
        for (int j = 0; j < height; ++j)
            for (int i = 0; i < width; ++i) {
                const int offset = width * j + i;
                int level = mask[offset], color = tinted ? (*tinted)[offset] : 0;
                for (int k = 0; k < 3; ++k) {
                    const int value = color ? (k == 0 ? color / 8 : k == 1 ? color * 7 / 8 : color) : level;
                    standard[4 * (832 * (75 + j) + 369 + i) + k] = value;
                    full.data()[(12 + 28 + j) * full.stride + 4 * (122 + 118 + i) + k] = value;
                    split.data()[(19 + 28 + j) * split.stride + 4 * (880 + 118 + i) + k] = 255 - value;
                }
            }
    }

    void checkStandard(const std::string &number, int unit) {
        const auto card = f15standard::read(standard).card;
        ordinary.record(card.turn != Turn::none,
                        card.turn == Turn::right && card.unit == unit && number == card.digits);
    }

    void checkNative(const std::string &number, int unit, bool right) {
        for (bool small : {false, true}) {
            const Banner &b = small ? split : full;
            f15card::Reading r;
            bool valid = f15card::read_banner(b.data(), 1440, 540, b.stride, r);
            (small ? dashboard : native)
                .record(valid, r.layout == int(small) && r.direction == (right ? DIR_RIGHT : DIR_LEFT) &&
                                   r.unit == unit && number == r.digits);
        }
    }

    void checkAll(const std::string &number, int unit) {
        checkStandard(number, unit);
        checkNative(number, unit, true);
    }

    int report(const char *test) {
        const int errors = ordinary.wrong + native.wrong + dashboard.wrong;
        // A disabled reader must not pass simply by blanking every card.
        if (std::strcmp(test, "glyphs") == 0 || std::strcmp(test, "clean_units") == 0)
            assert(ordinary.correct && native.correct && dashboard.correct);
        ordinary.report("standard", test);
        native.report("native_full", test);
        dashboard.report("native_dashboard", test);
        ordinary = native = dashboard = {};
        return errors;
    }
};
uint8_t Sheet::standard[f15standard::bytes];

// Draw clean controls and remove a single glyph's left edge, middle, or
// all but the last row. Native positions also mirror the primary arrow.
int damaged(Sheet &sheet) {
    for (bool right : {true, false}) {
        sheet.full.paint(right, false);
        sheet.split.paint(right, true);
        for (auto face : {CFSTR("HelveticaNeue-Bold"), CFSTR("Arial-BoldMT"), CFSTR("Verdana-Bold")})
            for (int cap : {42, 44, 48, 50})
                for (bool smooth : {false, true})
                    for (std::string number : {"30", "40", "50", "80", "90", "100", "130", "300", "350",
                                               "600", "930", "1000", "1039", "1060", "1090", "1400", "1001",
                                               "10", "65", "145", "427", "737", "725", "951", "800", "200",
                                               "400", "900", "500", "370", "700", "560", "1234", "1.2", "3.4",
                                               "0.1", "0.3", "20.6", "98.1", "75.6"}) {
                        const bool decimal = number.find('.') != std::string::npos;
                        const int unit = decimal ? U_KM : U_M;
                        const auto text = number + (decimal ? " km" : " m");
                        for (auto cut : {Clean, LeftEdge, MissingMiddle, LastRow})
                            for (int target = 0; target < (cut == Clean ? 1 : int(text.size())); ++target) {
                                if (text[target] == ' ' || text[target] == '.') continue;
                                const bool native = !target && (cut == Clean || cut == LastRow);
                                if (!right && !native) continue;
                                Bitmap pixels{};
                                render(pixels.data(), face, text, cap, smooth, cut, target);
                                sheet.place(pixels);
                                if (right) sheet.checkStandard(number, unit);
                                if (native) sheet.checkNative(number, unit, right);
                            }
                    }
    }
    return sheet.report("glyphs");
}

int units(Sheet &sheet) {
    sheet.full.paint(true, false);
    sheet.split.paint(true, true);
    int errors = 0;
    for (auto mode : {"clean_units", "faded_i", "faint_i", "colored_i", "fading_k", "identical_metres"}) {
        const std::string test(mode);
        for (auto face : {CFSTR("HelveticaNeue-Bold"), CFSTR("Arial-BoldMT"), CFSTR("Verdana-Bold")})
            for (int cap : {40, 44, 48})
                for (std::string n : {"1", "30", "40", "90", "100", "120", "130", "350", "800", "1100"}) {
                    Bitmap metres{}, miles{}, suffix{};
                    render(metres.data(), face, n + " m", cap, true, Clean, 0);
                    render(miles.data(), face, n + " mi", cap, true, Clean, 0);
                    for (size_t i = 0; i < miles.size(); ++i) {
                        assert(miles[i] >= metres[i]);
                        suffix[i] = miles[i] - metres[i];
                    }
                    if (test == "clean_units") {
                        for (int unit : {U_M, U_FT, U_YD, U_MI, U_KM}) {
                            Bitmap pixels{};
                            render(pixels.data(), face, n + " " + unitName(unit), cap, true, Clean, 0);
                            sheet.place(pixels);
                            sheet.checkAll(n, unit);
                        }
                    } else if (test == "faded_i" || test == "faint_i") {
                        const std::array<int, 4> dim{{32, 72, 96, 112}}, faint{{1, 8, 16, 24}};
                        for (int level : test == "faded_i" ? dim : faint) {
                            for (size_t i = 0; i < miles.size(); ++i)
                                miles[i] = metres[i] + suffix[i] * level / 255;
                            sheet.place(miles);
                            sheet.checkAll(n, U_MI);
                        }
                    } else if (test == "colored_i") {
                        sheet.place(metres, &suffix);
                        sheet.checkAll(n, U_MI);
                    } else if (test == "fading_k") {
                        Bitmap digits{}, prefix{}, km{}, fade{};
                        render(digits.data(), face, n, cap, true, Clean, 0);
                        render(prefix.data(), face, n + " k", cap, true, Clean, 0);
                        render(km.data(), face, n + " km", cap, true, Clean, 0);
                        for (int level : {0, 8, 72, 112}) {
                            for (size_t i = 0; i < km.size(); ++i) {
                                assert(km[i] >= prefix[i] && prefix[i] >= digits[i]);
                                const int k = prefix[i] - digits[i];
                                fade[i] = km[i] - k + k * level / 255;
                            }
                            sheet.place(fade);
                            sheet.checkAll(n, U_KM);
                        }
                    } else {
                        // This control is *literally* a clean m. Covering
                        // the entire i removes all discriminating pixels.
                        // Report visible m matches separately as the number
                        // at risk if the hidden route actually used miles.
                        for (size_t i = 0; i < miles.size(); ++i) miles[i] -= suffix[i];
                        assert(miles == metres);
                        sheet.place(miles);
                        sheet.checkAll(n, U_M);
                    }
                }
        errors += sheet.report(mode);
    }
    return errors;
}
} // namespace

int main() {
    Sheet sheet;
    sheet.board.line(true, false);
    std::puts("layout,group,frames,exact,blank,wrong");
    const int first = damaged(sheet);
    const int second = units(sheet);
    return first || second;
}
