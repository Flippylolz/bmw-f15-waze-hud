// Optional macOS U-turn holdout. Core Graphics draws the icon from a
// cubic path independently of both the demo and the reader's classifier.
#include "../tools/standard_drawing.hpp"
#define main allHoldouts
#include "banner_holdout.cpp"
#undef main
#include <cassert>

namespace {
using f15standard::Phase;
using f15standard::Session;
using f15standard::read;
uint8_t surface[f15standard::bytes];
standard_drawing::Drawing board{surface};
uint8_t icon[128 * 112], label[width * height];
Session session;

enum Cutout { Intact, MissingPoint, Entry, Arch, Head, Crossbar, Faded, OneStem };

void paint(int dx, int dy, int weight, Cutout cut) {
    std::memset(icon, 0, sizeof icon);
    auto grey = CGColorSpaceCreateDeviceGray();
    assert(grey);
    auto c = CGBitmapContextCreate(icon, 128, 112, 8, 128, grey, kCGImageAlphaNone);
    CGColorSpaceRelease(grey);
    assert(c);
    CGContextTranslateCTM(c, .5 + dx, 111.5 - dy);
    CGContextScaleCTM(c, 1, -1);
    CGContextSetLineWidth(c, weight);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetGrayStrokeColor(c, 1, 1);
    CGContextMoveToPoint(c, 91, 92);
    CGContextAddLineToPoint(c, 91, 45);
    CGContextAddCurveToPoint(c, 91, 14, 44, 14, 44, 45);
    CGContextAddLineToPoint(c, 44, 82);
    CGContextStrokePath(c);
    CGContextSetGrayFillColor(c, 1, 1);
    CGContextMoveToPoint(c, 25, 79);
    CGContextAddLineToPoint(c, 63, 79);
    CGContextAddLineToPoint(c, 44, 101);
    CGContextFillPath(c);
    CGContextRelease(c);

    for (int j = 0; j < 112; ++j)
        for (int i = 0; i < 128; ++i) {
            const int x = i - dx, y = j - dy;
            auto &v = icon[j * 128 + i];
            if (cut == MissingPoint && x < 65 && y >= 90) v = 0;
            if (cut == Entry && x > 75 && y >= 70) v = 0;
            if (cut == Arch && x >= 64 && x <= 70 && y < 30) v = 0;
            if (cut == Head && x < 65 && y >= 75) v = 0;
            if (cut == Crossbar && x >= 45 && x <= 90 && y >= 61 && y <= 67) v = 255;
            if (cut == Faded && x < 65 && y >= 79) v /= 4;
            if (cut == OneStem && x < 65) v = 0;
        }
}

enum Layout { Top, Lowered, Widget };
void compose(Layout layout, bool right, bool night) {
    std::memset(surface, 0, sizeof surface);
    const int delta = layout == Lowered ? 154 : 0;
    for (int j = 0; j < 112; ++j)
        for (int i = 0; i < 128; ++i)
            board.set(218 + i, 50 + j + delta, icon[j * 128 + (right ? 127 - i : i)]);
    for (int j = 0; j < height; j++)
        for (int i = 0; i < width; i++)
            board.set(369 + i, 75 + j + delta, label[j * width + i]);
    if (night) board.tint(32, 224);
    if (layout == Widget) {
        std::memcpy(surface + f15standard::imageBytes, surface, 832 * f15standard::widgetHeight * 4);
        std::memset(surface, 0, f15standard::imageBytes);
    }
    board.mapBackground(night);
    // Always use the same path, including when the card points right.
    if (layout == Widget) board.make(-1, 501, 348, 0, night);
}

struct Score {
    int total = 0, exact = 0, wrong = 0, premature = 0, stale = 0;

    void pair(Layout layout, bool right) {
        ++total;
        session.begin(10000);
        session.push(10101, 10100, read(surface));
        if (session.view.phase == Phase::confirmed) ++premature;
        session.push(10251, 10250, read(surface));
        session.tick(11449);
        if (session.view.phase == Phase::confirmed) {
            const auto &r = session.view.full;
            const bool match = r.direction == (right ? F15_VISUAL_UTURN_RIGHT : F15_VISUAL_UTURN_LEFT) &&
                               !strcmp(r.unit, "m") && !strcmp(r.digits, "120") &&
                               r.layout == (layout == Widget ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL) &&
                               f15_visual_visible(&r, 11449);
            ++(match ? exact : wrong);
        }
        session.tick(11450);
        const auto &v = session.view;
        if (v.full.bgra || v.phase == Phase::confirmed || v.full.digits[0] || v.full.unit[0]) ++stale;
    }
};
} // namespace

int main() {
    render(label, CFSTR("HelveticaNeue-Bold"), "120 m", 44, true, Clean, 0);
    Score tests[3][2] = {};
    for (int dx : {-2, 0, 2})
        for (int dy : {-2, 0, 2})
            for (int weight : {9, 10, 11})
                for (auto cut : {Intact, MissingPoint, Entry, Arch, Head, Crossbar, Faded, OneStem}) {
                    paint(dx, dy, weight, cut);
                    for (bool right : {false, true})
                        for (bool night : {false, true})
                            for (auto layout : {Top, Lowered, Widget}) {
                                compose(layout, right, night);
                                tests[layout][cut != Intact].pair(layout, right);
                            }
                }
    const char *names[] = {"top", "lowered", "widget"};
    int errors = 0;
    std::puts("layout,group,pairs,exact,blank,wrong,stale,premature");
    for (auto layout : {Top, Lowered, Widget})
        for (bool damaged : {false, true}) {
            const auto &s = tests[layout][damaged];
            std::printf("%s,%s,%d,%d,%d,%d,%d,%d\n", names[layout], damaged ? "damaged" : "intact", s.total,
                        s.exact, s.total - s.exact - s.wrong, s.wrong, s.stale, s.premature);
            // These are the measured macOS controls. Treat changes on
            // other font or rasterizer versions as a separate review.
            errors += s.wrong + s.premature + s.stale;
            errors += s.total != (damaged ? 756 : 108);
            errors += s.exact != (damaged ? 0 : 108);
        }
    return errors != 0;
}
