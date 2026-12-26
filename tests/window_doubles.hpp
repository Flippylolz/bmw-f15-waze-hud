// Test-only substitutes for the system picker, stream and filter.
// Nothing opens a window or asks macOS for screen access.
#pragma once
#import "f15_window_source.h"
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <cassert>

@interface F15WindowSource (Testing)
+ (void)disableExtras:(id)options;
+ (BOOL)trustedProcess:(pid_t)pid simulator:(BOOL)simulator;
+ (BOOL)checkProcess:(pid_t)pid rule:(NSString *)rule;
- (instancetype)initWithPickerClass:(Class)picker streamClass:(Class)stream bundle:(NSString *)bundle;
@end

@interface Extras : NSObject
@property(nonatomic) BOOL includeChildWindows, captureMicrophone, showMouseClicks;
@end
@implementation Extras
@end

@interface Picker : NSObject
@property(nonatomic, strong) id<SCContentSharingPickerObserver> observer;
@property(nonatomic, copy) SCContentSharingPickerConfiguration *defaultConfiguration;
@property(nonatomic, strong) NSNumber *maximumStreamCount;
@property(nonatomic, getter=isActive) BOOL active;
@property(nonatomic) int shown;
@end

@interface Filter : NSObject
@property(nonatomic) SCShareableContentStyle style;
@property(nonatomic) CGRect contentRect;
@property(nonatomic) float pointPixelScale;
@end

// Only properties exposed by the window picker are present.
@interface FixtureWindow : NSObject
@property(nonatomic, copy) NSString *bundleIdentifier;
@property(nonatomic) pid_t processID;
@end
@implementation FixtureWindow
- (id)owningApplication { return self; }
@end
@interface NamedFilter : Filter
@property(nonatomic, strong) NSArray *includedWindows;
@end
@implementation NamedFilter
@end

// Missing, mismatched and revoked owners must not reach stream setup.
// Only this double can admit the two invented process values.
static void (^duringVerification)(void);
@interface TestOwnerSource : F15WindowSource
@end
@implementation TestOwnerSource
+ (BOOL)trustedProcess:(pid_t)pid simulator:(BOOL)isSimulator {
    if (duringVerification) duringVerification();
    return pid == (isSimulator ? 41 : 42);
}
@end

static NamedFilter *selectionFor(BOOL simulator) {
    NamedFilter *chosen = [NamedFilter new];
    FixtureWindow *owner = [FixtureWindow new];
    owner.bundleIdentifier = simulator ? @"com.apple.CarPlaySimulator" : @"io.github.flippylolz.f15-synthetic-window";
    owner.processID = simulator ? 41 : 42;
    chosen.includedWindows = @[owner];
    return chosen;
}

@interface Stream : NSObject
@property(nonatomic, strong) SCStreamConfiguration *configuration;
@property(nonatomic, strong) id<SCStreamDelegate> delegate;
@property(nonatomic, strong) id<SCStreamOutput> output;
@property(nonatomic, copy) void (^started)(NSError *);
@property(nonatomic) int stops;
@end

static Picker *picker;
static Filter *filter;
static Stream *stream;
static bool rejectOutput, revokeOnRegistration;

@implementation Picker
+ (instancetype)sharedPicker { return picker; }
- (void)addObserver:(id<SCContentSharingPickerObserver>)observer {
    assert(!_observer && observer);
    _observer = observer;
}
- (void)removeObserver:(id<SCContentSharingPickerObserver>)observer {
    assert(_observer == observer);
    _observer = nil;
}
- (void)presentPickerUsingContentStyle:(SCShareableContentStyle)style {
    assert(style == SCShareableContentStyleWindow && _observer && _active);
    ++_shown;
}
@end

@implementation Filter
@end

@implementation Stream
- (instancetype)initWithFilter:(SCContentFilter *)selection configuration:(SCStreamConfiguration *)config
                      delegate:(id<SCStreamDelegate>)delegate {
    self = [super init];
    assert(selection == (SCContentFilter *)filter && delegate);
    _configuration = config;
    _delegate = delegate;
    stream = self;
    return self;
}
- (BOOL)addStreamOutput:(id<SCStreamOutput>)output type:(SCStreamOutputType)type
     sampleHandlerQueue:(dispatch_queue_t)queue error:(NSError **)error {
    assert(!_output && output && type == SCStreamOutputTypeScreen && queue == dispatch_get_main_queue());
    if (rejectOutput) return NO;
    _output = output;
    if (revokeOnRegistration) [_delegate outputVideoEffectDidStartForStream:(SCStream *)self];
    return YES;
}
- (BOOL)removeStreamOutput:(id<SCStreamOutput>)output type:(SCStreamOutputType)type error:(NSError **)error {
    assert(_output == output && type == SCStreamOutputTypeScreen);
    _output = nil;
    return YES;
}
- (void)startCaptureWithCompletionHandler:(void (^)(NSError *))callback {
    assert(_output && !_started);
    _started = callback;
}
- (void)stopCaptureWithCompletionHandler:(void (^)(NSError *))callback {
    assert(!_output && !callback);
    ++_stops;
}
@end

// Include a second main-queue turn for errors detected on the first turn.
static void drain() {
    __block BOOL done = NO;
    dispatch_async(dispatch_get_main_queue(), ^{
        dispatch_async(dispatch_get_main_queue(), ^{ done = YES; });
    });
    for (int i = 0; i < 50 && !done; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
    assert(done);
}

static void choose(SCStream *updating = nil) {
    [picker.observer contentSharingPicker:(SCContentSharingPicker *)picker
                     didUpdateWithFilter:(SCContentFilter *)filter forStream:updating];
}
