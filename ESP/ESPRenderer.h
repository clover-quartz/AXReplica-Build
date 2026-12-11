//
//  ESPRenderer.h
//  Metal 绘制器：把 ESP 数据画到 CAMetalLayer 上
//
//  设计要点：
//    · 所有图元都退化成「线段」—— 方框=4条线，血条=填充矩形用两条粗线模拟
//    · 一次 draw call 画完整帧（所有线段打包进一个 vertex buffer）
//    · 不用纹理、不用深度缓冲，纯 2D 屏幕坐标 → NDC
//    · 每帧重建 buffer，避免 CPU-GPU 同步等待
//

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <simd/simd.h>
#import "ESPTypes.h"

NS_ASSUME_NONNULL_BEGIN

@interface ESPRenderer : NSObject

/// 用某个 CAMetalLayer 初始化
- (instancetype)initWithLayer:(CAMetalLayer *)layer;

/// 画一帧。数据由调用方填好（从内核读出来的实体列表）
- (void)renderFrame:(const ESPFrameData *)frame;

/// 立即清空画面（停止时调用）
- (void)clear;

/// 统计：本帧画了多少条线
@property (nonatomic, readonly) NSUInteger lastLineCount;

@end

NS_ASSUME_NONNULL_END
