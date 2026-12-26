// A synthetic source for the macOS picker. This process only draws its own window.
#import <AppKit/AppKit.h>
#include "banner_fixture.hpp"

namespace {
using f15card_test::Banner;
constexpr NSUInteger steps = 12; // Three seconds at four visible changes per second.
constexpr NSUInteger phaseCount = 8;

CGImageRef picture(bool right, bool split, bool returning) {
    Banner source(right, split);
    if (returning) {
        source.returning(right,split);
        if (split) {
            // Light text on a dark tile. Keep the surrounding neutral
            // field untouched so a changing card cannot borrow an arrow.
            for (int y=19; y<163; ++y) for (int x=880; x<1422; ++x) {
                auto p=source.data()+y*source.stride+4*x;
                p[0]=p[1]=p[2]=p[0] ? 48 : 245;
            }
        }
    }
    NSData *bytes = [NSData dataWithBytes:source.data() length:source.size()];
    CGDataProviderRef data = CGDataProviderCreateWithCFData((__bridge CFDataRef)bytes);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef result = CGImageCreate(Banner::width, Banner::height, 8, 32, source.stride, space,
        kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst, data, nullptr, false,
        kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(data);
    return result;
}

void text(NSString *value, CGFloat x, CGFloat y, CGFloat size, NSColor *ink, NSFontWeight weight) {
    [value drawAtPoint:NSMakePoint(x, y) withAttributes:@{
        NSFontAttributeName: [NSFont systemFontOfSize:size weight:weight],
        NSForegroundColorAttributeName: ink
    }];
}
} // namespace

@interface F15SyntheticView : NSView
@property NSUInteger tick;
@end

@implementation F15SyntheticView {
    CGImageRef _cards[phaseCount];
}
- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    _cards[0] = picture(true, false, false);
    _cards[2] = picture(false, true, false);
    _cards[4] = picture(false, true, true);
    _cards[5] = picture(false, false, true);
    _cards[6] = picture(true, false, true);
    return self;
}
- (void)dealloc {
    for (auto card : _cards) if (card) CGImageRelease(card);
}
- (BOOL)isOpaque { return YES; }
- (BOOL)mouseDownCanMoveWindow { return YES; }
- (void)drawRect:(NSRect)dirty {
    // AppKit's unflipped view uses points. Cancel only its backing scale,
    // keeping the source at exactly one original pixel per backing pixel.
    const CGFloat unit = self.bounds.size.width / Banner::width;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    [NSGraphicsContext saveGraphicsState];
    CGContextScaleCTM(ctx, unit, unit);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
    const NSRect area = NSMakeRect(0, 0, Banner::width, Banner::height);
    const NSUInteger phase = _tick / steps;
    if (!_cards[phase]) {
        [[NSColor colorWithSRGBRed:128/255.0 green:128/255.0 blue:128/255.0 alpha:1] setFill];
        NSRectFill(area);
    } else {
        CGContextDrawImage(ctx, area, _cards[phase]);
    }

    // Leave the entire recognition area untouched. The progress bar changes
    // even during blank phases so a static-window filter receives new frames.
    NSColor *blue = [NSColor colorWithSRGBRed:0.35 green:0.81 blue:1 alpha:1];
    NSColor *gray = [NSColor colorWithSRGBRed:0.76 green:0.82 blue:0.9 alpha:1];
    [[NSColor colorWithSRGBRed:0.04 green:0.08 blue:0.14 alpha:1] setFill];
    NSRectFill(NSMakeRect(0, 0, Banner::width, 320));
    [blue setFill];
    NSRectFill(NSMakeRect(0, 312, Banner::width * (_tick % steps + 1) / steps, 8));
    NSArray *titles = @[@"Full screen  ·  Right in 100 m", @"Blank  ·  No turn",
                        @"Dashboard  ·  Left in 100 m", @"Blank  ·  No turn",
                        @"Dark Dashboard  ·  U-turn left in 100 m",
                        @"Full screen  ·  U-turn left in 100 m",
                        @"Full screen  ·  U-turn right in 100 m", @"Blank  ·  No turn"];
    text(@"SYNTHETIC    /    F15 WINDOW", 54, 247, 24, blue, NSFontWeightBold);
    text([NSString stringWithFormat:@"%lu / %lu", (unsigned long)phase + 1, (unsigned long)phaseCount],
         1290, 245, 26, gray, NSFontWeightMedium);
    text(titles[phase], 51, 166, 52, NSColor.whiteColor, NSFontWeightSemibold);
    text(@"In F15 Window Review, choose F15 Synthetic Window.", 54, 92, 31,
         NSColor.whiteColor, NSFontWeightMedium);
    text(@"1440 × 540 px   ·   Left 0, Top 0   ·   Drag to move   ·   Esc to close",
         54, 43, 26, gray, NSFontWeightRegular);
    [NSGraphicsContext restoreGraphicsState];
}
@end

