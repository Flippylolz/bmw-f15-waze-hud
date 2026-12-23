// Generate the actual companion window at a chosen physical pixel density.
#pragma once
#include "f15_visual_review.h"
#include <cassert>
#define main F15FixtureMain
#import "../tools/window_fixture.mm"
#undef main

@interface FixtureTestController : F15FixtureController
@end
@implementation FixtureTestController
- (void)showWindow:(id)sender { assert(!self.window.visible); }
@end

namespace {
using Pixels = std::vector<uint8_t>;

Pixels draw(NSView *view, CGFloat scale) {
    Pixels pixels(F15_VISUAL_BYTES);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(pixels.data(), F15_VISUAL_WIDTH, F15_VISUAL_HEIGHT,
        8, 4 * F15_VISUAL_WIDTH, space, kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
    assert(ctx);
    CGContextScaleCTM(ctx, scale, scale);
    NSGraphicsContext *offscreen = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    [view displayRectIgnoringOpacity:view.bounds inContext:offscreen];
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    return pixels;
}
} // namespace
