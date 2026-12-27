// Local visual review of one Apple Standard simulator size. The native
// projection reader and the vehicle provider do not use this profile.
#include "f15_standard.hpp"
#include "f15_card_distance.hpp"
#include "f15_read_banner.hpp"
#include "f15_v6f1.hpp"
#include <array>
#include <cmath>
#include <cstring>

namespace f15standard {
namespace {
using cp::waze::FrameView;

// A black banner also appears over a daytime map. Determine the card
// contrast locally, independent of the map, the Mac and time of day.
int background(const FrameView &frame, Box box) {
    std::array<int, 15> samples;
    for (int i = 0; i < 15; ++i) {
        int saturation;
        samples[i] =
            cp::waze::detail::pixelLumaSat(frame, box.x + (2 * i + 1) * box.w / 30, box.y + 1, saturation);
    }
    std::nth_element(samples.begin(), samples.begin() + 7, samples.end());
    return samples[7];
}

// Prefer low-chroma points below both card positions. On a largely green
// night map, require a dark supermajority as well as neutral shadows.
Tone mapTone(const FrameView &frame) {
    int light = 0, dark = 0, shaded = 0;
    for (int y = 548; y < 650; y += 10)
        for (int x = 400; x < 604; x += 12) {
            int saturation;
            int luma = cp::waze::detail::pixelLumaSat(frame, x, y, saturation);
            shaded += luma >= 8 && luma <= 98;
            if (saturation > 56) continue;
            light += luma >= 152;
            dark += luma >= 8 && luma <= 98;
        }
    // A solid black or ambiguous background supplies no appearance evidence.
    if (light >= 100) return Tone::light;
    if (dark >= 100 || (dark >= 36 && shaded >= 162)) return Tone::dark;
    return Tone::unknown;
}

// During an app switch the old card can remain perfectly legible while
// a second symbol slides in, partly faded or covered across the middle.
// Compare sparse inner and outer silhouettes in the *existing* icon box.
// The only possible effect is to withdraw the older card. No pixels or
// direction leave this check and it never searches the map or any text.
double bendEdge(double x, double y) {
    // At Standard scale the straight entry joins a quarter circle and
    // short horizontal shaft. The point is on the left before reflection.
    const double arc = std::hypot(std::max(x - 61., 0.), std::min(y - 67., 0.)) - 33.;
    const double path = std::hypot(arc, std::max({45. - x, y - 96., 0.})) - 5.;
    const double tip = std::max(x - 48., std::abs(y - 34.) - .88 * (x - 27.));
    return std::min(path, tip);
}

// Sample every third pixel. 43 columns fit in one word. A single
// registration must account for both the core and the surrounding space.
constexpr int cols = 43, rows = 37;
static_assert(primary.w == 128 && primary.h == 112, "Standard icon grid");
struct Fragment {
    uint64_t core[rows]{}, outer[rows]{};
    Fragment(bool back, bool right, double scale) {
        for (int j = 0; j < rows; ++j) {
            for (int i = 0; i < cols; ++i) {
                const double x = 64 + (right ? -1 : 1) * (3 * i - 63) / scale;
                const double y = 56 + (3 * j - 55) / scale;
                const double edge = back ? f15card::detail::return_edge(x, y) : bendEdge(x, y);
                core[j] |= uint64_t(edge < -2.25) << i;
                outer[j] |= uint64_t(edge <= 4.5) << i;
            }
        }
    }
};

// A match can only withdraw an older card. Include small, partially
// scaled glyphs during a slide. A large ordinary turn is too similar
// to the outline of unrelated controls, so keep its upper scale bound.
bool fragmentMatches(const uint64_t (&observed)[rows], unsigned mass) {
    if (mass < 65 || mass > 650) return false;
    static const Fragment patterns[] = {
        {true, false, 1}, {true, true, 1}, {false, false, 1}, {false, true, 1},
        {true, false, .84}, {true, true, .84}, {false, false, .84}, {false, true, .84},
        {true, false, 1.16}, {true, true, 1.16},
        {true, false, .91}, {true, true, .91}, {false, false, .91}, {false, true, .91},
        {true, false, 1.09}, {true, true, 1.09}, {false, false, 1.09}, {false, true, 1.09}
    };
    constexpr uint64_t all = (uint64_t(1) << cols) - 1;
    // Allow a slide of 51 by 12 pixels. Ignore any leading edge of a
    // label entering from the right, but count all other unrelated ink.
    for (int dx = -17; dx <= 17; ++dx) {
        auto shifted = [dx](uint64_t bits) { return (dx < 0 ? bits << -dx : bits >> dx) & all; };
        const uint64_t available = shifted(all);
        const uint64_t area = (uint64_t(1) << std::min(cols, 48 + dx)) - 1;
        uint64_t aligned[rows];
        int visible = 0;
        for (int j = 0; j < rows; ++j) {
            aligned[j] = shifted(observed[j]);
            visible += __builtin_popcountll(observed[j] & area);
        }
        for (const auto &p : patterns) {
            for (int dy = -4; dy <= 4; ++dy) {
                int missingEnds = 0, need = 0, matched = 0, found = 0, tail = 0;
                for (int y = std::max(0, -dy); y < std::min(rows, rows - dy); ++y) {
                    const uint64_t row = aligned[y + dy];
                    const uint64_t core = available & p.core[y];
                    need += __builtin_popcountll(core);
                    matched += __builtin_popcountll(row & core);
                    found += __builtin_popcountll(row & p.outer[y]);
                    if (y < 13 || y >= 24) missingEnds += __builtin_popcountll(core & ~row);
                    // This count can only increase. A rejected registration
                    // cannot become valid by inspecting the remaining rows.
                    if (missingEnds > 6) break;
                    if (y >= 27) tail += __builtin_popcountll(row & core);
                }
                // Require a substantial entry leg. A reply icon or a
                // horizontal arrow can otherwise resemble a clipped turn.
                if (missingEnds <= 6 && tail >= 6 && matched >= 52 &&
                    100 * matched >= 76 * need && 100 * found >= 99 * visible)
                    return true;
            }
        }
    }
    return false;
}

bool incomingFragment(const FrameView &f, Box box, int bg) {
    const bool light = bg < 128;
    const int range = light ? 255 - bg : bg;
    uint64_t observed[rows]{}, faint[rows]{};
    unsigned mass = 0, faintMass = 0;
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            int sat;
            const int lum = cp::waze::detail::pixelLumaSat(f, box.x + 1 + 3 * i, box.y + 1 + 3 * j, sat);
            if (sat >= 75) continue;
            const int contrast = light ? lum - bg : bg - lum;
            if (contrast * 4 >= range) {
                faint[j] |= uint64_t(1) << i;
                ++faintMass;
            }
            if (contrast * 3 >= range) {
                observed[j] |= uint64_t(1) << i;
                ++mass;
            }
        }
    }
    // Preserve every normal-contrast veto. A second, lower threshold
    // catches fades without losing the first registration to background ink.
    return fragmentMatches(observed, mass) ||
           (faintMass > mass && fragmentMatches(faint, faintMass));
}

