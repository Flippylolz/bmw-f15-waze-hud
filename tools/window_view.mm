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
    label(view, NSMakeRect(x, 43, 86, 20), title, 12, 0xC2CEDD, NSFontWeightMedium);
    NSTextField *f = [NSTextField textFieldWithString:@"0"];
    f.frame = NSMakeRect(x, 12, 75, 27);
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
    NSTextField *_badge, *_empty, *_cropHint, *_areaTitle;
    BOOL _standardMode;
    NSView *_offsets, *_automatic;
    NSImageView *_toneIcon;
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

    _areaTitle = label(self, NSMakeRect(185, 351, 290, 22), @"CarPlay area  ·  1440 × 540", 15, 0xF2F5FB, NSFontWeightSemibold);
    _cropHint = [NSTextField wrappingLabelWithString:@""];
    _cropHint.frame = NSMakeRect(185, 377, 292, 42);
    _cropHint.textColor = color(0xB7C7DA);
    _cropHint.font = [NSFont systemFontOfSize:13];
    [self addSubview:_cropHint];
    _offsets = [[NSView alloc] initWithFrame:NSMakeRect(497, 354, 310, 64)];
    [self addSubview:_offsets];
    _left = input(_offsets, 0, @"Left (px)");
    _top = input(_offsets, 96, @"Top (px)");
    _apply = button(_offsets, NSMakeRect(186, 6, 119, 39), @"Apply area");
    _results = button(self, NSMakeRect(503, 360, 185, 43), @"Review readings…");
    _results.bezelColor = color(0x235C9A);
    _forget = button(self, NSMakeRect(690, 360, 105, 43), @"Clear");
    _forget.accessibilityLabel = @"Clear test results";
    [self resultsAvailable:NO];

    _automatic = [[NSView alloc] initWithFrame:_offsets.frame];
    [self addSubview:_automatic];
    _automatic.hidden = YES;
    _units = [NSSegmentedControl segmentedControlWithLabels:@[@"m / km", @"ft / yd / mi"]
        trackingMode:NSSegmentSwitchTrackingSelectOne target:nil action:nullptr];
    _units.controlSize = NSControlSizeLarge;
    _units.frame = NSMakeRect(510, 362, 280, 40);
    _units.accessibilityLabel = @"Waze distance units";
    _units.hidden = YES;
    [self addSubview:_units];
    _toneIcon = [[NSImageView alloc] initWithFrame:NSMakeRect(23, 12, 42, 42)];
    _toneIcon.symbolConfiguration = [NSImageSymbolConfiguration configurationWithPointSize:25 weight:NSFontWeightMedium];
    [_automatic addSubview:_toneIcon];
    label(_automatic, NSMakeRect(82, 33, 210, 22), @"Automatic appearance", 13, 0xB7C7DA, NSFontWeightMedium);
    _appearanceStatus = label(_automatic, NSMakeRect(82, 5, 210, 27), @"Day / night", 18,
                              0xF5F8FF, NSFontWeightSemibold);
    NSArray<NSString *> *names = @[@"Pictures checked", @"Full-screen cards", @"Dashboard cards", @"Map shapes", @"Expiries"];
    NSMutableArray *counts = [NSMutableArray array];
    for (NSUInteger i = 0; i < names.count; ++i) {
        const CGFloat x = 25 + i*163;
        label(self, NSMakeRect(x, 450, 150, 18), names[i], 12, 0xA7B8CF, NSFontWeightMedium);
        NSTextField *value = label(self, NSMakeRect(x, 469, 150, 25), @"0", 18, 0xF5F8FF, NSFontWeightSemibold);
        value.accessibilityLabel = names[i];
        [counts addObject:value];
    }
    _counts = [counts copy];
    _choose = button(self, NSMakeRect(20, 512, 190, 43), @"Choose window…");
    _choose.bezelColor = color(0x156AC6);
    _example = button(self, NSMakeRect(213, 512, 146, 43), @"Try example");
    _dayDemo = button(self, NSMakeRect(362, 512, 189, 43), @"Day & night demo");
    _standard = button(self, _choose.frame, @"Test Standard");
    _standard.bezelColor = color(0x156AC6);
    _standard.hidden = YES;
    _manual = button(self, _example.frame, @"Manual area…");
    _manual.hidden = YES;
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
    if (_standardMode) area.size = NSMakeSize(k*1480-4, k*888-4);
    fill(area, color(_active ? 0x315A83 : 0x283D54), 2);
    [color(0x83BDF3) setStroke];
    [NSBezierPath strokeRect:area];
}

