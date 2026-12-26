// Real CoreMedia samples over generated pixels. No picker or capture session.
#include "f15_window_sample.h"
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <mach/mach_time.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(e) do { if (!(e)) { std::fprintf(stderr, "window_sample.mm:%d %s\n", __LINE__, #e); std::exit(1); } } while (0)

// Inject OS failures in this test translation unit only, as in mac_decoder.cpp.
namespace fault {
enum Fault { None, Clock, ZeroBase, Overflow, ExtraSample, Pending, MissingImage,
             Planar, NoWidth, TooWide, NoHeight, TooTall, Stride, Short, Lock, Base, Unlock };
Fault mode;
int locks;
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
#include "../src/f15_window_sample.mm"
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

    void attach() {
        CFArrayRef entries = CMSampleBufferGetSampleAttachmentsArray(sample, true);
        CHECK(entries && CFArrayGetCount(entries) == 1);
        info = (__bridge NSMutableDictionary *)CFArrayGetValueAtIndex(entries, 0);
        info[SCStreamFrameInfoStatus] = @(SCFrameStatusComplete);
        info[SCStreamFrameInfoContentRect] = rectangle(0, 0, spec.width / spec.scale, spec.height / spec.scale);
        info[SCStreamFrameInfoContentScale] = @1;
        info[SCStreamFrameInfoScaleFactor] = @(spec.scale);
        // Use an independently computed 10.5 seconds, not the sample PTS or delivery time.
        mach_timebase_info_data_t base;
        CHECK(mach_timebase_info(&base) == KERN_SUCCESS);
        const uint64_t stamp = (10500000000ULL * base.denom + base.numer - 1) / base.numer;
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
            CHECK(!result.captured_ms && !std::memcmp(dst, zero, sizeof zero));
        }
    }

    void changed(SCStreamFrameInfo key, id value, uint32_t state = F15_WINDOW_INVALID) {
        id old = info[key];
        info[key] = value;
        expect(state);
        info[key] = old;
    }
};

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
    static_assert(sizeof view == 832 * (656 + 164) * 4 && sizeof view <= sizeof zero, "mask bounds");
    for (Box b : {Box{218,50,128,112}, Box{344,75,442,68}}) {
        for (int y = b.y; y < b.y + b.h; ++y)
            std::memcpy(expected + ((656+y)*832 + b.x)*4,
                        sim.pixels.data() + (204+y)*sim.stride + (668+b.x)*4, b.w*4);
    }
    auto sample = f15_standard_sample(sim.sample, view);
    CHECK(sample.status == F15_WINDOW_FRAME && sample.captured_ms == 10500);
    CHECK(!std::memcmp(view, expected, sizeof view));
    fault::mode = fault::Unlock;
    CHECK(f15_standard_sample(sim.sample, view).status == F15_WINDOW_INVALID);
    CHECK(!std::memcmp(view, zero, sizeof view));
    fault::mode = fault::None;
    CHECK(f15_standard_sample(exact.sample, view).status == F15_WINDOW_RESIZED);
}
}

int main() {
    @autoreleasepool { checkSamples(); }
    std::puts("Window samples passed. Native pixels, original times, crop bounds and loss handling.");
}
