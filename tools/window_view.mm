// Window contents are never drawn here. Only the local, rendered candidate
// and a schematic of the chosen area can appear on the panel.
#import "window_view.h"

namespace {
NSColor *color(unsigned rgb) {
    return [NSColor colorWithSRGBRed:(rgb >> 16) / 255.0 green:((rgb >> 8) & 255) / 255.0
                               blue:(rgb & 255) / 255.0 alpha:1];
}
void fill(NSRect rect, NSColor *ink, CGFloat radius = 0) {
    [ink setFill];
    [[NSBezierPath bezierPathWithRoundedRect:rect xRadius:radius yRadius:radius] fill];
}
void line(NSPoint start, NSPoint end, unsigned rgb, CGFloat width) {
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:start];
    [path lineToPoint:end];
    path.lineWidth = width;
    [color(rgb) setStroke];
    [path stroke];
}
NSTextField *label(NSView *view, NSRect r, NSString *text, CGFloat size, unsigned rgb,
                   NSFontWeight weight = NSFontWeightRegular) {
    NSTextField *f = [NSTextField labelWithString:text];
    f.font = [NSFont systemFontOfSize:size weight:weight];
    f.textColor = color(rgb);
    f.frame = r;
    [view addSubview:f];
    return f;
}
NSButton *button(NSView *view, NSRect r, NSString *title) {
    NSButton *btn = [NSButton buttonWithTitle:title target:nil action:nullptr];
    btn.controlSize = NSControlSizeLarge;
    btn.frame = r;
    [view addSubview:btn];
    return btn;
}
NSTextField *input(NSView *view, CGFloat x, NSString *title) {
    label(view, NSMakeRect(x, 355, 86, 20), title, 12, 0xC2CEDD, NSFontWeightMedium);
    NSTextField *f = [NSTextField textFieldWithString:@"0"];
    f.frame = NSMakeRect(x, 379, 75, 27);
    f.font = [NSFont monospacedDigitSystemFontOfSize:15 weight:NSFontWeightRegular];
    f.alignment = NSTextAlignmentCenter;
    f.accessibilityLabel = title;
    [view addSubview:f];
    return f;
}
NSImage *rendered(const uint8_t *bgra) {
    constexpr int w = F15_VISUAL_PREVIEW_WIDTH, h = F15_VISUAL_PREVIEW_HEIGHT;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
        pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
        isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:w*4 bitsPerPixel:32];
    uint8_t *p = rep.bitmapData;
    // The F15 drawing is premultiplied white ink on a transparent ground.
    for (size_t i = 0; i < F15_VISUAL_PREVIEW_BYTES; i += 4) {
        p[i] = bgra[i + 2]; p[i + 1] = bgra[i + 1];
        p[i + 2] = bgra[i]; p[i + 3] = bgra[i + 3];
    }
    NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(w, h)];
    [image addRepresentation:rep];
    return image;
}
} // namespace

@implementation F15ReviewPanel {
    NSTextField *_badge, *_empty, *_cropHint;
    f15_window_spec _region;
    unsigned _matches;
    BOOL _active;
}

- (BOOL)isFlipped { return YES; }