- (void)checked:(NSUInteger)checked full:(NSUInteger)full dashboard:(NSUInteger)dashboard
         shapes:(NSUInteger)shapes expired:(NSUInteger)expired {
    const NSUInteger values[] = {checked,full,dashboard,shapes,expired};
    for (NSUInteger i = 0; i < _counts.count; ++i)
        _counts[i].stringValue = [NSString stringWithFormat:@"%lu", (unsigned long)values[i]];
}

- (void)resultsAvailable:(BOOL)available {
    _results.hidden = _forget.hidden = !available;
    _offsets.hidden = available;
    if (available) {
        _areaTitle.stringValue = @"Test results  ·  Mac only";
        _cropHint.stringValue = @"Compare the past readings with Waze. Starting a new test clears these results.";
    }
}

- (void)source:(NSString *)label active:(BOOL)active {
    _units.hidden = YES;
    _standard.hidden = _manual.hidden = YES;
    _example.hidden = _choose.hidden = NO;
    _dayDemo.hidden = active;
    _stop.hidden = !active;
    _standardMode = NO;
    _automatic.hidden = YES;
    [self resultsAvailable:NO];
    _areaTitle.stringValue = active ? @"CarPlay area  ·  1440 × 540" : @"Apple Standard or 1440 × 540";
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
    if (!_active) _cropHint.stringValue = @"Choose a window or try a demo. Day and night are detected automatically.";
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

- (void)standardArea {
    using namespace f15standard;
    [self area:{windowWidth,windowHeight,2,originX,originY} adjustable:NO];
    _standardMode = YES;
    _automatic.hidden = NO;
    _offsets.hidden = YES;
    _areaTitle.stringValue = @"Apple Standard  ·  800 × 480";
    _cropHint.stringValue = @"Full screen or Dashboard. Only the turn card can supply a distance.";
    self.needsDisplay = YES;
}

- (void)offerUnits:(BOOL)standard {
    _standard.hidden = NO;
    _standard.title = standard ? @"Test Standard" : @"Use these units";
    _manual.hidden = !standard;
    _example.hidden = _choose.hidden = YES;
    if (standard) [self standardArea];
    _offsets.hidden = YES;
    _units.selectedSegment = -1;
    _manual.enabled = _standard.enabled = NO;
    _units.hidden = NO;
    _automatic.hidden = YES;
    _areaTitle.stringValue = @"Waze distance units";
    _cropHint.stringValue = @"Match the setting in Waze. Wrong units can make miles look like metres.";
    [self showStandard:f15standard::Display{} now:0];
    if (standard)
        [self message:@"Standard display found"
               detail:@"Select the units Waze uses, then choose Test Standard for a 30-second review."];
    else
        [self message:@"Check Waze units"
               detail:@"Select the units Waze uses. Continue only with an original 1440 × 540 image."];
}

- (void)startStandard:(BOOL)example {
    [self source:example ? @"Day & night demo" : @"Standard test" active:YES];
    [self standardArea];
}

- (void)showStandard:(const f15standard::Display&)view now:(uint64_t)now {
    using namespace f15standard;
    NSString *symbol;
    if (view.tone == Tone::light) {
        _appearanceStatus.stringValue = @"Light map";
        symbol = @"sun.max.fill";
        _toneIcon.contentTintColor = color(0xFFCA70);
    } else if (view.tone == Tone::dark) {
        _appearanceStatus.stringValue = @"Dark map";
        symbol = @"moon.stars.fill";
        _toneIcon.contentTintColor = color(0xA7C9FF);
    } else {
        _appearanceStatus.stringValue = @"Day / night";
        symbol = @"circle.lefthalf.filled";
        _toneIcon.contentTintColor = color(0x97AAC1);
    }
    _toneIcon.image = [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil];
    if (view.phase == Phase::confirmed) {
        [self show:view.full];
        if (view.then != Turn::none) {
            NSString *next = view.then == Turn::right ? @"Right" : @"Left";
            _note.stringValue = [NSString stringWithFormat:@"Then  ·  %@\nVisual match only. For parked tests.", next];
        }
        return;
    }
    if (view.phase == Phase::checking || view.phase == Phase::late || view.phase == Phase::unitConflict) {
        f15_visual_result first = {};
        first.status = view.phase == Phase::late ? F15_VISUAL_STALE :
                       view.phase == Phase::unitConflict ? F15_VISUAL_UNIT_CONFLICT : F15_VISUAL_WAITING;
        [self show:first];
        return;
    }
    if (view.phase == Phase::idleLayout) {
        [self message:@"Turn cleared" detail:@"The map looks idle. Two fresh turn cards must agree before the preview returns."];
        return;
    }
    if (view.phase == Phase::empty) {
        [self message:@"Waiting for Waze" detail:@"Show the turn card or the split Dashboard. Two new pictures must agree."];
        return;
    }

    // Only the Mac panel draws reminders. No cached distance or old live
    // image can reappear when a timer fires or the map becomes visible.
    const BOOL turn = view.phase == Phase::history;
    const BOOL fresh = view.phase == Phase::map;
    const BOOL hairpin = view.lastTurn == Turn::uLeft || view.lastTurn == Turn::uRight;
    const BOOL right = turn ? (view.lastTurn == Turn::right || view.lastTurn == Turn::uRight)
                            : view.shape == Trace::rightJog;
    const NSUInteger seconds = (now - view.seenAt) / 1000;
    NSString *direction = hairpin ? (right ? @"U-turn right" : @"U-turn left") : (right ? @"Right" : @"Left");
    NSString *caption;
    if (turn) {
        caption = [NSString stringWithFormat:@"Last seen  ·  %lu s ago", (unsigned long)seconds];
        [self message:[NSString stringWithFormat:@"Last seen  ·  %@", direction]
               detail:view.shape == Trace::absent
                   ? @"Current turn unknown. Two new pictures must agree to restore the distance."
                   : @"Dashboard map visible. This earlier turn has no current distance."];
        _picture.accessibilityLabel = [NSString stringWithFormat:@"%@. %@. Current turn unknown.", caption, direction];
    } else {
        caption = fresh ? @"Dashboard map" : [NSString stringWithFormat:@"Last map  ·  %lu s ago", (unsigned long)seconds];
        [self message:fresh ? @"Dashboard  ·  Map only" : @"Last map shape"
               detail:fresh ? @"This line follows the visible map. It cannot confirm a turn or distance."
                            : @"The last map shape may be out of date. Current turn unknown."];
        _picture.accessibilityLabel = [NSString stringWithFormat:@"%@. Map bends %@ then continues forward. No distance.",
                                        caption, direction];
    }
    _empty.hidden = YES;
    _layout.stringValue = fresh ? @"Dashboard map" : @"History only";
    if (fresh) {
        _matches = 2;
        _counter.stringValue = @"2 of 2";
    }
    _picture.image = [NSImage imageWithSize:NSMakeSize(286, 150) flipped:YES
                              drawingHandler:^BOOL(NSRect rect) {
        NSBezierPath *path = NSBezierPath.bezierPath;
        NSPoint (^point)(CGFloat, CGFloat) = ^NSPoint(CGFloat x, CGFloat y) {
            return NSMakePoint(right ? x : 286 - x, y);
        };
        if (hairpin) {
            [path moveToPoint:point(116, 87)];
            [path lineToPoint:point(116, 51)];
            [path curveToPoint:point(170, 51) controlPoint1:point(116, 15) controlPoint2:point(170, 15)];
            [path lineToPoint:point(170, 90)];
            [path moveToPoint:point(154, 74)];
            [path lineToPoint:point(170, 90)];
            [path lineToPoint:point(186, 74)];
        } else if (turn) {
            [path moveToPoint:point(114, 94)];
            [path lineToPoint:point(114, 71)];
            [path curveToPoint:point(146, 39) controlPoint1:point(114, 51) controlPoint2:point(126, 39)];
            [path lineToPoint:point(173, 39)];
            [path moveToPoint:point(155, 21)];
            [path lineToPoint:point(173, 39)];
            [path lineToPoint:point(155, 57)];
        } else {
            [path moveToPoint:point(121, 86)];
            [path lineToPoint:point(121, 56)];
            [path lineToPoint:point(165, 56)];
            [path lineToPoint:point(165, 19)];
        }
        path.lineWidth = 8;
        path.lineJoinStyle = NSLineJoinStyleRound;
        path.lineCapStyle = NSLineCapStyleRound;
        [color(fresh ? 0xBC9DFA : 0xBE985D) setStroke];
        [path stroke];
        if (!turn) {
            auto pin = point(121, 89);
            [color(fresh ? 0x49C3DC : 0xBE985D) setFill];
            [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(pin.x-7, pin.y-7,14,14)] fill];
        }
        NSDictionary *attributes = @{NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize:15 weight:NSFontWeightMedium],
                                     NSForegroundColorAttributeName: color(fresh ? 0xD6C3FB : 0xF5C47B)};
        [caption drawAtPoint:NSMakePoint((rect.size.width - [caption sizeWithAttributes:attributes].width) / 2, 108)
              withAttributes:attributes];
        return YES;
    }];
}

