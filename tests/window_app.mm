// An off-screen AppKit window and synthetic buffers. No picker, no capture.
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <mach/mach_time.h>
#include <cassert>
#include <cstdio>
#define main F15TestMain
#import "../tools/window.mm"
#undef main
#include "window_drawing.hpp"
#include "window_doubles.hpp"

@interface TestApp : NSApplication
@end
@implementation TestApp
- (void)run { /* Never start the live event loop. */ }
@end

@interface TestController : F15ReviewController
@end
@implementation TestController
- (void)showWindow:(id)sender { /* Keep the application off-screen. */ }
@end

static uint64_t now = 100000;
static uint64_t clockNow() { return now; }
static F15WindowReady ready;
static F15WindowFrame receive;
static F15WindowEnded ended;
static bool attached;

// Only the macOS picker and stream services are substituted for the full loop.
@interface PickerSource : F15WindowSource
@end
@implementation PickerSource
+ (instancetype)new {
    return [[self alloc] initWithPickerClass:Picker.class streamClass:Stream.class bundle:@"test.f15-review"];
}
- (void)pickExcludingWindow:(NSInteger)number ready:(F15WindowReady)start frame:(F15WindowFrame)frame
                     ended:(F15WindowEnded)end {
    // An offscreen NSWindow may not have a WindowServer number.
    [super pickExcludingWindow:number > 0 ? number : 51 ready:start frame:frame ended:end];
}
@end

@interface TestSource : F15WindowSource
@end
@implementation TestSource
- (void)pickExcludingWindow:(NSInteger)number ready:(F15WindowReady)start frame:(F15WindowFrame)frame ended:(F15WindowEnded)end {
    assert(!attached);
    attached = true;
    ready = [start copy];
    receive = [frame copy];
    ended = [end copy];
}
- (void)stop { attached = false; }
@end

