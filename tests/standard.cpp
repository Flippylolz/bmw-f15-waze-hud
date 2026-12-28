// Exercise the real card reader using installed fonts and constructed shapes.
// The decoder and its image templates are never used to generate a test digit.
#define main allHoldouts
#include "banner_holdout.cpp"
#undef main
#include "../tools/standard_drawing.hpp"
#include "../tools/window_results.hpp"
#include "../src/f15_standard.cpp"
using f15standard::Phase;
using f15standard::Reading;
using f15standard::Session;
using f15standard::Trace;
using f15standard::Turn;
using standard_drawing::Drawing;
namespace {
static uint8_t storage[f15standard::bytes];
static Drawing image{storage};
static Session session;
static void reset() {
    std::memset(image.v, 0, sizeof image.v);
}
static void label(const std::string &text, int level = 0) {
    unsigned char bitmap[width * height] = {};
    render(bitmap, CFSTR("HelveticaNeue-Bold"), text, 44, true, Clean, 0);
    for (int j = 0; j < height; j++)
        for (int i = 0; i < width; i++)
            image.set(369 + i, 75 + j + level, bitmap[j * width + i]);
}

void flatMasks() {
    using namespace f15standard;
    const cp::waze::FrameView frame(image.v, f15standard::width, f15standard::height,
                                    f15standard::width * 4, cp::waze::FMT_BGRX);
    for (Box b : {primary, lower(primary), secondary, lower(secondary), compactIcon}) {
        reset();
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x)
                image.set(b.x + x, b.y + y, 235);
        assert(uniformIcon(frame, b) && arrow(frame, b) == Turn::none);
        // The entire first row must be constant. Every subsequent row
        // must agree, including the last pixel before the stride padding.
        for (int y : {0, 1, b.h - 1}) for (int x : {0, b.w / 2, b.w - 1}) {
            auto &byte = image.v[4 * ((b.y + y) * f15standard::width + b.x + x) + 2];
            byte ^= 1;
            assert(!uniformIcon(frame, b));
            byte ^= 1;
        }
    }
    reset();
}