- (instancetype)init {
    self = [super initWithFrame:NSMakeRect(0, 0, 844, 602)];
    self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    label(self, NSMakeRect(59, 23, 370, 18), @"X5 F15     /     CARPLAY", 12, 0x9CC2F0, NSFontWeightSemibold);
    label(self, NSMakeRect(25, 45, 600, 41), @"Waze window review", 29, 0xF5F8FF, NSFontWeightSemibold);
    _badge = label(self, NSMakeRect(629, 41, 186, 26), @"", 13, 0xCED9E6, NSFontWeightMedium);
    _badge.alignment = NSTextAlignmentRight;
    label(self, NSMakeRect(45, 117, 230, 20), @"WINDSHIELD PREVIEW", 11, 0xB5C9E1, NSFontWeightSemibold);
    label(self, NSMakeRect(393, 117, 111, 20), @"286 × 150", 11, 0xB5C9E1);
    _empty = label(self, NSMakeRect(32, 188, 440, 26), @"No turn to show", 17, 0x8397AD, NSFontWeightMedium);
    _empty.alignment = NSTextAlignmentCenter;
    _picture = [[NSImageView alloc] initWithFrame:NSMakeRect(109, 128, 286, 150)];
    _picture.imageScaling = NSImageScaleNone;
    [self addSubview:_picture];

    _heading = label(self, NSMakeRect(506, 105, 315, 31), @"", 21, 0xF5F8FF, NSFontWeightSemibold);
    _note = [NSTextField wrappingLabelWithString:@""];
    _note.frame = NSMakeRect(506, 142, 309, 60);
    _note.font = [NSFont systemFontOfSize:14];
    _note.textColor = color(0xB9C9DB);
    [self addSubview:_note];
    NSArray<NSString *> *keys = @[@"Matching samples", @"Window pixels", @"Card layout"];
    NSMutableArray *values = [NSMutableArray array];
    for (NSUInteger i = 0; i < keys.count; ++i) {
        const CGFloat y = 224 + 30 * i;
        label(self, NSMakeRect(506, y, 156, 20), keys[i], 13, 0x9FB1C9);
        NSTextField *v = label(self, NSMakeRect(657, y, 158, 20), @"—", 13, 0xF1F6FF, NSFontWeightMedium);
        v.alignment = NSTextAlignmentRight;
        [values addObject:v];
    }
    _counter = values[0]; _dimension = values[1]; _layout = values[2];

    label(self, NSMakeRect(185, 351, 290, 22), @"CarPlay area  ·  1440 × 540", 15, 0xF2F5FB, NSFontWeightSemibold);
    _cropHint = [NSTextField wrappingLabelWithString:@""];
    _cropHint.frame = NSMakeRect(185, 377, 292, 42);
    _cropHint.textColor = color(0xB7C7DA);
    _cropHint.font = [NSFont systemFontOfSize:13];
    [self addSubview:_cropHint];
    _left = input(self, 497, @"Left (px)");
    _top = input(self, 593, @"Top (px)");
    _apply = button(self, NSMakeRect(683, 373, 119, 39), @"Apply area");
    NSArray<NSString *> *names = @[@"Pictures checked", @"Full-screen matches", @"Dashboard matches", @"Expiries"];
    NSMutableArray *counts = [NSMutableArray array];
    for (NSUInteger i = 0; i < names.count; ++i) {
        const CGFloat x = 25 + i*201;
        label(self, NSMakeRect(x, 450, 174, 18), names[i], 12, 0xA7B8CF, NSFontWeightMedium);
        NSTextField *value = label(self, NSMakeRect(x, 469, 166, 25), @"0", 18, 0xF5F8FF, NSFontWeightSemibold);
        value.accessibilityLabel = names[i];
        [counts addObject:value];
    }
    _counts = [counts copy];
    _choose = button(self, NSMakeRect(20, 512, 190, 43), @"Choose window…");
    _choose.bezelColor = color(0x156AC6);
    _example = button(self, NSMakeRect(213, 512, 146, 43), @"Try example");
    _stop = button(self, NSMakeRect(362, 512, 107, 43), @"Stop");
    _stop.keyEquivalent = @"\e";
    NSTextField *boundary = label(self, NSMakeRect(474, 523, 343, 21), @"Mac only   /   No vehicle connection",
                                    13, 0xBCD0E6, NSFontWeightMedium);
    boundary.alignment = NSTextAlignmentRight;
    label(self, NSMakeRect(25, 561, 806, 24),
          @"Choose only the simulator or the synthetic test window. The review saves no pictures, sound or locations.",
          12, 0x9CACBF);
    return self;
}

// Draw the guide, never the selected window. The road is a fixed illustration.
- (void)drawRect:(NSRect)dirty {
    fill(self.bounds, color(0x10151E));
    const unsigned stripe[] = {0x7CCAF9, 0x3371CE, 0xFF554B};
    for (int i = 0; i < 3; ++i)
        line(NSMakePoint(29 + 7*i, 37), NSMakePoint(34 + 7*i, 24), stripe[i], 5);
    NSBezierPath *glass = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(27, 99, 450, 215)
                                                        xRadius:13 yRadius:13];
    NSGradient *sky = [[NSGradient alloc] initWithStartingColor:color(0x0B111B)
                                                   endingColor:color(0x213550)];
    [sky drawInBezierPath:glass angle:90];
    [NSGraphicsContext saveGraphicsState];
    [glass addClip];
    fill(NSMakeRect(27, 259, 450, 55), color(0x0B111B));
    for (int i = 0; i < 57; ++i) {
        const int h = 2 + ((i*29+17) % 7);
        fill(NSMakeRect(27 + i*8, 259-h, 9, h), color(0x172335));
        fill(NSMakeRect(27 + i*8, 260, 2, 1), color(0x627287));
    }
    for (int side = -1; side <= 1; side += 2) {
        line(NSMakePoint(252 + side*12, 260), NSMakePoint(252 + side*193, 320), 0x52667D, 1.2);
        for (int j = 0; j < 4; ++j) {
            double from = j*j*4, to = from + 2 + 3*j;
            line(NSMakePoint(252 + side*(3+from), 260 + from),
                 NSMakePoint(252 + side*(3+to), 260 + to), 0x67788C, 0.8 + j*0.55);
        }
    }
    [NSGraphicsContext restoreGraphicsState];
    [color(0x304159) setStroke];
    [glass stroke];

    for (unsigned i = 0; i < 2; ++i)
        fill(NSMakeRect(508+157*i, 207, 151, 4), color(i < _matches ? 0x66D9B6 : 0x324359), 2);

    fill(NSMakeRect(27, 332, 790, 100), color(0x1C2634), 12);
    const double w = MAX(_region.width, uint32_t(F15_WINDOW_WIDTH));
    const double h = MAX(_region.height, uint32_t(F15_WINDOW_HEIGHT));
    const double k = MIN(117/w, 61/h);
    const CGFloat x = 106-w*k/2, y = 382-h*k/2;
    fill(NSMakeRect(x-2, y-2, w*k+4, h*k+4), color(0x627287), 5);
    fill(NSMakeRect(x, y, w*k, h*k), color(0x111823), 3);
    NSRect area = NSMakeRect(x+_region.x*k+2, y+_region.y*k+2,
                             k*F15_WINDOW_WIDTH-4, k*F15_WINDOW_HEIGHT-4);
    fill(area, color(_active ? 0x315A83 : 0x283D54), 2);
    [color(0x83BDF3) setStroke];
    [NSBezierPath strokeRect:area];
}

