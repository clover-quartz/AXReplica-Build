//
//  ProcFinder.h
//  通过内核读遍历 allproc 链表，找到目标游戏进程
//
//  XNU 的进程链表：
//    allproc (struct procs) { struct proc *lh_first; }
//      ↓
//    proc.p_list.le_next → proc.p_list.le_next → ...
//      ↓
//    proc.p_pid / proc.p_comm（进程名）
//
//  找到 proc 后：
//    proc.task → task 结构体
//    task.map  → vm_map（进程的虚拟内存映射）
//

#ifndef ProcFinder_h
#define ProcFinder_h

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t proc_addr;     // struct proc *
    uint64_t task_addr;     // struct task *
    uint64_t vm_map_addr;   // struct vm_map *
    int32_t  pid;
    char     comm[32];      // 进程名（p_comm，最多 16 字符）
} AXProcHandle;

/// 按进程名查找（例如 "smoba" = 王者荣耀）
/// @param name  进程名，不区分大小写，支持前缀匹配
/// @param out   输出
/// @return 1 = 找到，0 = 没找到
int ProcFindByName(const char *name, AXProcHandle *out);

/// 按 PID 查找
int ProcFindByPid(int32_t pid, AXProcHandle *out);

/// 列出所有进程（调试用）
/// @param out     输出数组
/// @param maxCount 数组容量
/// @return 实际填了多少个
int ProcListAll(AXProcHandle *out, int maxCount);

/// 初始化指定进程的 vm_map（AXProcHandle 拿完后调一次，内部会缓存 pmap 等信息）
int ProcPrepareMemoryAccess(AXProcHandle *h);

#ifdef __cplusplus
}
#endif

#endif /* ProcFinder_h */
