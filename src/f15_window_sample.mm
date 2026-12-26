// ScreenCaptureKit supplies a sample only after the user selects a window.
// This adapter never starts a capture or treats a window as a trusted route.
#include "f15_window_sample.h"
#if !defined(__APPLE__) || !defined(CHS_HOST) || !defined(CHS_F15_LAB) || defined(__QNXNTO__)
#error Window review requires the isolated macOS bench.
#endif
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <mach/mach_time.h>
#include <algorithm>
#include <cstring>

namespace {
uint64_t milliseconds(uint64_t ticks) {
    mach_timebase_info_data_t base;
    if (mach_timebase_info(&base) != KERN_SUCCESS || !base.denom) return 0;
    // Multiplying a long uptime by the platform numerator can exceed 64 bits.
    const __uint128_t ms = __uint128_t(ticks) * base.numer / (1000000ULL * base.denom);
    return ms <= UINT64_MAX ? uint64_t(ms) : 0;
}

bool number(CFDictionaryRef info, SCStreamFrameInfo key, CFNumberType type, void *out) {
    const auto value = static_cast<CFNumberRef>(CFDictionaryGetValue(info, (__bridge CFStringRef)key));
    if (!value || CFGetTypeID(value) != CFNumberGetTypeID()) return false;
    // CFNumber can silently round a fractional status to SCFrameStatusComplete.
    if (type == kCFNumberSInt64Type && CFNumberIsFloatType(value)) return false;
    return CFNumberGetValue(value, type, out);
}

// The content rectangle is in points. It must fill the unscaled window,
// including any title bar. The caller selected the crop in pixels.
uint32_t geometry(CFDictionaryRef info, const f15_window_spec &spec) {
    const auto rect = static_cast<CFDictionaryRef>(
        CFDictionaryGetValue(info, (__bridge CFStringRef)SCStreamFrameInfoContentRect));
    CGRect area = {};
    double scale, ratio;
    if (!rect || CFGetTypeID(rect) != CFDictionaryGetTypeID() ||
        !CGRectMakeWithDictionaryRepresentation(rect, &area) ||
        !number(info, SCStreamFrameInfoScaleFactor, kCFNumberDoubleType, &scale) ||
        !number(info, SCStreamFrameInfoContentScale, kCFNumberDoubleType, &ratio))
        return F15_WINDOW_INVALID;
    if (scale != spec.scale || ratio != 1 || area.origin.x != 0 || area.origin.y != 0 ||
        area.size.width * scale != spec.width || area.size.height * scale != spec.height)
        return F15_WINDOW_RESIZED;
    return f15_window_crop_fits(&spec) ? F15_WINDOW_FRAME : F15_WINDOW_CROP;
}

void copyStandard(const uint8_t *source, size_t stride, uint8_t *dst) {
    using namespace f15standard;
    // Keep the 1:1 positions. Omit the menu, title bar and media pane.
    for (Box b : {primary, distance, secondary, lower(primary), lower(distance), lower(secondary), mapArea}) {
        for (int y = b.y; y < b.y + b.h; ++y)
            std::memcpy(dst + 4 * (y * width + b.x),
                        source + (originY + y) * stride + 4 * (originX + b.x), b.w * 4);
    }
    // Choose the row from the icon alone. A label below a compact card
    // must never be treated as the distance for a regular card.
    const auto widgetMask = [&](int offset, int top, Box b) {
        for (int y = b.y; y < b.y + b.h; ++y)
            std::memcpy(dst + offset + 4 * (y * width + b.x),
                        source + (originY + top + y) * stride + 4 * (originX + widgetX + b.x), b.w * 4);
    };
    widgetMask(imageBytes, widgetY, primary);
    widgetMask(compactOffset, compactY + primary.y, compactIcon);
    const auto position = widgetMatch(dst).position;
    if (position == Widget::regular) widgetMask(imageBytes, widgetY, distance);
    if (position == Widget::compact) widgetMask(compactOffset, compactY + primary.y, compactLine);
}

bool copyCrop(CVPixelBufferRef image, const f15_window_spec &spec, uint8_t *dst, bool standard) {
    const size_t stride = CVPixelBufferGetBytesPerRow(image);
    if (stride < 4 * spec.width || CVPixelBufferGetDataSize(image) / spec.height < stride ||
        CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
        return false;
    const auto *pixels = static_cast<const uint8_t *>(CVPixelBufferGetBaseAddress(image));
    constexpr size_t row = F15_WINDOW_WIDTH * 4;
    if (pixels && standard) {
        try {
            copyStandard(pixels, stride, dst);
        } catch (...) {
            // The symbol classifier can allocate. Still unlock once and
            // signal an invalid frame so the caller erases the entire copy.
            pixels = nullptr;
        }
    } else if (pixels) {
        for (size_t y = 0; y < F15_WINDOW_HEIGHT; ++y)
            std::memcpy(dst + y * row, pixels + (y + spec.y) * stride + 4 * spec.x, row);
    }
    return CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess && pixels;
}

f15_window_result convert(CMSampleBufferRef sample, const f15_window_spec &spec, uint8_t *dst, bool standard = false) {
    if (!sample || !CMSampleBufferIsValid(sample)) return {};
    CFArrayRef a = CMSampleBufferGetSampleAttachmentsArray(sample, false);
    if (!a || CFArrayGetCount(a) != 1) return {};
    const auto info = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(a, 0));
    int64_t status, ticks;
    if (!number(info, SCStreamFrameInfoStatus, kCFNumberSInt64Type, &status)) return {};
    switch (status) {
        case SCFrameStatusIdle: return {F15_WINDOW_IDLE, 0, 0, 0};
        case SCFrameStatusStarted: return {F15_WINDOW_WAIT, 0, 0, 0};
        case SCFrameStatusBlank: return {F15_WINDOW_BLANK, 0, 0, 0};
        case SCFrameStatusSuspended: return {F15_WINDOW_SUSPENDED, 0, 0, 0};
        case SCFrameStatusStopped: return {F15_WINDOW_LOST, 0, 0, 0};
        case SCFrameStatusComplete: break;
        default: return {};
    }
    if (!CMSampleBufferDataIsReady(sample)) return {};
    CVPixelBufferRef image = CMSampleBufferGetImageBuffer(sample);
    if (!image || CVPixelBufferGetPixelFormatType(image) != kCVPixelFormatType_32BGRA ||
        CVPixelBufferIsPlanar(image)) return {};
    const size_t w = CVPixelBufferGetWidth(image), h = CVPixelBufferGetHeight(image);
    if (!w || w > 4096 || !h || h > 2160 || !(spec.scale >= 1 && spec.scale <= 4)) return {};
    f15_window_result result = {F15_WINDOW_INVALID, uint32_t(w), uint32_t(h), 0};
    if (w != spec.width || h != spec.height) {
        result.status = F15_WINDOW_RESIZED;
        return result;
    }
    const uint32_t state = geometry(info, spec);
    if (state != F15_WINDOW_FRAME) {
        result.status = state;
        return result;
    }
    if (!number(info, SCStreamFrameInfoDisplayTime, kCFNumberSInt64Type, &ticks) || ticks <= 0)
        return result;
    const uint64_t timestamp = milliseconds(uint64_t(ticks));
    if (timestamp && copyCrop(image, spec, dst, standard)) {
        result.status = F15_WINDOW_FRAME;
        result.captured_ms = timestamp;
    }
    return result;
}
} // namespace

f15_window_result f15_standard_sample(CMSampleBufferRef sample, uint8_t (&pixels)[f15standard::bytes]) {
    using namespace f15standard;
    constexpr f15_window_spec standard = {windowWidth, windowHeight, 2, originX, originY};
    std::memset(pixels, 0, sizeof pixels);
    auto result = convert(sample, standard, pixels, true);
    // Classification or unlock can fail after part of a copy.
    if (result.status != F15_WINDOW_FRAME) std::memset(pixels, 0, sizeof pixels);
    return result;
}

uint64_t f15_window_now_ms(void) {
    return milliseconds(mach_absolute_time());
}

f15_window_result f15_window_sample(CMSampleBufferRef sample, const f15_window_spec *spec,
                                    uint8_t *bgrx, size_t capacity) {
    if (!bgrx) return {};
    f15_window_result result = {};
    if (spec && capacity >= F15_WINDOW_BYTES) result = convert(sample, *spec, bgrx);
    if (result.status != F15_WINDOW_FRAME)
        std::memset(bgrx, 0, std::min<size_t>(capacity, F15_WINDOW_BYTES));
    return result;
}