- (void)showTurn:(f15_visual_result)result {
    NSString *turn = result.direction == F15_VISUAL_LEFT ? @"Left" : @"Right";
    if (result.direction == F15_VISUAL_UTURN_LEFT) turn = @"U-turn left";
    if (result.direction == F15_VISUAL_UTURN_RIGHT) turn = @"U-turn right";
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
            [self message:@"No clear turn" detail:@"Keep the whole card visible. The reviewer checks left and right turns, including U-turns."];
            break;
        case F15_VISUAL_STALE:
            [self message:@"Late picture" detail:@"The picture arrived too late or out of order. The preview has cleared."];
            break;
        case F15_VISUAL_UNIT_CONFLICT:
            [self message:@"Check Waze units" detail:@"The label conflicts with your selection. Check the image or restart with the correct units."];
            break;
        default: // An invalid or failed observation must always withdraw the picture.
            [self message:@"Review stopped" detail:@"The picture or clock could not be verified. Choose the window again."];
            break;
    }
}
@end

@implementation F15ResultsPanel {
    NSTextField *_where, *_mapHeading, *_readingHeading, *_lagHeading, *_hint;
}

- (BOOL)isFlipped { return YES; }

- (void)drawRect:(NSRect)dirty {
    fill(self.bounds, color(0x10151E));
    for (unsigned i = 0; i < 8; i += 2)
        fill(NSMakeRect(26, 163+39*i, 792, 38), color(0x182432), 5);
}