- (void)checked:(NSUInteger)checked full:(NSUInteger)full dashboard:(NSUInteger)dashboard expired:(NSUInteger)expired {
    const NSUInteger values[] = {checked,full,dashboard,expired};
    for (NSUInteger i = 0; i < 4; ++i)
        _counts[i].stringValue = [NSString stringWithFormat:@"%lu", (unsigned long)values[i]];
}

- (void)source:(NSString *)label active:(BOOL)active {
    _active = active;
    _badge.stringValue = label;
    _badge.textColor = color(active ? 0x73DBBD : 0xA7B8CF);
    _choose.enabled = _example.enabled = !active;
    _stop.enabled = active;
    self.needsDisplay = YES;
}

- (void)area:(f15_window_spec)spec adjustable:(BOOL)adjustable {
    _region = spec;
    _dimension.stringValue = spec.width ? F15Dimensions(spec.width, spec.height) : @"—";
    _top.stringValue = [NSString stringWithFormat:@"%u", spec.y];
    _left.stringValue = [NSString stringWithFormat:@"%u", spec.x];
    _left.enabled = _top.enabled = _apply.enabled = adjustable;
    _cropHint.stringValue = adjustable ? @"Enter the top-left corner in window pixels, then apply to start a fresh check."
        : @"Use original pixels. Larger windows can include a toolbar above the map.";
    self.needsDisplay = YES;
}

- (void)message:(NSString *)title detail:(NSString *)detail {
    _picture.image = nil;
    _picture.accessibilityLabel = @"Blank windshield preview";
    _empty.hidden = NO;
    _heading.stringValue = title;
    _note.stringValue = detail;
    _matches = 0;
    _layout.stringValue = @"—";
    _counter.stringValue = @"0 of 2";
    self.needsDisplay = YES;
}

- (void)showTurn:(f15_visual_result)result {
    NSString *turn = result.direction == F15_VISUAL_LEFT ? @"Left" : @"Right";
    _heading.stringValue = [NSString stringWithFormat:@"%@  ·  %s %s", turn, result.digits, result.unit];
    _note.stringValue = @"Two pictures agree. This visual match cannot confirm a route or guide a driver.";
    _picture.image = rendered(result.bgra);
    _picture.accessibilityLabel = _heading.stringValue;
    _empty.hidden = YES;
    _layout.stringValue = result.layout == F15_VISUAL_FULL ? @"Full screen" : @"Dashboard";
    _matches = 2;
    _counter.stringValue = @"2 of 2";
    self.needsDisplay = YES;
}

- (void)show:(f15_visual_result)result {
    switch (result.status) {
        case F15_VISUAL_READY:
            [self showTurn:result];
            break;
        case F15_VISUAL_WAITING:
            [self message:@"Checking a turn" detail:@"One match so far. The next fresh picture needs the same arrow and distance."];
            _matches = 1;
            _counter.stringValue = @"1 of 2";
            break;
        case F15_VISUAL_EXPIRED:
            [self message:@"Preview expired" detail:@"No fresh match within 1.2 seconds. Two new pictures are needed."];
            break;
        case F15_VISUAL_BLANK:
            [self message:@"No clear turn" detail:@"Keep the full Waze banner visible. Only ordinary left and right turns can appear."];
            break;
        case F15_VISUAL_STALE:
            [self message:@"Late picture" detail:@"The picture arrived too late or out of order. The preview has cleared."];
            break;
        default: // An invalid or failed observation must always withdraw the picture.
            [self message:@"Review stopped" detail:@"The picture or clock could not be verified. Choose the window again."];
            break;
    }
}
@end
