// Host only. Build once to emit f15_metric_data.h, then with F15_METRIC_CHECK
// to compare the complete freestanding output against the original renderer.
#include "f15_card_distance.hpp"
#include <cstdio>
#include <cstring>

static_assert(F15_READ_WIDTH == 286 && F15_READ_HEIGHT == 150,
              "The reference font assumes a 286 x 150 card");
static unsigned char reference[F15_READ_BYTES];

static bool render(int metres, char (&label)[8]) {
    std::snprintf(label, sizeof label, "%d", metres);
    return f15card::paint_distance(label, f15card::artwork::Metres, reference);
}

#ifdef F15_METRIC_CHECK
#include "f15_metric.hpp"

int main() {
    static unsigned char actual[F15_READ_BYTES];
    std::memset(actual, 0x5a, sizeof actual);
    std::memset(reference, 0x5a, sizeof reference);
    if (f15card::paint_metres("1", nullptr)) return 1;
    const char *invalid[] = {nullptr, "", "0", "00", "01", "0150", "-1", "+1",
                             "1.5", "1m", "1 ", " 1", "5\xff", "1501", "9999",
                             "10000", "123456789012345678901234567890"};
    for (const char *label : invalid) {
        if (f15card::paint_metres(label, actual) ||
            std::memcmp(actual, reference, sizeof actual) != 0) return 1;
    }

    // Leave a non-blank symbol beside the empty distance area to check that
    // drawing the number also preserves the whole neighbouring arrow box.
    std::memset(reference, 0, sizeof reference);
    for (int y = 20; y < 120; ++y)
        std::memset(reference + 4 * (y * F15_READ_WIDTH + 40), 0x5a, 4 * 100);
    static unsigned char blank[F15_READ_BYTES];
    std::memcpy(blank, reference, sizeof blank);
    for (int metres = 1; metres <= 1500; ++metres) {
        char label[8];
        std::memcpy(actual, blank, sizeof actual);
        if (!render(metres, label) || !f15card::paint_metres(label, actual) ||
            std::memcmp(actual, reference, sizeof actual) != 0) {
            std::fprintf(stderr, "Metric atlas mismatch at %d m\n", metres);
            return 1;
        }
    }
    std::puts("Metric atlas matched all 1500 complete BGRA cards.");
    return 0;
}

#else
#include <map>
#include <vector>

using namespace f15card::distance_detail;
using Bytes = std::vector<unsigned char>;
constexpr int UnitTop = 90;

static unsigned char tone(int x, int y) {
    return reference[4 * (y * F15_READ_WIDTH + x)];
}

static bool empty_column(int x) {
    for (int y = Top; y < UnitTop; ++y)
        if (tone(x, y)) return false;
    return true;
}

// Store only nontransparent spans. Preserve each antialiased edge byte
// literally. A white interior costs two bytes regardless of its length.
static Bytes encode(int left, int right, int top, int bottom) {
    static_assert(F15_READ_WIDTH * F15_READ_HEIGHT <= 65536 && Right - Left <= 255,
                  "Pixel offsets and run lengths must fit the atlas format");
    Bytes out;
    for (int y = top; y < bottom; ++y) {
        int x = left;
        while (x < right) {
            if (!tone(x, y)) { ++x; continue; }
            const unsigned pixel = y * F15_READ_WIDTH + x;
            out.push_back(pixel & 255);
            out.push_back(pixel >> 8);
            while (x < right && tone(x, y)) {
                const int start = x;
                const unsigned char value = tone(x++, y);
                out.push_back(value);
                if (value == 255) {
                    while (x < right && tone(x, y) == 255) ++x;
                    out.push_back(x - start);
                }
            }
            out.push_back(0);
        }
    }
    return out;
}

template <class T>
static void emit(const char *declaration, const std::vector<T> &values) {
    std::printf("static const %s[] = {", declaration);
    for (size_t i = 0; i < values.size(); ++i) {
        if (i % 20 == 0) std::printf("\n    ");
        std::printf("%u,", static_cast<unsigned>(values[i]));
    }
    std::puts("\n};");
}

static bool generate() {
    // The font centres and condenses each label. Deduplicate after rasterizing
    // to retain its exact subpixel positioning and all edge intensities.
    std::map<Bytes, unsigned> glyphs;
    std::vector<unsigned> offsets(1, 0);
    Bytes spans, labels;
    auto index = [&](const Bytes &bytes) {
        const auto entry = glyphs.emplace(bytes, glyphs.size());
        if (entry.second) {
            spans.insert(spans.end(), bytes.begin(), bytes.end());
            offsets.push_back(spans.size());
        }
        return entry.first->second;
    };

    for (int metres = 1; metres <= 1500; ++metres) {
        char label[8];
        if (!render(metres, label)) return false;
        const Bytes unit = encode(Left, Right, UnitTop, Bottom);
        if (unit.empty() || index(unit) != 0) return false;

        // A blank column separates adjacent numerals. Require exactly one
        // strip per digit so font changes cannot silently shift the index.
        const size_t base = labels.size();
        for (int x = Left; x < Right; ) {
            if (empty_column(x)) { ++x; continue; }
            const int start = x++;
            while (x < Right && !empty_column(x)) ++x;
            const unsigned id = index(encode(start, x, Top, UnitTop));
            if (!id || id > 255) return false;
            labels.push_back(id);
        }
        if (labels.size() - base != std::strlen(label)) return false;
        labels.resize(base + 4, 0);
    }
    std::puts("// Generated by tests/metric_atlas.cpp from src/f15_card_distance.hpp.");
    emit("unsigned char labels", labels);
    emit("unsigned offsets", offsets);
    emit("unsigned char spans", spans);
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2 || std::strcmp(argv[1], "--emit") != 0) return 1;
    return !generate() || std::fflush(stdout) != 0 || std::ferror(stdout);
}
#endif