void turns() {
    const cp::waze::FrameView frame(image.v, 832, 656, 832 * 4, cp::waze::FMT_BGRX);
    for (bool right : {false, true})
        for (bool small : {false, true})
            for (int shift : {-2, 0, 2}) {
                auto b = small ? f15standard::secondary : f15standard::primary;
                for (int variant = 0; variant <= 10; variant++) {
                    image.line(right, small, variant, shift, -shift);
                    auto v = f15standard::arrow(frame, b);
                    assert(v == (variant ? Turn::none : right ? Turn::right : Turn::left));
                }
            }
    for (bool right : {false, true})
        for (auto number : {"30", "40", "100", "300"})
            for (int controls : {0, 154}) {
                reset();
                image.line(right, false, 0, 0, 0, controls);
                image.line(!right, true, 0, 0, 0, controls);
                label(std::string(number) + " m", controls);
                auto r = f15standard::read(image.v);
                assert(r.card.turn == (right ? Turn::right : Turn::left));
                assert(r.card.then == (right ? Turn::left : Turn::right));
                assert(!strcmp(r.card.digits, number) && r.card.unit == cp::kombi::U_M &&
                       r.map == Trace::absent);
            }
    reset();
    image.line(true, false);
    assert(f15standard::read(image.v).map == Trace::ambiguous); // no distance
    label("30 m");
    image.set(770, 75, 255);
    assert(f15standard::read(image.v).map == Trace::ambiguous); // clipped unit remnant
    image.line(false, false, 0, 0, 0, 154);
    assert(f15standard::read(image.v).map == Trace::ambiguous); // two primary icons
}
// Exercise a horizontal arrow independently of the rounded example. Change
// one piece of the silhouette at a time, keeping the other strokes intact.
void outlines() {
    using namespace cp::kombi;
    using namespace f15standard;
    const cp::waze::FrameView frame(image.v, 832, 656, 832 * 4, cp::waze::FMT_BGRX);
    for (auto shape : {Turn::left, Turn::right}) {
        int dir = shape == Turn::left ? DIR_LEFT : DIR_RIGHT;
        int half = shape == Turn::left ? DIR_HALF_LEFT : DIR_HALF_RIGHT;
        assert(agreeIcon(shape, false, dir, false, 0) == Turn::none);
        assert(agreeIcon(shape, true, dir, true, 0) == Turn::none);
        assert(agreeIcon(shape, true, dir, false, 3) == Turn::none);
        assert(agreeIcon(shape, true, dir, false, 0) == shape);
        assert(agreeIcon(shape, true, half, false, 0) == shape);
        assert(agreeIcon(shape, true, DIR_STRAIGHT, false, 0) == Turn::none);
    }
    reset();
    image.line(true, false);
    image.set(302, 81, 0); // A gap across the head invalidates even the veto.
    bool fragment = false;
    assert(curved(frame, primary, 126, 0, &fragment) == Turn::none && !fragment);

    // A branch below the bend or the horizontal shaft is not a
    // continuous rising curve, even if the remaining tip is clear.
    for (int x : {280, 294}) {
        image.line(true, false);
        for (int y = 84; y <= 110; ++y) image.set(x, y, 255);
        assert(curved(frame, primary, 126, 0, &fragment) == Turn::none && !fragment);
    }
    // A reply-like arrow without a long stem, an interrupted rise, a
    // pinched shaft and a step in the head cannot veto the main card.
    image.line(true, false, 9);
    image.set(250, 137, 255); // A lone dot cannot replace a stem.
    assert(curved(frame, primary, 126, 0, &fragment) == Turn::none && !fragment);
    for (int x : {276, 296, 304}) {
        image.line(true, false);
        for (int y = 67; y < 102; ++y)
            if (x == 276 ? y < 86 : std::abs(y - 84) > 1) image.set(x, y, 0);
        assert(curved(frame, primary, 126, 0, &fragment) == Turn::none && !fragment);
    }
    reset();
    image.returnTurn(false);
    for (int y = 45; y < 65; ++y)
        for (int x = 0; x < 128; ++x) image.set(218 + x, y + 50, 0);
    assert(!returnShape(frame, primary, 0, false, Placement::obscured));
    image.line(true, false);
    image.set(219, 70, 148); // A conflicting pixel at the lower threshold.
    assert(arrow(frame, primary) == Turn::none);
    image.v[(832 * 70 + 219) * 4] = 255;
    assert(curved(frame, primary, 165) == Turn::none);
    for (auto offset : {std::pair<int, int>{1, 14}, {55, 14}, {26, 1}, {26, 26}}) {
        reset();
        image.set(primary.x + offset.first, primary.y + offset.second, 255);
        image.set(primary.x + offset.first + 71, primary.y + offset.second + 84, 255);
        assert(curved(frame, primary, 165) == Turn::none);
    }
    reset();
    image.set(primary.x + 20, primary.y + 30, 255);
    image.set(primary.x + 92, primary.y + 115 - 12, 255);
    assert(curved(frame, primary, 165) == Turn::none);
    struct Band {
        int lo, hi;
    };
    using Shape = std::array<Band, 72>;
    Shape normal;
    for (int x = 0; x < 72; ++x) {
        if (x < 10)
            normal[x] = {39 - 2 * x, 84};
        else if (x < 36)
            normal[x] = {std::max(12, 22 - (x - 10) * 3 / 5), std::max(22, 51 - (x - 10) * 3 / 2)};
        else if (x < 52)
            normal[x] = {12, 22};
        else {
            int radius = (71 - x) * 17 / 19;
            normal[x] = {17 - radius, 17 + radius};
        }
    }
    auto classify = [&](const Shape &shape) {
        reset();
        for (int x = 0; x < 72; ++x)
            for (int y = shape[x].lo; y <= shape[x].hi; ++y)
                image.set(primary.x + x + 26, primary.y + y + 14, 255);
        return curved(frame, primary, 165);
    };
    assert(classify(normal) == Turn::right);
    auto reject = [&](std::initializer_list<std::pair<int, Band>> patches) {
        Shape shape = normal;
        for (auto p : patches)
            shape[p.first] = p.second;
        if (classify(shape) != Turn::none) {
            auto p = *patches.begin();
            std::fprintf(stderr, "Unexpected shape accepted at column %d [%d,%d]\n", p.first, p.second.lo,
                         p.second.hi);
            std::abort();
        }
    };
    reject({{30, {40, 45}}});
    reject({{30, {2, 5}}});  // disconnected
    reject({{4, {31, 54}}}); // split base
    reject({{0, {61, 84}}});
    reject({{0, {39, 69}}}); // inconsistent stem
    reject({{36, {0, 34}}});
    reject({{63, {0, 38}}}); // head too early or late
    reject({{52, {0, 48}}});
    reject({{52, {0, 0}}}); // tall or broken tip
    reject({{52, {12, 46}}, {53, {13, 43}}, {12, {0, 43}}});
    reject({{71, {13, 21}}});
    reject({{57, {11, 35}}});
    reject({{68, {19, 20}}, {69, {18, 19}}, {70, {17, 18}}});
    reject({{68, {14, 15}}, {69, {15, 16}}, {70, {16, 17}}});
    reject({{57, {1, 28}}});
    reject({{57, {5, 33}}}); // head widens again
    reject({{51, {0, 24}}}); // asymmetric shoulder
    reject({{50, {2, 32}}, {51, {7, 27}}});
    reject({{43, {19, 22}}});
    reject({{43, {12, 15}}});
    reject({{43, {16, 18}}});
    reject({{43, {7, 27}}});
    reject({{43, {9, 17}}});
    reject({{18, {17, 39}}});
    reject({{18, {37, 57}}});
    reject({{18, {18, 44}}});
    reject({{22, {18, 33}}});
    reject({{22, {14, 37}}});
    Shape shape = normal;
    shape[51] = {6, 28};
    assert(classify(shape) == Turn::right);
    for (int i = 46; i < 52; ++i)
        shape[i] = {6, 28};
    assert(classify(shape) == Turn::none);
    for (int i = 36; i < 46; ++i)
        shape[i] = {6, 28};
    assert(classify(shape) == Turn::none);
    shape = normal;
    for (int i = 3; i < 10; ++i)
        shape[i].hi = 58;
    assert(classify(shape) == Turn::none);
    shape = normal;
    for (int i = 0; i < 10; ++i)
        shape[i].hi = 54;
    for (int i = 25; i < 30; ++i)
        shape[i].hi = 84;
    assert(classify(shape) == Turn::none);
    shape = normal;
    for (int i = 52; i < 72; ++i)
        shape[i] = {12, 22};
    shape[13].lo = 0;
    shape[52] = {7, 27};
    assert(classify(shape) == Turn::none);
}

// Color alone is insufficient. Verify the limits separately from the shape
// so a muted blue vehicle pin or a very bright road cannot pass for ink.
void palette() {
    using namespace f15standard::dashboard;
    const cp::waze::FrameView frame(image.v + 220 * 832 * 4, 832, 436, 832 * 4, cp::waze::FMT_BGRX);
    Probe p{frame, 184};
    auto pixel = [&](int r, int g, int b, Ink kind) {
        image.rect(501, 400, 0, 0, (r << 16) | (g << 8) | b);
        return p.is(501, 400, kind);
    };
    assert(!pixel(60, 110, 130, Ink::marker));
    assert(!pixel(60, 110, 170, Ink::marker));
    assert(!pixel(48, 170, 160, Ink::marker));
    assert(!pixel(91, 74, 182, Ink::route));
    assert(!pixel(159, 132, 215, Ink::route));
    assert(!pixel(52, 142, 163, Ink::approach));
    assert(!pixel(146, 98, 233, Ink::approach));
    assert(!pixel(211, 146, 209, Ink::white));
    assert(!pixel(211, 203, 160, Ink::white));
    assert(!pixel(255, 253, 195, Ink::white));
    assert(!pixel(16, 190, 40, Ink::rim));
    assert(!pixel(10, 12, 190, Ink::rim));
    assert(!pixel(5, 6, 7, static_cast<Ink>(-1)));
    p.whiteFloor = 235;
    constexpr int cyan = 0x04afcc, background = 0xd9e1eb;
    auto generate = [&] {
        image.mapBackground(false);
        image.make(1, 501, 348);
    };
    generate();
    image.rect(501, 400, 20, 0, cyan);
    assert(p.marker() < 0);
    generate();
    image.rect(501, 400, 1, 0, background);
    assert(p.marker() < 0);
    image.mapBackground(false);
    image.make(-1, 520, 348);
    assert(p.marker() < 0);
    generate();
    image.rect(501, 390, 15, 0, background);
    assert(p.marker() < 0);
    generate();
    image.rect(501, 390, 15, 0, cyan);
    assert(p.marker() < 0);
    generate();
    image.rect(501, 410, 15, 0, background);
    assert(p.marker() < 0);
    generate();
    image.rect(501, 367, 4, 0, cyan);
    assert(p.marker() < 0);
    generate();
    image.rect(509, 306, 10, 0, background);
    assert(!p.bridge(501, 348, 1));
    generate();
    image.rect(533, 301, 17, 0, 0xffffff);
    assert(!p.head(501, 348, 1));
    generate();
    int foot = 345;
    while (foot <= 355 && !p.head(501, foot, 1))
        ++foot;
    assert(foot <= 355);
    image.rect(533, foot - 80, 16, 0, background);
    assert(!p.head(501, foot, 1));
    generate();
    image.rect(510, 302, 24, 0, 0x151f38);
    assert(!p.head(501, 348, 1));
}

