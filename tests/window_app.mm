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
#include "idle_map.hpp"
static bool simulator, badReading;

@interface TestApp : NSApplication
@end
@implementation TestApp
- (void)run { /* Never start the live event loop. */ }
@end

@interface TestController : F15ReviewController
@end
@implementation TestController
- (f15standard::Reading)standardReading {
    if (badReading) throw 1;
    return [super standardReading];
}
- (void)showWindow:(id)sender { /* Keep the application off-screen. */ }
@end

static uint64_t now = 100000;
static uint64_t nextRefresh;
static unsigned beforeRefresh;
static uint64_t clockNow() {
    const auto value = now;
    if (beforeRefresh) --beforeRefresh;
    else if (nextRefresh) {
        now = nextRefresh;
        nextRefresh = 0;
    }
    return value;
}
static F15WindowReady ready;
static F15WindowFrame receive;
static F15WindowEnded ended;
static bool attached;

// Only the macOS picker and stream services are substituted for the full loop.
@interface PickerSource : TestOwnerSource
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
- (BOOL)simulatorWindow { return simulator; }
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

enum class IdleControls { none, full, homeFocus, searchFocus, dashboard, compact };

void input(uint32_t w, uint32_t h, NSInteger status, uint32_t x = 0, uint32_t y = 0,
           bool card = true, F15WindowFrame deliver = receive, uint64_t captured = now,
           const uint8_t *drawing = nullptr, CGFloat scale = 2, IdleControls idle = IdleControls::none) {
    const size_t stride = w*4 + 56;
    std::vector<uint8_t> pixels(stride*h, 0x80);
    if (drawing && w == 1520) {
        assert(h == 1416);
        for (size_t i = 0; i < 656; ++i)
            std::memcpy(&pixels[(124+i)*stride+80], drawing+i*832*4, 832*4);
        for (auto b : {f15standard::primary, f15standard::distance})
            for (int j = b.y; j < b.y + b.h; ++j)
                std::memcpy(&pixels[(204+j)*stride+4*(668+b.x)], drawing+((656+j)*832+b.x)*4, b.w*4);
    } else if (drawing) {
        assert(w == 1440 && h == 540);
        for (size_t i = 0; i < h; ++i)
            std::memcpy(&pixels[i*stride], drawing+i*5760, 5760);
    } else if (card && x+1440 <= w && y+540 <= h) {
        f15card_test::Banner frame;
        for (size_t i = 0; i < 540; ++i)
            std::memcpy(&pixels[(i+y)*stride+4*x], frame.data()+i*5760, 5760);
    }
    if (idle != IdleControls::none) {
        assert(w == 1520 && h == 1416);
        idle_test::Canvas c{pixels.data(),stride,true};
        if (idle == IdleControls::dashboard || idle == IdleControls::compact) {
            c.glass(974,idle == IdleControls::compact ? 271 : 346,30,true);
            c.position();
        } else {
            for (int j=540; j<860; ++j)
                std::memset(c.data+j*c.stride+1340*4,228,160*4);
            c.house();
            c.glass(1420,779,26);
            if (idle == IdleControls::homeFocus) c.focus(629);
            if (idle == IdleControls::searchFocus) c.focus(782);
        }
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

void standardController(TestController *app) {
    auto p = app.panel;
    simulator = true;
    const auto select = [&] {
        [app choose:nil];
        ready(1520,1416,2);
        assert(!p.standard.hidden && p.example.hidden && !p.apply.enabled && !p.manual.hidden);
        assert(!p.units.hidden && p.units.selectedSegment==-1 && !p.standard.enabled && !p.manual.enabled);
        [app testStandard:nil];
        [app manual:nil];
        assert(!p.standard.hidden && !p.standard.enabled);
        p.units.selectedSegment=0;
        assert([NSApp sendAction:p.units.action to:p.units.target from:p.units]);
        assert(p.standard.enabled);
        assert([p.appearanceStatus.stringValue isEqual:@"Day / night"]);
    };
    [app testStandard:nil]; // A hidden action cannot change review mode.
    [app manual:nil];
    // Permission may be pending without a single stream callback. A
    // late notification must not unlock an expired or replacement test.
    const auto originalClock = now;
    now = 0; [app choose:nil]; now = originalClock;
    assert(!attached && [p.heading.stringValue isEqual:@"Clock unavailable"]);
    [app choose:nil]; now += 119999; [app tick:nil];
    assert(attached && !p.picture.image && [p.heading.stringValue isEqual:@"Choose one window"]);
    F15WindowReady oldReady = ready;
    ++now; [app tick:nil];
    assert(!attached && p.results.hidden && [p.heading.stringValue isEqual:@"No window received"]);
    [app choose:nil];
    oldReady(1520,1416,2);
    assert(attached && p.units.hidden && !p.counts[0].integerValue);
    now += 120000; ready(1520,1416,2);
    assert(!attached && [p.heading.stringValue isEqual:@"No window received"]);
    [app choose:nil]; --now; [app tick:nil]; ++now;
    assert(!attached && [p.heading.stringValue isEqual:@"No window received"]);
    [app choose:nil]; now += 119999; ready(1520,1416,2);
    ++now; [app tick:nil];
    assert(attached && !p.units.hidden);
    [app stop:nil];
    for (auto spec : {f15_window_spec{1521,1416,2,0,0}, {1520,1415,2,0,0}, {1520,1416,1,0,0}}) {
        [app choose:nil];ready(spec.width,spec.height,spec.scale);
        assert(!p.standard.hidden && [p.standard.title isEqual:@"Use these units"]);
        assert(p.manual.hidden && !p.units.hidden && !p.apply.enabled);
        [app stop:nil];
    }
    // Both an original window and a manual crop must ask before reading
    // simulator pixels. A completely lost i in mi could look exactly like m.
    for (bool cropped : {false,true}) for (bool metric : {false,true}) {
        const unsigned w = cropped ? 1600 : 1440, h = cropped ? 600 : 540;
        const unsigned x = cropped ? 80 : 0, y = cropped ? 60 : 0;
        auto picture = [&](unsigned elapsed) {
            now += elapsed;
            input(w,h,SCFrameStatusComplete,x,y);
        };
        [app choose:nil];
        ready(w,h,2);
        assert(!p.standard.enabled && !p.apply.enabled && p.units.selectedSegment==-1);
        if (metric && !cropped) snapshot(p,@"NativeUnits");
        [app testStandard:nil];
        [app apply:nil];
        picture(200);picture(200);
        assert(!p.counts[0].integerValue && !p.picture.image && !p.units.hidden);
        p.units.selectedSegment=metric ? 0 : 1;
        [app confirmUnits:nil];
        assert([NSApp sendAction:p.standard.action to:p.standard.target from:p.standard]);
        assert(p.units.hidden && p.apply.enabled==cropped);
        if (cropped) {
            picture(120);
            assert(!p.counts[0].integerValue && !p.picture.image);
            p.left.stringValue=@"80";p.top.stringValue=@"60";
            [app apply:nil];
        }
        picture(0);
        assert(!p.counts[0].integerValue);
        picture(200);
        assert(!p.picture.image);
        picture(200);
        assert(p.counts[0].integerValue==2);
        assert((p.picture.image!=nil)==metric && p.counts[1].integerValue==metric);
        if (!metric) assert([p.heading.stringValue isEqual:@"Check Waze units"]);
        input(w,h,SCFrameStatusStarted);
        picture(250);picture(200);
        assert((p.picture.image!=nil)==metric && p.counts[1].integerValue==2*metric);
        now += 1200;
        [app tick:nil];
        assert(!p.picture.image && p.counts[4].integerValue==metric);
        input(w,h,SCFrameStatusComplete,x,y,true,receive,now-1200);
        assert(p.counts[0].integerValue==4 && p.counts[4].integerValue==metric);
        [app stop:nil];
        assert(!p.results.hidden);
        [app readings:nil];
        auto native = (F15ResultsPanel *)app.window.contentView;
        assert([native.summary.stringValue containsString:@"4 checked"]);
        assert([native.summary.stringValue containsString:metric ? @"2 matches" : @"0 matches"]);
        assert([native.footnote.stringValue containsString:metric ? @"Unit conflicts 0" : @"Unit conflicts 4"]);
        assert([native.footnote.stringValue containsString:@"Start notices 1"]);
        assert([native.rows[0][3].stringValue isEqual:@"—"]);
        if (metric) {
            assert([native.rows[1][4].stringValue containsString:@"100 m"]);
            [app compare:native.compare];
            auto choice = native.ratings[1];
            assert([choice selectItemWithTag:f15results::Wrong]);
            [app mark:choice];
            assert([native.summary.stringValue containsString:@"1 wrong"]);
            [app compare:native.compare];
        }
        [app back:nil];
        [app forget:nil];
        assert(p.results.hidden && !p.counts[0].integerValue);
    }
    [app choose:nil];
    ready(1440,540,2);
    p.units.selectedSegment=0;
    [app testStandard:nil];
    now+=100;
    input(1440,540,SCFrameStatusComplete);
    [app stop:nil];
    [app readings:nil];
    auto single = (F15ResultsPanel *)app.window.contentView;
    assert([single.page.stringValue hasSuffix:@"1 group"]);
    [app back:nil];
    // A native review has the same 30 s boundary as Standard. Neither
    // restart notices nor a stalled callback can extend it.
    const auto nativeReview = [&] {
        [app choose:nil];
        ready(1440,540,2);
        p.units.selectedSegment=0;
        [app testStandard:nil];
        assert(attached && !p.apply.enabled);
    };
    nativeReview();
    now += 100;
    input(1440,540,SCFrameStatusComplete);
    now += 200;
    beforeRefresh=1; nextRefresh=now+1200;
    input(1440,540,SCFrameStatusComplete);
    assert(!p.picture.image && !p.counts[1].integerValue && p.counts[4].integerValue==1);
    now += 28499;
    input(1440,540,SCFrameStatusStarted);
    [app tick:nil];
    assert(attached);
    ++now;
    [app tick:nil];
    assert(!attached && [p.heading.stringValue containsString:@"finished"]);
    [app readings:nil];
    auto late = (F15ResultsPanel *)app.window.contentView;
    assert([late.summary.stringValue containsString:@"2 checked"]);
    assert([late.summary.stringValue containsString:@"0 matches"]);
    assert([late.summary.stringValue containsString:@"1 expiry"]);
    [app back:nil];
    nativeReview();
    now+=29999;
    beforeRefresh=1;nextRefresh=now+1;
    input(1440,540,SCFrameStatusComplete);
    assert(!attached && !p.counts[0].integerValue && p.results.hidden);
    nativeReview();
    now+=30000;
    input(1440,540,SCFrameStatusComplete);
    assert(!attached && p.results.hidden);
    nativeReview();
    --now;
    [app tick:nil];
    assert(!attached && [p.heading.stringValue isEqual:@"Clock unavailable"]);
    ++now;
    // Refuse to start a timed review without an initial clock in both
    // exact-pixel and adjustable-area paths.
    for (unsigned w : {1440u, 1500u}) {
        [app choose:nil];
        ready(w,540,2);
        p.units.selectedSegment=0;
        const auto saved = now;
        now = 0;
        [app testStandard:nil];
        if (w != 1440) [app apply:nil];
        now = saved;
        assert(!attached && [p.heading.stringValue isEqual:@"Clock unavailable"]);
        assert(!p.counts[0].integerValue && p.results.hidden);
    }
    select();
    assert([NSApp sendAction:p.manual.action to:p.manual.target from:p.manual]);
    assert(p.apply.enabled && p.standard.hidden && p.manual.hidden && !p.left.integerValue && !p.top.integerValue);
    [app stop:nil];
    select();
    snapshot(p,@"StandardStart");
    assert([NSApp sendAction:p.standard.action to:p.standard.target from:p.standard]);
    assert(p.standard.hidden && !p.apply.enabled && p.stop.enabled);
    static uint8_t drawingPixels[f15standard::bytes];
    standard_drawing::Drawing picture{drawingPixels};
    auto push = [&](uint64_t gap=170) {
        now += gap;
        input(1520,1416,SCFrameStatusComplete,0,0,false,receive,now,picture.v);
    };
    push(0);assert(!p.counts[0].integerValue); // Before the opt-in boundary.
    push();assert(!p.picture.image);
    std::memset(picture.v,212,sizeof picture.v);
    picture.make(1,501,348);
    push();push();
    assert(p.picture.image && [p.layout.stringValue isEqual:@"Dashboard map"]);
    assert([p.appearanceStatus.stringValue isEqual:@"Light map"]);
    snapshot(p,@"Dashboard");
    picture.mapBackground(true);
    picture.make(1,501,348,0,true);
    push();
    assert(p.picture.image && [p.appearanceStatus.stringValue isEqual:@"Dark map"]);
    snapshot(p,@"NightDashboard");
    now += 1200;
    [app tick:nil];
    assert([p.layout.stringValue isEqual:@"History only"]);
    snapshot(p,@"MapHistory");
    std::memset(picture.v,0,sizeof picture.v);
    const auto turn = [&](bool right, bool then, int shift) {
        std::memset(picture.v,0,sizeof picture.v);
        picture.line(right,false,0,0,0,shift);
        if(then)picture.line(!right,true,0,0,0,shift);
        f15card_test::Banner b;
        for(int y=40;y<100;++y)for(int x=226;x<430;++x)
            picture.set(x+136,y+40+shift,b.data()[4*(1440*y+x)]);
        push();push();
        assert([p.layout.stringValue isEqual:@"Full screen"]);
        assert([p.heading.stringValue containsString:@"100 m"]);
    };
    turn(true,true,0);
    picture.mapBackground(false);
    push();
    assert([p.appearanceStatus.stringValue isEqual:@"Light map"]);
    assert([p.note.stringValue containsString:@"Left"]);
    snapshot(p,@"StandardCard");
    picture.tint(32,224);
    picture.mapBackground(true);
    push();
    assert([p.appearanceStatus.stringValue isEqual:@"Dark map"] && [p.heading.stringValue containsString:@"100 m"]);
    snapshot(p,@"NightCard");
    std::memset(picture.v,0,sizeof picture.v);
    picture.mapBackground(true);
    picture.make(1,501,348,0,true);
    push();push();
    assert(p.picture.image && [p.appearanceStatus.stringValue isEqual:@"Dark map"]);
    assert([p.note.stringValue containsString:@"Dashboard"] && ![p.heading.stringValue containsString:@"100"]);
    snapshot(p,@"NightHistory");
    std::memset(picture.v,212,sizeof picture.v);
    picture.make(1,501,348);
    push();push();
    assert(p.picture.image && [p.note.stringValue containsString:@"Dashboard"]);
    assert(![p.heading.stringValue containsString:@"100"]);
    snapshot(p,@"DashboardHistory");
    std::memset(picture.v,0,sizeof picture.v);
    push();
    now += 5000;[app tick:nil];
    assert(p.picture.image && [p.picture.accessibilityLabel containsString:@"5 s ago"]);
    assert(![p.note.stringValue containsString:@"Left"]);
    assert([p.appearanceStatus.stringValue isEqual:@"Day / night"]);
    snapshot(p,@"TurnHistory");
    turn(false,true,154);
    assert([p.note.stringValue containsString:@"Right"]);
    turn(false,false,0);
    assert(![p.note.stringValue containsString:@"Right"]);
    std::memset(picture.v,0,sizeof picture.v);
    push();
    assert([p.heading.stringValue containsString:@"Left"]);
    snapshot(p,@"LeftHistory");
    const NSInteger dashboardCards = p.counts[2].integerValue;
    for (bool right : {true,false}) {
        std::memset(picture.v,0,sizeof picture.v);
        picture.returnTurn(right);
        f15card_test::Banner b;
        for (int y=40;y<100;++y) for (int x=226;x<430;++x)
            picture.set(x+136,y+40,b.data()[4*(1440*y+x)]);
        picture.toWidget();
        picture.tint(50,232);
        picture.mapBackground(true);
        picture.make(1,501,348,3,true);
        push();assert(!p.picture.image);
        push();
        assert([p.layout.stringValue isEqual:@"Dashboard"]);
        assert([p.heading.stringValue isEqual:(right ? @"U-turn right  ·  100 m" : @"U-turn left  ·  100 m")]);
        snapshot(p,right ? @"RightReturn" : @"LeftReturn");
        std::memset(picture.v,0,sizeof picture.v);
        push();
        assert([p.heading.stringValue isEqual:(right ? @"Last seen  ·  U-turn right" : @"Last seen  ·  U-turn left")]);
        assert(![p.picture.accessibilityLabel containsString:@"100"]);
        snapshot(p,right ? @"RightReturnHistory" : @"LeftReturnHistory");
    }
    assert(p.counts[2].integerValue == dashboardCards+2);
    input(1520,1416,SCFrameStatusStarted);
    assert(!p.picture.image);
    now += 30000;[app tick:nil];
    assert(!attached && [p.heading.stringValue containsString:@"finished"]);
    assert(!p.picture.image && p.standard.hidden && !p.example.hidden);
    snapshot(p,@"StandardEnd");
    assert(!p.results.hidden && !p.forget.hidden);
    [app readings:nil];
    auto history = (F15ResultsPanel *)app.window.contentView;
    assert([history.footnote.stringValue containsString:@"Start notices 1"]);
    assert(history.summary.stringValue.integerValue == p.counts[0].integerValue);
    [app back:nil];
    [app forget:nil];
    assert(p.results.hidden && p.forget.hidden && !p.counts[0].integerValue);
    [app readings:nil];
    assert(app.window.contentView == p);
    select();
    assert(!p.units.hidden && p.units.selectedSegment==0);
    p.units.selectedSegment=1;
    [app testStandard:nil];
    assert(p.units.hidden);
    std::memset(picture.v,0,sizeof picture.v);
    picture.example(4000);
    push();push(0);push();
    assert([p.heading.stringValue isEqual:@"Check Waze units"]);
    assert(!p.picture.image && !p.counts[1].integerValue && !p.counts[2].integerValue);
    [app stop:nil];
    [app readings:nil];
    history = (F15ResultsPanel *)app.window.contentView;
    assert([history.footnote.stringValue containsString:@"ft / yd / mi"]);
    assert([history.footnote.stringValue containsString:@"Unit conflicts 2"]);
    assert([history.rows[0][2].stringValue isEqual:@"Units differ"]);
    [app back:nil];
    select();
    assert(!p.units.hidden && p.units.selectedSegment==0);
    [app stop:nil];
    // A real Stop in Waze can leave idle controls over an old card.
    // Unlike an app switch this wipes history without stopping sharing.
    for (auto idle : {IdleControls::full, IdleControls::homeFocus, IdleControls::searchFocus,
                      IdleControls::dashboard, IdleControls::compact}) {
        select(); [app testStandard:nil];
        picture.example(4000);
        push(); push();
        assert(p.picture.image && [p.layout.stringValue isEqual:@"Full screen"]);
        now += 170;
        input(1520,1416,SCFrameStatusComplete,0,0,false,receive,now,picture.v,2,idle);
        assert(attached && !p.picture.image && [p.heading.stringValue isEqual:@"Turn cleared"]);
        assert([p.picture.accessibilityLabel isEqual:@"Blank windshield preview"]);
        assert([p.counter.stringValue isEqual:@"0 of 2"]);
        if (idle == IdleControls::full) snapshot(p,@"IdleMap");
        now += 1800; [app tick:nil];
        assert(!p.picture.image && !p.counts[4].integerValue);
        push(); assert(!p.picture.image && [p.counter.stringValue isEqual:@"1 of 2"]);
        push(); assert(p.picture.image);
        [app stop:nil];
    }
    [app readings:nil];
    history = (F15ResultsPanel *)app.window.contentView;
    assert([history.rows[2][2].stringValue isEqual:@"Idle layout"]);
    assert([history.rows[2][4].stringValue isEqual:@"—"]);
    assert([history.summary.stringValue containsString:@"3 blank"] &&
           [history.summary.stringValue containsString:@"0 reminders"]);
    [app back:nil];
    // macOS can suspend the same shared window while choosing units.
    // A resume is bounded and cannot reopen or extend a test.
    const auto pause = [&] { input(1520,1416,SCFrameStatusSuspended); };
    // Neither a manual crop of Standard nor another simulator size
    // may use Standard's resume logic, even before the first picture.
    select(); [app manual:nil];
    assert(p.units.hidden && p.apply.enabled);
    pause();
    assert(!attached && !p.picture.image && [p.heading.stringValue isEqual:@"Sharing suspended"]);
    [app choose:nil]; ready(1440,540,2);
    assert(!p.units.hidden);
    input(1440,540,SCFrameStatusSuspended);
    assert(!attached && !p.picture.image && [p.heading.stringValue isEqual:@"Sharing suspended"]);
    select(); pause();
    assert(attached && !p.picture.image && [p.heading.stringValue isEqual:@"Updates paused"]);
    assert(!p.manual.enabled && p.standard.enabled);
    [app manual:nil]; assert(!p.units.hidden);
    const auto suspendedAt = now;
    now += 1600;
    for (auto stamp : {suspendedAt-1, suspendedAt, now-F15_VISUAL_AGE_MS, now+1}) {
        input(1520,1416,SCFrameStatusComplete,0,0,false,receive,stamp,picture.v);
        assert(attached && !p.manual.enabled && [p.heading.stringValue isEqual:@"Updates paused"]);
    }
    push();
    assert([p.heading.stringValue isEqual:@"Standard display found"] && p.manual.enabled);
    assert(!p.counts[0].integerValue && p.units.selectedSegment == 0);
    pause(); [app testStandard:nil];
    const auto started = now;
    push(0);
    assert(attached && !p.picture.image && [p.heading.stringValue isEqual:@"Updates paused"]);
    push(); assert(!p.picture.image);
    push(); assert(p.picture.image);
    pause(); assert(attached && !p.picture.image && [p.counter.stringValue isEqual:@"0 of 2"]);
    input(1520,1416,SCFrameStatusStarted);
    now += 600;
    input(1520,1416,SCFrameStatusIdle);
    [app tick:nil];
    assert([p.heading.stringValue isEqual:@"Updates paused"]);
    input(1520,1416,SCFrameStatusComplete,0,0,false,receive,now-600,picture.v);
    assert([p.heading.stringValue isEqual:@"Updates paused"] && p.counts[0].integerValue == 2);
    push(); assert(!p.picture.image && [p.counter.stringValue isEqual:@"1 of 2"]);
    push(); assert(p.picture.image && p.counts[0].integerValue == 4);
    now = started + 29800;
    pause(); now += 200; [app tick:nil];
    assert(!attached && [p.heading.stringValue isEqual:@"30-second check finished"]);
    select(); pause();
    now += 7999; pause(); assert(attached);
    input(1520,1416,SCFrameStatusComplete,0,0,false,receive,now+1,picture.v);
    assert(!p.manual.enabled && [p.heading.stringValue isEqual:@"Updates paused"]);
    ++now; [app tick:nil];
    assert(!attached && [p.heading.stringValue isEqual:@"Sharing suspended"]);
    select(); [app testStandard:nil]; push(); push(); pause();
    now += 7999;
    input(1520,1416,SCFrameStatusComplete,0,0,false,receive,now-F15_VISUAL_AGE_MS,picture.v);
    assert(attached && !p.picture.image && p.counts[0].integerValue == 3);
    input(1520,1416,SCFrameStatusComplete,0,0,false,receive,now+1,picture.v);
    assert(attached && p.counts[0].integerValue == 3 && [p.heading.stringValue isEqual:@"Updates paused"]);
    ++now; [app tick:nil];
    assert(!attached && [p.heading.stringValue isEqual:@"Sharing suspended"]);
    select(); [app testStandard:nil]; push(); push(); pause();
    push(8000);
    assert(!attached && !p.picture.image && p.counts[0].integerValue == 2);
    select(); pause();
    ended(F15WindowUserStop);
    assert(!attached && !p.picture.image && [p.heading.stringValue isEqual:@"Sharing stopped"]);
    select(); pause(); --now; [app tick:nil];
    assert(!attached && [p.heading.stringValue isEqual:@"Sharing suspended"]);
    ++now;
    select();
    const auto savedClock = now;
    now = 0; pause(); now = savedClock;
    assert(!attached && [p.heading.stringValue isEqual:@"Sharing suspended"]);
    // The independently linked Standard implementation must reject a
    // faded symbol sliding over a previously confirmed, crisp other card.
    select();[app testStandard:nil];
    for (bool back : {false,true}) {
        picture.example(4000);
        push();push();
        assert([p.layout.stringValue isEqual:@"Full screen"]);
        const auto count = p.counts[1].integerValue;
        static uint8_t part[f15standard::bytes];
        std::memset(part, 0, sizeof part);
        standard_drawing::Drawing incoming{part};
        if (back) incoming.returnTurn(false);
        else incoming.line(false,false);
        std::memcpy(drawingPixels+f15standard::imageBytes, part, 832*164*4);
        for (int j=0;j<112;++j)
            for (int i=0;i<128;++i) {
                auto *q = drawingPixels + f15standard::imageBytes + 4*((j+50)*832+218+i);
                std::memset(q,j>=48 && j<58 ? 0 : q[0]*7/16,3);
            }
        push();push();
        assert(!p.picture.image && p.counts[1].integerValue==count);
    }
    [app stop:nil];
    // Identical aged observations on both capture paths must be visible
    // as blanks in the results, even if a run never gets a usable frame.
    for (bool standard : {false,true}) for (bool wrongUnits : {false,true}) {
        if (standard) select();
        else { [app choose:nil]; ready(1440,540,2); }
        p.units.selectedSegment=wrongUnits ? 1 : 0;
        [app testStandard:nil];
        picture.example(4000);
        const auto delayed = [&](unsigned lag) {
            input(standard ? 1520 : 1440, standard ? 1416 : 540, SCFrameStatusComplete,
                  0,0,true,receive,now-lag,standard ? picture.v : nullptr);
        };
        now += 1400;
        for (int n=1;n<=5;++n) {
            delayed(1200);
            assert(!p.picture.image && [p.heading.stringValue isEqual:@"Late picture"]);
            delayed(1200);
            delayed(1210);
            assert(p.counts[0].integerValue==n && !p.counts[1].integerValue);
            if (n<5) now+=180;
        }
        [app stop:nil];
        assert(!p.results.hidden);
        [app readings:nil];
        history = (F15ResultsPanel *)app.window.contentView;
        assert([history.summary.stringValue containsString:@"5 checked"] &&
               [history.summary.stringValue containsString:@"5 blank"]);
        assert([history.rows[0][2].stringValue isEqual:@"Late frame"]);
        assert([history.rows[0][5].stringValue isEqual:@"1200 ms"]);
        assert([history.footnote.stringValue containsString:@"Late frames 5"]);
        if (standard && wrongUnits) snapshot(history,@"LateResults");
        assert([history.footnote.stringValue containsString:@"Unit conflicts 0"]);
        assert([history.footnote.stringValue containsString:@"Longest gap 180 ms"]);
        [app compare:history.compare];
        assert(![history.ratings[0] selectItemWithTag:f15results::Stale]);
        assert([history.ratings[0] selectItemWithTag:f15results::Missed]);
        [app back:nil];
        if (wrongUnits) continue;
        if (standard) select();
        else { [app choose:nil]; ready(1440,540,2); p.units.selectedSegment=0; }
        [app testStandard:nil];
        now+=1400;
        delayed(1200); delayed(1199);
        assert(!p.picture.image && [p.counter.stringValue isEqual:@"1 of 2"]);
        delayed(10);
        assert(p.picture.image && p.counts[0].integerValue==3 && p.counts[1].integerValue==1);
        [app stop:nil];
    }
    // Both samples pass at recognition, but the second expires before the
    // screen refresh. The preview and report must both show zero matches.
    select();[app testStandard:nil];
    const uint64_t start=now;
    picture.example(4000);
    now=start+110;
    input(1520,1416,SCFrameStatusComplete,0,0,false,receive,start+100,picture.v);
    now=start+1299;
    nextRefresh=start+1470;
    input(1520,1416,SCFrameStatusComplete,0,0,false,receive,start+270,picture.v);
    assert([p.heading.stringValue containsString:@"Last seen"]);
    assert(p.counts[0].integerValue==2 && !p.counts[1].integerValue && p.counts[4].integerValue==1);
    [app stop:nil];
    [app readings:nil];
    history = (F15ResultsPanel *)app.window.contentView;
    assert([history.summary.stringValue containsString:@"0 matches"]);
    assert([history.summary.stringValue containsString:@"1 reminder"]);
    [app back:nil];
    select();[app testStandard:nil];
    badReading=true;push();badReading=false;
    assert(!attached && !p.picture.image && [p.heading.stringValue containsString:@"stopped"]);
    select();[app testStandard:nil];
    turn(true,true,0);
    ended(F15WindowInactive);
    assert(!attached && !p.picture.image && [p.heading.stringValue containsString:@"inactive"]);
    push();assert(!p.picture.image);
    assert(!p.results.hidden);
    [app readings:nil];
    history = (F15ResultsPanel *)app.window.contentView;
    assert([history.summary.stringValue containsString:@"1 match "]);
    [app applicationWillHide:notice()];
    assert(app.window.contentView == p && p.results.hidden && !p.counts[0].integerValue);
    simulator=false;
    [app choose:nil];ready(1520,1416,2);
    assert(p.standard.hidden);
    [app stop:nil];
}

void automaticExample(TestController *app) {
    auto p = app.panel;
    const auto play = [&] {
        assert(!attached && !p.dayDemo.hidden && p.stop.hidden);
        assert([NSApp sendAction:p.dayDemo.action to:p.dayDemo.target from:p.dayDemo]);
        assert(!attached && p.dayDemo.hidden && !p.stop.hidden && !p.apply.enabled);
        assert([app.window.title containsString:@"Demo"] && !p.picture.image);
    };
    play();
    [app tick:nil];
    assert(!p.counts[0].integerValue);
    for (int step=1;step<96;++step) {
        now += 250;
        [app tick:nil];
        [app tick:nil]; // No repeated picture at the same time.
        assert(!attached && p.counts[0].integerValue==step);
        if (step==2) {
            assert([p.appearanceStatus.stringValue isEqual:@"Light map"]);
            assert([p.layout.stringValue isEqual:@"Dashboard map"]);
            snapshot(p,@"DemoMap");
        }
        if (step==13 || step==24) {
            assert([p.appearanceStatus.stringValue isEqual:(step==13 ? @"Light map" : @"Dark map")]);
            assert([p.heading.stringValue isEqual:@"Right  ·  100 m"]);
            snapshot(p,step==13 ? @"DemoDay" : @"DemoDark");
        }
        if (step==37 || step==58) {
            assert([p.heading.stringValue isEqual:@"Last seen  ·  Right"]);
            assert([p.appearanceStatus.stringValue isEqual:(step==37 ? @"Dark map" : @"Day / night")]);
            assert(![p.note.stringValue containsString:@"100"]);
            snapshot(p,step==37 ? @"DemoReturn" : @"DemoOther");
        }
        if (step==60) assert(!p.picture.image);
        if (step==61 || step==73) {
            assert([p.heading.stringValue isEqual:@"U-turn left  ·  120 m"]);
            assert([p.appearanceStatus.stringValue isEqual:@"Dark map"]);
            assert([p.layout.stringValue isEqual:(step==61 ? @"Dashboard" : @"Full screen")]);
            assert(p.counts[2].integerValue && p.counts[3].integerValue);
            snapshot(p,step==61 ? @"DemoDashboardReturn" : @"DemoFullReturn");
        }
        // A new layout at 18 s, then a different distance at 19.5 s.
        // On each switch the reviewer must retire the number immediately.
        if (step>=61 && step<84) {
            if (step==72 || step==78) {
                assert([p.heading.stringValue isEqual:@"Last seen  ·  U-turn left"]);
                assert(![p.note.stringValue containsString:@"120"] && ![p.note.stringValue containsString:@"100"]);
                assert([p.layout.stringValue isEqual:@"History only"]);
            } else {
                assert([p.heading.stringValue isEqual:step < 78 ? @"U-turn left  ·  120 m" : @"U-turn left  ·  100 m"]);
                assert(p.picture.image && [p.counter.stringValue isEqual:@"2 of 2"]);
            }
        }
        if (step==84) assert(!p.picture.image);
        if (step==85) {
            assert([p.heading.stringValue isEqual:@"Left  ·  100 m"]);
            assert([p.appearanceStatus.stringValue isEqual:@"Light map"]);
            snapshot(p,@"DemoNew");
        }
    }
    now+=250;[app tick:nil];
    assert(!p.picture.image && [p.heading.stringValue isEqual:@"Demo complete"]);
    snapshot(p,@"DemoEnd");
    const auto click = [](NSButton *btn) { assert([NSApp sendAction:btn.action to:btn.target from:btn]); };
    click(p.results);
    auto results = (F15ResultsPanel *)app.window.contentView;
    assert([results isKindOfClass:F15ResultsPanel.class]);
    assert(!results.previous.enabled && results.next.enabled && results.summary.integerValue == 95);
    [app page:results.previous];
    assert([results.page.stringValue hasPrefix:@"Page 1"]);
    snapshot(results,@"DemoResults");
    // No implicit ground truth, even for this generated example. Every
    // comparison is a local, reversible choice about a complete group.
    const auto rate = [&](unsigned i, NSInteger tag) {
        auto item = results.ratings[i];
        assert(!item.hidden && [item selectItemWithTag:tag]);
        click(item);
    };
    using namespace f15results;
    click(results.compare);
    assert(results.comparing && [results.summary.stringValue hasPrefix:@"95 unrated"]);
    assert(![results.ratings[0] selectItemWithTag:Wrong] && ![results.ratings[3] selectItemWithTag:Missed]);
    rate(0, BlankOK);
    rate(1, Missed);
    rate(3, Same);
    rate(4, Wrong);
    rate(5, Stale);
    assert([results.summary.stringValue hasPrefix:@"61 unrated"]);
    assert(![results.summary.stringValue containsString:@"1 expected blanks"]);
    for (NSString *part in @[@"7 correct", @"4 wrong", @"12 stale", @"1 expected blank", @"10 missed"])
        assert([results.summary.stringValue containsString:part]);
    snapshot(results,@"DemoCompare");
    click(results.next);
    assert(results.ratings[0].tag == 8 && results.ratings[0].selectedTag == Unrated);
    click(results.previous);
    assert(results.ratings[3].selectedTag == Same && results.ratings[5].selectedTag == Stale);
    rate(5, Unrated);
    assert([results.summary.stringValue containsString:@"0 stale"]);
    results.ratings[0].tag = NSInteger(Trial::capacity);
    click(results.ratings[0]);
    click(results.compare);
    assert(results.ratings[3].hidden && !results.comparing && results.summary.integerValue == 95);
    click(results.ratings[3]);
    click(results.back);
    click(results.compare);
    click(results.next);
    click(p.results);
    F15ResultsPanel *oldResults = results;
    results = (F15ResultsPanel *)app.window.contentView;
    click(results.compare);
    click(oldResults.ratings[0]);
    assert(results.ratings[3].selectedTag == Same && results.ratings[5].selectedTag == Unrated);
    click(results.compare);
    unsigned n=0, full=0, side=0;
    bool dark=false, light=false, history=false;
    for (;;) {
        for (NSArray<NSTextField *> *line in results.rows) {
            if (!line[0].stringValue.length) {
                for (NSTextField *field in line) assert(field.stringValue.length==0);
                continue;
            }
            n+=line[1].integerValue;
            NSString *state = line[2].stringValue;
            dark |= [line[3].stringValue isEqual:@"Dark"];
            light |= [line[3].stringValue isEqual:@"Light"];
            if ([state isEqual:@"Full screen"]) full+=line[1].integerValue;
            else if ([state isEqual:@"Dashboard"]) {
                assert([line[4].stringValue isEqual:@"U-turn left  120 m"]);
                side+=line[1].integerValue;
            } else {
                history |= [state isEqual:@"Reminder"];
                assert([line[4].stringValue isEqual:@"—"]);
            }
            assert(line[5].integerValue == 0);
        }
        if (!results.next.enabled) break;
        click(results.next);
        assert(results.previous.enabled);
    }
    assert(n==95 && dark && light && history && full==44 && full==p.counts[1].integerValue && side==11 && p.counts[2].integerValue==11);
    snapshot(results,@"DemoResultsLast");
    click(results.previous);
    click(results.back);
    assert(app.window.contentView==p && !p.picture.image);
    play();
    assert(p.results.hidden && p.forget.hidden);
    now+=250;[app tick:nil];now+=250;[app tick:nil];
    assert(p.picture.image);
    [app stop:nil];
    now+=500;[app tick:nil];
    assert(!attached && !p.picture.image && !p.dayDemo.hidden);
    click(p.forget);
    assert(p.results.hidden && p.forget.hidden);
    play();
    badReading=true;now+=250;[app tick:nil];badReading=false;
    assert(!p.picture.image && !p.dayDemo.hidden && [p.heading.stringValue isEqual:@"Demo stopped"]);
}

void trialCounts() {
    using namespace f15standard;
    Session session{};
    session.begin(10000);
    f15results::Trial trial{};
    const auto push = [&](Phase phase, unsigned ms, unsigned delay, int direction, Turn then) {
        session.view.phase = phase;
        session.last = session.start + ms;
        ++session.checked;
        session.clock = session.last + delay;
        // Poison text and symbols in non-matches to check exclusion.
        session.view.full.direction = direction;
        session.view.then = then;
        std::strcpy(session.view.full.digits, "120");
        std::strcpy(session.view.full.unit, "m");
        trial.observe(session);
        trial.observe(session);
    };
    push(Phase::confirmed, 4900, 9, F15_VISUAL_UTURN_RIGHT, Turn::right);
    push(Phase::confirmed, 4940, 19, F15_VISUAL_UTURN_RIGHT, Turn::right);
    push(Phase::confirmed, 5000, 9, F15_VISUAL_UTURN_RIGHT, Turn::right);
    ++session.expired;
    trial.observe(session);
    push(Phase::confirmed, 6400, 9, F15_VISUAL_UTURN_RIGHT, Turn::right);
    trial.restart();
    push(Phase::confirmed, 6500, 20, F15_VISUAL_UTURN_RIGHT, Turn::right);
    assert(trial.expiries==1 && trial.restarts==1 && trial.confirmed==5 && trial.size==4);
    assert(trial.lastMs==6500 && trial.maxGap==1400);
    assert(trial.rows[0].count==2 && trial.rows[0].maxDelay==19);
    push(Phase::oldMap,6600,1,F15_VISUAL_LEFT, Turn::left);
    push(Phase::empty,6700,1,F15_VISUAL_RIGHT, Turn::right);
    assert(trial.reminders==1 && trial.blank()==1 && trial.pictures==7);
    for (unsigned i=4; i<6; ++i) {
        const auto &o = trial.rows[i].outcome;
        assert(!o.direction && o.then==Turn::none && !o.digits[0] && !o.unit[0]);
    }
    for (unsigned i=0;i<240;++i)
        push(i%2 ? Phase::empty : Phase::map, 7000+i, 0, 0, Turn::none);
    assert(trial.unlisted==6 && trial.size==trial.capacity && trial.pictures==247);
    assert(trial.counts()[f15results::Unrated] == 247);
    assert(!trial.mark(trial.size, f15results::Wrong));
    assert(!trial.mark(1, f15results::VerdictCount));
    assert(!trial.mark(0, f15results::Missed));
    assert(!trial.mark(4, f15results::Same));
    assert(trial.mark(0, f15results::Same) && trial.mark(5, f15results::BlankOK));
    assert(trial.counts()[f15results::Unrated]==244 && trial.counts()[f15results::Same]==2);
    assert(trial.mark(0, f15results::Stale) && trial.counts()[f15results::Same]==0);
    F15ResultsPanel *p = [F15ResultsPanel new];
    [p render:trial at:0 reason:@"Review stopped"];
    assert([p.footnote.stringValue containsString:@"6 extra"]);
    assert([p.rows[0][4].stringValue containsString:@"U-turn right"] &&
           [p.rows[0][4].stringValue containsString:@"then right"]);
    assert([p.rows[4][4].stringValue isEqual:@"—"] && [p.rows[5][2].stringValue isEqual:@"Blank"]);
    p.comparing = YES;
    [p render:trial at:trial.size-1 reason:@"Review stopped"];
    assert(!p.ratings[0].hidden && p.ratings[1].hidden);
    assert([p.summary.stringValue containsString:@"244 unrated"]);
}

void exercise(TestController *app) {
    F15ReviewPanel *p = app.panel;
    assert(!attached && p.choose.enabled && !p.stop.enabled && !p.picture.image);
    assert([app applicationShouldTerminateAfterLastWindowClosed:NSApp]);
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
           p.counts[2].integerValue == 4 && !p.counts[3].integerValue && p.counts[4].integerValue == 2);
    const uint64_t goodTime = now;
    now = 0;
    [app example:nil];
    assert([p.heading.stringValue isEqual:@"Clock unavailable"] && !p.stop.enabled);
    now = goodTime;
    for (auto reason : {F15WindowCancelled,F15WindowFailed,F15WindowRevoked,F15WindowUnsupported,
                        F15WindowInactive,F15WindowInterrupted,F15WindowEffect,F15WindowUserStop,
                        F15WindowNoSource,F15WindowConnection,F15WindowDeclined,F15WindowSystemStop}) {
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
    assert([p.note.stringValue containsString:@"including U-turns"]);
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
    input(1440,540,SCFrameStatusBlank);
    assert(!attached && [p.heading.stringValue isEqual:@"Display went blank"]);
    [app choose:nil];
    ready(1440,540,2);
    input(1440,540,SCFrameStatusStopped);
    assert(!attached && [p.heading.stringValue isEqual:@"Window stream stopped"]);
    [app choose:nil];
    ready(1440,540,2);
    input(1440,540,SCFrameStatusSuspended);
    assert([p.heading.stringValue isEqual:@"Sharing suspended"]);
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
    assert(!attached && [p.heading.stringValue isEqual:@"Window minimized"]);
    [app choose:nil];
    [app applicationWillHide:notice()];
    assert(!attached && [p.heading.stringValue isEqual:@"Reviewer hidden"]);
    NSDictionary *stops = @{NSWorkspaceWillSleepNotification:@"Mac went to sleep",
                            NSWorkspaceScreensDidSleepNotification:@"Display went to sleep",
                            NSWorkspaceSessionDidResignActiveNotification:@"Mac session inactive"};
    for (NSString *name in stops) {
        [app example:p.dayDemo];
        now+=250;[app tick:nil];now+=250;[app tick:nil];
        assert(p.picture.image);
        [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:name object:nil];
        assert(!p.picture.image && !p.counts[0].integerValue && p.results.hidden);
        assert([p.heading.stringValue isEqual:stops[name]]);
        [app choose:nil];
        [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:name object:nil];
        assert(!attached);
    }
    [app choose:nil];
    [app windowWillClose:notice()];
    assert(!attached);
    [app applicationWillTerminate:notice()];
}
// Keep real rendering, selection lifecycle, Apple sample objects, decoding,
// matching, timers and UI in one test. Only the system input is a substitute.
void loopback(CGFloat scale) {
    picker = [Picker new];
    filter = selectionFor(NO);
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
    // Continue into a new loop after the last blank. Changing layout
    // or side with no blank in between must reset the agreement count.
    NSArray<NSString *> *names = @[@"Right", @"", @"Left", @"",
                                   @"U-turn left", @"U-turn left", @"U-turn right", @""];
    for (unsigned i = 0; i < 98; i++) @autoreleasepool {
        now += 250;
        const Pixels raw = draw(drawing.panel,scale);
        input(1440,540,SCFrameStatusComplete,0,0,false,present,now,raw.data(),scale);
        const unsigned phase = (i / 12) % 8;
        if (!names[phase].length || !(i % 12)) {
            assert(!p.picture.image);
        } else {
            const bool split = phase == 2 || phase == 4;
            assert(p.picture.image && [p.layout.stringValue isEqual:(split ? @"Dashboard" : @"Full screen")]);
            assert([p.heading.stringValue isEqual:[names[phase] stringByAppendingString:@"  ·  100 m"]]);
        }
        [drawing advance:nil];
    }
    assert(p.counts[0].integerValue == 98 && p.counts[1].integerValue == 34 &&
           p.counts[2].integerValue == 22 && !p.counts[3].integerValue && !p.counts[4].integerValue);
    assert(p.picture.image && !drawing.window.visible && !app.window.visible);
    if (scale == 1) {
        [stream.delegate stream:(SCStream *)stream didStopWithError:[NSError errorWithDomain:@"test" code:1 userInfo:nil]];
        drain();
        assert([p.heading.stringValue isEqual:@"Stream interrupted"]);
    } else {
        assert([NSApp sendAction:p.stop.action to:p.stop.target from:p.stop]);
        assert([p.heading.stringValue isEqual:@"Review stopped"]);
    }
    assert(!p.picture.image && !picker.active && !stream.output && !picker.observer);
    assert(!p.results.hidden);
    [app readings:nil];
    auto native = (F15ResultsPanel *)app.window.contentView;
    assert([native.summary.stringValue containsString:@"98 checked"]);
    assert([native.summary.stringValue containsString:@"56 matches"]);
    assert([native.summary.stringValue containsString:@"42 blank"]);
    if (scale == 1) snapshot(native, @"NativeResults");
    [app back:nil];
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
            snapshot(app.panel, @"Start");
            standardController(app);
            automaticExample(app);
            trialCounts();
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
    std::puts("Window review app passed. 196 companion pictures through both apps, crop, handback and expiry.");
}