- (instancetype)init {
    self = [super initWithFrame:NSMakeRect(0,0,844,602)];
    self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    label(self, NSMakeRect(29,23,400,21), @"PAST READINGS    /    MAC TEST", 12, 0x9CC2F0, NSFontWeightSemibold);
    label(self, NSMakeRect(27,44,380,43), @"Window results", 28, 0xF5F8FF, NSFontWeightSemibold);
    _where = label(self, NSMakeRect(367,54,450,24), @"", 15, 0xC0D3EB, NSFontWeightMedium);
    _where.alignment = NSTextAlignmentRight;
    _summary = label(self, NSMakeRect(29,92,790,26), @"", 14, 0xDAE6F4, NSFontWeightMedium);
    NSArray<NSString *> *keys = @[@"Elapsed (s)", @"Frames", @"State", @"Map", @"Recorded reading", @"Max lag"];
    static const CGFloat columns[] = {33, 180, 246, 363, 442, 730, 818};
    NSMutableArray *rows = [NSMutableArray array];
    NSMutableArray *ratings = [NSMutableArray array];
    for (unsigned i = 0; i < 9; ++i) {
        NSMutableArray *line = [NSMutableArray array];
        for (unsigned k = 0; k < keys.count; ++k) {
            NSRect r = NSMakeRect(columns[k], 133+39*i, columns[k+1]-columns[k]-4, 22);
            auto text = label(self, r, keys[k], 12, 0x98ADC9, NSFontWeightSemibold);
            if (i) {
                text.stringValue = @"";
                text.font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightRegular];
                text.textColor = color(0xDCE7F4);
                [line addObject:text];
            } else {
                if (k == 3) _mapHeading = text;
                if (k == 4) _readingHeading = text;
                if (k == 5) _lagHeading = text;
            }
        }
        if (i) {
            [rows addObject:line];
            auto choice = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(632,128+39*i,186,32) pullsDown:NO];
            choice.font = [NSFont systemFontOfSize:13];
            choice.hidden = YES;
            [self addSubview:choice];
            [ratings addObject:choice];
        }
    }
    _rows = [rows copy];
    _ratings = [ratings copy];
    _footnote = label(self, NSMakeRect(29,487,790,22), @"", 13, 0xB5C9E1);
    _hint = label(self, NSMakeRect(29,509,795,22), @"", 13, 0xB5C9E1);
    _previous = button(self, NSMakeRect(20,540,121,42), @"Previous");
    _next = button(self, NSMakeRect(142,540,98,42), @"Next");
    _page = label(self, NSMakeRect(253,552,220,21), @"", 13, 0xB3C9E5);
    _compare = button(self, NSMakeRect(485,540,175,42), @"Compare with Waze");
    _back = button(self, NSMakeRect(666,540,157,42), @"Back to review");
    _back.keyEquivalent = @"\e";
    _back.bezelColor = color(0x235C9A);
    return self;
}