bool competingWidget(const uint64_t (&bits)[rows], int observed, int first, int end) {
    if (observed < 48) return false;
    static const Fragment patterns[] = {
        {true, false, 1}, {true, true, 1}, {false, false, 1}, {false, true, 1},
        {true, false, .94}, {true, true, .94}, {false, false, .94}, {false, true, .94},
        {true, false, 1.06}, {true, true, 1.06}, {false, false, 1.06}, {false, true, 1.06}
    };
    // A sliding card can shrink or expand slightly. Move only the
    // pattern within nine pixels. Moving the observed rectangle would
    // count ink from the confirmed card.
    for (const auto &p : patterns) for (int dy = -3; dy <= 3; ++dy) for (int dx = -3; dx <= 3; ++dx) {
        int need = 0, matched = 0, inside = 0;
        for (int j = std::max(first, dy); j < std::min(end, rows + dy); ++j) {
            const auto v = dx < 0 ? bits[j] << -dx : bits[j] >> dx;
            need += __builtin_popcountll(p.core[j - dy]);
            matched += __builtin_popcountll(v & p.core[j - dy]);
            inside += __builtin_popcountll(v & p.outer[j - dy]);
        }
        // A short entry stem can be the only part below the overlap.
        // On this small amount of ink require a perfect fit both ways.
        if (observed < 60 ? matched == need && inside == observed :
                            10 * matched >= 9 * need && 100 * inside >= 95 * observed) return true;
    }
    return false;
}

// A divider or detached mark can hide a competing turn. After checking
// the raw mask, try a veto that ignores isolated points and long bars.
// Keep at least half the ink. This pass cannot supply a turn or text.
bool widgetConflict(const uint64_t (&bits)[rows], int observed, int first, int end) {
    if (competingWidget(bits, observed, first, end)) return true;
    if (observed < 48) return false;
    uint64_t clean[rows]{}, used = 0, stripe = ~uint64_t(0);
    for (int j = first; j < end; ++j) {
        stripe &= bits[j];
        const auto side = (bits[j] << 1) | (bits[j] >> 1);
        const auto adjacent = (j > first ? bits[j - 1] : 0) | (j + 1 < end ? bits[j + 1] : 0);
        clean[j] = bits[j] & (side | adjacent | (adjacent << 1) | (adjacent >> 1));
        if (__builtin_popcountll(clean[j]) >= 32) clean[j] = 0;
        used |= clean[j];
    }
    // Preserve every run reaching the middle of the symbol mask.
    // Drop full-height bars and stop at horizontal gaps in the ink.
    constexpr int margin = 9;
    uint64_t keep = used & ((uint64_t(1) << (cols - margin)) - (uint64_t(1) << margin));
    for (int j = 0; j < margin; ++j) keep |= ((keep << 1) | (keep >> 1)) & used;
    int count = 0;
    for (int j = first; j < end; ++j) {
        clean[j] &= keep & ~stripe;
        count += __builtin_popcountll(clean[j]);
    }
    return count < observed && 2 * count >= observed && competingWidget(clean, count, first, end);
}

