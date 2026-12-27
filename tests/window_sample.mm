// Real CoreMedia samples over generated pixels. No picker or capture session.
#include "f15_window_sample.h"
#include "banner_fixture.hpp"
#include "f15_visual_review.h"
#include "idle_map.hpp"
#include "../tools/standard_drawing.hpp"
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <mach/mach_time.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#define CHECK(e) do { if (!(e)) { std::fprintf(stderr, "window_sample.mm:%d %s\n", __LINE__, #e); std::exit(1); } } while (0)

// Inject OS failures in this test translation unit only, as in mac_decoder.cpp.
namespace fault {
enum Fault { None, Clock, ZeroBase, Overflow, ExtraSample, Pending, MissingImage,
             Planar, NoWidth, TooWide, NoHeight, TooTall, Stride, Short, Lock, Base, Unlock, Classifier };
Fault mode;
int locks;
f15standard::WidgetMatch selectWidget(const uint8_t *pixels) {
    CHECK(locks == 1);
    if (mode == Classifier) throw std::bad_alloc();
    return f15standard::widgetMatch(pixels);
}
kern_return_t timebase(mach_timebase_info_t base) {
    if (mode == Clock) return KERN_FAILURE;
    if (mode == ZeroBase) { *base = {1, 0}; return KERN_SUCCESS; }
    if (mode == Overflow) { *base = {UINT32_MAX, 1}; return KERN_SUCCESS; }
    return mach_timebase_info(base);
}
CFIndex count(CFArrayRef a) { return mode == ExtraSample ? 2 : CFArrayGetCount(a); }
Boolean ready(CMSampleBufferRef s) { return mode != Pending && CMSampleBufferDataIsReady(s); }
CVImageBufferRef image(CMSampleBufferRef s) {
    return mode == MissingImage ? nullptr : CMSampleBufferGetImageBuffer(s);
}
Boolean planar(CVPixelBufferRef pb) { return mode == Planar || CVPixelBufferIsPlanar(pb); }
size_t width(CVPixelBufferRef pb) {
    return mode == NoWidth ? 0 : mode == TooWide ? SIZE_MAX : CVPixelBufferGetWidth(pb);
}
size_t height(CVPixelBufferRef pb) {
    return mode == NoHeight ? 0 : mode == TooTall ? SIZE_MAX : CVPixelBufferGetHeight(pb);
}
size_t stride(CVPixelBufferRef pb) { return mode == Stride ? 1 : CVPixelBufferGetBytesPerRow(pb); }
size_t length(CVPixelBufferRef pb) {
    if (mode == Short) return CVPixelBufferGetBytesPerRow(pb) * CVPixelBufferGetHeight(pb) - 1;
    return CVPixelBufferGetDataSize(pb);
}
CVReturn lock(CVPixelBufferRef pb, CVPixelBufferLockFlags flags) {
    CHECK(flags == kCVPixelBufferLock_ReadOnly && !locks);
    if (mode == Lock) return kCVReturnError;
    ++locks;
    return CVPixelBufferLockBaseAddress(pb, flags);
}
void *address(CVPixelBufferRef pb) {
    CHECK(locks == 1);
    return mode == Base ? nullptr : CVPixelBufferGetBaseAddress(pb);
}
CVReturn unlock(CVPixelBufferRef pb, CVPixelBufferLockFlags flags) {
    CHECK(flags == kCVPixelBufferLock_ReadOnly && locks == 1);
    --locks;
    CHECK(CVPixelBufferUnlockBaseAddress(pb, flags) == kCVReturnSuccess);
    return mode == Unlock ? kCVReturnError : kCVReturnSuccess;
}
}

