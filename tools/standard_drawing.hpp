// Generated symbols for the offline example and tests. The reader supplies no fixtures.
#pragma once
#include "banner_fixture.hpp"
#include "f15_standard.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
namespace standard_drawing {
constexpr uint64_t duration = 24000;
struct Drawing {
    using Box = f15standard::Box;
    uint8_t (&v)[f15standard::bytes];
    void set(int x, int y, int c) {
        assert(x >= 0 && y >= 0 && x < 832 && y < 656);
        std::memset(v + (832 * y + x) * 4, c, 3);
    }
    // Draw independently of the recognition code. A round cap joins
    // the two legs and the arrowhead points down the returning leg.
    void returnTurn(bool right, int shift = 0) {
        for (int j = 0; j < 112; ++j)
            for (int i = 0; i < 128; ++i) {
                const int x = right ? 127 - i : i;
                const int r2 = (x - 68) * (x - 68) + (j - 45) * (j - 45);
                bool bend = j < 45 && r2 >= 18 * 18 && r2 <= 28 * 28;
                bool legs = j >= 45 && ((x >= 40 && x <= 50 && j <= 81) ||
                                        (x >= 86 && x <= 96 && j <= 92));
                bool cap = (x - 91) * (x - 91) + (j - 92) * (j - 92) <= 25;
                bool tip = j >= 80 && 10 * std::abs(x - 45) <= 9 * (100 - j);
                set(218 + i, 50 + j + shift, bend || legs || cap || tip ? 255 : 0);
            }
    }

    void toWidget() {
        using namespace f15standard;
        std::memcpy(v + imageBytes, v, f15standard::width * widgetHeight * 4);
        std::memset(v, 0, imageBytes);
    }
    void line(bool right, bool small, int variant = 0, int dx = 0, int dy = 0, int level = 0) {
        double scale = small ? 0.42 : 1;
        auto b = small ? Box{740, 290, 80, 62} : Box{218, 50, 128, 112};
        b.y += level;
        double x0 = (small ? 774 : 248) + dx, y0 = (small ? 304 : 67) + dy + level;
        for (int j = b.y; j < b.y + b.h; ++j)
            for (int i = b.x; i < b.x + b.w; ++i) {
                const double x = right ? (i - x0) / scale : 70. - (i - x0) / scale, y = (j - y0) / scale;
                const double arc = hypot(x - 39., y - 51.);
                bool shaft = (x <= 39. && y <= 51. && fabs(arc - 34.) <= 4.75) ||
                             (fabs(x - 5.) <= 4.75 && y >= 51. && y <= 80.) || hypot(x - 5., y - 80.) <= 4.75;
                bool bar = x >= 39. && x <= 54. && fabs(y - 17.) <= 4.75;
                bool head = x >= 52. && x <= 71. && fabs(y - 17.) <= (72. - x) * .88;
                bool ink = shaft || bar || head;
                if (variant == 1) ink = false;                                         // blank
                if (variant == 2) ink = x > 5 && x < 65 && fabs(x + y - 72) < 6;       // diagonal
                if (variant == 3) ink = ink && x < 62;                                 // clipped point
                if (variant == 4) ink = ink && (x < 32 || x > 36);                     // broken bend
                if (variant == 5) ink = ink || (x > 55 && x < 65 && y > 20 && y < 82); // second stem
                if (variant == 6)
                    ink = fabs(hypot(x - 35., y - 34.) - 24) < 4 ||
                          (x > 30 && x < 40 && y >= 55 && y <= 85); // roundabout
                if (variant == 7)
                    ink = (x > 26 && x < 38 && y > 10 && y < 78) ||
                          (y > 0 && y < 20 && fabs(x - 32) < y); // straight
                if (variant == 8)
                    ink = ((x > 5 && x < 14 && y > 33 && y < 80) || (x > 42 && x < 52 && y > 33 && y < 68) ||
                           (y < 34 && fabs(hypot(x - 28., y - 34.) - 19.) < 5)); // U
                if (variant == 9) ink = ink && y < 38;                           // missing stem
                if (variant == 10) ink = (x > 0 && x < 70 && y > 0 && y < 80);   // block
                set(i, j, ink ? 255 : 0);
            }
    }