void shapes() {
    for (int dx : {-6, 0, 6})
        for (int y : {238, 277, 309, 348})
            for (int side : {-1, 1})
                for (int gap = 0; gap <= 7; ++gap) {
                    std::memset(image.v, 212, sizeof image.v);
                    image.make(side, 501 + dx, y, gap);
                    auto r = f15standard::read(image.v);
                    assert(r.card.turn == Turn::none);
                    assert(r.map == (gap ? Trace::absent : side > 0 ? Trace::rightJog : Trace::leftJog));
                }
    reset();
    assert(f15standard::read(image.v).map == Trace::absent);
    image.make(-1, 501, 348);
    assert(f15standard::read(image.v).map == Trace::absent); // no light background
    std::memset(image.v, 212, sizeof image.v);
    image.make(-1, 501, 348);
    image.make(1, 501, 348);
    assert(f15standard::read(image.v).map == Trace::ambiguous);
}
Reading full(Turn turn, const char *label, Turn then = Turn::none) {
    Reading v;
    assert(std::strlen(label) < sizeof v.card.digits);
    v.card.turn = turn;
    v.card.then = then;
    v.card.unit = cp::kombi::U_M;
    std::strcpy(v.card.digits, label);
    return v;
}
void expect(Phase phase) {
    assert(session.view.phase == phase);
    if (phase == Phase::confirmed) {
        assert(f15_visual_visible(&session.view.full, session.clock));
    } else {
        assert(!session.view.full.bgra && !session.view.full.digits[0] && !session.view.full.unit[0]);
        assert(session.view.then == Turn::none);
        for (auto byte : session.surface)
            assert(!byte);
    }
}

// An intact retained card over a Dashboard marker is a mixed picture.
// Neither the marker nor the path is ever an instruction to turn.
void overlays() {
    int total = 0;
    for (bool right : {false, true})
        for (int level : {0, 154})
            for (bool night : {false, true})
                for (int side : {-1, 1})
                    for (int gap : {0, 3}) {
                        reset();
                        image.line(right, false, 0, 0, 0, level);
                        label("130 m", level);
                        if (night) image.tint(32, 224);
                        image.mapBackground(night);
                        auto clear = f15standard::read(image.v);
                        assert(!strcmp(clear.card.digits, "130"));
                        session.begin(100);
                        session.push(201, 200, clear);
                        session.push(351, 350, clear);
                        expect(Phase::confirmed);
                        image.make(side, 501, 348, gap, night);
                        for (uint64_t time : {500, 650}) {
                            auto mixed = f15standard::read(image.v);
                            assert(mixed.card.turn == Turn::none && mixed.map == Trace::ambiguous);
                            session.push(time + 1, time, mixed);
                            expect(Phase::empty);
                            assert(!session.turnAt && !session.mapAt);
                        }
                        ++total;
                    }
    std::printf("Mixed full card and Dashboard marker: %d pairs withdrawn on the first frame.\n", total);
}

// An old full-screen card can remain sharp as the next Dashboard card
// slides into place. A displaced icon may veto it but cannot confirm it.
void slidingDashboard() {
    using namespace f15standard;
    enum class Layer { marker, tile, both, obscured, ordinary };
    for (bool right : {false, true})
        for (int level : {0, controlsShift}) {
            reset();
            image.line(!right, false, 0, 0, 0, level);
            label("40 m", level);
            image.tint(32, 224);
            image.mapBackground(true);
            const auto prior = read(storage);
            assert(prior.card.turn == (right ? Turn::left : Turn::right));
            // An unrecognized symbol near a map distance is not enough
            // to reject a full-screen card.
            reset();
            image.line(right, false, 6);
            label("120 m");
            image.toWidget();
            image.line(!right, false, 0, 0, 0, level);
            label("40 m", level);
            const auto control = read(storage);
            assert(control.card.turn == prior.card.turn && !strcmp(control.card.digits, "40"));
            reset();
            image.line(right, false);
            label("120 m");
            for (int y = 52; y < 62; ++y)
                for (int x = 0; x < 128; ++x) image.set(218 + x, y + 50, 0);
            // The broken ordinary icon cannot confirm a turn. It can
            // still withdraw a conflicting full-screen U-turn.
            assert(read(storage).card.turn == Turn::none);
            image.toWidget();
            image.returnTurn(!right, level);
            label("40 m", level);
            assert(read(storage).map == Trace::ambiguous);
            for (int dx : {-36, -24, -15, 4, 15, 25, 36})
                for (auto layer : {Layer::marker, Layer::tile, Layer::both, Layer::obscured,
                                   Layer::ordinary}) {
                    reset();
                    if (layer != Layer::marker) {
                        // Same ordinary turn but a different distance.
                        // A clipped edge still makes the older card unsafe.
                        if (layer == Layer::ordinary)
                            image.line(!right, false);
                        else
                            image.returnTurn(right);
                        if (layer == Layer::obscured)
                            for (int y = 52; y < 62; ++y)
                                for (int x = 0; x < 128; ++x) image.set(218 + x, 50 + y, 0);
                        label("120 m");
                        image.toWidget();
                        for (int y = 50; y < 162; ++y) {
                            auto row = storage + imageBytes + 4 * (832 * y + 218);
                            std::memmove(row + 4 * dx, row, 4 * 510);
                            if (dx > 0) std::memset(row, 0, 4 * dx);
                        }
                    }
                    image.line(!right, false, 0, 0, 0, level);
                    label("40 m", level);
                    image.tint(32, 224);
                    image.mapBackground(true);
                    if (layer == Layer::marker || layer == Layer::both)
                        image.make(1, 501 + (dx < 0 ? -15 : 15), 348, 0, true);
                    session.begin(100);
                    session.push(121, 120, prior);
                    session.push(171, 170, prior);
                    expect(Phase::confirmed);
                    for (int t : {200, 350}) {
                        auto mixed = read(storage);
                        assert(mixed.card.turn == Turn::none && mixed.map == Trace::ambiguous);
                        session.push(t + 1, t, mixed);
                        expect(Phase::empty);
                    }
                }
        }
}