#define mach_timebase_info fault::timebase
#define CFArrayGetCount fault::count
#define CMSampleBufferDataIsReady fault::ready
#define CMSampleBufferGetImageBuffer fault::image
#define CVPixelBufferIsPlanar fault::planar
#define CVPixelBufferGetWidth fault::width
#define CVPixelBufferGetHeight fault::height
#define CVPixelBufferGetBytesPerRow fault::stride
#define CVPixelBufferGetDataSize fault::length
#define CVPixelBufferLockBaseAddress fault::lock
#define CVPixelBufferGetBaseAddress fault::address
#define CVPixelBufferUnlockBaseAddress fault::unlock
#define widgetMatch fault::selectWidget
#include "../src/f15_window_sample.mm"
#undef widgetMatch
#undef mach_timebase_info
#undef CFArrayGetCount
#undef CMSampleBufferDataIsReady
#undef CMSampleBufferGetImageBuffer
#undef CVPixelBufferIsPlanar
#undef CVPixelBufferGetWidth
#undef CVPixelBufferGetHeight
#undef CVPixelBufferGetBytesPerRow
#undef CVPixelBufferGetDataSize
#undef CVPixelBufferLockBaseAddress
#undef CVPixelBufferGetBaseAddress
#undef CVPixelBufferUnlockBaseAddress

namespace {
uint8_t dst[F15_WINDOW_BYTES + 1], zero[F15_WINDOW_BYTES];
NSDictionary *rectangle(double x, double y, double w, double h) {
    return CFBridgingRelease(CGRectCreateDictionaryRepresentation(CGRectMake(x, y, w, h)));
}

struct Frame {
    f15_window_spec spec;
    size_t stride;
    std::vector<uint8_t> pixels;
    CMSampleBufferRef sample = nullptr;
    NSMutableDictionary *info;
    explicit Frame(f15_window_spec s, OSType format = kCVPixelFormatType_32BGRA)
      : spec(s), stride(s.width * 4 + 32), pixels(stride * s.height, 0xcd) {
        for (size_t y = 0; y < s.height; ++y) {
            for (size_t x = 0; x < s.width * 4; ++x)
                pixels[y * stride + x] = uint8_t(y * 13 + x * 7);
        }
        CVPixelBufferRef pb;
        CMVideoFormatDescriptionRef desc;
        CHECK(!CVPixelBufferCreateWithBytes(nullptr, s.width, s.height, format, pixels.data(),
                                           stride, nullptr, nullptr, nullptr, &pb));
        CHECK(!CMVideoFormatDescriptionCreateForImageBuffer(nullptr, pb, &desc));
        CMSampleTimingInfo timing = {kCMTimeInvalid, CMTimeMake(777, 1000), kCMTimeInvalid};
        CHECK(!CMSampleBufferCreateReadyWithImageBuffer(nullptr, pb, desc, &timing, &sample));
        CFRelease(desc);
        CFRelease(pb);
    }
    ~Frame() { CFRelease(sample); }

    void attach(uint64_t displayedMs = 10500) {
        CFArrayRef entries = CMSampleBufferGetSampleAttachmentsArray(sample, true);
        CHECK(entries && CFArrayGetCount(entries) == 1);
        info = (__bridge NSMutableDictionary *)CFArrayGetValueAtIndex(entries, 0);
        info[SCStreamFrameInfoStatus] = @(SCFrameStatusComplete);
        info[SCStreamFrameInfoContentRect] = rectangle(0, 0, spec.width / spec.scale, spec.height / spec.scale);
        info[SCStreamFrameInfoContentScale] = @1;
        info[SCStreamFrameInfoScaleFactor] = @(spec.scale);
        // The display timestamp is independent of the sample PTS and delivery time.
        mach_timebase_info_data_t base;
        CHECK(mach_timebase_info(&base) == KERN_SUCCESS);
        const uint64_t stamp = (displayedMs * 1000000ULL * base.denom + base.numer - 1) / base.numer;
        info[SCStreamFrameInfoDisplayTime] = @(stamp);
    }

