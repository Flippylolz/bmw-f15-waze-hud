// The system picker is the only source of a filter. One request owns its
// callbacks, so queued events from a stopped window cannot enter a new one.
#import "f15_window_source.h"
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <atomic>

// These public controls arrived in macOS 14.2 and 15.0. Ask the actual
// configuration which inputs it supports, including on earlier systems.
@protocol F15OptionalInputs <NSObject>
@optional
- (void)setIncludeChildWindows:(BOOL)include;
- (void)setCaptureMicrophone:(BOOL)capture;
- (void)setShowMouseClicks:(BOOL)show;
@end

// Some macOS releases do not include window metadata on a filter.
@protocol F15SelectedWindows <NSObject>
@property(nonatomic, readonly) NSArray<SCWindow *> *includedWindows;
@end

@interface F15WindowSource ()
+ (void)disableExtras:(id<F15OptionalInputs>)options;
@end

@interface F15WindowRequest : NSObject <SCContentSharingPickerObserver, SCStreamDelegate,
                                        SCStreamOutput>
@property(nonatomic, readonly) BOOL simulatorWindow;
- (void)pick:(NSInteger)number ready:(F15WindowReady)ready frame:(F15WindowFrame)frame ended:(F15WindowEnded)ended
      picker:(Class)pickerClass stream:(Class)streamClass bundle:(NSString *)bundle;
- (void)stop;
@end

@implementation F15WindowRequest {
    Class _streamClass;
    SCContentSharingPicker *_picker;
    SCContentSharingPickerConfiguration *_previous;
    NSNumber *_previousLimit;
    SCStream *_stream;
    F15WindowReady _ready;
    F15WindowFrame _frame;
    F15WindowEnded _ended;
    BOOL _started;
    std::atomic<bool> _selected, _retired;
}

- (instancetype)init {
    self = [super init];
    _selected.store(false);
    _retired.store(false);
    return self;
}

// ScreenCaptureKit may deliver observer, delegate and completion callbacks
// off-main. Block new frames immediately, then release on the owner queue.
- (void)finish:(F15WindowEnd)reason {
    if (_retired.exchange(true)) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        F15WindowEnded notify = self->_ended;
        [self stop];
        if (notify) notify(reason);
    });
}

- (void)stop {
    _retired.store(true);
    _simulatorWindow = NO;
    _ready = nil;
    _frame = nil;
    _ended = nil;
    [_picker removeObserver:self];
    _picker.active = NO;
    _picker.defaultConfiguration = _previous;
    _picker.maximumStreamCount = _previousLimit;
    _picker = nil;
    [_stream removeStreamOutput:self type:SCStreamOutputTypeScreen error:nullptr];
    [_stream stopCaptureWithCompletionHandler:nil];
    _stream = nil;
}

- (void)pick:(NSInteger)number ready:(F15WindowReady)ready frame:(F15WindowFrame)frame ended:(F15WindowEnded)ended
      picker:(Class)pickerClass stream:(Class)streamClass bundle:(NSString *)bundle {
    _ended = [ended copy];
    SCContentSharingPicker *picker = [pickerClass sharedPicker];
    if (number <= 0 || number > UINT32_MAX || picker.isActive) {
        [self finish:F15WindowFailed];
        return;
    }
    _ready = [ready copy];
    _frame = [frame copy];
    _streamClass = streamClass;
    _picker = picker;
    _previous = picker.defaultConfiguration;
    _previousLimit = picker.maximumStreamCount;
    SCContentSharingPickerConfiguration *limits = [SCContentSharingPickerConfiguration new];
    limits.allowedPickerModes = SCContentSharingPickerModeSingleWindow;
    limits.excludedWindowIDs = @[@(number)];
    if (bundle.length) limits.excludedBundleIDs = @[bundle];
    limits.allowsChangingSelectedContent = NO;
    picker.defaultConfiguration = limits;
    picker.maximumStreamCount = @1;
    [picker addObserver:self];
    picker.active = YES;
    [picker presentPickerUsingContentStyle:SCShareableContentStyleWindow];
}

