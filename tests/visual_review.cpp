// Use the actual parser and lettering. Inject only conditions the reader
// normally prevents, so rendering failures and exceptions reach the C API.
#include "banner_fixture.hpp"
#include "f15_read_banner.hpp"
#include <cassert>
#include <cstdio>
#include <new>

namespace f15card {
enum Fault { Normal, Miles, UnknownUnit, UnknownArrow, Allocation };
static Fault fault;
static bool sample(const unsigned char *data, int w, int h, int stride, Reading &out) {
    if (fault == Allocation) throw std::bad_alloc();
    if (!read_banner(data, w, h, stride, out)) return false;
    if (fault == Miles) out.unit = cp::kombi::U_MI;
    if (fault == UnknownUnit) out.unit = -1;
    if (fault == UnknownArrow) out.direction = -1;
    return true;
}
}
#define read_banner sample
#include "../src/f15_visual_review.cpp"
#undef read_banner

namespace {
using f15card_test::Banner;
f15_visual_review review;
const uint64_t start = (uint64_t(1) << 38) + 10;

f15_visual_result send(const Banner &b, uint64_t displayed, uint64_t delay = 1) {
    return f15_visual_push(&review, displayed + delay, displayed, b.data(), b.size());
}

void hidden(f15_visual_result value, f15_visual_status status, uint64_t expiry = 0) {
    assert(value.status == status && value.expires_ms == expiry && !value.bgra);
    assert(!value.direction && !value.layout && !*value.digits && !*value.unit);
    assert(!f15_visual_visible(&value, review.clock_ms));
    for (auto v : review.surface) assert(v == 0);
}

void ready(f15_visual_result value, uint64_t displayed, bool right = true, bool split = false) {
    assert(value.status == F15_VISUAL_READY && value.bgra == review.surface);
    assert(value.expires_ms == displayed + 1200);
    assert(value.direction == (right ? F15_VISUAL_RIGHT : F15_VISUAL_LEFT));
    assert(value.layout == (split ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
    assert(!std::strcmp(value.digits, "100") && !std::strcmp(value.unit, "m"));
    assert(!f15_visual_visible(nullptr, displayed));
    assert(value.checked_ms == review.clock_ms);
    assert(!f15_visual_visible(&value, value.checked_ms - 1));
    assert(f15_visual_visible(&value, value.checked_ms));
    assert(f15_visual_visible(&value, value.expires_ms - 1));
    assert(!f15_visual_visible(&value, value.expires_ms));
    value.checked_ms = 0;
    assert(!f15_visual_visible(&value, displayed));
    value.bgra = nullptr;
    assert(!f15_visual_visible(&value, displayed));
    // Same exact synthetic 100 m reference as the independent pipe test.
    uint32_t hash = 2166136261u;
    for (auto pixel : review.surface) hash = (hash ^ pixel) * 16777619u;
    assert(hash == (right ? 0xc03faaacu : 0xa90d232cu));
}

void lifecycle(bool right, bool split) {
    Banner b(right, split);
    f15_visual_reset(&review);
    hidden(f15_visual_tick(&review, start), F15_VISUAL_BLANK);
    hidden(send(b, start, 21), F15_VISUAL_WAITING, start + 1200);
    hidden(send(b, start, 500), F15_VISUAL_WAITING, start + 1200);
    ready(send(b, start + 550, 120), start + 550, right, split);
    ready(send(b, start + 800), start + 800, right, split);
    std::fill(b.bytes.begin(), b.bytes.end(), 0);
    // A duplicate cannot be interpreted as a fresh sample or keep the cue.
    ready(send(b, start + 800, 900), start + 800, right, split);
    ready(f15_visual_tick(&review, start + 1999), start + 800, right, split);
    hidden(f15_visual_tick(&review, start + 2000), F15_VISUAL_EXPIRED);
    b.paint(right, split);
    hidden(send(b, start + 800, 1201), F15_VISUAL_EXPIRED);
    hidden(send(b, start + 801, 1200), F15_VISUAL_STALE);
    hidden(send(b, start + 2100), F15_VISUAL_WAITING, start + 3300);
    // No intermediate timer. A late confirmation must start a new pair.
    hidden(send(b, start + 3299), F15_VISUAL_WAITING, start + 4499);
    ready(send(b, start + 3300), start + 3300, right, split);
    f15_visual_reset(&review);
    hidden(f15_visual_tick(&review, 1), F15_VISUAL_BLANK);
}

// The same session must follow the phone's automatic day and night
// transitions. Only the Dashboard widget inverts its text in this example.
void appearance(bool right, bool split) {
    f15_visual_reset(&review);
    uint64_t time = 0;
    for (bool night : {false,true,false}) {
        Banner b(right, split);
        for (size_t i = 0; i < b.size(); i += 4) {
            uint8_t *p = b.data() + i;
            if (p[0] == 128) {
                p[0] = night ? 73 : 235;
                p[1] = night ? 54 : 225;
                p[2] = night ? 42 : 217;
            } else if (night) {
                const bool ink = split ? p[0] == 0 : p[0] != 0;
                p[0] = p[1] = p[2] = ink ? 229 : 26;
            }
        }
        time += 170;
        const auto first = send(b, time);
        if (time == 170) hidden(first, F15_VISUAL_WAITING, time + 1200);
        else ready(first,time,right,split);
        time += 170;
        ready(send(b,time), time, right, split);
    }
}

void returning() {
    for(bool split : {false,true}) for(bool right : {false,true}) {
        Banner b(right,split);
        b.returning(right,split);
        f15_visual_begin(&review,1);
        hidden(send(b,10),F15_VISUAL_WAITING,1210);
        const auto v=send(b,11);
        assert(v.status==F15_VISUAL_READY && v.bgra);
        assert(v.direction==(right ? F15_VISUAL_UTURN_RIGHT : F15_VISUAL_UTURN_LEFT));
        assert(v.layout==(split ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
        assert(!std::strcmp(v.digits,"100") && !std::strcmp(v.unit,"m"));
        assert(f15_visual_tick(&review,1210).direction==v.direction);
        hidden(f15_visual_tick(&review,1211),F15_VISUAL_EXPIRED);
        hidden(send(b,1220),F15_VISUAL_WAITING,2420);
        Banner ordinary(right,split);
        hidden(send(ordinary,1221),F15_VISUAL_WAITING,2421);
        ready(send(ordinary,1222),1222,right,split);
        // A corrupt status can never become an apparent ordinary right.
        review.direction=-1;
        hidden(f15_visual_tick(&review,1223),F15_VISUAL_ERROR);
    }
}

void transitions() {
    Banner right, left(false), dash(false, true), blank;
    std::fill(blank.bytes.begin(), blank.bytes.end(), 0);
    f15_visual_reset(&review);
    hidden(send(right, 10), F15_VISUAL_WAITING, 1210);
    ready(send(right, 11), 11);
    hidden(send(left, 12), F15_VISUAL_WAITING, 1212);
    ready(send(left, 13), 13, false);
    hidden(send(dash, 14), F15_VISUAL_WAITING, 1214);
    ready(send(dash, 15), 15, false, true);
    // Slide the last zero out of the generated label to change 100 m to 10 m.
    for (int line = 19; line < 163; ++line) {
        auto *p = dash.data() + line * dash.stride + (880 + 190) * 4;
        std::memmove(p, p + 44 * 4, 110 * 4);
    }
    hidden(send(dash, 16), F15_VISUAL_WAITING, 1216);
    auto shorter = send(dash, 17);
    assert(shorter.status == F15_VISUAL_READY && !std::strcmp(shorter.digits, "10"));
    f15card::fault = f15card::Miles;
    hidden(send(dash, 18), F15_VISUAL_WAITING, 1218);
    auto miles = send(dash, 19);
    assert(miles.status == F15_VISUAL_READY && !std::strcmp(miles.unit, "mi"));
    f15card::fault = f15card::Normal;
    hidden(send(blank, 20), F15_VISUAL_BLANK);
    hidden(send(right, 21), F15_VISUAL_WAITING, 1221);
    hidden(send(blank, 22), F15_VISUAL_BLANK);
    hidden(send(right, 23), F15_VISUAL_WAITING, 1223);
    ready(send(right, 24), 24);
    hidden(send(right, 22, 4), F15_VISUAL_STALE);
    hidden(send(right, 24, 4), F15_VISUAL_STALE);
    hidden(send(right, 25, 4), F15_VISUAL_WAITING, 1225);
    hidden(f15_visual_tick(&review, 28), F15_VISUAL_INVALID);
    hidden(send(right, 26, 2), F15_VISUAL_INVALID);
    hidden(send(right, 30), F15_VISUAL_WAITING, 1230);
}

// A damaged second card can look identical to a previous, valid 100 m.
// The first such picture has to withdraw the live drawing. A later clean
// frame may start a new pair, but must never reuse the previous comparison.
void obscured(bool right, bool split) {
    const Banner clean(right, split);
    auto obscured = clean;
    const int x = (split ? 880 : 122) + 305, y = (split ? 19 : 12) + 28;
    for (int j = 8; j < 54; ++j) {
        if (j >= 16 && j < 22) continue;
        std::memset(obscured.data() + (y + j) * obscured.stride + x * 4, split ? 183 : 72, 7 * 4);
    }
    f15_visual_reset(&review);
    hidden(send(clean, 10), F15_VISUAL_WAITING, 1210);
    ready(send(clean, 210), 210, right, split);
    hidden(send(obscured, 410), F15_VISUAL_BLANK);
    hidden(send(obscured, 610), F15_VISUAL_BLANK);
    hidden(send(clean, 810), F15_VISUAL_WAITING, 2010);
    hidden(send(clean, 1010, 1000), F15_VISUAL_WAITING, 2210); // Prior expires exactly on delivery.
    ready(send(clean, 2011), 2011, right, split);
    f15_visual_reset(&review);
    hidden(f15_visual_tick(&review, 2012), F15_VISUAL_BLANK);
    hidden(send(clean, 2211), F15_VISUAL_WAITING, 3411);
    ready(send(clean, 2411), 2411, right, split);
}

// Ring with a separate incoming road and one of four outgoing arrows.
// This replaces only the fixture's icon. Keep its original 100 m label.
enum Exit { Rightward, Leftward, Ahead, Return };
void roundabout(Banner &b, bool split, Exit exit, int radius, bool clipped) {
    const int cx = (split ? 880 : 122) + 58, cy = (split ? 19 : 12) + 56;
    for (int y = -36; y <= 37; ++y) for (int x = -42; x <= 42; ++x) {
        const int distance = x*x + y*y;
        const bool ring = distance >= (radius-5)*(radius-5) && distance <= radius*radius;
        const int stem = exit == Return ? 8 : 0;
        const bool entry = y >= radius-9 && y <= 33 && std::abs(x-stem) <= 3;
        const int along = exit == Rightward ? x : exit == Leftward ? -x : exit == Ahead ? -y : y;
        const int across = std::abs(exit == Ahead ? x : exit == Return ? x+8 : y);
        const bool shaft = along >= radius-9 && along < 27 && across <= 3;
        const bool tip = along >= 25 && along <= 34 && across <= 34-along;
        const bool mask = clipped && (exit == Rightward ? x < -4 : x > 4);
        const bool ink = !mask && (ring || entry || shaft || tip);
        auto *p = b.data() + (cy+y)*b.stride + 4*(cx+x);
        p[0] = p[1] = p[2] = ink != split ? 255 : 0;
    }
}

void roundabout_pairs(bool split) {
    using namespace cp::kombi;
    const int expected[] = {DIR_ROUNDABOUT_CCW_R, DIR_ROUNDABOUT_CCW_L,
                            DIR_ROUNDABOUT_CCW_STR, DIR_ROUNDABOUT_CCW_UTURN};
    Banner b(true, split);
    auto reject = [&](Exit exit, int radius, bool clipped) {
        const bool right = exit != Leftward;
        const Banner turn(right, split);
        roundabout(b, split, exit, radius, clipped);
        // On the clipped copies the raw parser wrongly reports the same
        // ordinary turn as the preceding cue. Both samples must clear it.
        const auto p = cp::waze::parseFrame(cp::waze::FrameView(
            b.data(), b.width, b.height, b.stride, cp::waze::FMT_BGRX));
        const int direction = clipped ? (right ? DIR_RIGHT : DIR_LEFT) : expected[exit];
        assert(p.valid && p.direction == direction && p.dist_text == "100");
        f15_visual_reset(&review);
        hidden(send(turn, 10), F15_VISUAL_WAITING, 1210);
        ready(send(turn, 343), 343, right, split);
        hidden(send(b, 676), F15_VISUAL_BLANK);
        hidden(send(b, 1009), F15_VISUAL_BLANK);
        hidden(send(turn, 1342), F15_VISUAL_WAITING, 2542);
    };
    for (auto exit : {Rightward, Leftward, Ahead, Return})
        for (int radius : {12, 15, 18}) reject(exit, radius, false);
    for (auto exit : {Rightward, Leftward}) reject(exit, 12, true);
}

void bad_samples() {
    Banner b;
    f15_visual_reset(nullptr);
    f15_visual_reset(&review);
    hidden(f15_visual_tick(nullptr, 1), F15_VISUAL_INVALID);
    hidden(f15_visual_tick(&review, 0), F15_VISUAL_INVALID);
    hidden(f15_visual_push(nullptr, 10, 9, b.data(), b.size()), F15_VISUAL_INVALID);
    hidden(send(b, 0), F15_VISUAL_INVALID);
    hidden(send(b, 1), F15_VISUAL_WAITING, 1201);
    ready(send(b, 2), 2);
    hidden(f15_visual_push(&review, 4, 3, nullptr, b.size()), F15_VISUAL_INVALID);
    hidden(f15_visual_push(&review, 5, 6, b.data(), b.size()), F15_VISUAL_INVALID);
    hidden(f15_visual_push(&review, 7, 7, b.data(), b.size() - 1), F15_VISUAL_INVALID);
    hidden(f15_visual_push(&review, 8, 8, b.data(), b.size() + 1), F15_VISUAL_INVALID);
    hidden(send(b, UINT64_MAX - 1201), F15_VISUAL_WAITING, UINT64_MAX - 1);
    ready(send(b, UINT64_MAX - 1200), UINT64_MAX - 1200);
    hidden(send(b, UINT64_MAX - 1199), F15_VISUAL_INVALID);
}

void unit_selection() {
    using namespace f15card;
    f15_visual_begin(nullptr,1);
    for (bool split : {false, true}) for (bool metric : {false, true}) {
        Banner b(true,split);
        f15_visual_begin(&review,metric);
        fault=metric ? Normal : Miles;
        hidden(send(b,1),F15_VISUAL_WAITING,1201);
        assert(send(b,2).status==F15_VISUAL_READY);
        fault=metric ? Miles : Normal;
        hidden(send(b,3),F15_VISUAL_UNIT_CONFLICT);
        hidden(send(b,4),F15_VISUAL_UNIT_CONFLICT);
        assert(!review.unit && !review.direction && !*review.digits && review.displayed_ms==4);
        fault=metric ? Normal : Miles;
        hidden(send(b,4),F15_VISUAL_UNIT_CONFLICT);
        hidden(send(b,5),F15_VISUAL_WAITING,1205);
        auto v=send(b,6);
        assert(v.status==F15_VISUAL_READY && !std::strcmp(v.unit,metric ? "m" : "mi"));
    }
    fault=Normal;
}

void faults() {
    using namespace f15card;
    Banner b;
    f15_visual_reset(&review);
    for (auto error : {UnknownUnit, UnknownArrow}) {
        fault = error;
        const auto time = review.clock_ms + 1;
        hidden(send(b, time), F15_VISUAL_WAITING, time + 1200);
        hidden(send(b, time + 1), F15_VISUAL_ERROR);
    }
    fault = Normal;
    hidden(send(b, 100), F15_VISUAL_WAITING, 1300);
    ready(send(b, 110), 110);
    fault = Allocation;
    hidden(send(b, 120), F15_VISUAL_ERROR);
    fault = Normal;
    hidden(send(b, 120), F15_VISUAL_ERROR);
    hidden(send(b, 121), F15_VISUAL_WAITING, 1321);
}
} // namespace

int main() {
    for (bool right : {false, true}) for (bool split : {false, true}) lifecycle(right, split);
    for (bool split : {false, true}) roundabout_pairs(split);
    for (bool right : {false,true}) for (bool split : {false,true}) appearance(right,split);
    for (bool right : {false,true}) for (bool split : {false,true}) obscured(right,split);
    returning();
    transitions();
    unit_selection();
    bad_samples();
    faults();
    std::puts("Window review passed. Exact previews, roundabout rejection, expiry and immediate clearing.");
}