    void expect(uint32_t state) {
        static unsigned checks;
        ++checks;
        std::memset(dst, 0xa5, sizeof dst);
        const auto result = f15_window_sample(sample, &spec, dst, sizeof dst);
        if (result.status != state)
            std::fprintf(stderr, "Check %u expected %u, got %u, fault %d\n", checks, state, result.status, fault::mode);
        CHECK(result.status == state && !fault::locks);
        CHECK(dst[F15_WINDOW_BYTES] == 0xa5);
        if (state == F15_WINDOW_FRAME || state == F15_WINDOW_CROP || state == F15_WINDOW_RESIZED) {
            CHECK(result.width * 4 + 32 == stride && result.height == pixels.size() / stride);
        }
        if (state == F15_WINDOW_FRAME) {
            CHECK(result.captured_ms == 10500);
            for (size_t y = 0; y < F15_WINDOW_HEIGHT; ++y) {
                constexpr size_t row = F15_WINDOW_WIDTH * 4;
                CHECK(!std::memcmp(dst + y * row, pixels.data() + (spec.y + y) * stride + spec.x * 4, row));
            }
        } else {
            CHECK(result.captured_ms == (state == F15_WINDOW_CROP ? 10500 : 0));
            CHECK(!std::memcmp(dst, zero, sizeof zero));
        }
    }