bool conflictingInk(const FrameView &other, Box icon, int first, int end, int bg) {
    const int range = bg < 128 ? 255 - bg : bg;
    uint64_t bits[rows]{}, strong[rows]{};
    int observed = 0, solid = 0;
    for (int j = first; j < end; ++j) {
        for (int i = 0; i < cols; ++i) {
            int sat;
            const int lum = cp::waze::detail::pixelLumaSat(other, icon.x + 1 + 3 * i, icon.y + 1 + 3 * j, sat);
            if (sat >= 75) continue;
            const int contrast = bg < 128 ? lum - bg : bg - lum;
            if (3 * contrast >= range) {
                strong[j] |= uint64_t(1) << i;
                ++solid;
            }
            if (5 * contrast >= range) {
                bits[j] |= uint64_t(1) << i;
                ++observed;
            }
        }
    }
    // A dim stripe must not undo the veto from a darker, clearly
    // conflicting symbol. Also try the faint mask for a fading turn.
    return widgetConflict(strong, solid, first, end) ||
           (observed > solid && widgetConflict(bits, observed, first, end));
}

// The two widget positions share 37 rows. Only the other position's
// remaining rows can contradict a complete arrow. No label from the
// other position is needed, even for an arrow fading in mid-slide.
bool otherWidgetInk(const FrameView &other, Box icon, bool upper) {
    constexpr int shift = widgetY - compactY;
    constexpr int shared = primary.h - shift;
    static_assert(shared > 0 && shared < shift, "Dashboard icon overlap");
    const int first = upper ? 0 : (shared + 1) / 3;
    const int end = upper ? (shift + 1) / 3 : rows;
    // A horizontal divider can occupy the first background sample.
    // Retry from the opposite edge only when the two disagree strongly.
    const int bg = background(other, {icon.x, icon.y + 3 * first, icon.w, 3});
    if (conflictingInk(other, icon, first, end, bg)) return true;
    const int far = background(other, {icon.x, icon.y + 3 * (end - 1), icon.w, 3});
    return std::abs(bg - far) > 64 && conflictingInk(other, icon, first, end, far);
}

// During a slide the tip or the entry stem may lie outside the widget.
// Look for the visible part of a turn in either orientation. A fragment
// can only veto an older card. It supplies neither a direction nor text.
bool partialBend(const std::array<f15card::detail::Column, 160> &columns, int width) {
    // At Standard scale require 36 visible columns behind the shoulder
    // and at least six more columns showing the taper toward the tip.
    constexpr int arc = 36, shaft = 14, taper = 6;
    for (bool mirror : {false, true}) {
        for (int x = arc; x + taper < width; ++x) {
            auto col = [&](int d) -> const f15card::detail::Column & {
                return columns[mirror ? width - 1 - (x + d) : x + d];
            };
            const auto &head = col(0);
            const int mid = (head.top + head.bottom) / 2;
            if (head.ink < 22 || head.ink > 44 || head.bottom > 62 ||
                col(taper).ink >= head.ink || col(-arc).top <= mid)
                continue;
            // A reply icon has a similar curved top but no long entry leg.
            // If that leg is entirely out of view, leave the card alone.
            bool leg = false;
            for (int i = arc; i <= std::min(x, arc + 20); ++i)
                if (col(-i).bottom >= mid + 44 && col(-i).ink >= 22) leg = true;
            if (!leg) continue;
            bool valid = true;
            for (int d = -arc; d <= taper; ++d) {
                const auto &a = col(d);
                if (a.bottom - a.top + 1 != a.ink) valid = false;
                if (d < -shaft) {
                    // The bend rises smoothly into the horizontal shaft.
                    if (a.ink > 22 || std::abs(a.top - col(d + 1).top - 1) > 2) valid = false;
                } else {
                    if (std::abs(a.top + a.bottom - 2 * mid) > 5) valid = false;
                    if (d < 0 && (a.ink < 5 || 2 * a.ink > head.ink)) valid = false;
                    if (d > 0 && std::abs(a.ink - col(d - 1).ink + 2) > 3) valid = false;
                }
            }
            if (valid) return true;
        }
    }
    return false;
}

