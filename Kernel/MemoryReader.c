//
//  MemoryReader.c
//

#include "MemoryReader.h"
#include "KRW.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

// ── 全局状态：当前 attach 的进程 ──
static struct {
    int         attached;
    AXProcHandle  proc;
    uint64_t    pmap;
    uint64_t    ttep;       // 根页表物理地址
} g_mr = {0};

// 由 KRW 层提供：内核虚拟基址 / 物理基址（用于 phystokv）
extern uint64_t g_krw_kvirt_base;
extern uint64_t g_krw_kphys_base;
extern uint64_t g_krw_kphys_size;

// ── ARM64 页表常量 ──
#define PAGE_SHIFT      14          // 16KB 页（iOS arm64 用 16KB）
#define PAGE_SIZE       (1ULL << PAGE_SHIFT)
#define PAGE_MASK       (PAGE_SIZE - 1)
#define PTE_INDEX_BITS  14
#define PTE_INDEX_MASK  ((1ULL << PTE_INDEX_BITS) - 1)

// L3 表项：物理页号在 [47:14]
#define PTE_PPN_SHIFT   14
#define PTE_PPN_MASK    0x0000FFFFFFFC0000ULL

// 有效位
#define PTE_VALID       0x1ULL
#define PTE_TYPE_MASK   0x3ULL
#define PTE_TYPE_BLOCK  0x1ULL      // 块映射（L1/L2 直接映射大页）
#define PTE_TYPE_TABLE  0x3ULL      // 表项（指向下一级表）

// 权限位（低 8 位）
#define PTE_PERM_MASK   0xFFULL

// ── 物理地址 → 内核虚拟地址 ──
// iOS 上内核物理内存有一条线性映射区
// phystokv(pa) = pa - gPhysBase + gVirtBase（简化版，实际还有 ptov_table）
static uint64_t phys_to_kvirt(uint64_t pa)
{
    if (g_krw_kvirt_base && g_krw_kphys_base) {
        return pa - g_krw_kphys_base + g_krw_kvirt_base;
    }
    // 兜底：iOS 常见的内核物理映射偏移
    return pa + 0xFFFFFFF000000000ULL;
}

// 读一个页表项（物理地址处）
static uint64_t read_pte(uint64_t pa)
{
    return KRWRead64(phys_to_kvirt(pa));
}

// ── 三级页表遍历：va → pa ──
// 返回 0 表示失败，非 0 是物理地址
static uint64_t resolve_pa(uint64_t va)
{
    if (!g_mr.ttep) return 0;

    uint64_t l1_idx = (va >> 36) & 0x7;                 // L1: 3 位（T0SZ=25 时）
    uint64_t l2_idx = (va >> 25) & PTE_INDEX_MASK;      // L2: 11 位
    uint64_t l3_idx = (va >> PAGE_SHIFT) & PTE_INDEX_MASK;

    // L1
    uint64_t l1e = read_pte(g_mr.ttep + l1_idx * 8);
    if (!(l1e & PTE_VALID)) return 0;
    uint64_t l2_pa;
    if ((l1e & PTE_TYPE_MASK) == PTE_TYPE_TABLE) {
        l2_pa = l1e & PTE_PPN_MASK;
    } else {
        // L1 块映射（1TB 大页），极少见
        return 0;
    }

    // L2
    uint64_t l2e = read_pte(l2_pa + l2_idx * 8);
    if (!(l2e & PTE_VALID)) return 0;
    uint64_t l3_pa;
    if ((l2e & PTE_TYPE_MASK) == PTE_TYPE_TABLE) {
        l3_pa = l2e & PTE_PPN_MASK;
    } else if ((l2e & PTE_TYPE_MASK) == PTE_TYPE_BLOCK) {
        // L2 块映射（2MB 大页）
        uint64_t block_pa = l2e & PTE_PPN_MASK & ~((1ULL << 21) - 1);
        return block_pa + (va & ((1ULL << 21) - 1));
    } else {
        return 0;
    }

    // L3
    uint64_t l3e = read_pte(l3_pa + l3_idx * 8);
    if (!(l3e & PTE_VALID)) return 0;
    uint64_t pa = (l3e & PTE_PPN_MASK) + (va & PAGE_MASK);
    return pa;
}

