// Single-window visual review on a Mac. No control of a navigation session.
#ifndef F15_WINDOW_SOURCE_H
#define F15_WINDOW_SOURCE_H

#import <CoreMedia/CoreMedia.h>
#import <Foundation/Foundation.h>
#include <math.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, F15WindowEnd) {
    F15WindowCancelled,    // No selection.
    F15WindowUnsupported,  // Wrong picker mode or unsupported surface.
    F15WindowFailed,       // The picker or stream could not start.
    F15WindowRevoked,      // The window, selection or permission changed.
    F15WindowInactive,     // The stream became inactive.
    F15WindowInterrupted,  // ScreenCaptureKit reported a stream error.
    F15WindowEffect,       // An effect may alter the pixels.
    F15WindowUserStop,     // The system picker or sharing menu ended capture.
    F15WindowSystemStop,   // macOS ended the stream.
    F15WindowNoSource,     // macOS lost the selected source.
    F15WindowConnection,   // The app or capture service link changed.
    F15WindowDeclined      // This sharing request was declined.
};

typedef void (^F15WindowReady)(uint32_t width, uint32_t height, double scale);
typedef void (^F15WindowFrame)(CMSampleBufferRef sample);
typedef void (^F15WindowEnded)(F15WindowEnd reason);

// Do not round a fractional sample width or change the source scale.
#ifndef __cplusplus
static
#endif
inline uint32_t f15_window_pixels(double points, double scale, uint32_t limit) {
    const double pixels = points * scale;
    return scale >= 1 && scale <= 4 && pixels >= 1 && pixels <= limit &&
           trunc(pixels) == pixels ? (uint32_t)pixels : 0;
}

// One new object per button press. Retain it until stop or ended. Use and
// release on main. Keep the owner weak in callbacks. Successful start calls
// ready once on main with the original surface geometry, even for an idle
// window. Frames follow on main, borrowed for the duration of the callback.
// Validate every sample independently. Stop on app exit, sleep or lost access.
API_AVAILABLE(macos(14.0))
@interface F15WindowSource : NSObject
// Verified simulator application identity. Never infer route identity
// or read the window title. Missing selection metadata prevents capture.
@property(nonatomic, readonly) BOOL simulatorWindow;
- (void)pickExcludingWindow:(NSInteger)windowNumber
                      ready:(F15WindowReady)ready
                      frame:(F15WindowFrame)frame
                      ended:(F15WindowEnded)ended;

// Disconnects callbacks synchronously. An explicit stop never calls ended.
- (void)stop;
@end

NS_ASSUME_NONNULL_END
#endif
