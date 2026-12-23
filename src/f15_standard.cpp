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

// Use only low-chroma points below both possible card positions. Colorful
// icons, roads and mixed transition pictures must not decide the palette.
Tone mapTone(const FrameView &frame) {
    int light = 0, dark = 0;
    for (int y = 548; y < 650; y += 10)
        for (int x = 400; x < 604; x += 12) {
            int saturation;
            int luma = cp::waze::detail::pixelLumaSat(frame, x, y, saturation);
            if (saturation > 56) continue;
            light += luma >= 152;
            dark += luma >= 8 && luma <= 98;
        }
    // A solid black or ambiguous background supplies no appearance evidence.
    if (light >= 100) return Tone::light;
    if (dark >= 100) return Tone::dark;
    return Tone::unknown;
}

Turn curved(const FrameView &f, Box b, int threshold, int bg = 0) {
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
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (x0 < 2 || x1 >= b.w - 2 || y0 < 2 || y1 >= b.h - 2 || w < 24 || h < 28 || w * 100 < 65 * h ||
        w * 100 > 104 * h || ink * 100 < 12 * w * h || ink * 100 > 34 * w * h)
        return Turn::none;
    // A single, narrow vertical stem must enter from the bottom. Opposite
    // extrema to the stem must form a horizontal, symmetric arrowhead.
    int first = x1, last = x0, n = 0;
    for (int x = x0; x <= x1; x++) {
        auto &a = c[x];
        if (!a.ink || a.bottom - a.top + 1 != a.ink) return Turn::none;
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
// The upstream reader can call a rounded, horizontal arrow a slight turn.
// Accept the side only when the independent geometry also supports it.
Turn agreeIcon(Turn shape, bool valid, int dir, bool arrival, int exit) {
    using namespace cp::kombi;
    if (!valid || arrival || exit) return Turn::none;
    if (shape == Turn::right && (dir == DIR_RIGHT || dir == DIR_HALF_RIGHT)) return shape;
    if (shape == Turn::left && (dir == DIR_LEFT || dir == DIR_HALF_LEFT)) return shape;
    return Turn::none;
}

Turn arrow(const FrameView &f, Box b) {
    // The smaller, antialiased follow-up icon has thinner edges.
    const int bg = background(f, b);
    if (bg > 92 && bg < 164) return Turn::none;
    const Turn v = curved(f, b, b.w <= 80 ? 156 : 165, bg);
    if (v == Turn::none || v != curved(f, b, 126, bg)) return Turn::none;
    int dir = 0, exit = 0;
    bool arrival = false;
    float angle = 0;
    bool valid =
        cp::waze::detail::classifyIcon(f, b.x, b.y, b.w, b.h, bg < 128, bg, dir, exit, arrival, angle);
    return agreeIcon(v, valid, dir, arrival, exit);
}

Reading atPosition(const FrameView &frame, bool lowered, Turn direction) {
    const Box line = lowered ? lower(distance) : distance;
    using namespace cp::waze;
    const int bg = background(frame, line);
    if (std::abs(bg - background(frame, lowered ? lower(primary) : primary)) > 32)
        return {{}, Trace::ambiguous};
    ParsedBanner parsed;
    const auto text = detail::ocrLine(frame, line.x, line.y, line.w, line.h, bg < 128, bg, kDistTemplates,
                                      kDistCount, false, parsed.dist_score, false);
    parsed.valid = detail::parseDistance(text, parsed.dist_text, parsed.unit, parsed.distance_m);
    parsed.direction = direction == Turn::right ? cp::kombi::DIR_RIGHT : cp::kombi::DIR_LEFT;
    if (!f15card::detail::supported(parsed) ||
        !f15card::detail::distance_evidence(frame, line.x, line.y, line.w, bg, parsed))
        return {{}, Trace::ambiguous};
    Reading r;
    r.card.turn = direction;
    r.card.then = arrow(frame, lowered ? lower(secondary) : secondary);
    std::memcpy(r.card.digits, parsed.dist_text.data(), parsed.dist_text.size());
    r.card.unit = parsed.unit;
    r.tone = mapTone(frame);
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
    // Require a triangular cyan position marker in the Dashboard map pane.
    int marker() const {
        int lo = 551, hi = 451, n = 0;
        for (int x = 451; x <= 551; ++x)
            if (is(x, 400, Ink::marker)) {
                lo = std::min(lo, x);
                hi = x;
                ++n;
            }
        if (n < 25 || n > 38 || hi - lo + 1 > n + 2) return -1;
        const int x = (lo + hi) / 2;
        if (std::abs(x - 501) > 14 || line(x, 390, 8, Ink::marker) < 15 ||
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
Trace mapTrace(const FrameView &f, Tone tone) {
    dashboard::Probe p{f, tone == Tone::dark ? 184 : 235};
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

Reading read(const uint8_t (&pixels)[bytes]) {
    const FrameView card(pixels, width, height, width * 4, cp::waze::FMT_BGRX);
    const Turn top = arrow(card, primary);
    const Turn bottom = arrow(card, lower(primary));
    if (top != Turn::none && bottom != Turn::none) return {{}, Trace::ambiguous};
    if (top != Turn::none) return atPosition(card, false, top);
    if (bottom != Turn::none) return atPosition(card, true, bottom);
    const FrameView map(pixels + mapOffset * width * 4, width, height - mapOffset, width * 4,
                        cp::waze::FMT_BGRX);
    const auto tone = mapTone(card);
    const auto trace = mapTrace(map, tone);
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
    last = checked = matches = shapes = expired = 0;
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

void Session::fullScreen(const Card &card) {
    map = Trace::absent;
    mapAt = 0;
    const Card &prior = previous.card;
    if (card.turn != prior.turn || card.unit != prior.unit ||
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
    const bool left = card.turn == Turn::left;
    const int direction = left ? cp::kombi::DIR_LEFT : card.turn == Turn::right ? cp::kombi::DIR_RIGHT : -1;
    if (!f15card::render_v6f1(direction, 0, surface) ||
        !f15card::paint_distance(card.digits, card.unit, surface))
        return end(Phase::error);
    turnAt = last;
    turn = card.turn;
    ++matches;
    view.phase = Phase::confirmed;
    view.seenAt = last;
    if (prior.then == card.then) view.then = card.then;
    auto &dst = view.full;
    dst.status = F15_VISUAL_READY;
    dst.direction = left ? F15_VISUAL_LEFT : F15_VISUAL_RIGHT;
    dst.bgra = surface;
    dst.layout = F15_VISUAL_FULL;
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
    if (captured <= start || captured > now || captured < last || now - captured >= F15_VISUAL_AGE_MS) {
        clear();
        return;
    }
    if (captured == last) return;
    last = captured;
    ++checked;
    withdraw();
    if (reading.map == Trace::ambiguous) return clear();
    expires = last + F15_VISUAL_AGE_MS;
    if (reading.card.turn != Turn::none)
        fullScreen(reading.card);
    else
        dashboard(reading.map);
    if (start) {
        previous = reading;
        view.tone = reading.tone;
    }
}
} // namespace f15standard