// Borderless windows need to opt in to receive keyboard focus.
@interface F15SyntheticWindow : NSWindow
@end
@implementation F15SyntheticWindow
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }
@end

@interface F15FixtureController : NSWindowController <NSApplicationDelegate, NSWindowDelegate>
@property(readonly) F15SyntheticView *panel;
@property(readonly) NSButton *exitButton;
@property(readonly) NSTimer *timer;
@end

@implementation F15FixtureController
- (instancetype)init {
    NSWindow *window = [[F15SyntheticWindow alloc] initWithContentRect:NSMakeRect(0, 0, 720, 270)
        styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    self = [super initWithWindow:window];
    window.title = @"F15 Synthetic Window";
    window.releasedWhenClosed = NO;
    window.hasShadow = NO;
    window.movableByWindowBackground = YES;
    window.restorable = NO;
    window.colorSpace = NSColorSpace.sRGBColorSpace;
    _panel = [[F15SyntheticView alloc] initWithFrame:window.contentView.bounds];
    window.contentView = _panel;
    _exitButton = [NSButton buttonWithTitle:@"Close" target:self action:@selector(closeFixture:)];
    _exitButton.keyEquivalent = @"\e";
    [_panel addSubview:_exitButton];
    window.delegate = self;
    [self resizeForScale:window.backingScaleFactor];
    [window center];
    return self;
}
- (void)resizeForScale:(CGFloat)scale {
    [self.window setContentSize:NSMakeSize(Banner::width / scale, Banner::height / scale)];
    _exitButton.frame = NSMakeRect(1170 / scale, 48 / scale, 224 / scale, 74 / scale);
    _panel.needsDisplay = YES;
}
- (void)windowDidChangeBackingProperties:(NSNotification *)notification {
    [self resizeForScale:self.window.backingScaleFactor];
}
- (void)advance:(NSTimer *)timer {
    _panel.tick = (_panel.tick + 1) % (phaseCount * steps);
    _panel.needsDisplay = YES;
}
- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    NSMenu *bar = [NSMenu new];
    NSMenuItem *app = [bar addItemWithTitle:@"" action:nullptr keyEquivalent:@""];
    app.submenu = [NSMenu new];
    [app.submenu addItemWithTitle:@"Close Window" action:@selector(closeFixture:) keyEquivalent:@"w"].target = self;
    [app.submenu addItemWithTitle:@"Quit F15 Synthetic Window" action:@selector(terminate:) keyEquivalent:@"q"];
    NSApp.mainMenu = bar;
    _timer = [NSTimer scheduledTimerWithTimeInterval:0.25 target:self selector:@selector(advance:)
                                          userInfo:nil repeats:YES];
    [self showWindow:nil];
}
- (void)closeFixture:(id)sender { [self close]; }
- (void)windowWillClose:(NSNotification *)notification { [_timer invalidate]; }
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app { return YES; }
@end

int main() {
    @autoreleasepool {
        NSApplication *app = NSApplication.sharedApplication;
        F15FixtureController *controller = [F15FixtureController new];
        app.delegate = controller;
        [app run];
        [controller close];
    }
    return 0;
}
