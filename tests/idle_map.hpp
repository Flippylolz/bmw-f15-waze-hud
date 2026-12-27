// Generated controls for the measured Apple Standard window. These are
// geometry fixtures, with no route, address, title or captured picture.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace idle_test {
struct Canvas {
    uint8_t *data;
    size_t stride;
    bool light;
    void dot(int x, int y, bool blue = false) const {
        auto p = data + y*stride + x*4;
        if (blue) {
            p[0] = 241; p[1] = 146; p[2] = 14;
        } else {
            p[0] = p[1] = p[2] = light ? 12 : 246;
        }
    }

    void glass(int x, int y, int radius, bool blue = false, bool handle = true) const {
        for (int j = -radius-4; j <= radius+4; ++j)
            for (int i = -radius-4; i <= radius+4; ++i)
                if (std::abs(std::hypot(i,j)-radius) < 3.6) dot(x+i,y+j,blue);
        if (handle)
            for (int d = 2*radius/3; d < radius+7; ++d)
                for (int t = -4; t <= 4; ++t) dot(x+d,y+d+t,blue);
    }

    void house(bool walls = true, bool doubleRoof = true) const {
        for (int x = -30; x <= 30; ++x) {
            for (int t = -3; t <= 3; ++t) {
                dot(1423+x,599+std::abs(x)*8/15+t);
                if (doubleRoof) dot(1423+x,615+std::abs(x)/2+t);
                if (std::abs(x) >= 7) dot(1423+x,657+t);
                if (std::abs(x) <= 7) dot(1423+x,641+t);
            }
        }
        if (walls)
            for (int y = 618; y <= 657; ++y)
                for (int t = -3; t <= 3; ++t) {
                    dot(1393+t,y);
                    dot(1453+t,y);
                    if (y >= 641) {
                        dot(1416+t,y);
                        dot(1430+t,y);
                    }
                }
    }

    // Recolour only an already drawn glyph, then draw the controller
    // focus indicator. The ring contrasts less than the ordinary icon.
    void focus(int y, bool ring = true, bool tinted = false) const {
        for (int j = -74; j <= 74; ++j)
            for (int i = -74; i <= 74; ++i) {
                auto p = data + (y+j)*stride + (1423+i)*4;
                const double r = std::hypot(i,j);
                if (r < 50 && p[0] == (light ? 12 : 246)) {
                    p[0] = 250; p[1] = 190; p[2] = 25;
                }
                if (ring && std::abs(r-68) < 5) {
                    p[0] = p[1] = p[2] = light ? 155 : 113;
                    if (tinted) p[2] = light ? 55 : 213;
                }
            }
    }

    void position(int y = 820) const {
        for (int j = 0; j < 38; ++j)
            for (int i = -j/2; i <= j/2; ++i) {
                auto p = data + (y+j)*stride + (521+i)*4;
                p[0] = 203; p[1] = 172; p[2] = 16;
            }
    }
};
} // namespace idle_test
