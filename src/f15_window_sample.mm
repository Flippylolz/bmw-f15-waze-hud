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

// Measured 1520 x 1416 Apple Standard window, in window pixels. Read
// small control marks directly while the validated buffer is locked.
// No new image areas leave this function. Either match can only erase.
struct IdleMap {
    static_assert(f15standard::windowWidth == 1520 && f15standard::windowHeight == 1416,
                  "Idle controls require the measured Apple Standard window");
    const uint8_t *pixels;
    size_t stride;
    const uint8_t *at(int x, int y) const { return pixels + y * stride + 4 * x; }

    // Both day and night use the blue Dashboard magnifier. On the full
    // map, moving controller focus makes one icon cyan with a pale rim.
    enum class Ink { ordinary, dashboard, selected, rim };
    bool spot(int x, int y, int background, Ink ink) const {
        int hits = 0;
        for (int j = -5; j <= 5; j += 2) {
            for (int i = -5; i <= 5; i += 2) {
                const auto p = at(x+i, y+j);
                const int b = p[0], g = p[1], r = p[2];
                if (ink == Ink::dashboard) hits += b > 140 && b-g > 38 && g-r > 38;
                else if (ink == Ink::selected) hits += b > 170 && b-g > 8 && g > 122 && g-r > 52;
                else {
                    const int value = (r+g+b)/3;
                    const int delta = background < 128 ? value-background : background-value;
                    const int chroma = std::max({r,g,b}) - std::min({r,g,b});
                    hits += ink == Ink::rim ? delta > 48 && chroma < 64 : delta > 90 && chroma < 55;
                }
            }
        }
        return hits >= 8;
    }

    bool circle(int x, int y, int radius, int base, Ink ink) const {
        int edges = 0;
        const int d = (radius*7 + 5)/10;
        for (int side : {-1,1}) {
            edges += spot(x+side*radius, y, base, ink);
            edges += spot(x, y+side*radius, base, ink);
            edges += spot(x+side*d, y-d, base, ink);
            edges += spot(x+side*d, y+d, base, ink);
        }
        return edges >= 7;
    }

    bool focused(int y) const {
        return circle(1423, y, 68, at(1423,y-45)[1], Ink::rim);
    }

    bool lens(int x, int y, int radius, Ink ink) const {
        // Take the background from the button padding. Reading it from
        // the centre itself could mistake a filled disc for a dark ring.
        const int base = at(x, y-radius-18)[1];
        if (spot(x, y, base, ink) || !spot(x+radius+2, y+radius+2, base, ink)) return false;
        return circle(x, y, radius, base, ink);
    }

    bool home(Ink ink) const {
        // Roof peak, eaves, uprights and the hollow centre. A speaker
        // and a fork occupy these two buttons during active guidance.
        // The middle of the second roof crosses y=621. Sample the
        // hollow band between the inner roof and the top of the door.
        const int base = at(1423,582)[1];
        if (!spot(1423,599,base,ink) || spot(1423,629,base,ink)) return false;
        for (int side : {-1,1})
            if (!spot(1423+side*19,612,base,ink) || !spot(1423+side*30,639,base,ink))
                return false;
        return true;
    }

    bool fullScreen() const {
        // Focus is exclusive. Never accept two coloured controls or a
        // coloured control without its separate, concentric focus rim.
        if (lens(1420,779,26,Ink::ordinary))
            return home(Ink::ordinary) || (home(Ink::selected) && focused(629));
        return lens(1420,779,26,Ink::selected) && focused(782) && home(Ink::ordinary);
    }

    bool marker(int x, int y) const {
        const auto p = at(x,y);
        return p[0] > p[1] && p[1] > 105 && p[1]-p[2] > 60 && p[0]-p[2] > 72;
    }

    int markerWidth(int y) const {
        // Count only the run crossing the centre of the triangle. A
        // collection of blue fragments elsewhere is not a position mark.
        int left = 521, right = 521;
        while (left > 499 && marker(left-1,y)) --left;
        while (right < 543 && marker(right+1,y)) ++right;
        return right-left+1;
    }

    bool visible() const {
        if (fullScreen()) return true;
        // Search alone also occurs on an active Dashboard. Require the
        // lower position triangle where the ETA strip used to be.
        for (int y = 827; y <= 852; ++y)
            if (!marker(521,y)) return false;
        const int top = markerWidth(827);
        if (top < 5 || top > 18 || markerWidth(842) < 19 || markerWidth(852) < 29)
            return false;
        return lens(974,271,30,Ink::dashboard) || lens(974,346,30,Ink::dashboard);
    }
};

uint32_t copyCrop(CVPixelBufferRef image, const f15_window_spec &spec, uint8_t *dst, bool standard) {
    const size_t stride = CVPixelBufferGetBytesPerRow(image);
    if (stride < 4 * spec.width || CVPixelBufferGetDataSize(image) / spec.height < stride ||
        CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
        return F15_WINDOW_INVALID;
    const auto *pixels = static_cast<const uint8_t *>(CVPixelBufferGetBaseAddress(image));
    uint32_t status = F15_WINDOW_FRAME;
    constexpr size_t row = F15_WINDOW_WIDTH * 4;
    if (pixels && standard) {
        try {
            if (IdleMap{pixels, stride}.visible()) status = F15_WINDOW_IDLE_LAYOUT;
            else copyStandard(pixels, stride, dst);
        } catch (...) {
            // The symbol classifier can allocate. Still unlock once and
            // signal an invalid frame so the caller erases the entire copy.
            pixels = nullptr;
        }
    } else if (pixels) {
        for (size_t y = 0; y < F15_WINDOW_HEIGHT; ++y)
            std::memcpy(dst + y * row, pixels + (y + spec.y) * stride + 4 * spec.x, row);
    }
    if (CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess || !pixels)
        return F15_WINDOW_INVALID;
    return status;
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
    if (state == F15_WINDOW_INVALID || state == F15_WINDOW_RESIZED) {
        result.status = state;
        return result;
    }
    if (!number(info, SCStreamFrameInfoDisplayTime, kCFNumberSInt64Type, &ticks) || ticks <= 0)
        return result;
    const uint64_t timestamp = milliseconds(uint64_t(ticks));
    if (!timestamp) return result;
    // A bounds-only sample may resume a paused unit prompt. Validate its
    // timestamp too, but never lock or copy pixels for an invalid crop.
    result.status = state == F15_WINDOW_CROP ? state : copyCrop(image, spec, dst, standard);
    if (result.status != F15_WINDOW_INVALID) result.captured_ms = timestamp;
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