namespace {
void snapshot(NSView *view, NSString *name) {
    // A caller can request a rendering of our generated UI only. Never
    // save an actual window or receive a capture permission in this test.
    [view layoutSubtreeIfNeeded];
    NSBitmapImageRep *image = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:image];
    assert(image.pixelsWide >= 844 && image.pixelsHigh >= 602);
    if (getenv("F15_EXAMPLE_IMAGES")) {
        NSData *bytes = [image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        assert([bytes writeToFile:[name stringByAppendingPathExtension:@"png"]
                          options:NSDataWritingWithoutOverwriting error:nil]);
    }
}

void input(uint32_t w, uint32_t h, NSInteger status, uint32_t x = 0, uint32_t y = 0,
           bool card = true, F15WindowFrame deliver = receive, uint64_t captured = now,
           const uint8_t *drawing = nullptr, CGFloat scale = 2) {
    const size_t stride = w*4 + 56;
    std::vector<uint8_t> pixels(stride*h, 0x80);
    if (drawing) {
        assert(w == 1440 && h == 540);
        for (size_t i = 0; i < h; ++i)
            std::memcpy(&pixels[i*stride], drawing+i*5760, 5760);
    } else if (card && x+1440 <= w && y+540 <= h) {
        f15card_test::Banner frame;
        for (size_t i = 0; i < 540; ++i)
            std::memcpy(&pixels[(i+y)*stride+4*x], frame.data()+i*5760, 5760);
    }
    CVPixelBufferRef pb;
    CMVideoFormatDescriptionRef desc;
    CMSampleBufferRef sample;
    assert(!CVPixelBufferCreateWithBytes(nullptr, w, h, kCVPixelFormatType_32BGRA, pixels.data(),
                                        stride, nullptr, nullptr, nullptr, &pb));
    assert(!CMVideoFormatDescriptionCreateForImageBuffer(nullptr, pb, &desc));
    CMSampleTimingInfo timing = {kCMTimeInvalid, CMTimeMake(1, 1000), kCMTimeInvalid};
    assert(!CMSampleBufferCreateReadyWithImageBuffer(nullptr, pb, desc, &timing, &sample));
    CFArrayRef a = CMSampleBufferGetSampleAttachmentsArray(sample, true);
    NSMutableDictionary *meta = (__bridge NSMutableDictionary *)CFArrayGetValueAtIndex(a, 0);
    meta[SCStreamFrameInfoStatus] = @(status);
    meta[SCStreamFrameInfoContentRect] = CFBridgingRelease(
        CGRectCreateDictionaryRepresentation(CGRectMake(0,0,w/scale,h/scale)));
    meta[SCStreamFrameInfoContentScale] = @1;
    meta[SCStreamFrameInfoScaleFactor] = @(scale);
    mach_timebase_info_data_t base;
    assert(!mach_timebase_info(&base));
    meta[SCStreamFrameInfoDisplayTime] = @((captured*1000000ULL*base.denom + base.numer-1) / base.numer);
    deliver(sample);
    CFRelease(sample);
    CFRelease(desc);
    CFRelease(pb);
}

NSNotification *notice() { return [NSNotification notificationWithName:@"Generated" object:nil]; }

void exercise(TestController *app) {
    F15ReviewPanel *p = app.panel;
    assert(!attached && p.choose.enabled && !p.stop.enabled && !p.picture.image);
    assert([app applicationShouldTerminateAfterLastWindowClosed:NSApp]);
    snapshot(p, @"Start");
    assert(p.example.action == @selector(example:) && p.apply.action == @selector(apply:));
    assert(p.stop.action == @selector(stop:) && p.choose.action == @selector(choose:));
    assert([NSApp sendAction:p.example.action to:p.example.target from:p.example]);
    assert(!p.picture.image && [p.counter.stringValue isEqual:@"1 of 2"]);
    assert(!attached && !p.choose.enabled && p.stop.enabled);
    [app tick:nil];
    // Delayed text notifications must not interrupt another session.
    [app apply:nil];
    [app controlTextDidChange:notice()];
    assert([p.counter.stringValue isEqual:@"1 of 2"]);
    now += 500;
    [app tick:nil];
    assert(p.picture.image && [p.heading.stringValue isEqual:@"Right  ·  100 m"]);
    assert([p.layout.stringValue isEqual:@"Full screen"]);
    snapshot(p, @"Right");
    for (int i = 0; i < 3; i++) {
        now += 500;
        [app tick:nil];
    }
    now += 1199;
    [app tick:nil];
    assert(p.picture.image);
    ++now;
    [app tick:nil];
    assert(!p.picture.image && [p.heading.stringValue isEqual:@"Preview expired"]);
    snapshot(p, @"Expired");
    now += 800;
    [app tick:nil];
    now += 500;
    [app tick:nil];
    assert(p.picture.image && [p.heading.stringValue isEqual:@"Left  ·  100 m"]);
    assert([p.layout.stringValue isEqual:@"Dashboard"]);
    snapshot(p, @"Left");
    for (int i = 0; i < 3; i++) {
        now += 500;
        [app tick:nil];
    }
    now += 2000;
    [app tick:nil];
    assert(!p.picture.image && [p.heading.stringValue isEqual:@"Example complete"] && !attached);
    snapshot(p, @"Totals");
    assert(p.counts[0].integerValue == 10 && p.counts[1].integerValue == 4 &&
           p.counts[2].integerValue == 4 && p.counts[3].integerValue == 2);
    const uint64_t goodTime = now;
    now = 0;
    [app example:nil];
    assert([p.heading.stringValue isEqual:@"Clock unavailable"] && !p.stop.enabled);
    now = goodTime;
    for (auto reason : {F15WindowCancelled,F15WindowFailed,F15WindowRevoked,F15WindowUnsupported}) {
        [app choose:nil];
        assert(attached);
        ended(reason);
        assert(!attached && !p.picture.image && p.choose.enabled);
    }
    F15WindowReady staleStart = ready;
    F15WindowFrame stale = receive;
    F15WindowEnded oldEnd = ended;
    [app choose:nil];
    staleStart(1440,540,2);
    input(1440,540,SCFrameStatusComplete,0,0,false,stale);
    oldEnd(F15WindowFailed);
    assert(attached);
    ready(900,540,2);
    assert(!attached && [p.heading.stringValue isEqual:@"Window too small"]);
    [app choose:nil];
    ready(1440,1100,2);
    assert(attached && !p.picture.image && p.apply.enabled);
    snapshot(p, @"Tall");
    [app tick:nil];
    [app stop:nil];
    [app choose:nil];
    ready(1600,600,2);
    input(1600,600,SCFrameStatusStarted);
    input(1600,600,SCFrameStatusComplete,80,60);
    assert(!p.picture.image && p.apply.enabled && [p.counter.stringValue isEqual:@"0 of 2"]);
    for (NSString *bad in @[@"",@"23456",@"-1",@"2.0",@"5A",@"161"]) {
        p.left.stringValue = bad;
        [app apply:nil];
        assert([p.heading.stringValue isEqual:@"Area outside window"]);
    }
    p.left.stringValue = @"80";
    p.top.stringValue = @"a";
    [app apply:nil];
    assert([p.heading.stringValue isEqual:@"Area outside window"]);
    p.top.stringValue = @"60";
    [app apply:nil];
    input(1600,600,SCFrameStatusComplete,80,60); // queued before Apply
    assert([p.counter.stringValue isEqual:@"0 of 2"]);
    now += 150;
    input(1600,600,SCFrameStatusComplete,80,60);
    input(1600,600,SCFrameStatusComplete,80,60);
    assert(!p.picture.image && [p.counter.stringValue isEqual:@"1 of 2"]);
    now += 150;
    input(1600,600,SCFrameStatusComplete,80,60);
    assert(p.picture.image);
    snapshot(p, @"Crop");
    [app controlTextDidChange:notice()];
    assert(!p.picture.image && [p.heading.stringValue isEqual:@"Area changed"]);
    input(1600,600,SCFrameStatusComplete,80,60);
    assert([p.counter.stringValue isEqual:@"0 of 2"]);
    [app apply:nil];
    input(1600,600,SCFrameStatusStarted);
    now += 150;
    input(1600,600,SCFrameStatusComplete,80,60);
    now += 150;
    input(1600,600,SCFrameStatusComplete,80,60);
    assert(p.picture.image);
    now += 1200;
    input(1600,600,SCFrameStatusIdle);
    assert(!p.picture.image);
    input(1600,604,SCFrameStatusComplete,80,60);
    assert(!attached && [p.heading.stringValue isEqual:@"Window size changed"]);
    [app choose:nil];
    ready(1440,540,2);
    assert([p.heading.stringValue isEqual:@"Waiting for pictures"] && !p.apply.enabled);
    assert(!p.counts[0].integerValue);
    now += 100;
    input(1440,540,SCFrameStatusComplete,0,0,false);
    assert(!p.apply.enabled && [p.heading.stringValue isEqual:@"No clear turn"]);
    now += 200;
    input(1440,540,SCFrameStatusComplete);
    now += 200;
    input(1440,540,SCFrameStatusComplete);
    assert(p.picture.image && !p.apply.enabled);
    assert(p.counts[0].integerValue == 3 && p.counts[1].integerValue == 1);
    input(1440,540,SCFrameStatusComplete);
    assert(p.counts[0].integerValue == 3 && p.counts[1].integerValue == 1);
    input(1440,540,SCFrameStatusStarted);
    input(1440,540,SCFrameStatusComplete,0,0,true,receive,now-200);
    input(1440,540,SCFrameStatusComplete);
    assert(!p.picture.image && [p.counter.stringValue isEqual:@"0 of 2"]);
    now += 200;
    input(1440,540,SCFrameStatusComplete);
    assert(!p.picture.image && [p.counter.stringValue isEqual:@"1 of 2"]);
    now += 200;
    input(1440,540,SCFrameStatusComplete);
    assert(p.picture.image && p.counts[0].integerValue == 5 && p.counts[1].integerValue == 2);
    input(1440,540,SCFrameStatusSuspended);
    assert(!attached && !p.picture.image);
    [app choose:nil];
    ready(1440,540,2);
    input(1440,540,999);
    assert(!attached && [p.heading.stringValue isEqual:@"Picture unavailable"]);
    [app choose:nil];
    ready(1440,540,2);
    now += 100;
    input(1440,540,SCFrameStatusComplete);
    --now; // A regressing clock must revoke the session before the next image.
    input(1440,540,SCFrameStatusComplete);
    assert(!attached && !p.picture.image && [p.heading.stringValue isEqual:@"Review stopped"]);
    ++now;
    [app choose:nil];
    ready(1440,540,2);
    input(1440,540,SCFrameStatusComplete,0,0,true,receive,now+1);
    assert(!attached && !p.picture.image && !p.counts[0].integerValue);
    for (auto state : {F15_VISUAL_STALE,F15_VISUAL_INVALID,F15_VISUAL_ERROR}) {
        [app choose:nil];
        f15_visual_result result = {};
        result.status = state;
        [app display:result];
        assert(!p.picture.image && attached == (state == F15_VISUAL_STALE));
    }
    [app choose:nil];
    [app windowWillMiniaturize:notice()];
    assert(!attached);
    [app choose:nil];
    [app applicationWillHide:notice()];
    assert(!attached);
    [app choose:nil];
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceWillSleepNotification object:nil];
    assert(!attached);
    [app choose:nil];
    [app windowWillClose:notice()];
    assert(!attached);
    [app applicationWillTerminate:notice()];
}
// Keep real rendering, selection lifecycle, Apple sample objects, decoding,
// matching, timers and UI in one test. Only the system input is a substitute.
void loopback(CGFloat scale) {
    picker = [Picker new];
    filter = [Filter new];
    filter.contentRect = CGRectMake(0,0,1440/scale,540/scale);
    filter.pointPixelScale = scale;
    filter.style = SCShareableContentStyleWindow;
    FixtureTestController *drawing = [FixtureTestController new];
    [drawing applicationDidFinishLaunching:notice()];
    assert(drawing.window.canBecomeKeyWindow && drawing.window.canBecomeMainWindow);
    assert([drawing applicationShouldTerminateAfterLastWindowClosed:NSApp]);
    assert(drawing.timer.valid);
    // Keep virtual time deterministic during main queue dispatch.
    drawing.timer.fireDate = NSDate.distantFuture;
    [drawing windowDidChangeBackingProperties:notice()];
    [drawing resizeForScale:scale];
    TestController *app = [[TestController alloc] initWithClock:clockNow sourceClass:PickerSource.class];
    assert(!drawing.window.visible && !app.window.visible);
    F15ReviewPanel *p = app.panel;
    assert([NSApp sendAction:p.choose.action to:p.choose.target from:p.choose]);
    assert(picker.active && picker.shown == 1 && picker.observer);
    choose();
    drain();
    assert(stream.started && stream.configuration.width == 1440 && stream.configuration.height == 540);
    stream.started(nil);
    drain();
    assert([p.heading.stringValue isEqual:@"Waiting for pictures"]);
    F15WindowFrame present = ^(CMSampleBufferRef picture) {
        [stream.output stream:(SCStream *)stream didOutputSampleBuffer:picture ofType:SCStreamOutputTypeScreen];
    };
    for (unsigned i = 0; i < 50; i++) @autoreleasepool {
        now += 250;
        const Pixels raw = draw(drawing.panel,scale);
        input(1440,540,SCFrameStatusComplete,0,0,false,present,now,raw.data(),scale);
        const unsigned phase = (i / 12) % 4;
        if (phase % 2 || !(i % 12)) {
            assert(!p.picture.image);
        } else {
            assert(p.picture.image && [p.layout.stringValue isEqual:(phase ? @"Dashboard" : @"Full screen")]);
            assert([p.heading.stringValue isEqual:(phase ? @"Left  ·  100 m" : @"Right  ·  100 m")]);
        }
        [drawing advance:nil];
    }
    assert(p.counts[0].integerValue == 50 && p.counts[1].integerValue == 12 &&
           p.counts[2].integerValue == 11 && !p.counts[3].integerValue);
    assert(p.picture.image && !drawing.window.visible && !app.window.visible);
    if (scale == 1) {
        [stream.delegate stream:(SCStream *)stream didStopWithError:[NSError errorWithDomain:@"test" code:1 userInfo:nil]];
        drain();
        assert([p.heading.stringValue isEqual:@"Sharing ended"]);
    } else {
        assert([NSApp sendAction:p.stop.action to:p.stop.target from:p.stop]);
        assert([p.heading.stringValue isEqual:@"Review stopped"]);
    }
    assert(!p.picture.image && !picker.active && !stream.output && !picker.observer);
    [app close];
    assert([NSApp sendAction:drawing.exitButton.action to:drawing.exitButton.target from:drawing.exitButton]);
    assert(!drawing.timer.valid && !drawing.window.visible);
    picker = nil;
    filter = nil;
    stream = nil;
}
} // namespace

int main() {
    @autoreleasepool {
        [TestApp sharedApplication];
        assert([NSApp isKindOfClass:TestApp.class]);
        assert(!F15TestMain());
        assert(!F15FixtureMain());
        @autoreleasepool {
            TestController *app = [[TestController alloc] initWithClock:clockNow sourceClass:TestSource.class];
            [app applicationDidFinishLaunching:notice()];
            exercise(app);
            [app close];
        }
        // The source may have queued a final callback before the UI went away.
        ready(1440,540,2);
        input(1440,540,999);
        ended(F15WindowFailed);
        assert(!attached);
        loopback(1);
        loopback(2);
    }
    std::puts("Window review app passed. 100 companion pictures through both apps, crop, handback and expiry.");
}
