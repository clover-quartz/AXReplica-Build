//
//  MemoryReader.h
//  跨进程读内存（用内核读写 + 页表遍历实现）
//
//  原理：
//    单靠 kernel R/W 只能读写「内核虚拟地址」。
//    要读另一个用户进程的内存，必须自己走页表：
//
//      目标虚拟地址 va
//        ↓  拆成 L1/L2/L3 三级索引
//      pmap->ttep（根页表物理地址）
//        ↓  每一级：读表项 → 拿下一级表的物理地址
//      最终表项 → 物理页号 PPN
//        ↓
//      物理地址 pa = (PPN << 14) | (va & 0x3FFF)
//        ↓
//      物理地址转内核虚拟地址（phystokv）
//        ↓
//      kernel R/W 读那个地址
//

#ifndef MemoryReader_h
#define MemoryReader_h

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include "ProcFinder.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 准备好对某个进程的内存读取
int MemReaderAttach(const AXProcHandle *h);

/// 读目标进程的虚拟内存
/// @param va    目标进程内的虚拟地址
/// @param buf   输出缓冲
/// @param len   要读多少字节（可跨页，内部自动分段）
/// @return 实际读到的字节数，<0 表示失败
ssize_t MemRead(uint64_t va, void *buf, size_t len);

/// 便捷：读 uint64
static inline uint64_t MemRead64(uint64_t va)
{
    uint64_t v = 0;
    MemRead(va, &v, sizeof(v));
    return v;
}

/// 便捷：读 uint32
static inline uint32_t MemRead32(uint64_t va)
{
    uint32_t v = 0;
    MemRead(va, &v, sizeof(v));
    return v;
}

/// 便捷：读 float
static inline float MemReadFloat(uint64_t va)
{
    float v = 0;
    MemRead(va, &v, sizeof(v));
    return v;
}

/// 便捷：读 3 个 float（vec3）
static inline void MemReadVec3(uint64_t va, float out[3])
{
    MemRead(va, out, sizeof(float) * 3);
}

/// 遍历目标进程的 vm_map，找包含某地址的 region
/// @param va       目标虚拟地址
/// @param startOut 输出 region 起始
/// @param endOut   输出 region 结束
/// @return 1 = 找到了
int MemFindRegion(uint64_t va, uint64_t *startOut, uint64_t *endOut);

/// 扫描一段内存找特征（用于定位游戏里的对象）
/// @param start     起始虚拟地址
/// @param size      扫描长度
/// @param pattern   特征字节
/// @param patLen    特征长度
/// @param hitVa     输出：命中的虚拟地址
/// @param maxHits   最多找几个
/// @return 命中数
int MemScanPattern(uint64_t start, uint64_t size,
                   const void *pattern, size_t patLen,
                   uint64_t *hitVa, int maxHits);

#ifdef __cplusplus
}
#endif

#endif /* MemoryReader_h */
