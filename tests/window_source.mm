// Exercises the real lifecycle with stand-ins for the two system entry points.
// No system picker, SCStream, screen, microphone, permission or app is opened.
#import "f15_window_source.h"
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <cassert>
#include <cstdio>
#include <thread>

#include "window_doubles.hpp"

static F15WindowSource *source;
static CMSampleBufferRef sample;
static bool stopOnReady, stopOnFrame;
static int starts, frames, ends;
static F15WindowEnd cause;

static void emit(id<SCStreamOutput> target) {
    [target stream:(SCStream *)stream didOutputSampleBuffer:sample ofType:SCStreamOutputTypeScreen];
}

static void request(NSInteger number = 51) {
    [source pickExcludingWindow:number ready:^(uint32_t w, uint32_t h, double scale) {
        assert(NSThread.isMainThread && !starts && !ends && w == 1440 && h == 584 && scale == 2);
        emit(stream.output); // No frames during the owner's geometry check.
        ++starts;
        if (stopOnReady) [source stop];
    } frame:^(CMSampleBufferRef ref) {
        assert(NSThread.isMainThread && starts == 1 && !ends && ref == sample);
        ++frames;
        if (stopOnFrame) [source stop];
    } ended:^(F15WindowEnd reason) {
        assert(NSThread.isMainThread);
        cause = reason;
        ++ends;
    }];
}

static void fresh(NSInteger number = 51, NSString *bundle = @"test.preview", BOOL busy = NO) {
    source = nil;
    stream = nil;
    rejectOutput = revokeOnRegistration = stopOnReady = stopOnFrame = false;
    starts = frames = ends = 0;
    picker = [Picker new];
    picker.active = busy;
    picker.maximumStreamCount = @3;
    picker.defaultConfiguration = [SCContentSharingPickerConfiguration new];
    picker.defaultConfiguration.allowedPickerModes = SCContentSharingPickerModeSingleDisplay;
    filter = selectionFor(YES);
    filter.contentRect = CGRectMake(17, 81, 720, 292);
    filter.pointPixelScale = 2;
    filter.style = SCShareableContentStyleWindow;
    source = [[TestOwnerSource alloc] initWithPickerClass:Picker.class streamClass:Stream.class bundle:bundle];
    request(number);
}

static void checkEnd(F15WindowEnd reason) {
    drain();
    assert(ends == 1 && cause == reason && !picker.observer);
    assert(picker.maximumStreamCount.intValue == 3);
    assert(picker.defaultConfiguration.allowedPickerModes == SCContentSharingPickerModeSingleDisplay);
    assert(!stream.output);
}

static NSError *failure() {
    return [NSError errorWithDomain:@"test" code:1 userInfo:nil];
}

static void pickerCases() {
    @autoreleasepool {
        // Constructing and dropping the real owner must not present anything.
        F15WindowSource *unused = [F15WindowSource new];
        [unused stop];
    }
    [F15WindowSource disableExtras:[NSObject new]];
    Extras *extras = [Extras new];
    extras.includeChildWindows = extras.captureMicrophone = extras.showMouseClicks = YES;
    [F15WindowSource disableExtras:extras];
    assert(!extras.includeChildWindows && !extras.captureMicrophone && !extras.showMouseClicks);
    fresh(0); checkEnd(F15WindowFailed);
    fresh((NSInteger)UINT32_MAX + 1); checkEnd(F15WindowFailed);
    fresh(51, nil, YES); checkEnd(F15WindowFailed);
    assert(!picker.shown && picker.active);
    fresh(51, nil);
    assert(!picker.defaultConfiguration.excludedBundleIDs.count);
    [picker.observer contentSharingPickerStartDidFailWithError:failure()];
    [picker.observer contentSharingPickerStartDidFailWithError:failure()];
    checkEnd(F15WindowFailed);
    fresh();
    request();
    assert(picker.shown == 1 && picker.maximumStreamCount.intValue == 1);
    SCContentSharingPickerConfiguration *c = picker.defaultConfiguration;
    assert(c.allowedPickerModes == SCContentSharingPickerModeSingleWindow);
    assert(!c.allowsChangingSelectedContent && [c.excludedWindowIDs isEqual:@[@51]]);
    assert([c.excludedBundleIDs isEqual:@[@"test.preview"]]);
    [picker.observer contentSharingPicker:(SCContentSharingPicker *)picker didCancelForStream:nil];
    checkEnd(F15WindowCancelled);
    fresh();
    [picker.observer contentSharingPickerStartDidFailWithError:failure()];
    [source stop]; drain(); assert(!ends && !picker.active);
    fresh();
    choose(); [source stop]; drain(); assert(!ends && !stream && !picker.active);
    fresh(); filter.style = SCShareableContentStyleDisplay; choose(); checkEnd(F15WindowUnsupported);
    fresh(); filter.pointPixelScale = NAN; choose(); checkEnd(F15WindowUnsupported);
    fresh(); filter.pointPixelScale = 4.1; choose(); checkEnd(F15WindowUnsupported);
    fresh(); filter.contentRect = CGRectMake(0, 0, 720.25, 292); choose(); checkEnd(F15WindowUnsupported);
    fresh(); filter.contentRect = CGRectMake(0, 0, 2049, 292); choose(); checkEnd(F15WindowUnsupported);
    fresh(); filter.contentRect = CGRectMake(0, 0, 720, 0); choose(); checkEnd(F15WindowUnsupported);
    fresh(); rejectOutput = true; choose(); checkEnd(F15WindowFailed);
    assert(!stream.started);
    fresh(); revokeOnRegistration = true; choose(); checkEnd(F15WindowEffect);
    assert(!stream.started);
}

