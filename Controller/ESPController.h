//
//  ESPController.h
//  ESP 主控制器：串起「内核读取 → 算坐标 → 绘制」的每帧循环
//

#import <Foundation/Foundation.h>
#import "ESPTypes.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, ESPControllerState) {
    ESPControllerStateIdle = 0,
    ESPControllerStateKernelInit,
    ESPControllerStateFindingGame,
    ESPControllerStateScanningOffsets,
    ESPControllerStateRunning,
    ESPControllerStateFailed,
};

@interface ESPController : NSObject

+ (instancetype)shared;

/// 启动。
/// @param kernelcachePath  kernelcache 文件路径（可以 nil，会用默认路径）
/// @param gameProcessName 游戏进程名，王者荣耀是 "smoba"
- (BOOL)startWithKernelcache:(nullable NSString *)kernelcachePath
           gameProcessName:(NSString *)gameProcessName;

- (void)stop;

/// 当前状态
@property (nonatomic, readonly) ESPControllerState state;

/// 状态文字（给 UI 显示用）
@property (nonatomic, readonly, copy) NSString *statusText;

/// 运行时统计
@property (nonatomic, readonly) NSInteger entityCount;
@property (nonatomic, readonly) double    fps;

/// 样式（可外部修改，实时生效）
@property (nonatomic, assign) ESPStyle style;

/// 日志回调（每行日志都会调）
@property (nonatomic, copy, nullable) void (^logHandler)(NSString *line);

@end

NS_ASSUME_NONNULL_END
