//
//  ESPController.m
//

#import "ESPController.h"
#import "ESPOverlay.h"
#import "ESPMath.h"

#include "KRW.h"
#include "ProcFinder.h"
#include "MemoryReader.h"
#include "GameOffsets.h"
#include "LogRedirect.h"

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

// ── stderr 日志桥接（C 函数，发给当前 ESPController）──
static __weak ESPController *g_logTarget = nil;

static void AXLogBridge(const char *line)
{
    if (!line || !g_logTarget) return;
    NSString *s = [NSString stringWithUTF8String:line];
    if (!s) return;
    void (^handler)(NSString *) = g_logTarget.logHandler;
    if (handler) {
        dispatch_async(dispatch_get_main_queue(), ^{
            handler(s);
        });
    }
}

@interface ESPController ()
@property (nonatomic, assign) ESPControllerState state;
@property (nonatomic, copy)   NSString *statusText;
@property (nonatomic, assign) NSInteger entityCount;
@property (nonatomic, assign) double fps;

@property (nonatomic, strong) CADisplayLink *link;
@property (nonatomic, assign) CFTimeInterval lastTs;
@property (nonatomic, assign) uint64_t scanBase;      // 游戏里扫描到的基址
@property (nonatomic, assign) AXProcHandle gameProc;
@property (nonatomic, assign) BOOL gameAttached;
@end

@implementation ESPController

+ (instancetype)shared
{
    static ESPController *s = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s = [[ESPController alloc] init];
    });
    return s;
}

- (instancetype)init
{
    if (!(self = [super init])) return nil;
    _state      = ESPControllerStateIdle;
    _statusText = @"未启动";
    _style      = ESPDefaultStyle();
    return self;
}

- (void)log:(NSString *)fmt, ...
{
    va_list ap;
    va_start(ap, fmt);
    NSString *line = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    NSLog(@"[ESP] %@", line);
    if (self.logHandler) self.logHandler(line);
}

- (void)setStateText:(ESPControllerState)st text:(NSString *)t
{
    self.state = st;
    self.statusText = t;
    [self log:@"状态 → %@", t];
}

// ── 启动 ──
- (BOOL)startWithKernelcache:(NSString *)kcpath gameProcessName:(NSString *)procName
{
    if (self.state == ESPControllerStateRunning) return YES;

    // ★ 第一步：把所有 stderr（含 ClearSword 的 LOG）重定向到文件 + UI
    //    这样即使手机 panic 重启，日志也已经落盘了
    g_logTarget = self;
    NSString *docs = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES) firstObject];
    NSString *logPath = [docs stringByAppendingPathComponent:@"exploit.log"];
    AXLogRedirectStart([logPath UTF8String], AXLogBridge);
    [self log:@"日志文件: %@", logPath];
    [self log:@"=== 开始 exploit ==="];

    [self setStateText:ESPControllerStateKernelInit text:@"初始化内核读写…"];

    // 1) 内核读写
    const char *kc = kcpath ? [kcpath UTF8String] : NULL;
    KRWStatus st = KRWInit(kc);
    AXLogRedirectFlush();
    if (st != KRW_OK) {
        [self setStateText:ESPControllerStateFailed
                      text:[NSString stringWithFormat:@"内核初始化失败（%d）", (int)st]];
        return NO;
    }
    [self log:@"内核就绪，slide=0x%llx base=0x%llx",
         KRWGetOffsets()->kernel_slide, KRWGetOffsets()->kernel_base];
    AXLogRedirectFlush();

    // 2) 找游戏进程
    [self setStateText:ESPControllerStateFindingGame
                  text:[NSString stringWithFormat:@"查找进程 %@…", procName]];

    AXProcHandle h;
    BOOL found = NO;
    for (int retry = 0; retry < 30; retry++) {   // 最多等 30 秒让游戏起来
        if (ProcFindByName([procName UTF8String], &h)) { found = YES; break; }
        [NSThread sleepForTimeInterval:1.0];
    }
    if (!found) {
        [self setStateText:ESPControllerStateFailed
                      text:[NSString stringWithFormat:@"找不到进程 %@（游戏要先跑起来）", procName]];
        return NO;
    }
    self.gameProc = h;
    [self log:@"找到游戏：pid=%d proc=0x%llx", h.pid, h.proc_addr];

    // 3) attach 内存
    if (!MemReaderAttach(&h)) {
        [self setStateText:ESPControllerStateFailed text:@"内存读取初始化失败"];
        return NO;
    }
    self.gameAttached = YES;

    // 4) 扫描游戏关键对象（模块基址 / 全局对象指针）
    [self setStateText:ESPControllerStateScanningOffsets text:@"扫描游戏偏移…"];
    if (!GameOffsetsScan()) {
        [self setStateText:ESPControllerStateFailed text:@"游戏偏移扫描失败"];
        return NO;
    }
    [self log:@"游戏基址=0x%llx", GameOffsetsGetBase()];

    // 5) 显示覆盖层
    if (![[ESPOverlay shared] show]) {
        [self setStateText:ESPControllerStateFailed text:@"悬浮窗创建失败（需要 windowScene）"];
        return NO;
    }

    // 6) 启动帧循环
    [self setStateText:ESPControllerStateRunning text:@"运行中"];
    self.lastTs = 0;
    self.link = [CADisplayLink displayLinkWithTarget:self selector:@selector(onFrame)];
    if (@available(iOS 15.0, *)) {
        self.link.preferredFrameRateRange = CAFrameRateRangeMake(30, 60, 60);
    }
    [self.link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    return YES;
}

- (void)stop
{
    [self.link invalidate];
    self.link = nil;
    [[ESPOverlay shared] hide];
    self.gameAttached = NO;
    KRWDeinit();
    [self setStateText:ESPControllerStateIdle text:@"已停止"];
}

// ── 每帧 ──
static ESPFrameData g_frame;   // 静态，避免每帧在栈上分配 256*sizeof(ESPEntity)

- (void)onFrame
{
    if (self.state != ESPControllerStateRunning) return;

    CFTimeInterval now = CACurrentMediaTime();
    if (self.lastTs > 0) {
        double dt = now - self.lastTs;
        if (dt > 0.0001) {
            double inst = 1.0 / dt;
            self.fps = self.fps > 0 ? (self.fps * 0.9 + inst * 0.1) : inst;
        }
    }
    self.lastTs = now;

    memset(&g_frame, 0, sizeof(g_frame));
    g_frame.style = self.style;

    // 1) 读摄像机
    if (!GameReadCamera(&g_frame.camera)) {
        // 摄像机读不到（比如在菜单界面），只清屏
        [[ESPOverlay shared] clearDisplay];
        self.entityCount = 0;
        return;
    }

    // 2) 读实体列表
    int n = GameReadEntities(g_frame.entities, ESP_MAX_ENTITIES, &g_frame.camera);
    g_frame.entityCount = n;
    self.entityCount = n;

    // 3) 屏幕尺寸
    CGRect bounds = [UIScreen mainScreen].bounds;
    g_frame.viewportSize = (simd_float2){ (float)bounds.size.width,
                                          (float)bounds.size.height };

    // 4) 交给渲染
    [[ESPOverlay shared] submitFrame:&g_frame];
}

- (void)dealloc
{
    [self.link invalidate];
}

@end