// Faded arrows often fail the positive reader, even when the previous
// card is still crisp. Withhold on either layout while the cards overlap.
void switchFragments() {
    using namespace f15standard;
    const auto turn = [](bool back, bool right, int dy) {
        if (back) image.returnTurn(right, dy);
        else image.line(right, false, 0, 0, 0, dy);
        label("120 m", dy);
    };
    for (bool toWidget : {false, true})
        for (int level : {0, controlsShift})
            for (bool back : {false, true})
                for (bool right : {false, true})
                    for (bool night : {false, true}) {
                        reset();
                        turn(toWidget ? back : !back, toWidget ? right : !right, 0);
                        image.toWidget();
                        turn(toWidget ? !back : back, toWidget ? !right : right, level);
                        // Erase a band through the middle of the incoming
                        // icon and reduce its contrast before the switch.
                        const int dy = toWidget ? 0 : level;
                        auto pixels = storage + (toWidget ? imageBytes : 0);
                        for (int j = 0; j < primary.h; ++j)
                            for (int i = 0; i < primary.w; ++i) {
                                auto *q = pixels + 4 * (f15standard::width * (primary.y + dy + j) + primary.x + i);
                                std::memset(q, j >= 48 && j < 58 ? 0 : q[0] * 5 / 9, 3);
                            }
                        if (night) image.tint(32, 224);
                        else image.tint(236, 16);
                        image.mapBackground(night);
                        if (!toWidget) image.make(1, 501, 348, 0, night);
                        const auto mixed = read(storage);
                        assert(mixed.map == Trace::ambiguous && mixed.card.turn == Turn::none);
                    }

    // A fading icon may be below one third contrast. Its outline can
    // withdraw a prior cue, but cannot supply a new one. Check both
    // cutoffs against a black card with a known white foreground.
    const FrameView card(storage, 832, 656, 832 * 4, cp::waze::FMT_BGRX);
    for (bool back : {false, true})
        for (bool right : {false, true})
            for (int intensity : {63, 74}) {
                reset();
                turn(back, right, 0);
                for (int j = 0; j < primary.h; ++j)
                    for (int i = 0; i < primary.w; ++i) {
                        auto *q = storage + 4 * (832 * (primary.y + j) + primary.x + i);
                        std::memset(q, q[0] * intensity / 255, 3);
                    }
                assert(incomingFragment(card, primary, 0) == (intensity == 74));
                assert(read(storage).card.turn == Turn::none);
            }
    // A fading pause button has enough ink at the lower contrast,
    // but neither bar has the shoulder of an approaching turn.
    reset();
    for (int j = 21; j < 91; ++j)
        for (int i = 0; i < 13; ++i)
            for (int x : {36, 76})
                image.set(primary.x + x + i, primary.y + j, 74);
    assert(!incomingFragment(card, primary, 0));
    // A bright panel or saturated artwork is insufficient. Neither a
    // missing centre nor an extra branch is evidence of this silhouette.
    reset();
    for (int j = 0; j < primary.h; ++j)
        for (int i = 0; i < primary.w; ++i)
            image.set(primary.x + i, primary.y + j, 255);
    assert(!incomingFragment(card, primary, 0));
    for (int j = 0; j < primary.h; ++j)
        for (int i = 0; i < primary.w; ++i)
            storage[4 * (832 * (primary.y + j) + primary.x + i)] = 0;
    assert(!incomingFragment(card, primary, 0));
    for (bool right : {false, true}) {
        image.returnTurn(right);
        for (int j = 39; j < 72; ++j)
            for (int i = 0; i < primary.w; ++i)
                image.set(primary.x + i, primary.y + j, 0);
        assert(!incomingFragment(card, primary, 0));
        image.returnTurn(right);
        for (int j = 39; j < 72; ++j)
            for (int i = 59; i < 69; ++i)
                image.set(primary.x + i, primary.y + j, 255);
        assert(!incomingFragment(card, primary, 0));
    }
}

void maskedDistance() {
    for (bool right : {false, true})
        for (int level : {0, 154})
            for (bool night : {false, true})
                for (int intensity : {0, 32, 96}) {
                    reset();
                    image.line(right, false, 0, 0, 0, level);
                    label("130 m", level);
                    // Strip the first glyph without disturbing the 30 m
                    // suffix. This used to pass even two observations.
                    for (int y = 75 + level; y < 143 + level; ++y)
                        for (int x = 369; x < 390; ++x)
                            image.set(x, y, image.v[4 * (832 * y + x)] * intensity / 255);
                    if (night) image.tint(32, 224);
                    image.mapBackground(night);
                    auto damaged = f15standard::read(image.v);
                    assert(damaged.card.turn == Turn::none && damaged.map == Trace::ambiguous);
                }
}

