//
//  KRW.h
//  内核读写原语接口
//
//  这一层是「内核漏洞利用」的统一抽象。
//  底层可以接：
//    · ClearSword（CVE-2025-43520，VFS 竞态，开源，iOS 15~26.0.1）
//    · 或其他任意能提供 kernel R/W 的实现
//
//  上层（进程遍历 / 游戏内存读取）只依赖本接口，不关心漏洞细节。
//

#ifndef KRW_h
#define KRW_h

#include <stdint.h>
#include <stdbool.h>
#include <mach/mach.h>

#ifdef __cplusplus
extern "C" {
#endif

// ── 返回值 ──
typedef enum {
    KRW_OK              = 0,
    KRW_ERR_NOT_READY   = -1,   // 还没初始化
    KRW_ERR_INIT_FAILED = -2,   // 漏洞利用失败
    KRW_ERR_KERNELCACHE = -3,   // 内核缓存/偏移解析失败
    KRW_ERR_READ        = -4,
    KRW_ERR_WRITE       = -5,
    KRW_ERR_BADADDR     = -6,
} KRWStatus;

// ── 内核符号偏移（由 XPF 从 kernelcache 解析出来）──
typedef struct {
    uint64_t kernel_base;       // 内核基址（KASLR slide 后）
    uint64_t kernel_slide;      // KASLR slide

    uint64_t allproc;           // struct procs *allproc
    uint64_t kernproc;          // proc_t kernproc

    // 结构体字段偏移
    uint32_t proc_p_list_next;  // proc.p_list.le_next
    uint32_t proc_p_pid;
    uint32_t proc_p_comm;       // char p_comm[17]
    uint32_t proc_task;         // proc.task

    uint32_t task_vm_map;       // task.map (vm_map_t)
    uint32_t task_itk_space;    // task.itk_space

    uint32_t vm_map_pmap;       // vm_map.pmap
    uint32_t vm_map_hdr_links_next;
    uint32_t vm_map_entry_next;
    uint32_t vm_map_entry_start;
    uint32_t vm_map_entry_end;
    uint32_t vm_map_entry_vnode; // 或 object
    uint32_t vm_map_entry_offset;

    uint32_t pmap_ttep;         // pmap.ttep
} KRWOffsets;

// ── 生命周期 ──

/// 初始化内核读写。
/// @param kernelcachePath  从 ipsw 提取的 kernelcache 文件路径
///        （例如 /var/mobile/Documents/kernelcache.release.iPhone16,1）
///        如果为 NULL，会尝试从设备本地路径读取
KRWStatus KRWInit(const char *kernelcachePath);

/// 是否已经拿到内核读写能力
bool KRWIsReady(void);

/// 已解析的偏移（KRWInit 成功后可用）
const KRWOffsets *KRWGetOffsets(void);

/// 释放
void KRWDeinit(void);

// ── 原语 ──

/// 读内核虚拟地址
KRWStatus KRWRead(uint64_t kaddr, void *buf, size_t len);

/// 写内核虚拟地址
KRWStatus KRWWrite(uint64_t kaddr, const void *buf, size_t len);

/// 便捷：读 uint64
static inline uint64_t KRWRead64(uint64_t kaddr)
{
    uint64_t v = 0;
    KRWRead(kaddr, &v, sizeof(v));
    return v;
}

/// 便捷：读 uint32
static inline uint32_t KRWRead32(uint64_t kaddr)
{
    uint32_t v = 0;
    KRWRead(kaddr, &v, sizeof(v));
    return v;
}

/// 便捷：写 uint64
static inline void KRWWrite64(uint64_t kaddr, uint64_t v)
{
    KRWWrite(kaddr, &v, sizeof(v));
}

/// 便捷：写 uint32
static inline void KRWWrite32(uint64_t kaddr, uint32_t v)
{
    KRWWrite(kaddr, &v, sizeof(v));
}

// ── 便捷：解 PAC 指针 ──
// iOS 15+ 内核指针带 PAC 签名，低 8 位是 tag
// 真实地址 = ptr & 0x0000FFFFFFFFFFFF（具体掩码看 pointer_mask）
extern uint64_t g_krw_pointer_mask;
static inline uint64_t KRWStripPtr(uint64_t p)
{
    return p & (g_krw_pointer_mask ? g_krw_pointer_mask : 0x0000FFFFFFFFFFFFULL);
}

#ifdef __cplusplus
}
#endif

#endif /* KRW_h */