Turn curved(const FrameView &f, Box b, int threshold, int bg = 0, bool *fragment = nullptr) {
    if (fragment) *fragment = false;
    const bool lightInk = bg < 128;
    const int range = lightInk ? 255 - bg : bg;
    threshold = threshold * range / 255;
    using namespace cp::waze::detail;
    // The two fixed boxes are at most 128 columns wide.
    std::array<f15card::detail::Column, 160> c;
    int x0 = b.w, x1 = -1, y0 = b.h, y1 = -1, ink = 0;
    for (int x = 0; x < b.w; x++)
        for (int y = 0; y < b.h; y++) {
            int sat = 0, lum = pixelLumaSat(f, b.x + x, b.y + y, sat);
            if (sat > 74) return Turn::none;
            const int contrast = lightInk ? lum - bg : bg - lum;
            if (contrast < threshold) continue;
            c[x].add(y);
            ++ink;
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
            y0 = std::min(y0, y);
            y1 = std::max(y1, y);
        }
    if (fragment) *fragment = partialBend(c, b.w);
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (x0 < 2 || x1 >= b.w - 2 || y0 < 2 || y1 >= b.h - 2 || w < 24 || h < 28 || w * 100 < 65 * h ||
        w * 100 > 104 * h || ink * 100 < 12 * w * h || ink * 100 > 34 * w * h)
        return Turn::none;
    // A single, narrow vertical stem must enter from the bottom. Opposite
    // extrema to the stem must form a horizontal, symmetric arrowhead.
    int first = x1, last = x0, n = 0;
    const int gap = fragment ? h / 6 : 0;
    for (int x = x0; x <= x1; x++) {
        auto &a = c[x];
        if (!a.ink || a.bottom - a.top + 1 > a.ink + gap) return Turn::none;
        if (x > x0 && (a.top > c[x - 1].bottom || a.bottom < c[x - 1].top)) return Turn::none;
        if (a.bottom >= y0 + 3 * h / 4) {
            first = std::min(first, x);
            last = std::max(last, x);
            ++n;
        }
    }
    if (n * 100 < 6 * w || n * 100 > 24 * w || n != last - first + 1) return Turn::none;
    bool right = last <= x0 + w / 4, left = first >= x1 - w / 4;
    if (right == left) return Turn::none;
    auto col = [&](int i) -> const f15card::detail::Column & { return c[right ? x0 + i : x1 - i]; };
    // A small gap is permitted only at the stem end of a competing
    // icon. Its horizontal shaft and arrowhead must remain intact.
    if (fragment)
        for (int i = w / 4; i < w; ++i)
            if (col(i).bottom - col(i).top + 1 != col(i).ink) return Turn::none;
    for (int i = first; i <= last; i++)
        if (c[i].top > y0 + h * 63 / 100 || c[i].bottom < y1 - h / 9) return Turn::none;
    int peak = w / 2;
    for (int i = w / 2; i < w; ++i)
        if (col(i).ink > col(peak).ink) peak = i;
    int mid = (col(peak).top + col(peak).bottom) / 2;
    const int tol = std::max(2, h / 22);
    if (peak * 100 < 62 * w || peak * 100 > 85 * w || col(peak).ink * 100 < 27 * h ||
        col(peak).ink * 100 > 53 * h || mid - y0 > h / 3 || col(w - 1).ink > tol * 2 + 1)
        return Turn::none;
    for (int i = peak; i < w; ++i) {
        auto &a = col(i);
        if (std::abs(a.top + a.bottom - 2 * mid) > 2 * tol || a.top > mid + 1 || a.bottom < mid - 1)
            return Turn::none;
        if (i > peak && (a.top + 1 < col(i - 1).top || a.bottom > col(i - 1).bottom + 1)) return Turn::none;
    }
    int shoulder = peak;
    while (shoulder > w / 2 && col(shoulder - 1).ink * 100 > 22 * h)
        --shoulder;
    if (shoulder * 100 < 60 * w || peak - shoulder > tol + 1) return Turn::none;
    for (int i = shoulder; i < peak; ++i) {
        const auto &a = col(i);
        if (std::abs(a.top + a.bottom - 2 * mid) > 2 * tol || a.ink > col(i + 1).ink + 1) return Turn::none;
    }
    for (int i = w / 2; i < shoulder; ++i) {
        auto &a = col(i);
        if (a.top > mid + 1 || a.bottom < mid - 1 || a.ink * 100 < 4 * h || a.ink * 100 > 22 * h ||
            std::abs(a.top + a.bottom - 2 * mid) > 2 * tol)
            return Turn::none;
    }
    // A rounded bend rises into the horizontal segment. Rule out a
    // diagonal, an elbow with a second branch and a flat T junction.
    if (col(w / 4).top <= mid || col(w / 4).bottom >= y0 + 2 * h / 3 || col(w / 4).ink * 100 > 30 * h)
        return Turn::none;
    for (int i = w / 4 + 1; i <= w / 2; ++i) {
        if (col(i).top > col(i - 1).top + 1 || col(i).bottom > col(i - 1).bottom + 1) return Turn::none;
    }
    return right ? Turn::right : Turn::left;
}
// A standalone U-turn on the Standard display has two parallel stems
// joined by a semicircle and a downward triangle on the returning stem.
// Check the entire silhouette against these primitives, including the
// empty space between the stems. A roundabout, clipped tip or extra
// branch must not count. Coordinates below are local to the icon mask.
enum class Placement { fixed, sliding, obscured };
bool returnShape(const FrameView &f, Box box, int bg, bool right, Placement placement = Placement::fixed) {
    // Only a veto may use a clipped silhouette. The fixed positive
    // match always needs the entire stem, crest and downward tip.
    const bool sliding = placement != Placement::fixed, obscured = placement == Placement::obscured;
    const int maxX = obscured ? 40 : (sliding ? 31 : 2);
    const int maxY = sliding ? 16 : 3;
    const bool light = bg < 128;
    const int range = light ? 255 - bg : bg;
    // Measure registration once, without scaling. Small shifts in
    // antialiasing and placement affect both sides equally. The complete
    // mask still has to agree, so a detached stroke can't pass by itself.
    auto strong = [&](int x, int y) {
        int sat;
        const int lum = cp::waze::detail::pixelLumaSat(f, box.x + x, box.y + y, sat);
        return (light ? lum - bg : bg - lum) * 2 >= range;
    };
    int lo = box.w, hi = -1, top = 0;
    auto scan = [&](int row) {
        for (int i = 0; i < box.w; ++i) {
            if (!strong(i, row)) continue;
            lo = std::min(lo, i);
            hi = i;
        }
    };
    if (obscured) {
        // A cropped stem or an overlay can corrupt the middle scanline.
        // Align the arc from the center of the uppermost strong pixels.
        while (top <= 17 + maxY) {
            scan(top);
            if (hi >= 0) break;
            ++top;
        }
    } else {
        scan(60);
        if (hi - lo < 50) return false;
        const int center = (lo + hi) / 2;
        while (top <= 17 + maxY && !strong(center, top)) ++top;
    }
    const int dx = (lo + hi - (right ? 119 : 135)) / 2;
    const int dy = top - 17;
    if (std::abs(dx) > maxX || std::abs(dy) > maxY) return false;
    // The label may cross the edge while sliding. Only compare pixels
    // in the translated icon box. A fixed match checks the entire mask.
    const int start = sliding ? std::max(0, dx) : 0;
    const int stop = sliding ? std::min(box.w, box.w + dx) : box.w;
    // Blur may leave a partial stroke. Only the rejection pass uses
    // the same foreground threshold inside and outside the silhouette.
    const int requiredInk = (obscured ? 126 : 165) * range;
    // Allow half a pixel of additional blur only for an obscured return.
    const double tolerance = obscured ? 3.0 : 2.5;
    int firstGap = box.h;
    for (int j = 0; j < box.h; ++j) {
        for (int i = start; i < stop; ++i) {
            const double x = right ? box.w - 1 - (i - dx) : i - dx;
            const double y = j - dy;
            const double edge = f15card::detail::return_edge(x, y);
            int sat;
            const int lum = cp::waze::detail::pixelLumaSat(f, box.x + i, box.y + j, sat);
            const int ink = (light ? lum - bg : bg - lum) * 255;
            if (sat > 74 || (edge > tolerance && ink >= 126 * range)) return false;
            if (edge < -tolerance && ink < requiredInk) {
                // A missing band of at most one eighth of the mask can
                // only invalidate an old card. Extra branches never pass.
                firstGap = std::min(firstGap, j);
                if (!obscured || j - firstGap >= box.h / 8) return false;
            }
        }
    }
    return true;
}