static void start() {
    fresh(); choose(); drain();
    assert(stream.started && stream.output && !starts && !frames && !ends);
    SCStreamConfiguration *c = stream.configuration;
    assert(c.width == 1440 && c.height == 584 && !c.scalesToFit && c.preservesAspectRatio);
    assert(c.captureResolution == SCCaptureResolutionBest && c.ignoreShadowsSingleWindow);
    assert(c.pixelFormat == kCVPixelFormatType_32BGRA && !c.capturesAudio && !c.showsCursor);
    assert(c.queueDepth == 3 && CMTimeCompare(c.minimumFrameInterval, CMTimeMake(1, 6)) == 0);
    if (@available(macOS 14.2, *)) assert(!c.includeChildWindows);
    if (@available(macOS 15.0, *)) assert(!c.captureMicrophone && !c.showMouseClicks);
}

static void readyCases() {
    // macOS validates the calling test process against Apple's real
    // requirement. It can never be the simulator or a bundled fixture.
    const pid_t selfPID = NSProcessInfo.processInfo.processIdentifier;
    assert(![F15WindowSource trustedProcess:selfPID simulator:YES]);
    assert(![F15WindowSource trustedProcess:selfPID simulator:NO]);
    assert(![F15WindowSource checkProcess:0 rule:@"anchor apple"]);
    assert(![F15WindowSource checkProcess:INT_MAX rule:@"anchor apple"]);
    assert(![F15WindowSource checkProcess:selfPID rule:@"not a requirement"]);
    fresh();
    Filter *missing = [Filter new];
    missing.style = filter.style;
    missing.pointPixelScale = filter.pointPixelScale;
    missing.contentRect = filter.contentRect;
    filter = missing;
    choose(); checkEnd(F15WindowUnsupported);
    assert(!stream);
    fresh(); filter.contentRect = CGRectMake(0,0,144,75);
    choose(); checkEnd(F15WindowUnsupported); assert(!stream);
    fresh(); filter.contentRect = CGRectMake(0,0,720,269);
    choose(); checkEnd(F15WindowUnsupported); assert(!stream);
    fresh(); duringVerification = ^{ [source stop]; };
    choose(); drain(); assert(!stream && !starts && !picker.active);
    duringVerification = nil;
    FixtureWindow *apple = [FixtureWindow new], *other = [FixtureWindow new];
    apple.bundleIdentifier = @"com.apple.CarPlaySimulator";
    apple.processID = 41;
    other.bundleIdentifier = @"test.other";
    FixtureWindow *copy = [FixtureWindow new], *empty = [FixtureWindow new];
    copy.bundleIdentifier = apple.bundleIdentifier;
    copy.processID = 42;
    for (NSArray *windows in @[@[apple], @[other], @[apple,other], @[], @[copy], @[empty]]) {
        fresh();
        NamedFilter *one = [NamedFilter new];
        one.includedWindows = windows;
        one.style = filter.style;
        one.pointPixelScale = filter.pointPixelScale;
        one.contentRect = filter.contentRect;
        filter = one;
        choose(); drain();
        if (windows.count == 1 && windows.firstObject == apple) {
            assert(source.simulatorWindow && stream.started);
        } else {
            assert(!source.simulatorWindow && !stream && ends == 1 && cause == F15WindowUnsupported);
        }
        [source stop];
        assert(!source.simulatorWindow);
    }
    for (CGSize size : {CGSizeMake(720,270),CGSizeMake(760,270),CGSizeMake(720,292)}) {
        fresh();
        NamedFilter *one = selectionFor(NO);
        one.style = filter.style;
        one.pointPixelScale = 2;
        one.contentRect = CGRectMake(0,0,size.width,size.height);
        filter = one;
        choose(); drain();
        if (size.width == 720 && size.height == 270) assert(stream.started && !source.simulatorWindow);
        else assert(!stream && ends == 1 && cause == F15WindowUnsupported);
        [source stop];
    }
    start();
    std::thread worker([] { @autoreleasepool { stream.started(nil); } });
    worker.join();
    emit(stream.output);
    assert(!starts && !frames);
    drain();
    assert(starts == 1 && !frames && !ends); // A static window still reports readiness.
    stream.started(nil); drain();
    assert(starts == 1);
    start();
    stream.started(nil);
    [source stop]; drain();
    assert(!starts && !ends && !stream.output);
    start();
    stream.started(nil);
    [stream.delegate stream:(SCStream *)stream didStopWithError:failure()];
    checkEnd(F15WindowInterrupted);
    assert(!starts && stream.stops == 1);
    start();
    id<SCStreamOutput> queued = stream.output;
    stopOnReady = true;
    stream.started(nil); drain();
    emit(queued);
    assert(starts == 1 && !frames && !ends && !stream.output && !picker.active && stream.stops == 1);
}