    void rect(int x, int y, int rx, int ry, unsigned color) {
        for (int j = y - ry; j <= y + ry; ++j)
            for (int i = x - rx; i <= x + rx; ++i) {
                auto p = &v[((j + 220) * 832 + i) * 4];
                for (int k = 0; k < 3; ++k)
                    p[k] = (color >> (8 * k)) & 255;
            }
    }
    void tint(int base, int ink) {
        for (int i = 0; i < f15standard::bytes; i += 4) {
            int n = base + (ink - base) * v[i] / 255;
            std::memset(v + i, n, 3);
        }
    }
    void mapBackground(bool night) { rect(501, 281, 108, 151, night ? 0x2a3649 : 0xd9e1eb); }
    void make(int side, int x, int foot, int exclude = 0, bool night = false) {
        const unsigned dark = night ? 0x0d1523 : 0x302a39, white = night ? 0xe0e9f4 : 0xfefefe;
        if (exclude != 1)
            for (int y = 378; y <= 413; ++y)
                rect(x, y, 3 + (y - 378) / 2, 0, night ? 0x108dad : 0x04afcc);
        if (exclude != 2)
            for (int y = foot + 5; y < 374; ++y)
                rect(x, y, 9, 0, night ? 0x4c429c : 0x675ec6);
        if (exclude != 3) {
            rect(x, foot - 20, 11, 20, dark);
            rect(x, foot - 20, 7, 18, white);
        }
        if (exclude != 4) {
            rect(x + side * 13, foot - 34, 16, 9, dark);
            rect(x + side * 12, foot - 33, 15, 5, white);
        }
        const int ax = x + side * 32;
        if (exclude != 5) rect(ax, foot - 83, 10, 23, night ? 0x561999 : 0x6611bf);
        if (exclude != 6)
            for (int i = 0; i < 30; ++i)
                rect(ax, foot - 59 + i, 2 + i * 2 / 3, 0, dark);
        if (exclude != 7)
            for (int i = 0; i < 23; ++i)
                rect(ax, foot - 54 + i, 1 + i * 2 / 3, 0, white);
    }
    // The sample changes colors and layouts, never the reader's state. It has
    // no way to supply a theme, direction or distance directly to the preview.
    void example(uint64_t elapsed) {
        std::memset(v, 0, sizeof v);
        const auto scene = elapsed / 3000;
        if (scene == 4) return; // Another app covers the map.
        const bool night = scene > 1 && scene < 7;
        if (scene == 0 || scene == 3) {
            mapBackground(night);
            make(1, 501, 348, 0, night);
            return;
        }
        if (scene == 5 || scene == 6) {
            returnTurn(false);
        } else {
            const bool right = scene != 7;
            line(right, false);
            line(!right, true);
        }
        f15card_test::Banner b;
        for (int y = 40; y < 100; ++y)
            for (int x = 226; x < 430; ++x)
                set(x + 136, y + 40, b.data()[4 * (1440 * y + x)]);
        // On the night return, change "100 m" to "120 m" by drawing a
        // new tens digit. Leave the last 1.5 s of the full card at 100 m
        // so the reviewer must withhold the distance and confirm it again.
        if (elapsed >= 15000 && elapsed < 19500) {
            for (int j = -24; j <= 24; ++j) {
                for (int i = -19; i <= 19; ++i) {
                    const int up = i * i + (j + 7) * (j + 7);
                    const bool arch = (j <= -7 || (i >= 0 && j <= 0)) && up >= 9 * 9 && up <= 17 * 17;
                    const bool diagonal = j >= -1 && j <= 19 && std::abs(5 * i + 6 * j - 52) <= 33;
                    const bool foot = j >= 15 && j < 24 && i >= -17 && i <= 17;
                    set(423 + i, 110 + j, arch || diagonal || foot ? 255 : 0);
                }
            }
        }
        if (scene == 5) toWidget();
        if (night) tint(32, 224);
        mapBackground(night);
        if (scene == 5) make(1, 501, 348, 3, true);
    }
};
} // namespace standard_drawing