// The upstream reader can call a rounded, horizontal arrow a slight turn.
// Accept the side only when the independent geometry also supports it.
Turn agreeIcon(Turn shape, bool valid, int dir, bool arrival, int exit) {
    using namespace cp::kombi;
    if (!valid || arrival || exit) return Turn::none;
    if (shape == Turn::right && (dir == DIR_RIGHT || dir == DIR_HALF_RIGHT)) return shape;
    if (shape == Turn::left && (dir == DIR_LEFT || dir == DIR_HALF_LEFT)) return shape;
    if (shape == Turn::uLeft && dir == DIR_UTURN_LEFT) return shape;
    if (shape == Turn::uRight && dir == DIR_UTURN_RIGHT) return shape;
    return Turn::none;
}

// All Standard masks are fixed rectangles inside private BGRX buffers.
// A flat mask has no ink relative to its own background. Prove that
// every pixel matches before skipping either the reader or the veto.
bool uniformIcon(const FrameView &f, Box box) {
    const auto *first = f.data + box.y * f.stride + 4 * box.x;
    const size_t span = 4 * box.w;
    if (std::memcmp(first, first + 4, span - 4)) return false;
    for (int j = 1; j < box.h; ++j)
        if (std::memcmp(first, first + j * f.stride, span)) return false;
    return true;
}

Turn arrow(const FrameView &f, Box b) {
    if (uniformIcon(f, b)) return Turn::none;
    // The smaller, antialiased follow-up icon has thinner edges.
    const int bg = background(f, b);
    if (bg > 92 && bg < 164) return Turn::none;
    Turn v = curved(f, b, b.w <= 80 ? 156 : 165, bg);
    if (v != curved(f, b, 126, bg)) return Turn::none;
    if (v == Turn::none) {
        if (b.w != primary.w) return Turn::none;
        if (returnShape(f, b, bg, false))
            v = Turn::uLeft;
        else if (returnShape(f, b, bg, true))
            v = Turn::uRight;
        else
            return Turn::none;
    }
    int dir = 0, exit = 0;
    bool arrival = false;
    float angle = 0;
    bool valid =
        cp::waze::detail::classifyIcon(f, b.x, b.y, b.w, b.h, bg < 128, bg, dir, exit, arrival, angle);
    return agreeIcon(v, valid, dir, arrival, exit);
}

Reading atPosition(const FrameView &frame, bool lowered, Turn direction, Tone tone, bool widget = false,
                   bool compact = false) {
    const Box line = compact ? compactLine : lowered ? lower(distance) : distance;
    const Box icon = compact ? compactIcon : lowered ? lower(primary) : primary;
    using namespace cp::waze;
    const int bg = background(frame, line);
    if (std::abs(bg - background(frame, icon)) > 32)
        return {{}, Trace::ambiguous};
    ParsedBanner parsed;
    const auto text = detail::ocrLine(frame, line.x, line.y, line.w, line.h, bg < 128, bg, kDistTemplates,
                                      kDistCount, false, parsed.dist_score, false);
    parsed.valid = detail::parseDistance(text, parsed.dist_text, parsed.unit, parsed.distance_m);
    // Both measured card positions start the label 25–27 pixels into
    // this strip. Leave room for the first digit's side bearing, but
    // reject a whole missing glyph even if the remaining text is valid.
    // A wider gap can hide a clipped leading digit on compact cards.
    constexpr int maxFirst = 34;
    using f15card::detail::DistanceUse;
    const auto use = widget && tone == Tone::light ? DistanceUse::lightWidget : DistanceUse::standard;
    if (!f15card::detail::supported_distance(parsed) ||
        !f15card::detail::distance_evidence(frame, line.x, line.y, line.w, bg, parsed, maxFirst, use))
        return {{}, Trace::ambiguous};
    Reading r;
    r.card.turn = direction;
    r.card.widget = widget;
    r.card.compact = compact;
    if (!widget) r.card.then = arrow(frame, lowered ? lower(secondary) : secondary);
    std::memcpy(r.card.digits, parsed.dist_text.data(), parsed.dist_text.size());
    r.card.unit = parsed.unit;
    r.tone = tone;
    return r;
}