    void changed(SCStreamFrameInfo key, id value, uint32_t state = F15_WINDOW_INVALID) {
        id old = info[key];
        info[key] = value;
        expect(state);
        info[key] = old;
    }
};

// Read actual CoreMedia buffers all the way through the native reviewer.
// Both the source stride and the crop offset differ from the packed input.
void checkPaddedReview() {
    static f15_visual_review reviewer;
    f15_visual_begin(&reviewer, 1);
    auto submit = [&](bool dashboard, uint64_t displayed, uint64_t now) {
        Frame frame({1468, 566, 2, 7, 9});
        f15card_test::Banner card(!dashboard, dashboard, 8);
        if (dashboard) card.returning(false, true);
        for (int y = 0; y < card.height; ++y)
            std::memcpy(frame.pixels.data() + (9+y)*frame.stride + 7*4,
                        card.data() + y*card.stride, card.width*4);
        frame.attach(displayed);
        const auto sample = f15_window_sample(frame.sample, &frame.spec, dst, sizeof dst);
        CHECK(sample.status == F15_WINDOW_FRAME && sample.captured_ms == displayed && !fault::locks);
        return f15_visual_push(&reviewer, now, sample.captured_ms, dst, F15_WINDOW_BYTES);
    };
    for (bool dashboard : {false, true}) {
        const uint64_t t = dashboard ? 11000 : 10500;
        const auto first = submit(dashboard, t, t+10);
        CHECK(first.status == F15_VISUAL_WAITING && !first.bgra && !first.digits[0]);
        const auto duplicate = submit(dashboard, t, t+100);
        CHECK(duplicate.status == F15_VISUAL_WAITING && duplicate.expires_ms == t+1200);
        const auto pair = submit(dashboard, t+167, t+190);
        CHECK(f15_visual_visible(&pair, t+190) && pair.expires_ms == t+1367);
        CHECK(pair.direction == (dashboard ? F15_VISUAL_UTURN_LEFT : F15_VISUAL_RIGHT));
        CHECK(pair.layout == (dashboard ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
        CHECK(!std::strcmp(pair.digits, "100") && !std::strcmp(pair.unit, "m"));
    }
    const auto last = f15_visual_tick(&reviewer, 12366);
    CHECK(f15_visual_visible(&last, 12366) && !f15_visual_visible(&last, 12367));
    const auto expired = f15_visual_tick(&reviewer, 12367);
    CHECK(expired.status == F15_VISUAL_EXPIRED && !expired.bgra && !expired.digits[0]);
    CHECK(!std::memcmp(reviewer.surface, zero, sizeof reviewer.surface));
}

void checkSamples() {
    CHECK(!f15_window_crop_fits(nullptr));
    CHECK(f15_window_now_ms() > 0);
    Frame f({1468, 566, 2, 7, 9});
    CHECK(f15_window_sample(nullptr, &f.spec, dst, sizeof dst).status == F15_WINDOW_INVALID);
    CHECK(f15_window_sample(f.sample, nullptr, dst, sizeof dst).status == F15_WINDOW_INVALID);
    CHECK(f15_window_sample(f.sample, &f.spec, nullptr, sizeof dst).status == F15_WINDOW_INVALID);
    std::memset(dst, 0xa5, sizeof dst);
    CHECK(f15_window_sample(f.sample, &f.spec, dst, 3).status == F15_WINDOW_INVALID);
    CHECK(!dst[0] && !dst[1] && !dst[2] && dst[3] == 0xa5);
    f.expect(F15_WINDOW_INVALID);
    f.attach();
    const auto original = f.pixels;
    f.expect(F15_WINDOW_FRAME);
    f.changed(SCStreamFrameInfoStatus, @(SCFrameStatusStarted), F15_WINDOW_WAIT);
    f.changed(SCStreamFrameInfoStatus, @(SCFrameStatusIdle), F15_WINDOW_IDLE);
    f.changed(SCStreamFrameInfoStatus, @(SCFrameStatusStopped), F15_WINDOW_LOST);
    f.changed(SCStreamFrameInfoStatus, @(SCFrameStatusBlank), F15_WINDOW_BLANK);
    f.changed(SCStreamFrameInfoStatus, @(SCFrameStatusSuspended), F15_WINDOW_SUSPENDED);
    f.changed(SCStreamFrameInfoStatus, @17);
    f.changed(SCStreamFrameInfoStatus, nil);
    f.changed(SCStreamFrameInfoStatus, @NO);
    f.changed(SCStreamFrameInfoStatus, @0.5);
    f.changed(SCStreamFrameInfoContentRect, nil);
    f.changed(SCStreamFrameInfoContentRect, @7);
    f.changed(SCStreamFrameInfoContentRect, @{});
    f.changed(SCStreamFrameInfoContentScale, nil);
    f.changed(SCStreamFrameInfoScaleFactor, @"2");
    f.changed(SCStreamFrameInfoDisplayTime, nil);
    f.changed(SCStreamFrameInfoDisplayTime, @-1);
    f.changed(SCStreamFrameInfoDisplayTime, @1);
    f.changed(SCStreamFrameInfoContentScale, @0.5, F15_WINDOW_RESIZED);
    f.changed(SCStreamFrameInfoScaleFactor, @1, F15_WINDOW_RESIZED);
    for (id rect in @[rectangle(1, 0, 734, 283), rectangle(0, 1, 734, 283),
                      rectangle(0, 0, 735, 283), rectangle(0, 0, 734, 282)])
        f.changed(SCStreamFrameInfoContentRect, rect, F15_WINDOW_RESIZED);
    f.spec.width++;
    f.expect(F15_WINDOW_RESIZED);
    f.spec.width--;
    f.spec.height++;
    f.expect(F15_WINDOW_RESIZED);
    f.spec.height--;
    f.spec.scale = 5;
    f.expect(F15_WINDOW_INVALID);
    f.spec.scale = 0;
    f.expect(F15_WINDOW_INVALID);
    f.spec.scale = 2;
    f.spec.x = UINT32_MAX;
    f.expect(F15_WINDOW_CROP);
    f.changed(SCStreamFrameInfoDisplayTime, nil);
    f.changed(SCStreamFrameInfoDisplayTime, @0);
    f.changed(SCStreamFrameInfoDisplayTime, @1);
    fault::mode = fault::Lock;
    f.expect(F15_WINDOW_CROP); // only metadata required
    fault::mode = fault::None;
    f.spec.x = 28;
    f.spec.y = UINT32_MAX;
    f.expect(F15_WINDOW_CROP);
    f.spec.y = 26;
    f.expect(F15_WINDOW_FRAME);
    for (auto fault : {fault::Clock, fault::ZeroBase, fault::ExtraSample, fault::Pending,
                       fault::MissingImage, fault::Planar, fault::NoWidth, fault::TooWide,
                       fault::NoHeight, fault::TooTall, fault::Stride, fault::Short,
                       fault::Lock, fault::Base, fault::Unlock}) {
        fault::mode = fault;
        f.expect(F15_WINDOW_INVALID);
    }
    fault::mode = fault::Overflow;
    f.changed(SCStreamFrameInfoDisplayTime, @(INT64_MAX));
    fault::mode = fault::None;
    f.expect(F15_WINDOW_FRAME);
    CHECK(original == f.pixels);
    CHECK(!CMSampleBufferInvalidate(f.sample));
    f.expect(F15_WINDOW_INVALID);
    Frame small({1439, 540, 1, 0, 0});
    small.attach();
    small.expect(F15_WINDOW_CROP);
    Frame shortFrame({1440, 539, 1, 0, 0});
    shortFrame.attach();
    shortFrame.expect(F15_WINDOW_CROP);
    Frame exact({1440, 540, 1, 0, 0});
    exact.attach();
    exact.expect(F15_WINDOW_FRAME);
    Frame rgb({1440, 540, 1, 0, 0}, kCVPixelFormatType_32ARGB);
    rgb.attach();
    rgb.expect(F15_WINDOW_INVALID);

    // Independent mask over padded rows. The title, application rail, media
    // tile, ETA and all other unneeded areas must stay out of the scratch view.
    using namespace f15standard;
    static uint8_t view[bytes], expected[bytes];
    Frame sim({1520,1416,2,20,124});
    sim.attach();
    for (Box b : {Box{218,50,128,112}, Box{344,75,442,68}, Box{740,290,80,62},
                  Box{218,204,128,112}, Box{344,229,442,68}, Box{740,444,80,62},
                  Box{392,348,218,306}}) {
        for (int y = b.y; y < b.y + b.h; ++y)
            std::memcpy(expected + (y*832 + b.x)*4, sim.pixels.data() + (124+y)*sim.stride + (20+b.x)*4, b.w*4);
    }
    std::memset(view, 0x55, sizeof view);
    static_assert(sizeof view == 832 * (656 + 164 + 112) * 4 && sizeof view <= sizeof zero, "mask bounds");
    // Neither icon is recognizable. No distance strip should be copied.
    for (int y = 0; y < 112; ++y) {
        std::memcpy(expected + ((656+50+y)*832 + 218)*4,
                    sim.pixels.data() + (254+y)*sim.stride + 886*4, 128*4);
        std::memcpy(expected + ((656+164+y)*832 + 218)*4,
                    sim.pixels.data() + (179+y)*sim.stride + 886*4, 128*4);
    }
    auto sample = f15_standard_sample(sim.sample, view);
    CHECK(sample.status == F15_WINDOW_FRAME && sample.captured_ms == 10500);
    CHECK(!std::memcmp(view, expected, sizeof view));

    // Padded real CoreMedia rows, independently placed at each measured
    // position. Move only the distance to the other row as a negative.
    static uint8_t generated[bytes];
    standard_drawing::Drawing drawing{generated};
    drawing.example(16000);
    for (bool compact : {false,true}) for (bool crossed : {false,true}) {
        std::fill(sim.pixels.begin(), sim.pixels.end(), 32);
        for (int y = 0; y < 656; ++y)
            std::memcpy(sim.pixels.data() + (124+y)*sim.stride + 80, generated + y*832*4, 832*4);
        for (int j = 0; j < 112; ++j)
            std::memcpy(sim.pixels.data() + ((compact ? 179 : 254)+j)*sim.stride + 886*4,
                        generated+((656+50+j)*832+218)*4, 128*4);
        for (int j = 0; j < 68; ++j)
            std::memcpy(sim.pixels.data() + ((compact != crossed ? 204 : 279)+j)*sim.stride + 1012*4,
                        generated+((656+75+j)*832+344)*4, 442*4);
        CHECK(f15_standard_sample(sim.sample,view).status == F15_WINDOW_FRAME);
        const auto v = read(view);
        CHECK(widgetMatch(view).position == (compact ? Widget::compact : Widget::regular));
        if (crossed) CHECK(v.card.turn == Turn::none && v.map == Trace::ambiguous);
        else CHECK(v.card.turn == Turn::uLeft && v.card.widget && v.card.compact == compact &&
                   !std::strcmp(v.card.digits,"120") && v.tone == Tone::dark);
        const int unused = compact ? 656+75 : 656+164+25;
        for (int j = 0; j < 68; ++j)
            CHECK(!std::memcmp(view+((unused+j)*832+346)*4,zero,440*4));
    }
    for (auto fault : {fault::Unlock, fault::Classifier}) {
        fault::mode = fault;
        std::memset(view, 0x55, sizeof view);
        const auto failed = f15_standard_sample(sim.sample, view);
        CHECK(failed.status == F15_WINDOW_INVALID && !failed.captured_ms);
        CHECK(!fault::locks && !std::memcmp(view, zero, sizeof view));
    }
    fault::mode = fault::None;
    CHECK(f15_standard_sample(sim.sample, view).status == F15_WINDOW_FRAME && !fault::locks);
    CHECK(f15_standard_sample(exact.sample, view).status == F15_WINDOW_RESIZED);

    // Full-screen Home + Search, or lower triangle + Dashboard Search.
    // One control alone is insufficient. Neither retained labels nor a
    // user-visible app name are inputs to this decision.
    for (bool light : {false,true}) {
        idle_test::Canvas c{sim.pixels.data(),sim.stride,light};
        auto reset = [&]{ std::fill(sim.pixels.begin(),sim.pixels.end(),light ? 228 : 38); };
        int fixture = 0;
        auto check = [&](bool idle) {
            ++fixture;
            std::memset(view,0x55,sizeof view);
            const auto v = f15_standard_sample(sim.sample,view);
            if ((v.status == F15_WINDOW_IDLE_LAYOUT) != idle)
                std::fprintf(stderr, "Idle fixture %d (light %d), status %u\n", fixture, light, v.status);
            CHECK(v.status == (idle ? F15_WINDOW_IDLE_LAYOUT : F15_WINDOW_FRAME));
            CHECK(v.captured_ms == 10500 && !fault::locks);
            if (idle) CHECK(!std::memcmp(view,zero,sizeof view));
        };
        reset(); c.house(); check(false);
        reset(); c.glass(1420,779,26); check(false);
        c.house(false); check(false);
        c.house(); check(true);
        fault::mode = fault::Unlock;
        auto failed = f15_standard_sample(sim.sample,view);
        CHECK(failed.status == F15_WINDOW_INVALID && !failed.captured_ms);
        CHECK(!fault::locks && !std::memcmp(view,zero,sizeof view));
        fault::mode = fault::None;
        reset(); c.house(); c.glass(1420,779,26,false,false); check(false);
        reset(); c.house(true,false); c.glass(1420,779,26); check(true);
        // The measured house has a second roof and a door. A solid
        // centre, or a solid disc in place of Search, is insufficient.
        reset(); c.house(); c.glass(1420,779,26); check(true);
        for (int j=-5; j<=5; ++j) for (int i=-5; i<=5; ++i)
            c.dot(1423+i,629+j);
        check(false);
        reset(); c.house(); c.glass(1420,779,26);
        for (int j=-5; j<=5; ++j) for (int i=-5; i<=5; ++i)
            c.dot(1420+i,779+j);
        check(false);
        // A missing eave and a high-contrast but coloured magnifier
        // must not erase a turn, even when all other strokes match.
        reset(); c.house(); c.glass(1420,779,26);
        for (int j=-5; j<=5; ++j)
            std::memset(c.data+(612+j)*c.stride+(1442-5)*4,light ? 228 : 38,11*4);
        check(false);
        reset(); c.house(); c.glass(1420,779,26,true); check(false);
        const auto controls = [&]{ reset(); c.house(); c.glass(1420,779,26); };
        for (int center : {629,782}) {
            controls(); c.focus(center,false); check(false);
            controls(); c.focus(center,true,true); check(false);
            controls(); c.focus(center); check(true);
            // A second selected control is not a valid focus state.
            c.focus(629+782-center); check(false);
        }
        reset(); c.glass(1420,779,26); c.focus(782); check(false);
        reset(); c.house(); c.focus(629); check(false);
        auto recolor = [&](int x, int row, uint8_t b, uint8_t g, uint8_t r) {
            auto p = c.data + row*c.stride + x*4;
            p[0] = b; p[1] = g; p[2] = r;
        };
        // A rim does not make an arbitrary coloured glyph eligible.
        const uint8_t offCyan[][3] = {{170,153,16},{198,190,25},{250,122,25},{250,190,138}};
        for (const auto &ink : offCyan) {
            controls(); c.focus(782);
            for (int j=-5; j<=5; ++j) for (int i=-5; i<=5; ++i)
                recolor(1448+i,807+j,ink[0],ink[1],ink[2]);
            check(false);
        }
        for (int y : {271,346}) {
            reset(); c.position(); check(false);
            c.glass(974,y,30,true); check(true);
            reset(); c.glass(974,y,30,true); c.position(724); check(false);
            reset(); c.position(); c.glass(974,y,30,false); check(false);
            reset(); c.position(); c.glass(974,y,30,true,false); check(false);
            // A suggestion can shift the marker above the idle position.
            // Don't treat Search, a broad stripe or a clipped tip as Stop.
            reset(); c.position(790); c.glass(974,y,30,true); check(false);
            reset(); c.position(804); c.glass(974,y,30,true); check(false);
            // Three unrelated blue spans were enough to pass a total
            // pixel count at each height. Neither these nor a disconnected
            // stack of bars is an idle position marker.
            reset(); c.glass(974,y,30,true);
            for (int x=499; x<=507; ++x) recolor(x,827,203,172,16);
            for (int x=525; x<=543; ++x) recolor(x,842,203,172,16);
            for (int x=499; x<=527; ++x) recolor(x,852,203,172,16);
            check(false);
            reset(); c.position(); c.glass(974,y,30,true);
            std::memset(c.data+835*c.stride+499*4,light ? 228 : 38,45*4);
            check(false);
            reset(); c.glass(974,y,30,true);
            for (int j=827; j<=852; ++j)
                for (int x=499; x<=543; ++x) recolor(x,j,203,172,16);
            check(false); // a solid block reaches both bounds but has no tip
            for (int row : {827,842,852}) {
                reset(); c.position(); c.glass(974,y,30,true);
                std::memset(c.data+row*c.stride+499*4,light ? 228 : 38,45*4);
                recolor(521,row,203,172,16);
                check(false);
                // Preserve the vertical spine and many blue fragments,
                // but break both sides of the actual horizontal run.
                for (int x=499; x<=543; ++x)
                    if (std::abs(x-521) > 1) recolor(x,row,203,172,16);
                check(false);
            }
            // Keep the correct outlines but miss one colour condition
            // at a time. Values below are in CoreVideo's BGR order.
            reset(); c.position(); c.glass(974,y,30,true);
            for (int j=-5; j<=5; ++j) for (int i=-5; i<=5; ++i)
                recolor(1006+i,y+32+j,241,146,125);
            check(false);
            const uint8_t offMarker[][3] = {{203,105,16},{203,172,112},{183,172,111}};
            for (const auto &ink : offMarker) {
                reset(); c.position(); c.glass(974,y,30,true);
                for (int x=505; x<=537; ++x) recolor(x,852,ink[0],ink[1],ink[2]);
                check(false);
            }
        }
    }
    std::puts("Idle controls passed. Both polarities, controller focus, both Dashboard heights and blank output.");
}
}

int main() {
    @autoreleasepool { checkSamples(); checkPaddedReview(); }
    std::puts("Window samples passed. Native pixels, original times, crop bounds and loss handling.");
}
