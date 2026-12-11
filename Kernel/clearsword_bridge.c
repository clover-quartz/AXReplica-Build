//
//  clearsword_bridge.c
//  ClearSword 桥接层
//
//  职责
//  ----
//  1. 启动 XPF（解析内核符号 + 结构体偏移）
//  2. 调 clearsword_run() 拿内核 R/W
//  3. 暴露 kread/kwrite 给上层
//
//  偏移注入
//  --------
//  不在这里改 g_offsets。原因：clearsword_run() 内部会调 offsets_init()，
//  它会把硬编码值重新写一遍，覆盖我们预置的任何值。
//
//  正确做法（已实现）：
//    Vendor/ClearSword/utils.c 的 offsets_init() 末尾调用弱符号 AXApplyXPFOffsets()
//    Kernel/xpf_bridge.c 提供该函数，用 XPF 解析值覆盖硬编码偏移
//    这样注入点在 offsets_init 内部，不会被覆盖
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "xpf_bridge.h"

// ── ClearSword 的接口 ──
#if defined(__APPLE__)
    #define CS_WEAK __attribute__((weak_import))
#else
    #define CS_WEAK
#endif

extern int  clearsword_run(void) CS_WEAK;
extern void kread_length(uint64_t address, void *buffer, uint64_t size) CS_WEAK;
extern void kwrite_length(uint64_t dst, void *src, uint64_t size) CS_WEAK;
extern uint64_t early_kread64(uint64_t where) CS_WEAK;
extern void early_kwrite64(uint64_t where, uint64_t what) CS_WEAK;

// ── 桥接状态 ──
static int g_bridge_ready = 0;
static int g_xpf_used = 0;

#define BRIDGE_LOG(fmt, ...)  fprintf(stderr, "[CSBridge] " fmt "\n", ##__VA_ARGS__)
#define BRIDGE_ERR(fmt, ...)  fprintf(stderr, "[CSBridge] ✗ " fmt "\n", ##__VA_ARGS__)

// ── 初始化 ──
int CSBridgeInitWithKernelcache(const char *kernelcachePath)
{
    if (g_bridge_ready) return 0;

    // 1) 先跑 XPF（必须在 clearsword_run 之前，因为 offsets_init 会回调它）
    if (kernelcachePath && kernelcachePath[0]) {
        BRIDGE_LOG("步骤 1/3: 启动 XPF 解析内核符号");
        if (XPFBridgeInit(kernelcachePath) == 0) {
            BRIDGE_LOG("XPF 就绪，偏移会在 offsets_init 里自动注入");
            g_xpf_used = 1;
        } else {
            BRIDGE_ERR("XPF 失败: %s", XPFGetError());
            BRIDGE_LOG("继续，但会用 ClearSword 硬编码偏移（可能 panic）");
        }
    } else {
        BRIDGE_LOG("步骤 1/3: 没提供 kernelcache，跳过 XPF");
        BRIDGE_LOG("  将使用 ClearSword 硬编码偏移（iOS 17.5.1 上可能 panic）");
    }

    // 2) 检查 ClearSword 符号
    BRIDGE_LOG("步骤 2/3: 检查 ClearSword 符号");
    if (!clearsword_run) {
        BRIDGE_ERR("clearsword_run 符号不存在");
        BRIDGE_ERR("请确认 Vendor/ClearSword 的源码已加入编译");
        return -1;
    }
    if (!kread_length || !kwrite_length) {
        BRIDGE_ERR("kread_length / kwrite_length 符号不存在");
        return -1;
    }
    BRIDGE_LOG("ClearSword 符号齐全");

    // 3) 跑漏洞
    BRIDGE_LOG("步骤 3/3: 调用 clearsword_run()…");
    BRIDGE_LOG("  （如果这里之后手机重启，说明偏移还是不对）");

    int r = clearsword_run();
    if (r != 0) {
        BRIDGE_ERR("clearsword_run 返回 %d（漏洞可能已修复/设备不匹配）", r);
        return -1;
    }

    BRIDGE_LOG("✓ clearsword_run 成功，内核 R/W 已建立");
    BRIDGE_LOG("  偏移来源: %s", g_xpf_used ? "XPF 动态解析" : "ClearSword 硬编码");

    g_bridge_ready = 1;
    return 0;
}

// 兼容旧接口
int CSBridgeInit(void)
{
    return CSBridgeInitWithKernelcache(NULL);
}

// ── 读 ──
int CSBridgeRead(uint64_t kaddr, void *buf, size_t len)
{
    if (!g_bridge_ready) return -1;
    if (!kaddr || !buf || !len) return -1;
    kread_length(kaddr, buf, (uint64_t)len);
    return 0;
}

// ── 写 ──
int CSBridgeWrite(uint64_t kaddr, const void *buf, size_t len)
{
    if (!g_bridge_ready) return -1;
    if (!kaddr || !buf || !len) return -1;
    kwrite_length(kaddr, (void *)buf, (uint64_t)len);
    return 0;
}

// ── 清理 ──
void CSBridgeDeinit(void)
{
    XPFBridgeDeinit();
    g_bridge_ready = 0;
    g_xpf_used = 0;
}

int CSBridgeIsReady(void) { return g_bridge_ready; }
int CSBridgeUsedXPF(void) { return g_xpf_used; }