namespace dashboard {
enum class Ink { marker, route, approach, white, rim };
struct Probe {
    const FrameView &frame;
    int whiteFloor;
    // All coordinates are inside the map area, relative to its vertical offset.
    bool is(int x, int y, Ink k) const {
        const auto *p = frame.data + y * frame.stride + 4 * x;
        const int r = p[2], g = p[1], b = p[0];
        switch (k) {
        case Ink::marker:
            return g > 105 && b > 118 && r < 100 && b - r > 72 && g - r > 60 && b > g;
        case Ink::route:
            return b > 116 && b - r >= 40 && r > g + 24 && g < 120;
        case Ink::approach:
            return b > 118 && b - r >= 53 && b - g >= 57 && r < 145;
        case Ink::white:
            return r >= whiteFloor && g >= whiteFloor && b >= whiteFloor &&
                   std::max({r, g, b}) - std::min({r, g, b}) < 42;
        case Ink::rim:
            return r < 128 && g < 128 && b < 135;
        }
        return false;
    }
    int line(int cx, int y, int radius, Ink k) const {
        int count = 0;
        for (int x = cx - radius; x <= cx + radius; ++x)
            count += is(x, y, k);
        return count;
    }
    // At night the route itself can be cyan. A tight triangle check lets
    // that line pass *beside* the position marker. Use this only to check
    // the split-screen layout, never as the source of a turn.
    bool widgetAnchor() const {
        return line(501, 385, 5, Ink::marker) >= 10 && line(501, 385, 12, Ink::marker) <= 17 &&
               line(501, 400, 12, Ink::marker) >= 24 && line(501, 400, 18, Ink::marker) <= 34 &&
               line(501, 410, 16, Ink::marker) >= 31;
    }
    // Require a triangular cyan position marker in the Dashboard map pane.
    int marker(int center = 501) const {
        int lo = center + 50, hi = center - 50, n = 0;
        for (int x = center - 50; x <= center + 50; ++x)
            if (is(x, 400, Ink::marker)) {
                lo = std::min(lo, x);
                hi = x;
                ++n;
            }
        if (n < 25 || n > 38 || hi - lo + 1 > n + 2) return -1;
        const int x = (lo + hi) / 2;
        if (std::abs(x - center) > 14 || line(x, 390, 8, Ink::marker) < 15 ||
            line(x, 390, 21, Ink::marker) > 27 || line(x, 410, 19, Ink::marker) < 34 ||
            line(x, 367, 19, Ink::marker) > 2)
            return -1;
        return x;
    }
    // Require a distinct edge on each side on both a pale road and a
    // charcoal road. A flat dark field cannot stand in for the black outline.
    bool edge(int cx, int y, int side) const {
        int rim = 255, ambient = 0, sat;
        for (int i = -2; i <= 2; ++i) {
            rim = std::min(rim, cp::waze::detail::pixelLumaSat(frame, cx + side * 10 + i, y, sat));
            ambient += cp::waze::detail::pixelLumaSat(frame, cx + side * 20 + i, y, sat);
        }
        return std::abs(ambient / 5 - rim) >= 12;
    }
    bool stem(int x, int foot) const {
        if (!edge(x, foot - 10, -1) || !edge(x, foot - 10, 1)) return false;
        // A white stem bounded by two dark edges and a purple approach.
        for (int off : {-8, -14, -20}) {
            const int y = foot + off;
            if (line(x, y, 5, Ink::white) < 9 || line(x - 10, y, 2, Ink::rim) < 2 ||
                line(x + 10, y, 2, Ink::rim) < 2)
                return false;
        }
        for (int y = foot + 10; y < 373; y += 6)
            if (line(x, y, 8, Ink::approach) < 11) return false;
        return line(x, foot + 10, 8, Ink::approach) >= 11;
    }
    bool bridge(int x, int foot, int side) const {
        return line(x + side * 7, foot - 33, 5, Ink::white) >= 9 &&
               line(x + side * 8, foot - 42, 6, Ink::rim) >= 8;
    }
    bool head(int x, int foot, int side) const {
        // Only a short lateral step followed by the broad, forward-pointing
        // triangle on a purple segment is recognized. A fork is ambiguous.
        for (int step = 28; step <= 38; ++step) {
            const int h = x + side * step;
            if (line(h, foot - 47, 5, Ink::white) < 7 || line(h, foot - 35, 12, Ink::white) < 21 ||
                line(h, foot - 47, 13, Ink::white) > 16 || line(h, foot - 42, 7, Ink::white) < 13 ||
                line(h - 10, foot - 46, 3, Ink::rim) < 2 || line(h + 10, foot - 46, 3, Ink::rim) < 2 ||
                line(h, foot - 58, 4, Ink::rim) < 2 || line(h, foot - 69, 8, Ink::route) < 13 ||
                line(h, foot - 80, 8, Ink::route) < 13)
                continue;
            if (!edge(h, foot - 46, -1) || !edge(h, foot - 46, 1)) continue;
            return true;
        }
        return false;
    }
};
} // namespace dashboard
Trace mapTrace(const dashboard::Probe &p) {
    const int x = p.marker();
    if (x < 0) return Trace::absent;
    bool left = false, right = false, connected = false;
    for (int y = 229; y <= 362; ++y) {
        if (!p.stem(x, y)) continue;
        const bool l = p.head(x, y, -1), r = p.head(x, y, 1);
        if (l) {
            left = true;
            connected |= p.bridge(x, y, -1);
        }
        if (r) {
            right = true;
            connected |= p.bridge(x, y, 1);
        }
    }
    if (left && right) return Trace::ambiguous;
    if (!connected) return Trace::absent;
    return right ? Trace::rightJog : Trace::leftJog;
}
} // namespace

