//
//  xpf_bridge.h
//  XPF 桥接层：动态解析内核符号和结构体偏移
//

#ifndef XPF_BRIDGE_H
#define XPF_BRIDGE_H

#include <stdint.h>
#include <stdbool.h>

// ── 偏移项 ID ──
typedef enum {
    XPF_OFF_PROC_P_RO = 0,          // proc 里 p_ro 的偏移
    XPF_OFF_PROC_RO_TASK,           // proc_ro 里 task 的偏移
    XPF_OFF_TASK_MAP,               // task 里 map 的偏移
    XPF_OFF_THREAD_T_RO,            // thread 里 t_ro 的偏移
    XPF_OFF_THREAD_RO_PROC,         // thread_ro 里 proc 的偏移
    XPF_OFF_INPCB_INP_SOCKET,       // inpcb 里 inp_socket 的偏移
    XPF_OFF_SOCKET_SO_COUNT,        // socket 里 so_count 的偏移
    XPF_OFF_SOCKET_SO_BG_THREAD,    // socket 里 so_background_thread 的偏移
    XPF_OFF_INPCB_ICMP6FILT,        // inpcb 里 icmp6filt 的偏移
    XPF_OFF_COUNT
} XPFOffsetId;

// ── 偏移来源（可信度）──
#define XPF_SRC_UNKNOWN      0
#define XPF_SRC_HARDCODED    1     // ClearSword 默认值，可能不对
#define XPF_SRC_KERNELCACHE  2     // 从 kernelcache 反推，较可信
#define XPF_SRC_XPF          3     // XPF 动态解析，最可信

// ── 生命周期 ──
int  XPFBridgeInit(const char *kernelcachePath);
void XPFBridgeDeinit(void);

// ── 状态 ──
int         XPFIsReady(void);
const char *XPFGetError(void);
const char *XPFGetKernelVersion(void);
const char *XPFGetDeviceMachine(void);

// ── 内核符号 ──
uint64_t XPFGetAllproc(void);
uint64_t XPFGetPtovTable(void);
uint64_t XPFGetPointerMask(void);
uint64_t XPFGetProcStructSize(void);
uint64_t XPFGetVmMapPmap(void);
uint64_t XPFGetTaskItkSpace(void);

// ── 结构体偏移 ──
uint64_t    XPFOffsetGet(XPFOffsetId id);
int         XPFOffsetSource(XPFOffsetId id);
const char *XPFOffsetName(XPFOffsetId id);
void        XPFOffsetSet(XPFOffsetId id, uint64_t value, int source);

// ── 调试 ──
void XPFPrintOffsets(void);

#endif /* XPF_BRIDGE_H */