int MemReaderAttach(const AXProcHandle *h)
{
    memset(&g_mr, 0, sizeof(g_mr));
    if (!h || !KRWIsReady()) return 0;

    const KRWOffsets *off = KRWGetOffsets();
    if (!off) return 0;

    g_mr.proc = *h;

    // vm_map → pmap
    uint64_t pmap = KRWStripPtr(KRWRead64(h->vm_map_addr + off->vm_map_pmap));
    if (!pmap) {
        fprintf(stderr, "[MemReader] 拿不到 pmap\n");
        return 0;
    }
    g_mr.pmap = pmap;

    // pmap → ttep
    if (!off->pmap_ttep) {
        fprintf(stderr, "[MemReader] 缺少 pmap.ttep 偏移\n");
        return 0;
    }
    uint64_t ttep = KRWStripPtr(KRWRead64(pmap + off->pmap_ttep));
    if (!ttep) {
        fprintf(stderr, "[MemReader] ttep 为 0\n");
        return 0;
    }
    // ttep 是物理地址，可能带 ASID 位，清掉高 16 位
    ttep &= 0x0000FFFFFFFFFFFFULL;
    g_mr.ttep = ttep;

    g_mr.attached = 1;
    printf("[MemReader] attach %s  pmap=0x%llx ttep=0x%llx\n",
           h->comm, pmap, ttep);
    return 1;
}

ssize_t MemRead(uint64_t va, void *buf, size_t len)
{
    if (!g_mr.attached || !buf) return -1;
    if (len == 0) return 0;

    uint8_t *dst = (uint8_t *)buf;
    size_t done = 0;

    while (done < len) {
        uint64_t cur = va + done;
        size_t page_left = PAGE_SIZE - (cur & PAGE_MASK);
        size_t chunk = (len - done < page_left) ? (len - done) : page_left;

        uint64_t pa = resolve_pa(cur);
        if (!pa) {
            // 该页未映射（paravirtualized 或未分配），跳过整个页
            done += chunk;
            continue;
        }

        uint64_t ka = phys_to_kvirt(pa);
        if (KRWRead(ka, dst + done, chunk) != KRW_OK) {
            return (ssize_t)done;
        }
        done += chunk;
    }
    return (ssize_t)done;
}

int MemFindRegion(uint64_t va, uint64_t *startOut, uint64_t *endOut)
{
    if (!g_mr.attached) return 0;
    const KRWOffsets *off = KRWGetOffsets();
    if (!off) return 0;

    // vm_map 的 entry 链表：vm_map.hdr.links.next 指向第一个 vm_map_entry
    uint64_t first = KRWStripPtr(KRWRead64(g_mr.proc.vm_map_addr + off->vm_map_hdr_links_next));
    if (!first) return 0;

    uint64_t cur = first;
    for (int i = 0; i < 100000; i++) {
        if (!cur) break;

        uint64_t start = KRWRead64(cur + off->vm_map_entry_start);
        uint64_t end   = KRWRead64(cur + off->vm_map_entry_end);

        if (va >= start && va < end) {
            if (startOut) *startOut = start;
            if (endOut)   *endOut   = end;
            return 1;
        }
        if (start > va) break;   // entry 按地址升序，后面的不用看了

        uint64_t next = KRWStripPtr(KRWRead64(cur + off->vm_map_entry_next));
        if (next == first) break;
        cur = next;
    }
    return 0;
}

int MemScanPattern(uint64_t start, uint64_t size,
                   const void *pattern, size_t patLen,
                   uint64_t *hitVa, int maxHits)
{
    if (!g_mr.attached || !pattern || patLen == 0 || !hitVa || maxHits <= 0)
        return 0;

    const size_t BUF = PAGE_SIZE;
    uint8_t *buf = malloc(BUF + patLen);
    if (!buf) return 0;

    int hits = 0;
    uint64_t pos = start;
    uint64_t endAddr = start + size;

    while (pos < endAddr && hits < maxHits) {
        size_t want = BUF;
        if (pos + want > endAddr) want = (size_t)(endAddr - pos);

        ssize_t got = MemRead(pos, buf, want);
        if (got <= 0) { pos += want; continue; }

        for (ssize_t i = 0; i + (ssize_t)patLen <= got; i++) {
            if (memcmp(buf + i, pattern, patLen) == 0) {
                hitVa[hits++] = pos + (uint64_t)i;
                if (hits >= maxHits) break;
            }
        }
        pos += (uint64_t)got;
    }

    free(buf);
    return hits;
}
