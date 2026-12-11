//
//  ESPOverlay.h
//  透明悬浮窗：盖在游戏画面上，不接收触摸
//
//  关键技术点：
//    1. windowLevel 必须高于游戏窗口（UIWindowLevelAlert 之上）
//    2. 背景全透明 + isOpaque = NO
//    3. userInteractionEnabled = NO（不挡游戏触摸）
//    4. 绑定到游戏的 UIWindowScene（iOS 13+ 必须）
//    5. CAMetalLayer 铺满窗口，每帧重绘
//

#import <UIKit/UIKit.h>
#import "ESPRenderer.h"
#import "ESPTypes.h"

NS_ASSUME_NONNULL_BEGIN

@interface ESPOverlay : UIWindow

/// 单例（全局只有一个覆盖层）
+ (instancetype)shared;

/// 显示覆盖层（会自动找到当前活跃的 windowScene）
- (BOOL)show;

/// 隐藏
- (void)hide;

/// 是否正在显示
@property (nonatomic, readonly) BOOL isShowing;

/// 输出一帧数据
- (void)submitFrame:(const ESPFrameData *)frame;

/// 只清屏（停止渲染但保留窗口）
- (void)clearDisplay;

/// 帧统计
@property (nonatomic, readonly) NSUInteger renderedFrames;

@end

NS_ASSUME_NONNULL_END
