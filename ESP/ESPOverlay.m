//
//  ESPOverlay.m
//

#import "ESPOverlay.h"
#import <QuartzCore/QuartzCore.h>

// 一个足够高的窗口层级：盖住游戏（UIWindowLevelAlert=2000）、键盘、状态栏
static const UIWindowLevel kESPWindowLevel = 20100000.0;

@interface ESPOverlay ()
@property (nonatomic, strong) UIView        *hostView;
@property (nonatomic, strong) CAMetalLayer  *metalLayer;
@property (nonatomic, strong) ESPRenderer   *renderer;
@property (nonatomic, assign) BOOL           showing;
@property (nonatomic, assign) NSUInteger     frames;
@end

@implementation ESPOverlay

+ (instancetype)shared
{
    static ESPOverlay *s = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s = [[ESPOverlay alloc] initWithFrame:[UIScreen mainScreen].bounds];
    });
    return s;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    if (!(self = [super initWithFrame:frame])) return nil;

    self.windowLevel           = kESPWindowLevel;
    self.backgroundColor       = [UIColor clearColor];
    self.opaque                = NO;
    self.userInteractionEnabled = NO;   // 关键：不挡游戏触摸
    self.hidden                = YES;
    self.rootViewController    = [[UIViewController alloc] init];
    self.rootViewController.view.backgroundColor = [UIColor clearColor];
    self.rootViewController.view.userInteractionEnabled = NO;

    // 宿主视图
    _hostView = [[UIView alloc] initWithFrame:self.bounds];
    _hostView.backgroundColor = [UIColor clearColor];
    _hostView.opaque = NO;
    _hostView.userInteractionEnabled = NO;
    _hostView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    [self.rootViewController.view addSubview:_hostView];

    // Metal 层
    _metalLayer = [CAMetalLayer layer];
    _metalLayer.frame           = _hostView.bounds;
    _metalLayer.opaque          = NO;
    _metalLayer.framebufferOnly = YES;
    _metalLayer.pixelFormat     = MTLPixelFormatBGRA8Unorm;
    CGFloat scale = [UIScreen mainScreen].scale;
    _metalLayer.contentsScale   = scale;
    _metalLayer.drawableSize    = CGSizeMake(_hostView.bounds.size.width  * scale,
                                             _hostView.bounds.size.height * scale);
    [_hostView.layer addSublayer:_metalLayer];

    _renderer = [[ESPRenderer alloc] initWithLayer:_metalLayer];
    _frames   = 0;

    // 屏幕旋转 / 尺寸变化
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(onBoundsChanged)
                                                 name:UIApplicationDidChangeStatusBarOrientationNotification
                                               object:nil];

    return self;
}

- (void)onBoundsChanged
{
    dispatch_async(dispatch_get_main_queue(), ^{
        self.frame = [UIScreen mainScreen].bounds;
        self.hostView.frame = self.bounds;
        CGFloat scale = [UIScreen mainScreen].scale;
        self.metalLayer.frame        = self.hostView.bounds;
        self.metalLayer.drawableSize = CGSizeMake(self.hostView.bounds.size.width  * scale,
                                                  self.hostView.bounds.size.height * scale);
    });
}

// ── 找到游戏的 UIWindowScene ──
- (UIWindowScene *)findActiveScene
{
    // iOS 15+ 推荐用 connectedScenes
    for (UIScene *scene in [UIApplication sharedApplication].connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        UIWindowScene *ws = (UIWindowScene *)scene;
        if (ws.activationState == UISceneActivationStateForegroundActive) {
            return ws;
        }
    }
    // 退化：拿第一个 foregroundInactive 的
    for (UIScene *scene in [UIApplication sharedApplication].connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        UIWindowScene *ws = (UIWindowScene *)scene;
        if (ws.activationState == UISceneActivationStateForegroundInactive) {
            return ws;
        }
    }
    return nil;
}

- (BOOL)show
{
    if (_showing) return YES;

    UIWindowScene *scene = [self findActiveScene];
    if (!scene) {
        NSLog(@"[ESPOverlay] 找不到活跃的 windowScene，覆盖层无法显示");
        return NO;
    }

    // iOS 13+ 必须把 window 绑到 scene 上
    if (@available(iOS 13.0, *)) {
        self.windowScene = scene;
    }

    self.frame = scene.coordinateSpace.bounds;
    self.hostView.frame = self.bounds;
    CGFloat scale = [UIScreen mainScreen].scale;
    self.metalLayer.frame        = self.hostView.bounds;
    self.metalLayer.drawableSize = CGSizeMake(self.hostView.bounds.size.width  * scale,
                                              self.hostView.bounds.size.height * scale);

    self.hidden = NO;
    [self makeKeyAndVisible];
    // 关键：makeKeyAndVisible 会把 window 变 key，抢走键盘焦点
    // 但因为我们 userInteractionEnabled=NO，触摸会穿透
    // 如果游戏需要键盘输入，需要把 key 还回去 → 用 hidden=NO + 单独 layer 更稳

    _showing = YES;
    NSLog(@"[ESPOverlay] 已显示，scene=%@  bounds=%@  scale=%.1f  windowLevel=%.0f",
          scene, NSStringFromCGRect(self.bounds), scale, self.windowLevel);
    return YES;
}

- (void)hide
{
    if (!_showing) return;
    [self.renderer clear];
    self.hidden = YES;
    _showing = NO;
    NSLog(@"[ESPOverlay] 已隐藏，共渲染 %lu 帧", (unsigned long)_frames);
}

- (void)submitFrame:(const ESPFrameData *)frame
{
    if (!_showing || !frame) return;
    // 保证 viewport 和 layer 尺寸一致
    ESPFrameData f = *frame;
    CGFloat scale = self.metalLayer.contentsScale;
    f.viewportSize = (simd_float2){
        (float)(self.metalLayer.drawableSize.width  / scale),
        (float)(self.metalLayer.drawableSize.height / scale)
    };
    [self.renderer renderFrame:&f];
    _frames++;
}

- (void)clearDisplay
{
    [self.renderer clear];
}

- (BOOL)isShowing { return _showing; }
- (NSUInteger)renderedFrames { return _frames; }

- (void)dealloc
{
    [[NSNotificationCenter defaultCenter] removeObserver:self];
}

@end
