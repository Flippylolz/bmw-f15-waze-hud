// Host build step only. Reduce the four supported drawings to horizontal
// runs. Derive every pixel from the pinned renderer, never from a screenshot.
#include "f15_v6f1.hpp"
#include <cstdio>

int main() {
    using namespace cp::kombi;
    static unsigned char pixels[286 * 150 * 4];
    std::puts("// Generated for local tests. See SOURCES.md and vendor/f15 for notices.\n"
              "static const Band symbol_rows[] = {");
    for (int id : {DIR_LEFT, DIR_RIGHT, DIR_UTURN_LEFT, DIR_UTURN_RIGHT}) {
        if (!f15card::render_v6f1(id, 0, pixels)) return 1;
        unsigned total = 0;
        for (int y = 0; y < 150; ++y) {
            for (int x = 0; x < 286; ) {
                const auto *p = pixels + 4 * (286*y + x);
                const int start = x++;
                if (!p[3]) continue;
                if (y < 20 || y >= 120 || start < 40 || start >= 140) return 1;
                while (x < 140 && pixels[4 * (286*y + x) + 3] == 255 &&
                       pixels[4 * (286*y + x)] == *p) ++x;
                std::printf("    {%d,%d,%d,%d,%u},\n",id,y,start,x,unsigned(*p));
                ++total;
            }
        }
        if (!total) return 1;
    }
    std::puts("};");
    return std::fflush(stdout) != 0 || std::ferror(stdout);
}