bool accepts(Units family, int unit) {
    return (family == Units::metric || family == Units::imperial) &&
           f15card::matches_unit(unit, family == Units::metric);
}

WidgetMatch widgetMatch(const uint8_t *pixels) {
    const FrameView regular(pixels + imageBytes, width, widgetHeight, width * 4, cp::waze::FMT_BGRX);
    const FrameView compact(pixels + compactOffset, width, compactHeight, width * 4, cp::waze::FMT_BGRX);
    const Turn a = arrow(regular, primary), b = arrow(compact, compactIcon);
    if (a != Turn::none && b != Turn::none) return {Widget::conflict, Turn::none};
    if (a != Turn::none) {
        if (otherWidgetInk(compact, compactIcon, true)) return {Widget::conflict, Turn::none};
        return {Widget::regular, a};
    }
    if (b != Turn::none) {
        if (otherWidgetInk(regular, primary, false)) return {Widget::conflict, Turn::none};
        return {Widget::compact, b};
    }
    return {Widget::none, Turn::none};
}

Reading read(const uint8_t (&pixels)[bytes]) {
    const FrameView card(pixels, width, height, width * 4, cp::waze::FMT_BGRX);
    const Turn top = arrow(card, primary);
    const Turn bottom = arrow(card, lower(primary));
    if (top != Turn::none && bottom != Turn::none) return {{}, Trace::ambiguous};
    const FrameView map(pixels + mapOffset * width * 4, width, height - mapOffset, width * 4,
                        cp::waze::FMT_BGRX);
    const auto tone = mapTone(card);
    const dashboard::Probe probe{map, tone == Tone::dark ? 184 : 235};
    const FrameView widget(pixels + imageBytes, width, widgetHeight, width * 4, cp::waze::FMT_BGRX);
    const FrameView raised(pixels + compactOffset, width, compactHeight, width * 4, cp::waze::FMT_BGRX);
    const auto side = widgetMatch(pixels);
    if (side.position == Widget::conflict) return {{}, Trace::ambiguous};
    if (side.turn != Turn::none) {
        if (top != Turn::none || bottom != Turn::none || !probe.widgetAnchor() ||
            incomingFragment(card, primary, background(card, primary)) ||
            incomingFragment(card, lower(primary), background(card, lower(primary))))
            return {{}, Trace::ambiguous};
        const bool compact = side.position == Widget::compact;
        return atPosition(compact ? raised : widget, false, side.turn, tone, true, compact);
    }
    if (top != Turn::none || bottom != Turn::none) {
        // A slide can retain a complete old card over the Dashboard.
        // Its position marker vetoes the mixed picture, even without
        // a readable path. It can never create a maneuver.
        if (probe.marker() >= 0 || probe.widgetAnchor()) return {{}, Trace::ambiguous};
        // The Dashboard can slide under a retained full-screen card.
        // Look for its triangle within the existing map mask only to
        // reject a mixed picture. Map and widget acceptance stay fixed.
        // Each center admits 14 pixels on either side.
        for (int dx : {-28, 28, -56, 56})
            if (probe.marker(501 + dx) >= 0) return {{}, Trace::ambiguous};
        // A partial U-turn may appear before the marker arrives. This
        // extra check can only withdraw the competing full-screen card.
        const auto competing = [](const FrameView &f, Box icon) {
            if (uniformIcon(f, icon)) return false;
            const int bg = background(f, icon);
            for (auto mode : {Placement::sliding, Placement::obscured})
                if (returnShape(f, icon, bg, false, mode) || returnShape(f, icon, bg, true, mode))
                    return true;
            bool fragment = false;
            return curved(f, icon, 126, bg, &fragment) != Turn::none || fragment ||
                   incomingFragment(f, icon, bg);
        };
        if (competing(widget, primary) || competing(raised, compactIcon))
            return {{}, Trace::ambiguous};
        return atPosition(card, bottom != Turn::none, top != Turn::none ? top : bottom, tone);
    }
    const auto trace = mapTrace(probe);
    return {{}, trace, trace == Trace::absent ? Tone::unknown : tone};
}

