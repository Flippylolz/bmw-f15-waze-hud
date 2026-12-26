// Exercise only our generated content in memory. Never order a window on screen.
#include "f15_visual_review.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include "window_drawing.hpp"

@interface FixtureTestApp : NSApplication
@property NSMenu *testMenu;
@end
@implementation FixtureTestApp
- (void)run { /* No application event loop. */ }
- (void)setMainMenu:(NSMenu *)menu { self.testMenu = menu; }
@end

namespace {
// Check the four text rows without depending on a particular system font.
bool hasInk(const Pixels &pixels, unsigned top, unsigned bottom) {
    for (unsigned y = top; y < bottom; ++y)
        for (unsigned x = 48; x < 1100; ++x)
            if (pixels[4 * (y * F15_VISUAL_WIDTH + x) + 1] > 170) return true;
    return false;
}

void exercise(FixtureTestController *app, CGFloat scale) {
    [app resizeForScale:scale];
    assert(app.window.frame.size.width * scale == F15_VISUAL_WIDTH);
    assert(app.window.frame.size.height * scale == F15_VISUAL_HEIGHT);
    assert(NSEqualSizes(app.window.frame.size, app.panel.bounds.size));
    assert(NSContainsRect(app.panel.bounds, app.exitButton.frame));
    f15_visual_review review;
    f15_visual_begin(&review,1);
    uint64_t now = 10000;
    for (unsigned phase = 0; phase < 8; ++phase) {
        const bool right = phase == 0 || phase == 6;
        const bool blank = phase == 1 || phase == 3 || phase == 7;
        const bool split = phase == 2 || phase == 4;
        const bool returning = phase >= 4 && phase <= 6;
        Banner expected(right, split);
        if (returning) expected.returning(right,split);
        if (phase == 4) {
            for (int j=0; j<144; ++j) for (int i=0; i<542; ++i) {
                auto dst=expected.data()+expected.stride*(j+19)+4*(880+i);
                std::fill_n(dst, 3, *dst==0 ? 245 : 48);
            }
        }
        if (blank) std::fill(expected.bytes.begin(), expected.bytes.end(), 128);
        for (size_t i = 3; i < expected.size(); i += 4) expected.bytes[i] = 255;
        for (unsigned step = 0; step < 12; ++step) @autoreleasepool {
            assert(app.panel.tick == phase * 12 + step);
            const auto pixels = draw(app.panel, scale);
            // Compare every pixel above the instructions, including both card origins.
            assert(!std::memcmp(pixels.data(), expected.data(), 220 * expected.stride));
            const size_t edge = 4 * (224 * F15_VISUAL_WIDTH + (step + 1) * 120);
            assert(pixels[edge - 4] > 200 && (step == 11 || pixels[edge] < 100));
            if (!step) {
                assert(hasInk(pixels, 250, 300) && hasInk(pixels, 307, 385));
                assert(hasInk(pixels, 400, 450) && hasInk(pixels, 460, 507));
            }
            const auto r = f15_visual_push(&review, now, now, pixels.data(), pixels.size());
            if (blank) assert(r.status == F15_VISUAL_BLANK && !r.bgra);
            else if (!step) assert(r.status == F15_VISUAL_WAITING && !r.bgra);
            else {
                assert(r.status == F15_VISUAL_READY && r.bgra && r.expires_ms == now + 1200);
                const int arrow = returning ? (right ? F15_VISUAL_UTURN_RIGHT : F15_VISUAL_UTURN_LEFT)
                                            : (right ? F15_VISUAL_RIGHT : F15_VISUAL_LEFT);
                assert(r.direction == arrow);
                assert(r.layout == (split ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
                assert(!std::strcmp(r.digits, "100") && !std::strcmp(r.unit, "m"));
            }
            [app advance:app.timer];
            now += 250;
        }
    }
    assert(!app.panel.tick && !app.window.visible);
}
} // namespace

int main() {
    @autoreleasepool {
        FixtureTestApp *test = [FixtureTestApp sharedApplication];
        assert([NSApp isKindOfClass:FixtureTestApp.class] && !F15FixtureMain());
        FixtureTestController *app = [FixtureTestController new];
        NSNotification *notice = [NSNotification notificationWithName:@"Generated" object:nil];
        [app applicationDidFinishLaunching:notice];
        assert(!app.window.visible && app.window.styleMask == NSWindowStyleMaskBorderless);
        assert(!app.window.hasShadow && app.window.canBecomeKeyWindow && app.window.canBecomeMainWindow);
        assert(app.window.movableByWindowBackground && app.panel.mouseDownCanMoveWindow && app.panel.opaque);
        assert([app.window.title isEqual:@"F15 Synthetic Window"]);
        assert([app.window.colorSpace isEqual:NSColorSpace.sRGBColorSpace]);
        assert([app applicationShouldTerminateAfterLastWindowClosed:test]);
        assert(app.timer.valid && app.timer.timeInterval == 0.25);
        [app windowDidChangeBackingProperties:notice];
        exercise(app, 1);
        exercise(app, 2);
        NSMenu *menu = [test.testMenu itemAtIndex:0].submenu;
        assert([[menu itemAtIndex:0].keyEquivalent isEqual:@"w"]);
        assert([menu itemAtIndex:0].action == app.exitButton.action);
        assert([[menu itemAtIndex:1].keyEquivalent isEqual:@"q"]);
        assert([menu itemAtIndex:1].action == @selector(terminate:));
        assert([app.exitButton.keyEquivalent isEqual:@"\e"]);
        assert([test sendAction:app.exitButton.action to:app.exitButton.target from:app.exitButton]);
        assert(!app.timer.valid && !app.window.visible);
    }
    std::puts("Synthetic window passed. Two offscreen cycles, pixel equality and visual matches at 1× and 2×.");
}