// The generated 24 s Mac example is also a timed regression. Score
// every observation against the storyboard, including the first frame
// after a layout change and the 120 m to 100 m update in full screen.
void demoReplay() {
    using f15standard::Tone;
    const uint64_t origin = 10000;
    session.begin(origin);
    unsigned matches = 0, reminders = 0, maps = 0, blanks = 0;
    for (unsigned ms = 250; ms < standard_drawing::duration; ms += 250) {
        image.example(ms);
        const auto now = origin + ms;
        session.push(now, now, f15standard::read(image.v));
        const auto &v = session.view;
        const bool night = ms >= 6000 && ms < 21000;
        const bool hidden = ms >= 12000 && ms < 15000;
        assert(v.tone == (hidden ? Tone::unknown : (night ? Tone::dark : Tone::light)));
        if (ms == 250 || ms == 3000 || ms == 15000 || ms == 21000) {
            expect(ms == 250 ? Phase::empty : Phase::checking);
            ++blanks;
        } else if (ms < 3000) {
            expect(Phase::map);
            ++maps;
        } else if ((ms >= 9000 && ms < 15000) || ms == 18000 || ms == 19500) {
            expect(Phase::history);
            assert(v.lastTurn == (ms < 15000 ? Turn::right : Turn::uLeft));
            assert(now - v.seenAt == (ms < 15000 ? ms - 8750 : 250));
            ++reminders;
        } else {
            expect(Phase::confirmed);
            const bool returning = ms >= 15000 && ms < 21000;
            const int direction = ms < 9000 ? F15_VISUAL_RIGHT :
                                  returning ? F15_VISUAL_UTURN_LEFT : F15_VISUAL_LEFT;
            const bool widget = returning && ms < 18000;
            assert(v.full.direction == direction && v.full.expires_ms == now + 1200);
            assert(v.full.layout == (widget ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
            assert(!std::strcmp(v.full.digits, returning && ms < 19500 ? "120" : "100"));
            assert(!std::strcmp(v.full.unit, "m"));
            ++matches;
        }
    }
    assert(session.checked == 95 && matches == 55 && reminders == 26 && maps == 10 && blanks == 4);
    session.end();
    expect(Phase::ended);
    std::puts("Automatic demo. 95 pictures, 55 exact, 26 dated reminders, 10 map only, 4 blank.");
}

void expiryRecovery() {
    // All times are source clock milliseconds. A slow callback gets only
    // the remainder of the original 1.2 s, even without an intervening tick.
    const auto turn = full(Turn::left, "40", Turn::right);
    session.begin(10000);
    session.push(10100, 10100, turn);
    session.push(11299, 10200, turn);
    expect(Phase::confirmed);
    assert(session.view.full.expires_ms == 11400);
    session.tick(11399);
    expect(Phase::confirmed);
    session.tick(11400);
    expect(Phase::history);
    assert(session.view.seenAt == 10200);
    session.push(11500, 11500, turn);
    expect(Phase::history);
    session.push(12700, 12600, turn); // The prior sample just expired.
    expect(Phase::history);
    assert(session.view.seenAt == 10200 && session.expired == 2);
    session.push(12710, 12600, turn); // Duplicate.
    expect(Phase::history);
    session.push(12800, 12800, turn);
    expect(Phase::confirmed);
    session.end(); // Explicit Stop, e.g. after route cancellation.
    expect(Phase::ended);
    session.push(13000, 12900, turn);
    expect(Phase::ended);
    session.begin(13200);
    session.push(13300, 13100, turn); // Still young, but from before the restart.
    expect(Phase::empty);
    session.push(13301, 13300, turn);
    expect(Phase::checking);
    session.end(); // Disconnect after only the first observation.
    session.begin(13400);
    session.push(13501, 13500, turn);
    expect(Phase::checking);
    session.push(13601, 13600, turn);
    expect(Phase::confirmed);
    assert(session.checked == 2 && session.matches == 1 && session.expired == 0);
    session.end();
    expect(Phase::ended);
}

// Run actual generated pixels at 6 Hz, five seconds per scene. Appearance
// changes midway through each. Repeat with the card positions exchanged.
void appSwitch() {
    int exact = 0, acquiring = 0, withheld = 0, wrong = 0, stale = 0;
    for (bool right : {false, true})
        for (bool nightFirst : {false, true})
            for (bool lowerFirst : {false, true}) {
                constexpr uint64_t base = 9000;
                uint64_t lastTurn = 0;
                session.begin(base);
                for (int scene = 0; scene < 5; ++scene)
                    for (int n = 0; n < 30; ++n) {
                        const bool night = nightFirst != (n >= 15);
                        const bool turn = scene == 1 || scene == 4;
                        const bool direction = scene == 1 ? right : !right;
                        const char *number = scene == 1 ? "40" : "30";
                        if (n % 15 == 0) {
                            reset();
                            if (turn) {
                                const int level = lowerFirst != (scene == 4) ? 154 : 0;
                                image.line(direction, false, 0, 0, 0, level);
                                if (scene == 1) image.line(!direction, true, 0, 0, 0, level);
                                label(std::string(number) + " m", level);
                                if (night) image.tint(32, 224);
                                image.mapBackground(night);
                            } else if (scene == 3) {
                                // An unrelated app grid has colored tiles
                                // and no turn card, map or route signal.
                                for (int y = 78; y < 600; y += 163)
                                    for (int x = 100; x < 800; x += 155)
                                        image.rect(x, y - 220, 48, 48, night ? 0x184274 : 0x3fadd8);
                            } else {
                                image.mapBackground(night);
                                image.make(right ? 1 : -1, 501, 348, 0, night);
                            }
                        }
                        const uint64_t t = base + scene * 5000 + n * 1000 / 6 + 1;
                        session.push(t + 2, t, f15standard::read(image.v));
                        const auto &v = session.view;
                        if (v.phase == Phase::confirmed) {
                            if (!turn || !n || !f15_visual_visible(&v.full, t + 2)) {
                                ++stale;
                            } else if (v.full.direction != (direction ? F15_VISUAL_RIGHT : F15_VISUAL_LEFT) ||
                                       strcmp(v.full.digits, number) || strcmp(v.full.unit, "m") ||
                                       v.then != (scene == 1 ? (right ? Turn::left : Turn::right) : Turn::none)) {
                                ++wrong;
                            } else {
                                ++exact;
                                lastTurn = t;
                            }
                        } else {
                            assert(!v.full.bgra && !v.full.digits[0] && !v.full.unit[0] && v.then == Turn::none);
                            if (turn) {
                                ++acquiring;
                                assert(!n && v.phase == Phase::checking);
                            } else {
                                ++withheld;
                                if (scene == 0) {
                                    assert(v.phase == (n ? Phase::map : Phase::empty));
                                } else {
                                    assert(v.phase == Phase::history && v.seenAt == lastTurn);
                                }
                            }
                        }
                    }
                assert(session.checked == 150 && session.shapes == 58 && session.matches == 58);
                session.end();
                expect(Phase::ended);
            }
    std::printf("Generated switches: %d exact, %d waiting, %d no card, %d wrong, %d stale.\n",
                exact, acquiring, withheld, wrong, stale);
    assert(exact == 464 && acquiring == 16 && withheld == 720 && !wrong && !stale);
}

// Independent day/night inputs. A day map can have a black card. Night
// tests also dim the card and the colored path rather than just the map.
void automatic() {
    using f15standard::Tone;
    uint64_t time = 12000;
    auto observe = [&] {
        auto value = f15standard::read(image.v);
        time += 151;
        session.push(time + 1, time, value);
        return value;
    };
    for (bool right : {false, true})
        for (int level : {0, 154}) {
            session.begin(time);
            for (bool night : {false, true, false}) {
                reset();
                image.line(right, false, 0, 0, 0, level);
                image.line(!right, true, 0, 0, 0, level);
                label("40 m", level);
                if (night) image.tint(32, 224);
                image.mapBackground(night);
                auto first = observe();
                assert(first.tone == (night ? Tone::dark : Tone::light));
                assert(first.card.turn == (right ? Turn::right : Turn::left));
                assert(!strcmp(first.card.digits, "40"));
                if (session.checked > 1) expect(Phase::confirmed);
                observe();
                expect(Phase::confirmed);
                assert(session.view.tone == first.tone && session.view.then == first.card.then);
            }
            // Verify dark text on a light panel as an independent combination.
            reset();
            image.line(right, false, 0, 0, 0, level);
            label("30 m", level);
            image.tint(239, 18);
            image.mapBackground(true);
            assert(observe().tone == Tone::dark);
            expect(Phase::history);
            observe();
            expect(Phase::confirmed);
            assert(!strcmp(session.view.full.digits, "30") && session.view.then == Turn::none);
            reset();
            image.line(right, false, 0, 0, 0, level);
            label("40 m", level);
            image.tint(114, 136);
            assert(observe().card.turn == Turn::none);
        }
    for (int dir : {-1, 1}) {
        session.begin(time);
        for (bool night : {false, true, false}) {
            image.mapBackground(night);
            image.make(dir, 501, 348, 0, night);
            auto a = observe();
            assert(a.tone == (night ? Tone::dark : Tone::light));
            assert(a.map == (dir == 1 ? Trace::rightJog : Trace::leftJog));
            if (session.checked > 1) expect(Phase::map);
            observe();
            expect(Phase::map);
            assert(session.view.tone == a.tone && !session.turnAt);
        }
        for (int gap = 1; gap <= 7; ++gap) {
            image.mapBackground(true);
            image.make(dir, 501, 348, gap, true);
            auto trace = observe().map;
            if (trace != Trace::absent)
                std::fprintf(stderr, "Night mode gap %d, sign %d, trace %d\n", gap, dir, int(trace));
            assert(trace == Trace::absent);
        }
    }
    reset();
    image.line(true, false);
    label("30 m");
    assert(f15standard::read(image.v).tone == Tone::unknown);
    for (int x = 365; x < 786; ++x)
        image.set(x, 76, 200);
    assert(f15standard::read(image.v).map == Trace::ambiguous);
    std::puts("Automatic light, dark and return. Full cards, inverted text, lowered controls, both map bends "
              "and missing parts.");
}

// Recreate the 27 Dec change of state from the Mac review table. These
// are synthetic readings, not captured images or a claim of OCR accuracy.
// Only group endpoints were observed. Interpolate the samples in between.
void stationarySwitch() {
    auto u = full(Turn::uLeft, "120");
    auto split = u;
    split.card.widget = true;
    const auto changed = full(Turn::right, "30", Turn::right);
    const Reading hidden{}, mixed{{}, Trace::ambiguous};
    struct Group { unsigned start, end, count; Reading input; Phase expected; };
    const Group rows[] = {
        {67,67,1,u,Phase::checking},
        {234,4941,29,u,Phase::confirmed},
        {5108,9981,30,hidden,Phase::history},
        {10148,14835,29,hidden,Phase::history},
        {15001,15001,1,hidden,Phase::history},
        {15168,15168,1,u,Phase::history},
        {15340,18858,22,u,Phase::confirmed},
        {19025,19025,1,hidden,Phase::history},
        {19192,19192,1,mixed,Phase::empty},
        {19359,19359,1,split,Phase::checking},
        {19526,19860,3,split,Phase::confirmed},
        {20028,24882,30,split,Phase::confirmed},
        {25050,26393,9,split,Phase::confirmed},
        {26561,26729,2,hidden,Phase::history},
        {26896,27064,2,hidden,Phase::history},
        {27231,27397,2,hidden,Phase::history},
        {27564,27564,1,changed,Phase::checking},
        {27732,29907,14,changed,Phase::confirmed},
    };
    const uint64_t base = 100000;
    session.begin(base);
    unsigned history = 0, blank = 0;
    for (const auto &row : rows) for (unsigned i=0; i<row.count; ++i) {
        const auto at = base + row.start + (row.end-row.start)*i/std::max(1u,row.count-1);
        session.push(at+2,at,row.input);
        expect(row.expected);
        if (row.expected == Phase::history) {
            ++history;
            assert(session.view.lastTurn == Turn::uLeft);
            assert(session.view.seenAt == base + (row.start <= 15168 ? 4941 : row.start == 19025 ? 18858 : 26393));
        } else if (row.expected == Phase::confirmed) {
            assert(session.view.full.direction == (row.start == 27732 ? F15_VISUAL_RIGHT : F15_VISUAL_UTURN_LEFT));
            assert(session.view.full.layout == (row.input.card.widget ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
            assert(!strcmp(session.view.full.unit,"m"));
            assert(!strcmp(session.view.full.digits,row.input.card.digits));
            assert(session.view.then == row.input.card.then);
        } else ++blank;
    }
    assert(session.checked == 179 && session.matches == 65 && session.widgets == 42);
    assert(history == 68 && blank == 4 && !session.expired);
    session.tick(base+30000);
    expect(Phase::ended);
}

// Group endpoints, counts and maximum lags come from the redacted light
// Stop trial. Generate the pictures and model the sampler's idle flag.
// One blank picture followed by a lowered card models the toolbar gap.
// The same timing in dark appearance is an additional synthetic case.
void stationaryStop(bool night) {
    using f15standard::Tone;
    enum Input { upper, lowered, covered, idle };
    struct Group {
        unsigned first, last, count;
        Input input;
        Phase expected;
        unsigned maxLag;
    };
    constexpr Group groups[] = {
        {  103,   103,  1, upper,   Phase::checking,    7},
        {  271,  4963, 29, upper,   Phase::confirmed,  12},
        { 5131,  5298,  2, upper,   Phase::confirmed,   8},
        { 5464,  5464,  1, covered, Phase::history,     6},
        { 5632,  5632,  1, lowered, Phase::history,     6},
        { 5798,  6467,  5, lowered, Phase::confirmed,   8},
        { 6634,  6634,  1, covered, Phase::history,     3},
        { 6801,  9994, 20, idle,    Phase::idleLayout,  9},
        {10163, 13504, 21, idle,    Phase::idleLayout,  6},
        {13675, 14847,  8, covered, Phase::empty,       8},
        {15014, 19883, 30, covered, Phase::empty,      10},
        {20051, 20217,  2, covered, Phase::empty,       3},
        {20385, 20886,  4, idle,    Phase::idleLayout, 14},
        {21054, 24906, 24, covered, Phase::empty,       7},
        {25070, 26251,  8, covered, Phase::empty,       8},
        {26415, 29936, 22, idle,    Phase::idleLayout,  5},
    };
    constexpr uint64_t base = 100000;
    f15results::Trial trial;
    unsigned cleared = 0, idleMatches = 0;
    session.begin(base);
    for (const auto &row : groups) {
        reset();
        const bool card = row.input == upper || row.input == lowered;
        if (card) {
            const int shift = row.input == upper ? 0 : f15standard::controlsShift;
            image.returnTurn(false, shift);
            label("120 m", shift);
            if (night) image.tint(51, 238);
            else image.tint(236, 16);
            image.mapBackground(night);
        }
        for (unsigned i = 0; i < row.count; ++i) {
            // Interpolate within each group and use its maximum lag once.
            // The longest gap's position was not saved. Model it just
            // after the first idle match without changing either endpoint.
            auto at = row.first + (row.last - row.first) * i / std::max(1u, row.count - 1);
            if (row.first == 6801 && i == 1) at = row.first + 183;
            Reading input;
            if (row.input == idle) input.idleLayout = true;
            else input = f15standard::read(image.v);
            if (card) assert(f15standard::accepts(trial.units, input.card.unit));
            session.push(base + at + (i ? 2 : row.maxLag), base + at, input);
            trial.observe(session);
            expect(row.expected);
            const auto &v = session.view;
            assert(v.tone == (card ? (night ? Tone::dark : Tone::light) : Tone::unknown));
            if (v.phase == Phase::confirmed) {
                assert(v.full.direction == F15_VISUAL_UTURN_LEFT && v.full.layout == F15_VISUAL_FULL);
                assert(!strcmp(v.full.digits, "120") && !strcmp(v.full.unit, "m"));
                assert(v.then == Turn::none && v.seenAt == base + at);
            } else if (v.phase == Phase::history) {
                assert(v.lastTurn == Turn::uLeft && v.seenAt == base + (at == 6634 ? 6467 : 5298));
            }
            if (at >= 6801) {
                ++cleared;
                idleMatches += v.phase == Phase::idleLayout;
                assert(!v.full.direction && !v.full.expires_ms && !v.seenAt);
                assert(v.lastTurn == Turn::none && v.shape == Trace::absent);
                assert(!session.expires && !session.turnAt && !session.mapAt);
                assert(session.turn == Turn::none && session.map == Trace::absent);
                assert(session.previous.card.turn == Turn::none && !session.previous.card.digits[0]);
            }
        }
    }
    assert(cleared == 139 && idleMatches == 67 && cleared - idleMatches == 72);
    assert(session.checked == 179 && session.matches == 36 && !session.widgets && !session.shapes);
    assert(trial.pictures == 179 && trial.confirmed == 36 && trial.reminders == 3 && trial.blank() == 140);
    assert(!trial.dashboard && !trial.maps && !trial.expiries && !trial.late && !trial.conflicts);
    assert(trial.size == 16 && !trial.unlisted && trial.maxGap == 183);
    for (unsigned i = 0; i < trial.size; ++i) {
        const auto &actual = trial.rows[i];
        const auto &row = groups[i];
        assert(actual.from == row.first && actual.to == row.last && actual.count == row.count);
        assert(actual.outcome.phase == row.expected && actual.maxDelay == row.maxLag);
        if (row.expected != Phase::confirmed) {
            assert(!actual.outcome.direction && actual.outcome.then == Turn::none);
            assert(!actual.outcome.digits[0] && !actual.outcome.unit[0]);
        }
    }
    session.tick(base + f15standard::duration);
    expect(Phase::ended);
}

void idleAfterGuidance() {
    const auto turn = full(Turn::right,"30",Turn::right);
    const Reading path{{},Trace::rightJog};
    Reading idle = turn; // even a legible old card must lose to idle controls
    idle.idleLayout = true;
    for (bool map : {false,true}) for (bool hidden : {false,true}) {
        session.begin(10000);
        auto first = map ? path : turn;
        session.push(10170,10170,first);
        session.push(10340,10340,first);
        expect(map ? Phase::map : Phase::confirmed);
        if (hidden) {
            session.push(10510,10510,{});
            expect(map ? Phase::oldMap : Phase::history);
        }
        session.push(10680,10680,idle);
        expect(Phase::idleLayout);
        assert(!session.expires && !session.turnAt && !session.mapAt && !session.view.seenAt);
        assert(session.turn == Turn::none && session.map == Trace::absent);
        assert(session.previous.card.turn == Turn::none && session.previous.map == Trace::absent);
        session.push(10681,10680,turn);
        expect(Phase::idleLayout);
        session.tick(11900);
        expect(Phase::idleLayout);
        session.push(11990,11990,{});
        expect(Phase::empty);
        session.push(12160,12160,turn);
        expect(Phase::checking);
        session.push(12330,12330,turn);
        expect(Phase::confirmed);
        session.push(13700,12500,idle);
        expect(Phase::late);
        session.push(13870,13870,{});
        expect(Phase::empty);
    }
}

void sequence() {
    const auto turn = full(Turn::right, "30", Turn::left);
    auto simple = turn;
    simple.card.then = Turn::none;
    const auto opposite = full(Turn::left, "90");
    const auto near = full(Turn::right, "20", Turn::left);
    const Reading none{}, right{{}, Trace::rightJog}, left{{}, Trace::leftJog},
        conflict{{}, Trace::ambiguous};
    constexpr uint64_t base = 91000;
    auto push = [&](uint64_t t, const Reading &c) { session.push(base + t + 1, base + t, c); };
    session.begin(base);
    // Reproduce two gaps at the measured transition times. Timestamps within
    // each interval are interpolated. No saved frames or phone identifiers.
    for (int n = 1; n <= 121; ++n) {
        uint64_t t = 0;
        if (n == 1)
            t = 161;
        else if (n <= 20)
            t = 331 + (n - 2) * 167;
        else if (n < 54)
            t = 3517 + (n - 21) * 167;
        else if (n < 70)
            t = 9042 + (n - 54) * 167;
        else if (n < 90)
            t = 11724 + (n - 70) * 167;
        else
            t = 15077 + (n - 90) * 168;
        const bool gap = (n >= 21 && n < 54) || (n >= 70 && n < 90);
        push(t, gap ? none : (n >= 54 && n < 70 ? simple : turn));
        if (n == 1) {
            expect(Phase::checking);
            continue;
        }
        if (gap || n == 54 || n == 90) {
            expect(Phase::history);
            assert(session.view.lastTurn == Turn::right &&
                   session.view.seenAt == base + (n <= 54 ? 3337 : 11547));
        } else {
            expect(Phase::confirmed);
            assert(session.view.then == (n >= 55 && n < 70 ? Turn::none : Turn::left));
            assert(!strcmp(session.view.full.digits, "30"));
        }
    }
    assert(session.matches == 65 && session.checked == 121);
    session.end();
    expect(Phase::ended);
    push(26000, turn);
    expect(Phase::ended);

    session.begin(base);
    push(10, turn);
    push(10, turn);
    expect(Phase::checking);
    push(150, turn);
    expect(Phase::confirmed);
    session.tick(base + 1349);
    expect(Phase::confirmed);
    session.tick(base + 1350);
    expect(Phase::history);
    push(1500, near);
    expect(Phase::history);
    push(1700, near);
    expect(Phase::confirmed);
    push(1750, opposite);
    expect(Phase::checking);
    push(2000, opposite);
    expect(Phase::confirmed);
    push(2250, none);
    expect(Phase::history);
    push(2400, turn);
    expect(Phase::checking);
    push(2550, turn);
    expect(Phase::confirmed);
    session.clear();
    expect(Phase::empty);
    push(2750, turn);
    push(3000, turn);
    push(3300, none);
    session.tick(base + 29999);
    expect(Phase::history);
    session.tick(base + 30000);
    expect(Phase::ended);

    session.begin(base);
    push(0, turn);
    expect(Phase::empty);
    push(100, turn);
    push(250, turn);
    session.push(base + 300, base + 150, turn);
    expect(Phase::empty);
    push(500, turn);
    push(630, turn);
    session.push(base + 2001, base + 801, turn);
    expect(Phase::late);
    assert(session.checked == 5 && session.last == base + 801);
    session.push(base + 2002, base + 801, turn);
    expect(Phase::late);
    assert(session.checked == 5 && !session.expires && session.turn == Turn::none);
    push(2400, turn);
    push(2600, turn);
    session.push(base + 2800, base + 2801, turn);
    expect(Phase::empty);
    push(3000, turn);
    push(3200, turn);
    session.tick(base + 3100);
    expect(Phase::error);
    session.begin(0);
    expect(Phase::error);
    session.begin(UINT64_MAX - 30);
    expect(Phase::error);

    session.begin(base);
    push(50, right);
    push(250, right);
    expect(Phase::map);
    assert(!session.turnAt && session.mapAt == base + 250);
    session.tick(base + 1450);
    expect(Phase::oldMap);
    push(1500, right);
    expect(Phase::oldMap);
    push(1650, right);
    expect(Phase::map);
    push(1800, left);
    expect(Phase::empty);
    push(2000, left);
    expect(Phase::map);
    push(2200, conflict);
    expect(Phase::empty);
    push(2400, turn);
    push(2550, turn);
    expect(Phase::confirmed);
    push(2700, right);
    push(2900, right);
    expect(Phase::history);
    assert(session.view.seenAt == base + 2550 && session.view.shape == Trace::rightJog);
    push(3100, left);
    expect(Phase::empty);
    push(3300, opposite);
    push(3450, opposite);
    expect(Phase::confirmed);
    push(3600, left);
    expect(Phase::history);
    push(3800, right);
    expect(Phase::empty);
    push(4000, turn);
    push(4150, simple);
    expect(Phase::confirmed);
    assert(session.view.then == Turn::none);
    auto km = turn;
    km.card.unit = cp::kombi::U_KM;
    push(4300, km);
    expect(Phase::history);
    push(4500, km);
    expect(Phase::confirmed);
    auto invalid = turn;
    invalid.card.unit = -1;
    push(4650, invalid);
    push(4800, invalid);
    expect(Phase::error);
    session.begin(base);
    invalid.card.turn = static_cast<Turn>(-1);
    push(200, invalid);
    push(350, invalid);
    expect(Phase::error);
    session.begin(base);
    push(200, turn);
    push(350, turn);
    push(500, near);
    expect(Phase::history);
}
#include "standard_widget.hpp"
} // namespace
int main() {
    using f15standard::Units;
    for (int unit = -1; unit <= 6; ++unit) {
        assert(accepts(Units::metric, unit) == (unit==cp::kombi::U_M || unit==cp::kombi::U_KM));
        assert(accepts(Units::imperial, unit) == (unit==cp::kombi::U_MI || unit==cp::kombi::U_YD ||
                                                  unit==cp::kombi::U_FT));
        assert(!accepts(static_cast<Units>(2), unit));
    }
    flatMasks();
    turns();
    outlines();
    shapes();
    palette();
    sequence();
    automatic();
    overlays();
    slidingDashboard();
    switchFragments();
    maskedDistance();
    expiryRecovery();
    demoReplay();
    appSwitch();
    stationarySwitch();
    idleAfterGuidance();
    std::puts("Stationary replay passed. 179 observations, 68 reminders, 4 blanks. Idle layouts forget all cues.");
    for (bool night : {false, true}) stationaryStop(night);
    std::puts("Generated Waze Stop passed in light and dark. Each run had 179 samples in 16 groups, "
              "36 live, 3 reminders and 140 blank. All 139 samples from first idle stayed clear.");
    checkDashboardCards();
    std::puts("Standard display passed. Card positions, split map, app switches, expiry and recovery.");
}