void Session::withdraw() {
    view = {};
    std::memset(surface, 0, sizeof surface);
}

void Session::clear() {
    withdraw();
    previous = {};
    turn = Turn::none;
    map = Trace::absent;
    turnAt = mapAt = expires = 0;
}

void Session::end(Phase reason) {
    clear();
    start = 0;
    view.phase = reason;
}

void Session::begin(uint64_t now) {
    clear();
    last = checked = matches = widgets = shapes = expired = 0;
    start = clock = now;
    if (!now || now > UINT64_MAX - duration - F15_VISUAL_AGE_MS) end(Phase::error);
}

// History belongs only to the Mac panel. Never retain a distance, a second
// maneuver, the live drawing or an expiry that might make it look current.
void Session::remember() {
    if (turn != Turn::none) {
        view.phase = Phase::history;
        view.lastTurn = turn;
        view.seenAt = turnAt;
    } else if (map != Trace::absent) {
        view.phase = Phase::oldMap;
        view.shape = map;
        view.seenAt = mapAt;
    }
}

void Session::tick(uint64_t now) {
    if (!start) return;
    if (now < clock) return end(Phase::error);
    if (now - start >= duration) return end();
    clock = now;
    if (expires && now >= expires) {
        ++expired;
        previous = {};
        expires = 0;
        withdraw();
        remember();
    }
}

void Session::observeCard(const Card &card) {
    map = Trace::absent;
    mapAt = 0;
    const Card &prior = previous.card;
    if (card.turn != prior.turn || card.widget != prior.widget || card.compact != prior.compact ||
        card.unit != prior.unit ||
        std::memcmp(card.digits, prior.digits, sizeof card.digits)) {
        if (turn != card.turn) {
            turn = Turn::none;
            turnAt = 0;
            view.phase = Phase::checking;
        } else {
            remember();
        }
        return;
    }
    int direction, symbol;
    switch (card.turn) {
    case Turn::left:   direction = cp::kombi::DIR_LEFT;        symbol = F15_VISUAL_LEFT; break;
    case Turn::right:  direction = cp::kombi::DIR_RIGHT;       symbol = F15_VISUAL_RIGHT; break;
    case Turn::uLeft:  direction = cp::kombi::DIR_UTURN_LEFT;  symbol = F15_VISUAL_UTURN_LEFT; break;
    case Turn::uRight: direction = cp::kombi::DIR_UTURN_RIGHT; symbol = F15_VISUAL_UTURN_RIGHT; break;
    default: direction = -1; symbol = 0; break;
    }
    if (!f15card::render_v6f1(direction, 0, surface) ||
        !f15card::paint_distance(card.digits, card.unit, surface))
        return end(Phase::error);
    turnAt = last;
    turn = card.turn;
    if (card.widget)
        ++widgets;
    else
        ++matches;
    view.phase = Phase::confirmed;
    view.seenAt = last;
    if (!card.widget && prior.then == card.then) view.then = card.then;
    auto &dst = view.full;
    dst.status = F15_VISUAL_READY;
    dst.direction = symbol;
    dst.bgra = surface;
    dst.layout = card.widget ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL;
    dst.checked_ms = clock;
    dst.expires_ms = expires;
    std::memcpy(dst.digits, card.digits, sizeof dst.digits);
    std::strncpy(dst.unit, cp::kombi::unitName(card.unit), sizeof dst.unit - 1);
}

void Session::dashboard(Trace trace) {
    if (trace == Trace::absent) {
        expires = 0;
        remember();
        return;
    }
    // A conflicting map shape can withdraw a reminder. It can never create
    // a maneuver, prove the route is active or renew a confirmed turn.
    if ((turn == Turn::right && trace == Trace::leftJog) ||
        (turn == Turn::left && trace == Trace::rightJog)) {
        turn = Turn::none;
        turnAt = 0;
    }
    if (map != trace) {
        map = Trace::absent;
        mapAt = 0;
    }
    if (trace != previous.map) {
        remember();
        return;
    }
    map = trace;
    mapAt = last;
    ++shapes;
    if (turn != Turn::none) {
        remember();
    } else {
        view.phase = Phase::map;
        view.seenAt = mapAt;
    }
    view.shape = map;
}

void Session::push(uint64_t now, uint64_t captured, const Reading &reading) {
    tick(now);
    if (!start) return;
    if (captured <= start || captured > now || captured < last) {
        clear();
        return;
    }
    if (captured == last) return;
    last = captured;
    ++checked;
    // Count each advancing, in-session timestamp exactly once, even
    // when the frame already missed its deadline. Never count duplicates
    // or let a late frame contribute a symbol, a unit or history.
    if (now - captured >= F15_VISUAL_AGE_MS) {
        clear();
        view.phase = Phase::late;
        return;
    }
    // An idle map can still contain remnants of the old card during
    // animation. Forget both the confirmation pair and all reminders.
    if (reading.idleLayout) {
        clear();
        view.phase = Phase::idleLayout;
        return;
    }
    if (reading.map == Trace::ambiguous) return clear();
    withdraw();
    expires = last + F15_VISUAL_AGE_MS;
    if (reading.card.turn != Turn::none)
        observeCard(reading.card);
    else
        dashboard(reading.map);
    if (start) {
        previous = reading;
        view.tone = reading.tone;
    }
}
} // namespace f15standard
