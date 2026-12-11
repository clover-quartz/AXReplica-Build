//
//  ProcFinder.c
//

#include "ProcFinder.h"
#include "KRW.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>

// 防死循环：最多遍历这么多个进程
#define PROC_MAX_WALK 4096

// 大小写不敏感前缀匹配
static int str_prefix_ci(const char *hay, const char *needle)
{
    if (!hay || !needle) return 0;
    size_t n = strlen(needle);
    for (size_t i = 0; i < n; i++) {
        if (!hay[i]) return 0;
        if (tolower((unsigned char)hay[i]) != tolower((unsigned char)needle[i]))
            return 0;
    }
    return 1;
}

// 读进程名。p_comm 在 proc 里固定 17 字节（XNU 里是 char p_comm[MAXCOMLEN+1]）
static void read_comm(uint64_t proc_addr, const KRWOffsets *off, char *out, size_t outSz)
{
    memset(out, 0, outSz);
    if (!off) return;
    size_t n = outSz - 1;
    if (n > 17) n = 17;
    KRWRead(proc_addr + off->proc_p_comm, out, n);
    out[n] = 0;
    // 去掉尾部可能的垃圾
    for (size_t i = 0; i < n; i++) {
        if (out[i] == 0) break;
        if ((unsigned char)out[i] < 0x20 || (unsigned char)out[i] > 0x7E) {
            out[i] = 0;
            break;
        }
    }
}

// 从 proc 拿到 task / vm_map，填充 AXProcHandle
static int fill_handle(uint64_t proc_addr, const KRWOffsets *off, AXProcHandle *out)
{
    if (!off || !out) return 0;
    memset(out, 0, sizeof(*out));

    out->proc_addr = proc_addr;
    out->pid       = (int32_t)KRWRead32(proc_addr + off->proc_p_pid);
    read_comm(proc_addr, off, out->comm, sizeof(out->comm));

    // proc.task
    uint64_t task = KRWStripPtr(KRWRead64(proc_addr + off->proc_task));
    if (!task) return 0;
    out->task_addr = task;

    // task.map
    uint64_t vmmap = KRWStripPtr(KRWRead64(task + off->task_vm_map));
    if (!vmmap) return 0;
    out->vm_map_addr = vmmap;

    return 1;
}

int ProcFindByName(const char *name, AXProcHandle *out)
{
    if (!name || !out) return 0;
    if (!KRWIsReady()) {
        fprintf(stderr, "[ProcFinder] 内核读写未就绪\n");
        return 0;
    }
    const KRWOffsets *off = KRWGetOffsets();
    if (!off || !off->allproc) {
        fprintf(stderr, "[ProcFinder] 缺少 allproc 偏移\n");
        return 0;
    }

    // struct procs { struct proc *lh_first; } allproc
    // 所以 allproc 的地址处存的就是第一个 proc 的指针
    uint64_t first = KRWStripPtr(KRWRead64(off->allproc));
    if (!first) {
        fprintf(stderr, "[ProcFinder] allproc 为空\n");
        return 0;
    }

    uint64_t cur = first;
    for (int i = 0; i < PROC_MAX_WALK; i++) {
        if (!cur) break;

        char comm[32];
        read_comm(cur, off, comm, sizeof(comm));

        if (comm[0] && str_prefix_ci(comm, name)) {
            if (fill_handle(cur, off, out)) {
                printf("[ProcFinder] 命中 '%s' → proc=0x%llx pid=%d task=0x%llx vm_map=0x%llx\n",
                       out->comm, out->proc_addr, out->pid,
                       out->task_addr, out->vm_map_addr);
                return 1;
            }
        }

        // 下一个：proc.p_list.le_next
        uint64_t next = KRWStripPtr(KRWRead64(cur + off->proc_p_list_next));
        if (next == first) break;   // 链表成环，兜底
        cur = next;
    }

    return 0;
}

int ProcFindByPid(int32_t pid, AXProcHandle *out)
{
    if (!out) return 0;
    if (!KRWIsReady()) return 0;
    const KRWOffsets *off = KRWGetOffsets();
    if (!off || !off->allproc) return 0;

    uint64_t first = KRWStripPtr(KRWRead64(off->allproc));
    uint64_t cur = first;
    for (int i = 0; i < PROC_MAX_WALK; i++) {
        if (!cur) break;
        int32_t p = (int32_t)KRWRead32(cur + off->proc_p_pid);
        if (p == pid) {
            return fill_handle(cur, off, out);
        }
        uint64_t next = KRWStripPtr(KRWRead64(cur + off->proc_p_list_next));
        if (next == first) break;
        cur = next;
    }
    return 0;
}

int ProcListAll(AXProcHandle *out, int maxCount)
{
    if (!out || maxCount <= 0) return 0;
    if (!KRWIsReady()) return 0;
    const KRWOffsets *off = KRWGetOffsets();
    if (!off || !off->allproc) return 0;

    uint64_t first = KRWStripPtr(KRWRead64(off->allproc));
    uint64_t cur = first;
    int n = 0;

    for (int i = 0; i < PROC_MAX_WALK && n < maxCount; i++) {
        if (!cur) break;
        AXProcHandle h;
        if (fill_handle(cur, off, &h)) {
            out[n++] = h;
        }
        uint64_t next = KRWStripPtr(KRWRead64(cur + off->proc_p_list_next));
        if (next == first) break;
        cur = next;
    }
    return n;
}

int ProcPrepareMemoryAccess(AXProcHandle *h)
{
    if (!h || !KRWIsReady()) return 0;
    const KRWOffsets *off = KRWGetOffsets();
    if (!off) return 0;

    // vm_map → pmap
    uint64_t pmap = KRWStripPtr(KRWRead64(h->vm_map_addr + off->vm_map_pmap));
    if (!pmap) {
        fprintf(stderr, "[ProcFinder] vm_map.pmap 为空\n");
        return 0;
    }
    printf("[ProcFinder] %s pmap=0x%llx\n", h->comm, pmap);
    return 1;
}