- (void)begin:(SCContentFilter *)filter {
    if (_retired.load()) return;
    const double scale = filter.pointPixelScale;
    const CGSize size = filter.contentRect.size;
    const uint32_t width = f15_window_pixels(size.width, scale, 4096);
    const uint32_t height = f15_window_pixels(size.height, scale, 2160);
    if (filter.style != SCShareableContentStyleWindow || !width || !height) {
        [self finish:F15WindowUnsupported];
        return;
    }
    id<F15SelectedWindows> selection = (id)filter;
    if ([selection respondsToSelector:@selector(includedWindows)]) {
        NSArray<SCWindow *> *windows = selection.includedWindows;
        _simulatorWindow = windows.count == 1 &&
            [windows.firstObject.owningApplication.bundleIdentifier isEqual:@"com.apple.CarPlaySimulator"];
    }
    SCStreamConfiguration *config = [SCStreamConfiguration new];
    config.width = width;
    config.height = height;
    config.pixelFormat = kCVPixelFormatType_32BGRA;
    config.captureResolution = SCCaptureResolutionBest;
    config.ignoreShadowsSingleWindow = YES;
    config.scalesToFit = NO;
    config.preservesAspectRatio = YES;
    config.capturesAudio = NO;
    config.showsCursor = NO;
    [F15WindowSource disableExtras:(id)config];
    config.minimumFrameInterval = CMTimeMake(1, 6);
    config.queueDepth = 3;
    SCStream *stream = [[_streamClass alloc] initWithFilter:filter configuration:config delegate:self];
    if (![stream addStreamOutput:self type:SCStreamOutputTypeScreen
             sampleHandlerQueue:dispatch_get_main_queue() error:nullptr]) {
        [self finish:F15WindowFailed];
        return;
    }
    _stream = stream;
    // A delegate can report loss while the output is being registered.
    // The queued finish will detach that output without starting capture.
    if (_retired.load()) return;
    __weak SCStream *pending = stream;
    [stream startCaptureWithCompletionHandler:^(NSError *error) {
        if (error) {
            [self finish:F15WindowFailed];
            return;
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->_retired.load()) {
                // Retry a completed stop that overtook startup. If teardown
                // is still queued, it will remove the output and stop once.
                if (!self->_stream) [pending stopCaptureWithCompletionHandler:nil];
                return;
            }
            F15WindowReady notify = self->_ready;
            if (!notify) return;
            self->_ready = nil;
            notify(width, height, scale);
            // The owner may reject the geometry and stop inside ready.
            self->_started = !self->_retired.load();
        });
    }];
}

- (void)contentSharingPicker:(SCContentSharingPicker *)picker
         didUpdateWithFilter:(SCContentFilter *)filter forStream:(SCStream *)stream {
    if (stream || _selected.exchange(true)) {
        [self finish:F15WindowRevoked];
        return;
    }
    dispatch_async(dispatch_get_main_queue(), ^{ [self begin:filter]; });
}

- (void)contentSharingPicker:(SCContentSharingPicker *)picker didCancelForStream:(SCStream *)stream {
    [self finish:F15WindowCancelled];
}

- (void)contentSharingPickerStartDidFailWithError:(NSError *)error {
    [self finish:F15WindowFailed];
}

- (void)stream:(SCStream *)stream didStopWithError:(NSError *)error {
    [self finish:F15WindowInterrupted];
}

- (void)streamDidBecomeInactive:(SCStream *)stream {
    [self finish:F15WindowInactive];
}

- (void)outputVideoEffectDidStartForStream:(SCStream *)stream {
    [self finish:F15WindowEffect];
}

- (void)stream:(SCStream *)stream didOutputSampleBuffer:(CMSampleBufferRef)sample
        ofType:(SCStreamOutputType)type {
    if (!_retired.load() && _started && stream == _stream && type == SCStreamOutputTypeScreen) {
        F15WindowFrame deliver = _frame;
        deliver(sample);
    }
}
@end

// The picker and stream may retain their observer. Keeping it separate from
// the owner makes dropping the source sufficient to detach the observer.
@implementation F15WindowSource {
    Class _pickerClass, _streamClass;
    NSString *_bundle;
    F15WindowRequest *_request;
}

+ (void)disableExtras:(id<F15OptionalInputs>)options {
    if ([options respondsToSelector:@selector(setIncludeChildWindows:)]) [options setIncludeChildWindows:NO];
    if ([options respondsToSelector:@selector(setCaptureMicrophone:)]) [options setCaptureMicrophone:NO];
    if ([options respondsToSelector:@selector(setShowMouseClicks:)]) [options setShowMouseClicks:NO];
}

- (instancetype)initWithPickerClass:(Class)picker streamClass:(Class)stream bundle:(NSString *)bundle {
    self = [super init];
    _pickerClass = picker;
    _streamClass = stream;
    _bundle = [bundle copy];
    return self;
}

- (instancetype)init {
    return [self initWithPickerClass:SCContentSharingPicker.class streamClass:SCStream.class
                             bundle:NSBundle.mainBundle.bundleIdentifier];
}

- (void)pickExcludingWindow:(NSInteger)number ready:(F15WindowReady)ready
                      frame:(F15WindowFrame)frame ended:(F15WindowEnded)ended {
    if (_request) return;
    _request = [F15WindowRequest new];
    [_request pick:number ready:ready frame:frame ended:ended
            picker:_pickerClass stream:_streamClass bundle:_bundle];
}

- (BOOL)simulatorWindow { return _request.simulatorWindow; }

- (void)stop {
    [_request stop];
}

- (void)dealloc {
    [_request stop];
}
@end
