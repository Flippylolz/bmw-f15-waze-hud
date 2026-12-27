// Standalone macOS review. A window is never a route observation. This
// process only links a visual reader and the Apple window and UI frameworks.
#import "window_view.h"
#import "f15_window_source.h"
#include "banner_fixture.hpp"
#include "standard_drawing.hpp"
#include <algorithm>
#include <cstring>

namespace {
using Clock = uint64_t (*)(void);

bool offset(NSString *text, uint32_t &out) {
    if (!text.length || text.length > 4) return false;
    out = 0;
    for (NSUInteger i = 0; i < text.length; ++i) {
        const unichar c = [text characterAtIndex:i];
        if (c < '0' || c > '9') return false;
        out = 10 * out + c - '0';
    }
    return true;
}

void menu() {
    NSMenu *bar = [NSMenu new];
    NSMenuItem *app = [bar addItemWithTitle:@"" action:nullptr keyEquivalent:@""];
    app.submenu = [NSMenu new];
    [app.submenu addItemWithTitle:@"Quit F15 Window Review" action:@selector(terminate:) keyEquivalent:@"q"];
    NSMenuItem *edit = [bar addItemWithTitle:@"Edit" action:nullptr keyEquivalent:@""];
    edit.submenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [edit.submenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [edit.submenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [edit.submenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [edit.submenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    NSApp.mainMenu = bar;
}
} // namespace

@interface F15ReviewController : NSWindowController <NSApplicationDelegate, NSWindowDelegate, NSTextFieldDelegate>
@property(readonly) F15ReviewPanel *panel;
- (instancetype)initWithClock:(Clock)clock sourceClass:(Class)sourceClass;
@end

@implementation F15ReviewController {
    Clock _now;
    Class _sourceClass;
    F15WindowSource *_source;
    NSTimer *_timer;
    uint64_t _generation, _acceptedAfter, _expires, _demoStart, _pausedAt, _pickerStart;
    NSInteger _demoStep;
    uint64_t _nativeStart, _lastSample;
    f15_visual_review _review;
    f15standard::Session _standard;
    f15results::Trial _trial;
    unsigned _firstGroup;
    uint8_t _standardPixels[f15standard::bytes];
    f15_window_spec _spec;
    BOOL _accepted;
    uint8_t _pixels[F15_WINDOW_BYTES];
}

- (instancetype)initWithClock:(Clock)clock sourceClass:(Class)sourceClass {
    F15ReviewPanel *panel = [F15ReviewPanel new];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:panel.frame
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self = [super initWithWindow:window];
    _panel = panel;
    _sourceClass = sourceClass;
    _now = clock;
    window.releasedWhenClosed = NO;
    window.appearance = panel.appearance;
    window.title = @"F15 Window Review";
    window.contentView = panel;
    window.delegate = self;
    window.restorable = NO;
    [window center];
    for (NSButton *button in @[panel.choose, panel.stop, panel.example, panel.dayDemo,
                               panel.standard, panel.manual, panel.apply]) button.target = self;
    panel.choose.action = @selector(choose:);
    panel.example.action = @selector(example:);
    panel.dayDemo.action = @selector(example:);
    panel.standard.action = @selector(testStandard:);
    panel.units.target = self;
    panel.units.action = @selector(confirmUnits:);
    panel.manual.action = @selector(manual:);
    panel.stop.action = @selector(stop:);
    panel.results.target = panel.forget.target = self;
    panel.results.action = @selector(readings:);
    panel.forget.action = @selector(forget:);
    panel.apply.action = @selector(apply:);
    panel.left.delegate = panel.top.delegate = self;
    panel.left.target = panel.top.target = self;
    panel.left.action = panel.top.action = @selector(apply:);
    [self detach];
    [_panel message:@"Ready to review" detail:@"Try a demo without sharing or choose the main CarPlay Simulator window."];
    return self;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    menu();
    NSNotificationCenter *workspace = NSWorkspace.sharedWorkspace.notificationCenter;
    for (NSString *name in @[NSWorkspaceWillSleepNotification, NSWorkspaceScreensDidSleepNotification,
                              NSWorkspaceSessionDidResignActiveNotification])
        [workspace addObserver:self selector:@selector(privacyStop:) name:name object:nil];
    [self showWindow:nil];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app { return YES; }
- (void)windowWillMiniaturize:(NSNotification *)notification { [self discard:@"Window minimized"]; }
- (void)applicationWillHide:(NSNotification *)notification { [self discard:@"Reviewer hidden"]; }
- (void)windowWillClose:(NSNotification *)notification { [self privacyStop:nil]; }
- (void)applicationWillTerminate:(NSNotification *)notification {
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:self];
    [self privacyStop:nil];
}

- (void)resetReader {
    _expires = 0;
    f15_visual_begin(&_review, _trial.units == f15standard::Units::metric);
    std::memset(_pixels, 0, sizeof _pixels);
}

- (void)detach {
    ++_generation;
    [_timer invalidate];
    _timer = nil;
    [_source stop];
    _source = nil;
    _pickerStart = _pausedAt = _demoStart = _acceptedAfter = _nativeStart = _lastSample = 0;
    _spec = {};
    _accepted = NO;
    _standard.end();
    std::memset(_standardPixels, 0, sizeof _standardPixels);
    self.window.title = @"F15 Window Review";
    [self resetReader];
    [_panel source:@"Stopped" active:NO];
    [_panel area:_spec adjustable:NO];
    [_panel resultsAvailable:_trial.pictures != 0];
    [_panel message:@"Review stopped" detail:@"The preview has cleared. Start a new review to examine another window."];
}

- (void)stop:(id)sender { [self detach]; }

- (void)back:(id)sender { self.window.contentView = _panel; }

- (void)forget:(id)sender {
    _trial = {};
    [self back:nil];
    [_panel resultsAvailable:NO];
    [_panel source:@"Stopped" active:NO];
    [_panel area:{} adjustable:NO];
    [_panel checked:0 full:0 dashboard:0 shapes:0 expired:0];
    [_panel message:@"Results cleared" detail:@"No previous readings are available."];
}

- (void)discard:(NSString *)title {
    [self detach];
    [self forget:nil];
    [_panel message:title detail:@"Review stopped and past readings cleared. Start a new test to continue."];
}

- (void)privacyStop:(NSNotification *)notice {
    if ([notice.name isEqual:NSWorkspaceWillSleepNotification]) [self discard:@"Mac went to sleep"];
    else if ([notice.name isEqual:NSWorkspaceScreensDidSleepNotification]) [self discard:@"Display went to sleep"];
    else if ([notice.name isEqual:NSWorkspaceSessionDidResignActiveNotification]) [self discard:@"Mac session inactive"];
    else [self discard:@"Review closed"];
}

- (void)readings:(id)sender {
    if (_panel.results.hidden) return;
    F15ResultsPanel *results = [F15ResultsPanel new];
    results.previous.target = results.next.target = results.back.target = self;
    results.previous.action = results.next.action = @selector(page:);
    results.back.action = @selector(back:);
    results.compare.target = self;
    results.compare.action = @selector(compare:);
    for (NSPopUpButton *rating in results.ratings) {
        rating.target = self;
        rating.action = @selector(mark:);
    }
    _firstGroup = 0;
    [results render:_trial at:0 reason:_panel.heading.stringValue];
    self.window.contentView = results;
}

- (void)compare:(NSButton *)sender {
    if (sender.superview != self.window.contentView) return;
    F15ResultsPanel *results = (F15ResultsPanel *)sender.superview;
    results.comparing = !results.comparing;
    [results render:_trial at:_firstGroup reason:_panel.heading.stringValue];
}

- (void)mark:(NSPopUpButton *)sender {
    // Ignore a popup left over from an older review or a privacy stop.
    if (sender.superview != self.window.contentView || sender.hidden) return;
    F15ResultsPanel *results = (F15ResultsPanel *)sender.superview;
    if (_trial.mark((unsigned)sender.tag, (unsigned)sender.selectedTag))
        [results render:_trial at:_firstGroup reason:_panel.heading.stringValue];
}

- (void)page:(NSButton *)sender {
    F15ResultsPanel *results = (F15ResultsPanel *)self.window.contentView;
    if (sender.superview != results || !sender.enabled) return;
    unsigned pageSize = (unsigned)results.rows.count;
    if (sender == results.next) _firstGroup += pageSize;
    else _firstGroup -= pageSize;
    [results render:_trial at:_firstGroup reason:_panel.heading.stringValue];
}

- (void)totals {
    [_panel checked:_trial.pictures full:_trial.confirmed - _trial.dashboard dashboard:_trial.dashboard
             shapes:0 expired:_trial.expiries];
}

- (void)begin:(NSString *)label {
    _trial = {};
    [self back:nil];
    [self detach];
    [self totals];
    [_panel source:label active:YES];
    _timer = [NSTimer timerWithTimeInterval:0.05 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}

// A highlighted window does not guarantee delivery of a usable stream.
// Retire an unanswered picker even when no frames or callbacks arrive.
// Check the ready callback too in case the main timer was delayed.
- (BOOL)pickerTimedOut {
    if (!_pickerStart) return NO;
    const uint64_t now = _now();
    if (now >= _pickerStart && now - _pickerStart < 120000) return NO;
    [self detach];
    [_panel message:@"No window received" detail:@"No review started. Close any remaining picker and choose the main simulator again."];
    return YES;
}

- (void)choose:(id)sender {
    [self begin:@"Choosing a window"];
    _pickerStart = _now();
    if (!_pickerStart) {
        [self detach];
        [_panel message:@"Clock unavailable" detail:@"No window request was started. Try again when the Mac clock is available."];
        return;
    }
    [_panel message:@"Choose one window" detail:@"Select the simulator and confirm sharing in macOS. This request times out after two minutes."];
    _source = [_sourceClass new];
    const uint64_t session = _generation;
    __weak F15ReviewController *owner = self;
    [_source pickExcludingWindow:self.window.windowNumber
        ready:^(uint32_t w, uint32_t h, double scale) {
            F15ReviewController *target = owner;
            if (target && session == target->_generation)
                [target ready:w height:h scale:scale];
        } frame:^(CMSampleBufferRef sample) {
            F15ReviewController *target = owner;
            if (target && session == target->_generation)
                [target receive:sample];
        } ended:^(F15WindowEnd reason) {
            F15ReviewController *target = owner;
            if (target && session == target->_generation) [target ended:reason];
        }];
}

- (void)ended:(F15WindowEnd)reason {
    [self detach];
    switch (reason) {
        case F15WindowCancelled:
            [_panel message:@"No window selected" detail:@"Sharing was cancelled. Try the example without sharing anything."];
            break;
        case F15WindowUnsupported:
            [_panel message:@"Unsupported window" detail:@"On macOS 15.2 or later, choose the main CarPlay Simulator window or this build’s synthetic window."];
            break;
        case F15WindowFailed:
            [_panel message:@"Sharing unavailable" detail:@"macOS could not start a window stream. Check the simulator and try again."];
            break;
        case F15WindowInterrupted:
            [_panel message:@"Stream interrupted" detail:@"macOS reported a stream error. Select the main simulator window again."];
            break;
        case F15WindowInactive:
            [_panel message:@"Stream inactive" detail:@"Sharing became inactive. Keep the simulator visible and select it again."];
            break;
        case F15WindowEffect:
            [_panel message:@"Video effect started" detail:@"An effect may change the picture. End the effect and select the window again."];
            break;
        case F15WindowDeclined:
            [_panel message:@"Sharing declined" detail:@"No further pictures will be checked. Try a demo without sharing."];
            break;
        case F15WindowUserStop:
            [_panel message:@"Sharing stopped" detail:@"Sharing ended through the macOS controls. Choose a window to start again."];
            break;
        case F15WindowSystemStop:
            [_panel message:@"macOS ended sharing" detail:@"The system stopped this stream. Make sure the simulator is visible and select it again."];
            break;
        case F15WindowNoSource:
            [_panel message:@"Source unavailable" detail:@"macOS lost the selected window. Check the simulator before sharing again."];
            break;
        case F15WindowConnection:
            [_panel message:@"Capture link lost" detail:@"macOS reported a capture connection error. Select the main simulator window again."];
            break;
        default: // Revoked or an unknown end reason. Drop all callbacks.
            [_panel message:@"Sharing ended" detail:@"The selection or access changed. Choose the window again to resume."];
            break;
    }
}

- (void)controlTextDidChange:(NSNotification *)notification {
    if (!_panel.apply.enabled) return;
    _accepted = NO;
    [self resetReader];
    [_panel message:@"Area changed" detail:@"Review is paused. Apply the new offsets to begin with two fresh pictures."];
}

// Separately accepted crops are different tests. Only the user's unit
// choice carries over. Restart notices must never extend the check.
- (BOOL)beginNative:(uint64_t)start {
    if (!start) {
        [self detach];
        [_panel message:@"Clock unavailable" detail:@"No monotonic time was available. Start a new review to retry."];
        return NO;
    }
    const auto units = _trial.units;
    _trial = {};
    _trial.native = true;
    _trial.demo = !_source.simulatorWindow;
    _trial.units = units;
    _lastSample = 0;
    _nativeStart = _acceptedAfter = start;
    [self totals];
    return YES;
}

- (void)apply:(id)sender {
    if (!_panel.apply.enabled) return;
    f15_window_spec area = _spec;
    [self resetReader];
    _accepted = NO;
    if (!offset(_panel.left.stringValue, area.x) || !offset(_panel.top.stringValue, area.y) ||
        !f15_window_crop_fits(&area)) {
        [_panel message:@"Area outside window" detail:@"Enter whole numbers that leave 1440 × 540 pixels inside the selected window."];
        return;
    }
    _accepted = YES;
    if (![self beginNative:_now()]) return;
    _spec = area;
    [_panel source:@"Sharing one window" active:YES];
    [_panel area:_spec adjustable:YES];
    [_panel message:@"Area applied" detail:@"Waiting for new pictures. Keep the Waze card visible in the selected area."];
}

// A title bar is common. Do not silently resize the window or infer an image
// origin from its size. Confirm an explicit crop before inspecting any pixels.
- (void)ready:(uint32_t)w height:(uint32_t)h scale:(double)scale {
    if ([self pickerTimedOut]) return;
    _pickerStart = 0;
    _spec = {w,h,scale,0,0};
    if (!f15_window_crop_fits(&_spec)) {
        [self detach];
        [_panel message:@"Window too small" detail:[NSString stringWithFormat:
            @"This window is %@. The reader needs a native 1440 × 540 CarPlay image.", F15Dimensions(w,h)]];
        return;
    }
    [_panel source:@"Sharing one window" active:YES];
    if (_source.simulatorWindow) {
        _accepted = NO;
        [_panel area:_spec adjustable:NO];
        [_panel offerUnits:f15standard::matches(w, h, scale)];
        return;
    }
    // The pinned generated fixture has a known metric card.
    [self nativeArea];
}

- (void)nativeArea {
    [self resetReader];
    _accepted = _spec.width == F15_WINDOW_WIDTH && _spec.height == F15_WINDOW_HEIGHT;
    if (_accepted && ![self beginNative:_now()]) return;
    [_panel area:_spec adjustable:!_accepted];
    if (_accepted) [_panel message:@"Waiting for pictures" detail:@"Keep the selected window visible. Two fresh pictures are needed."];
    else [_panel message:@"Set the image area" detail:@"Exclude the toolbar and borders. Apply the offsets before checking a turn."];
}

- (void)manual:(id)sender {
    if (_pausedAt || _panel.manual.hidden || ![self selectUnits]) return;
    [_panel source:@"Sharing one window" active:YES];
    [self nativeArea];
    [_panel message:@"Manual area" detail:@"Use this only for an original 1440 × 540 image. Set the offsets and apply the area."];
}

- (void)confirmUnits:(id)sender {
    const NSInteger choice = _panel.units.selectedSegment;
    _panel.standard.enabled = choice == 0 || choice == 1;
    _panel.manual.enabled = !_pausedAt && _panel.standard.enabled;
}

- (BOOL)selectUnits {
    [self confirmUnits:nil];
    if (_panel.standard.hidden || !_panel.standard.enabled) return NO;
    _trial.units = _panel.units.selectedSegment == 0 ? f15standard::Units::metric : f15standard::Units::imperial;
    return YES;
}

- (void)testStandard:(id)sender {
    if (![self selectUnits]) return;
    if (!f15standard::matches(_spec.width, _spec.height, _spec.scale)) {
        [_panel source:@"Sharing one window" active:YES];
        [self nativeArea];
        return;
    }
    _accepted = YES;
    _spec.x = f15standard::originX;
    _spec.y = f15standard::originY;
    _acceptedAfter = _now();
    [_panel startStandard:NO];
    [self resetReader];
    _standard.begin(_acceptedAfter);
    [self refreshStandard];
}

- (f15standard::Reading)standardReading {
    return f15standard::read(_standardPixels);
}

- (void)inspectStandard:(uint64_t)stamp idleLayout:(bool)idle {
    try {
        if (_demoStart) standard_drawing::Drawing{_standardPixels}.example(stamp - _demoStart);
        f15standard::Reading reading;
        if (idle) reading.idleLayout = true;
        else reading = [self standardReading];
        const auto before = _standard.checked;
        const bool conflict = reading.card.turn != f15standard::Turn::none &&
            !f15standard::accepts(_trial.units, reading.card.unit);
        if (conflict) reading = {{}, f15standard::Trace::ambiguous};
        _standard.push(_now(), stamp, reading);
        // A late frame is already unusable, regardless of its units.
        if (conflict && _standard.checked != before && _standard.view.phase == f15standard::Phase::empty)
            _standard.view.phase = f15standard::Phase::unitConflict;
    } catch (...) {
        _standard.end(f15standard::Phase::error);
    }
    [self refreshStandard];
}

// A suspended sample reports a pause in updates on the selected stream.
// Never ask for a different source or restart a stopped stream. Keep the
// original test deadline and erase all pending and displayed cues.
- (void)showPause {
    [_panel message:@"Updates paused" detail:@"Keep the simulator visible. Waiting up to 8 seconds for this window."];
}

- (BOOL)pauseExpired {
    if (!_pausedAt) return NO;
    const uint64_t now = _now();
    if (now >= _pausedAt && now - _pausedAt < 8000) return NO;
    [self detach];
    [_panel message:@"Sharing suspended" detail:@"Window updates did not resume. Select the simulator again."];
    return YES;
}

- (void)refreshStandard {
    using namespace f15standard;
    const uint64_t now = _now();
    _standard.tick(now);
    if (_standard.view.phase == Phase::error) {
        const BOOL demo = _demoStart != 0;
        [self detach];
        if (demo) [_panel message:@"Demo stopped" detail:@"The example or clock could not be verified. Start a new demo to retry."];
        else [_panel message:@"Standard check stopped" detail:@"The picture or clock could not be verified. Select the simulator again."];
        return;
    }
    if (_demoStart && now - _demoStart >= standard_drawing::duration) {
        [self detach];
        [_panel message:@"Demo complete" detail:@"The generated day and night views have cleared. No window was shared."];
        return;
    }
    if (_standard.view.phase == Phase::ended) {
        [self detach];
        [_panel message:@"30-second check finished" detail:@"The display has cleared. Select the window again to repeat the test."];
        return;
    }
    _trial.observe(_standard);
    // A picture can expire between recognition and refresh. Only count
    // turns eligible for this refresh, using the same sample as the table.
    [_panel checked:_trial.pictures full:_trial.confirmed - _trial.dashboard dashboard:_trial.dashboard
             shapes:_standard.shapes expired:_trial.expiries];
    if (_pausedAt) [self showPause];
    else [_panel showStandard:_standard.view now:now];
    const uint64_t remaining = (_demoStart ? standard_drawing::duration : duration) - (now - _standard.start);
    self.window.title = [NSString stringWithFormat:@"F15 Window Review   ·   %@   ·   %llu s left",
                         _demoStart ? @"Demo" : @"Standard", (unsigned long long)((remaining + 999) / 1000)];
}

- (void)receive:(CMSampleBufferRef)sample {
    if ([self pauseExpired]) return;
    f15_window_spec request = _spec;
    // Force a bounds-only check while editing. The sample adapter copies no
    // input in this state and can still signal a stopped or resized stream.
    if (!_accepted) request.x = _spec.width;
    const auto frame = _standard.start ? f15_standard_sample(sample, _standardPixels)
                                       : f15_window_sample(sample, &request, _pixels, sizeof _pixels);
    if (_pausedAt && frame.captured_ms > _acceptedAfter) {
        // Only a fresh post-pause display time proves that updates resumed.
        // Count late samples in an active trial without releasing the pause.
        const uint64_t now = _now();
        if (frame.captured_ms > now) {
            std::memset(_standardPixels, 0, sizeof _standardPixels);
            return;
        }
        if (now - frame.captured_ms < F15_VISUAL_AGE_MS) {
            _pausedAt = 0;
            if (frame.status == F15_WINDOW_CROP) {
                // The unit prompt requests bounds only. No picture was copied.
                [self confirmUnits:nil];
                [_panel message:@"Standard display found" detail:@"Check the units, then choose Test Standard for a 30-second review."];
            }
        }
    }
    switch (frame.status) {
        case F15_WINDOW_IDLE_LAYOUT:
        case F15_WINDOW_FRAME:
            if (_standard.start) {
                if (frame.captured_ms > _acceptedAfter)
                    [self inspectStandard:frame.captured_ms idleLayout:frame.status == F15_WINDOW_IDLE_LAYOUT];
                std::memset(_standardPixels, 0, sizeof _standardPixels);
                return;
            }
            if (frame.captured_ms > _acceptedAfter)
                [self inspect:_pixels time:frame.captured_ms];
            std::memset(_pixels, 0, sizeof _pixels);
            return;
        case F15_WINDOW_CROP:
        case F15_WINDOW_IDLE:
            [self expire];
            return;
        case F15_WINDOW_WAIT:
            // A restarted producer may deliver queued samples from before
            // this boundary. Do not let them confirm the previous turn.
            _acceptedAfter = std::max(_acceptedAfter, _now());
            [self resetReader];
            if (_standard.start || _nativeStart) _trial.restart();
            _standard.clear();
            if (_accepted && !_pausedAt) [_panel message:@"Waiting for pictures" detail:@"Keep the CarPlay window visible while sharing starts."];
            return;
        case F15_WINDOW_RESIZED:
            [self detach];
            [_panel message:@"Window size changed" detail:@"Scaling or resizing can change a distance. Start again at the original size."];
            return;
        case F15_WINDOW_BLANK:
            [self detach];
            [_panel message:@"Display went blank" detail:@"macOS stopped supplying the picture. Keep the display awake and select the simulator again."];
            return;
        case F15_WINDOW_SUSPENDED:
            if (_source.simulatorWindow && (_standard.start || !_panel.units.hidden) &&
                f15standard::matches(_spec.width, _spec.height, _spec.scale)) {
                if (_pausedAt) return; // further notices cannot extend the pause
                _pausedAt = _now();
                if (_pausedAt) {
                    _acceptedAfter = std::max(_acceptedAfter, _pausedAt);
                    _standard.clear();
                    _trial.separate = true;
                    _panel.manual.enabled = NO;
                    [self showPause];
                    return;
                }
            }
            [self detach];
            [_panel message:@"Sharing suspended" detail:@"Window updates paused. Keep the simulator visible and select it again."];
            return;
        case F15_WINDOW_LOST:
            [self detach];
            [_panel message:@"Window stream stopped" detail:@"The selected stream ended. Select the simulator again to start a new review."];
            return;
        default:
            [self detach];
            [_panel message:@"Picture unavailable" detail:@"The window did not provide a complete, timed image in the expected format."];
            return;
    }
}

- (void)display:(f15_visual_result)result {
    if (result.status == F15_VISUAL_ERROR || result.status == F15_VISUAL_INVALID)
        [self detach];
    _expires = result.expires_ms;
    [_panel show:result];
}

- (BOOL)endNativeAt:(uint64_t)now {
    if (_trial.demo) return NO;
    if (now < _nativeStart) {
        [self detach];
        [_panel message:@"Clock unavailable" detail:@"The Mac clock changed. Select the window again to start a new review."];
        return YES;
    }
    const auto elapsed = now - _nativeStart;
    if (elapsed >= f15standard::duration) {
        [self detach];
        [_panel message:@"30-second check finished" detail:@"The display has cleared. Select the window again to repeat the test."];
        return YES;
    }
    self.window.title = [NSString stringWithFormat:@"F15 Window Review   ·   1440 × 540   ·   %llu s left",
        (unsigned long long)((f15standard::duration - elapsed + 999) / 1000)];
    return NO;
}

- (void)inspect:(const uint8_t *)image time:(uint64_t)time {
    // A slow recognition pass must not make an old window picture current.
    const uint64_t session = _generation;
    [self expire];
    if (session != _generation) return;
    f15_visual_push(&_review, _now(), time, image, F15_WINDOW_BYTES);
    const auto checked = _now();
    const auto result = f15_visual_tick(&_review, checked);
    if ([self endNativeAt:checked]) return;
    [self display:result];
    if (session != _generation) return;
    if (time > _lastSample) {
        _lastSample = time;
        if (result.status == F15_VISUAL_EXPIRED) ++_trial.expiries;
        _trial.observeNative(result, unsigned(time - _nativeStart), unsigned(checked - time));
        [self totals];
    }
    [self expire];
}

- (void)expire {
    if (_standard.start) [self refreshStandard];
    if (!_nativeStart) return;
    const auto now = _now();
    if ([self endNativeAt:now]) return;
    if (_expires) {
        const auto result = f15_visual_tick(&_review, now);
        if (!result.expires_ms) {
            if (result.status == F15_VISUAL_EXPIRED) {
                ++_trial.expiries;
                _trial.separate = true;
                [self totals];
            }
            [self display:result];
        }
    }
}

- (void)example:(id)sender {
    [self begin:@"Synthetic example"];
    _demoStart = _now();
    if (!_demoStart) {
        [self detach];
        [_panel message:@"Clock unavailable" detail:@"The Mac could not supply a display clock. Start a new example to retry."];
        return;
    }
    if (sender == _panel.dayDemo) {
        _trial.demo = true;
        _demoStep = 0;
        [_panel startStandard:YES];
        _standard.begin(_demoStart);
        [self refreshStandard];
        return;
    }
    [self beginNative:_demoStart];
    _demoStep = -1;
    [_panel area:{F15_WINDOW_WIDTH, F15_WINDOW_HEIGHT, 1, 0, 0} adjustable:NO];
    [self tick:nil];
}

- (void)tick:(NSTimer *)timer {
    if ([self pickerTimedOut] || [self pauseExpired]) return;
    [self expire];
    if (!_demoStart) return;
    if (_standard.start) {
        // The same freshness checks and pixel reader as a shared Standard
        // window. Skip missed ticks instead of inventing duplicate samples.
        const NSInteger step = NSInteger((_standard.clock - _demoStart) / 250);
        if (step == _demoStep) return;
        _demoStep = step;
        [self inspectStandard:_demoStart + step * 250 idleLayout:false];
        std::memset(_standardPixels, 0, sizeof _standardPixels);
        return;
    }
    // Feed the same visual reader as a window. Each 4 s segment gives
    // five observations, then a pause long enough to show expiry.
    const uint64_t elapsed = _now() - _demoStart;
    if (elapsed >= 8000) {
        [self detach];
        [_panel message:@"Example complete" detail:@"Two simulated turns and two gaps. Choose a window to check the real layout."];
        return;
    }
    const NSInteger step = NSInteger(elapsed / 500);
    if (step == _demoStep || step % 8 >= 5) return;
    _demoStep = step;
    const bool first = step < 8;
    auto sample = f15card_test::Banner(first, !first);
    [self inspect:sample.data() time:_demoStart + step*500];
}
@end

int main() {
    @autoreleasepool {
        NSApplication *app = NSApplication.sharedApplication;
        F15ReviewController *controller = [[F15ReviewController alloc]
            initWithClock:f15_window_now_ms sourceClass:F15WindowSource.class];
        app.delegate = controller;
        [app run];
        [controller close];
    }
    return 0;
}