static void streamCases() {
    // Nothing from the error description is sent to the view. A code
    // from an unrelated domain must not match.
    const auto report = [](NSErrorDomain domain, NSInteger code, F15WindowEnd expected) {
        start(); stream.started(nil); drain();
        NSError *e = [NSError errorWithDomain:domain code:code
            userInfo:@{NSLocalizedDescriptionKey:@"arbitrary text"}];
        [stream.delegate stream:(SCStream *)stream didStopWithError:e];
        checkEnd(expected);
    };
    report(@"test", SCStreamErrorUserDeclined, F15WindowInterrupted);
    report(SCStreamErrorDomain, SCStreamErrorUserDeclined, F15WindowDeclined);
    report(SCStreamErrorDomain, SCStreamErrorUserStopped, F15WindowUserStop);
    if (@available(macOS 15.0, *))
        report(SCStreamErrorDomain, SCStreamErrorSystemStoppedStream, F15WindowSystemStop);
    for (auto code : {SCStreamErrorNoWindowList, SCStreamErrorNoDisplayList, SCStreamErrorNoCaptureSource})
        report(SCStreamErrorDomain, code, F15WindowNoSource);
    for (auto code : {SCStreamErrorFailedApplicationConnectionInvalid,
                      SCStreamErrorFailedApplicationConnectionInterrupted,
                      SCStreamErrorFailedNoMatchingApplicationContext})
        report(SCStreamErrorDomain, code, F15WindowConnection);
    report(SCStreamErrorDomain, SCStreamErrorInternalError, F15WindowInterrupted);
    start();
    emit(stream.output); assert(!frames);
    stream.started(failure()); checkEnd(F15WindowFailed); assert(!starts);
    start();
    [source stop]; assert(stream.stops == 1 && !stream.output);
    stream.started(nil); drain(); assert(stream.stops == 2 && !starts && !ends);
    start();
    stream.started(nil); drain();
    [stream.output stream:(SCStream *)[Stream new] didOutputSampleBuffer:sample ofType:SCStreamOutputTypeScreen];
    [stream.output stream:(SCStream *)stream didOutputSampleBuffer:sample ofType:SCStreamOutputTypeAudio];
    assert(!frames);
    emit(stream.output); assert(frames == 1);
    id<SCStreamOutput> old = stream.output;
    std::thread worker([] {
        @autoreleasepool { [stream.delegate stream:(SCStream *)stream didStopWithError:failure()]; }
    });
    worker.join();
    // Revocation blocks samples already queued before main-thread cleanup.
    emit(old); assert(frames == 1);
    checkEnd(F15WindowInterrupted);
    assert(!picker.active && stream.stops == 1);
    start(); stream.started(nil); drain();
    emit(old); assert(!frames);
    choose(); checkEnd(F15WindowRevoked);
    start(); choose((SCStream *)stream); checkEnd(F15WindowRevoked);
    start(); [stream.delegate outputVideoEffectDidStartForStream:(SCStream *)stream];
    checkEnd(F15WindowEffect);
    if (@available(macOS 15.2, *)) {
        start(); [stream.delegate streamDidBecomeInactive:(SCStream *)stream];
        checkEnd(F15WindowInactive);
    }
    start(); stream.started(nil); drain();
    stopOnFrame = true;
    emit(stream.output);
    assert(frames == 1 && !ends && !stream.output && !picker.active);
    __weak Stream *retiredStream;
    __weak id retiredObserver;
    @autoreleasepool {
        start(); stream.started(nil); drain();
        retiredStream = stream;
        retiredObserver = picker.observer;
        source = nil;
        assert(!stream.output && !picker.active && !picker.observer && stream.stops == 1);
        stream = nil;
    }
    assert(!retiredStream && !retiredObserver);
}

int main() {
    @autoreleasepool {
        CVPixelBufferRef pixels;
        CMVideoFormatDescriptionRef format;
        CMSampleTimingInfo timing = { CMTimeMake(1, 6), kCMTimeZero, kCMTimeInvalid };
        assert(CVPixelBufferCreate(nullptr, 2, 2, kCVPixelFormatType_32BGRA,
                                   nullptr, &pixels) == kCVReturnSuccess);
        assert(!CMVideoFormatDescriptionCreateForImageBuffer(nullptr, pixels, &format));
        assert(!CMSampleBufferCreateReadyWithImageBuffer(nullptr, pixels, format, &timing, &sample));
        pickerCases();
        readyCases();
        streamCases();
        CFRelease(sample);
        CFRelease(format);
        CVPixelBufferRelease(pixels);
        puts("Window source passed. Single-window limits, native sizes, readiness, stop and late callbacks.");
    }
}