- (void)render:(const f15results::Trial&)trial at:(unsigned)first reason:(NSString *)reason {
    using namespace f15standard;
    using namespace f15results;
    _compare.title = _comparing ? @"View timing" : @"Compare with Waze";
    _hint.stringValue = _comparing
        ? @"Rate every frame in a row together. If Waze changed or you missed part of a row, leave it unrated."
        : @"Check each match against Waze. Lag measures capture to review. A visual match cannot prove the route is current.";
    _mapHeading.hidden = _comparing;
    [_readingHeading setFrameOrigin:NSMakePoint(_comparing ? 363 : 442, 133)];
    _lagHeading.stringValue = _comparing ? @"Your check" : @"Max lag";
    [_lagHeading setFrameOrigin:NSMakePoint(_comparing ? 642 : 730, 133)];
    NSString *profile = trial.native ? @"1440 × 540" : @"Standard";
    _where.stringValue = [NSString stringWithFormat:@"%@%@   /   %@", trial.demo ? @"Generated  ·  " : @"", profile, reason];
    _summary.stringValue = [NSString stringWithFormat:
        @"%u checked     ·     %u match%@     ·     %u blank     ·     %u reminder%@     ·     %u map only     ·     %u expir%@",
        trial.pictures, trial.confirmed, trial.confirmed == 1 ? @"" : @"es", trial.blank(),
        trial.reminders, trial.reminders == 1 ? @"" : @"s", trial.maps,
        trial.expiries, trial.expiries == 1 ? @"y" : @"ies"];
    const unsigned limit = (unsigned)_rows.count;
    _previous.enabled = first != 0;
    _next.enabled = first + limit < trial.size;
    _page.stringValue = [NSString stringWithFormat:@"Page %u of %u    ·    %u group%@",
        1+first/limit, (trial.size+limit-1)/limit, trial.size, trial.size == 1 ? @"" : @"s"];
    _footnote.stringValue = trial.unlisted
        ? [NSString stringWithFormat:@"%u extra frames in totals only.   Unit conflicts %u   ·   Late frames %u", trial.unlisted, trial.conflicts, trial.late]
        : [NSString stringWithFormat:@"%@  ·  Unit conflicts %u  ·  Late frames %u  ·  Start notices %u  ·  Last picture %.2f s  ·  Longest gap %u ms",
           trial.units == Units::metric ? @"m / km" : @"ft / yd / mi", trial.conflicts, trial.late, trial.restarts,
           trial.lastMs / 1000., trial.maxGap];
    if (_comparing) {
        const auto totals = trial.counts();
        _summary.stringValue = [NSString stringWithFormat:
            @"%u unrated   ·   %u correct   ·   %u wrong   ·   %u stale   ·   %u expected blank%@   ·   %u missed",
            totals[Unrated], totals[Same], totals[Wrong], totals[Stale], totals[BlankOK],
            totals[BlankOK] == 1 ? @"" : @"s", totals[Missed]];
        _footnote.stringValue = @"Your counts are per frame. Mark a cue stale only if it stayed after a known change or stop.";
    }
    for (unsigned i = 0; i < limit; ++i) {
        auto row = _rows[i];
        auto rating = _ratings[i];
        rating.hidden = !_comparing || first+i >= trial.size;
        row[3].hidden = row[5].hidden = _comparing;
        [row[4] setFrameOrigin:NSMakePoint(_comparing ? 363 : 442, row[4].frame.origin.y)];
        if (first+i >= trial.size) {
            for (NSTextField *cell in row) cell.stringValue = @"";
            continue;
        }
        const auto &r = trial.rows[first+i];
        const auto &o = r.outcome;
        if (_comparing) {
            [rating removeAllItems];
            rating.tag = first+i;
            [rating addItemWithTitle:@"Unrated"];
            rating.lastItem.tag = Unrated;
            if (o.phase == Phase::confirmed) {
                [rating addItemWithTitle:@"Correct cue"];
                rating.lastItem.tag = Same;
                [rating addItemWithTitle:@"Wrong cue"];
                rating.lastItem.tag = Wrong;
                [rating addItemWithTitle:@"Stale cue"];
                rating.lastItem.tag = Stale;
            } else {
                [rating addItemWithTitle:@"Expected blank"];
                rating.lastItem.tag = BlankOK;
                [rating addItemWithTitle:@"Missed cue"];
                rating.lastItem.tag = Missed;
            }
            [rating selectItemWithTag:r.verdict];
            rating.accessibilityLabel = [NSString stringWithFormat:@"Compare group %u, %u frame%@", first+i+1, r.count,
                r.count == 1 ? @"" : @"s"];
        }
        row[0].stringValue = [NSString stringWithFormat:@"%.3f – %.3f", r.from/1000., r.to/1000.];
        row[1].stringValue = [NSString stringWithFormat:@"%u", r.count];
        row[3].stringValue = o.tone == Tone::light ? @"Light" : o.tone == Tone::dark ? @"Dark" : @"—";
        row[5].stringValue = [NSString stringWithFormat:@"%u ms", r.maxDelay];
        NSString *state = @"Blank";
        NSString *reading = @"—";
        unsigned ink = 0xA6B8CD;
        if (o.phase == Phase::confirmed) {
            state = o.layout == F15_VISUAL_FULL ? @"Full screen" : @"Dashboard";
            ink = 0x71DEBF;
            NSString *symbol = o.direction == F15_VISUAL_LEFT ? @"Left" :
                o.direction == F15_VISUAL_RIGHT ? @"Right" :
                o.direction == F15_VISUAL_UTURN_RIGHT ? @"U-turn right" : @"U-turn left";
            NSString *more = o.then == Turn::left ? @", then left" : o.then == Turn::right ? @", then right" : @"";
            reading = [NSString stringWithFormat:@"%@  %s %s%@", symbol, o.digits.data(), o.unit.data(), more];
        } else if (o.phase == Phase::history || o.phase == Phase::oldMap) {
            state = @"Reminder";
            ink = 0xF0BE7A;
        } else if (o.phase == Phase::checking) {
            state = @"Checking";
        } else if (o.phase == Phase::late) {
            state = @"Late frame";
        } else if (o.phase == Phase::unitConflict) {
            state = @"Units differ";
        } else if (o.phase == Phase::idleLayout) {
            state = @"Idle layout";
        } else if (o.phase == Phase::map) {
            state = @"Map only";
        }
        row[2].stringValue = state;
        row[2].textColor = color(ink);
        row[4].stringValue = reading;
    }
}
@end
