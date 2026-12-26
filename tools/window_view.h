// UI for a local visual comparison. Never display window titles or source pixels.
#import <AppKit/AppKit.h>
#import "f15_window_sample.h"
#import "f15_visual_review.h"

static inline NSString *F15Dimensions(uint32_t w, uint32_t h) {
    return [NSString stringWithFormat:@"%u × %u", w, h];
}

@interface F15ReviewPanel : NSView
@property(readonly) NSButton *choose, *example, *dayDemo, *standard, *manual, *stop, *apply;
@property(readonly) NSTextField *left, *top;
@property(readonly) NSTextField *heading, *note, *dimension, *layout, *counter, *appearanceStatus;
@property(readonly) NSImageView *picture;
@property(readonly) NSArray<NSTextField *> *counts;
- (void)checked:(NSUInteger)checked full:(NSUInteger)full dashboard:(NSUInteger)dashboard
         shapes:(NSUInteger)shapes expired:(NSUInteger)expired;
- (void)source:(NSString *)label active:(BOOL)active;
- (void)area:(f15_window_spec)spec adjustable:(BOOL)adjustable;
- (void)message:(NSString *)title detail:(NSString *)detail;
- (void)show:(f15_visual_result)result;
- (void)offerStandard;
- (void)startStandard:(BOOL)example;
- (void)showStandard:(const f15standard::Display&)view now:(uint64_t)now;
@end
