//
//  GameOffsets.c
//

#include "GameOffsets.h"
#include "KRW.h"
#include "MemoryReader.h"
#include "ProcFinder.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

static GameOffsets g_off = {0};
static int g_scanned = 0;

const GameOffsets *GameOffsetsGet(void) { return &g_off; }
uint64_t GameOffsetsGetBase(void)       { return g_off.module_base; }

void GameOffsetsSet(const GameOffsets *off)
{
    if (off) { g_off = *off; g_scanned = 1; }
}

// ── 判断一个浮点数是否像个正常的坐标 ──
static inline int reasonable_float(float f)
{
    if (isnan(f) || isinf(f)) return 0;
    if (fabsf(f) < 0.001f) return 0;
    if (fabsf(f) > 100000.0f) return 0;
    return 1;
}

// ── 判断一段内存是否像一个 vec3 世界坐标 ──
static int looks_like_vec3(uint64_t va, float out[3])
{
    float v[3] = {0};
    if (MemRead(va, v, sizeof(v)) != (ssize_t)sizeof(v)) return 0;
    if (!reasonable_float(v[0]) || !reasonable_float(v[1]) || !reasonable_float(v[2]))
        return 0;
    // 王者荣耀地图大概 ±100 米量级
    if (fabsf(v[0]) > 1000.0f || fabsf(v[1]) > 1000.0f || fabsf(v[2]) > 1000.0f)
        return 0;
    if (out) { out[0]=v[0]; out[1]=v[1]; out[2]=v[2]; }
    return 1;
}

// ── 判断矩阵是否像 View-Projection ──
static int looks_like_viewproj(uint64_t va)
{
    float m[16] = {0};
    if (MemRead(va, m, sizeof(m)) != (ssize_t)sizeof(m)) return 0;

    int nonzero = 0, finite = 1;
    for (int i = 0; i < 16; i++) {
        if (isnan(m[i]) || isinf(m[i])) { finite = 0; break; }
        if (fabsf(m[i]) > 0.0001f) nonzero++;
    }
    if (!finite || nonzero < 10) return 0;

    // 投影矩阵的特征：
    //   m[15] 通常是 0（透视投影）或 1（正交投影）
    //   m[11] 通常是 -1（列主序时 clip.w = -z）
    if (fabsf(m[15]) > 0.01f && fabsf(m[15] - 1.0f) > 0.01f) return 0;

    // 左上 3x3 不能全是 0
    float sum = 0;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            sum += fabsf(m[i*4+j]);
    if (sum < 0.5f) return 0;

    return 1;
}

// ── 扫描游戏模块里的写实地址，找 Unity 结构 ──
// 思路：Unity IL2CPP 的模块里，全局静态字段区有指向托管对象的指针
// 我们先扫出一批「看起来像对象指针」的地址，再逐个验证
int GameOffsetsScan(void)
{
    if (!KRWIsReady()) return 0;

    printf("[GameOffsets] 开始扫描…\n");

    // ① 找游戏主模块的加载地址
    //    Unity 游戏的模块名：UnityFramework 或 libil2cpp.so 或游戏自己的二进制
    static const char *modNames[] = {
        "UnityFramework", "il2cpp", "smoba", "Game",
        "libil2cpp.so", "libunity.so", NULL
    };

    uint64_t base = 0, size = 0;
    for (int i = 0; modNames[i]; i++) {
        // 在 vm_map 里找工作区间的最大那块（通常是主模块）
        // 简化：直接扫整块 vm_map，找包含模块名 path 的 region
        // 完整实现需要解析 vm_map_entry 的 vnode → path
        (void)modNames[i];
    }

    // ② 简化版：扫 vm_map 里所有可执行的 region，找特征
    //    这里用一个更鲁棒的策略：找 0x1000 对齐、大小 > 1MB 的 region
    //    然后从里面扫 Unity 的 header 特征

    // Unity IL2CPP metadata 特征：'AF 1B B1 FA'（大端 0xFAB11BAF）
    static const uint8_t kUnityMetaMagic[] = { 0xAF, 0x1B, 0xB1, 0xFA };
    // Unity 二进制特征：'UnityPlayer' / 'il2cpp'
    static const uint8_t kIl2cppStr[] = "il2cpp";

    uint64_t hits[64];
    int nHits = 0;

    // 扫一段用户空间（0x100000000 ~ 0x300000000，iOS arm64 用户态范围）
    // 分段扫，避免一次读太多
    const uint64_t scanStart = 0x100000000ULL;
    const uint64_t scanEnd   = 0x300000000ULL;
    const uint64_t step      = 0x10000000ULL;   // 256MB 一跳

    for (uint64_t a = scanStart; a < scanEnd && nHits < 64; a += step) {
        int got = MemScanPattern(a, step,
                                 kUnityMetaMagic, sizeof(kUnityMetaMagic),
                                 &hits[nHits], 64 - nHits);
        if (got > 0) {
            nHits += got;
            printf("[GameOffsets] 0x%llx 附近发现 Unity metadata 特征 ×%d\n", a, got);
        }
        if (nHits > 0) break;   // 找到就停
    }

    if (nHits == 0) {
        // 退化：扫 il2cpp 字符串
        for (uint64_t a = scanStart; a < scanEnd && nHits < 64; a += step) {
            int got = MemScanPattern(a, step,
                                     kIl2cppStr, sizeof(kIl2cppStr) - 1,
                                     &hits[nHits], 64 - nHits);
            if (got > 0) {
                nHits += got;
                printf("[GameOffsets] 0x%llx 附近发现 'il2cpp' 字符串 ×%d\n", a, got);
            }
            if (nHits > 0) break;
        }
    }

    if (nHits == 0) {
        printf("[GameOffsets] ✗ 没找到 Unity 特征，游戏可能没在前台\n");
        return 0;
    }

    // ③ 从命中点向前后找模块头（Mach-O 的 0xFEEDFACF）
    static const uint8_t kMachOMagic[] = { 0xCF, 0xFA, 0xED, 0xFE };
    for (int i = 0; i < nHits; i++) {
        uint64_t probe = hits[i] & ~0xFFFULL;   // 页对齐
        for (int back = 0; back < 4096; back++) {
            uint64_t addr = probe - (uint64_t)back * 0x1000ULL;
            uint8_t m[4];
            if (MemRead(addr, m, 4) != 4) break;
            if (memcmp(m, kMachOMagic, 4) == 0) {
                base = addr;
                printf("[GameOffsets] ✓ 找到 Mach-O 头 @0x%llx\n", base);
                break;
            }
        }
        if (base) break;
    }

    if (!base) {
        // 退而求其次：用命中点所在的页区间
        base = hits[0] & ~0xFFFFFFULL;
        printf("[GameOffsets] ⚠ 没找到 Mach-O 头，用近似基址 0x%llx\n", base);
    }

    g_off.module_base = base;
    g_off.module_size = 0x2000000;   // 32MB 估计
    g_off.world_scale = 1.0f;

    // ④ 找摄像机矩阵：在模块的数据区扫
    //    策略：扫一批地址，用 looks_like_viewproj 验证
    uint64_t camHits[16];
    int nCam = 0;
    for (uint64_t a = base; a < base + 0x4000000 && nCam < 16; a += 0x100000) {
        for (uint64_t off = 0; off < 0x100000 && nCam < 16; off += 0x40) {
            if (looks_like_viewproj(a + off)) {
                camHits[nCam++] = a + off;
                printf("[GameOffsets] 疑似 VP 矩阵 @0x%llx\n", a + off);
                break;
            }
        }
    }
    if (nCam > 0) {
        g_off.camera_addr = camHits[0] - 0;   // 矩阵地址
        g_off.cam_viewproj = 0;               // 矩阵就在这个地址
        printf("[GameOffsets] ✓ 摄像机矩阵 0x%llx\n", g_off.camera_addr);
    }

    // ⑤ 实体列表偏移：需要用户按版本填
    //    这里给一个常见 IL2CPP 结构的默认值范围（仅示例）
    if (!g_off.ent_world_pos) g_off.ent_world_pos = 0x88;   // ← 需按版本校准
    if (!g_off.ent_hp)        g_off.ent_hp        = 0x2C;
    if (!g_off.ent_hp_max)    g_off.ent_hp_max    = 0x30;
    if (!g_off.ent_team)      g_off.ent_team      = 0x1C;
    if (!g_off.ent_kind)      g_off.ent_kind      = 0x20;
    if (!g_off.ent_alive)     g_off.ent_alive     = 0x18;
    if (!g_off.ent_height)    g_off.ent_height    = 0x90;
    if (!g_off.ent_next)      g_off.ent_next      = 0x8;

    g_scanned = 1;
    printf("[GameOffsets] 扫描完成 base=0x%llx\n", base);
    return 1;
}

// ── 读摄像机 ──
int GameReadCamera(ESPCamera *out)
{
    if (!out || !g_scanned || !g_off.camera_addr) return 0;

    float m[16] = {0};
    if (MemRead(g_off.camera_addr + g_off.cam_viewproj, m, sizeof(m))
        != (ssize_t)sizeof(m)) {
        return 0;
    }
    // 简单有效性
    int nonzero = 0;
    for (int i = 0; i < 16; i++)
        if (fabsf(m[i]) > 0.0001f) nonzero++;
    if (nonzero < 10) return 0;

    memcpy(out->viewProj, m, sizeof(m));
    out->fovY   = 60.0f;
    out->aspect = 16.0f / 9.0f;
    out->nearZ  = 0.1f;
    out->farZ   = 1000.0f;

    // 相机世界坐标：从 VP 矩阵反推不准，这里如果是独立字段就读，否则留 0
    if (g_off.cam_position) {
        float p[3] = {0};
        if (MemRead(g_off.camera_addr + g_off.cam_position, p, sizeof(p))
            == (ssize_t)sizeof(p)) {
            out->position = (simd_float3){ p[0], p[1], p[2] };
        }
    }
    return 1;
}

// ── 读实体列表 ──
int GameReadEntities(ESPEntity *out, int maxCount, const ESPCamera *cam)
{
    if (!out || maxCount <= 0 || !g_scanned) return 0;
    if (!g_off.entity_list && !g_off.list_head) return 0;

    int n = 0;
    simd_float3 camPos = cam ? cam->position : (simd_float3){0,0,0};

    if (g_off.list_is_array) {
        // 数组式：base + i * stride
        for (int i = 0; i < maxCount; i++) {
            uint64_t ea = g_off.entity_list + (uint64_t)i * g_off.list_stride;
            ESPEntity e = {0};
            e.address = ea;

            float wp[3] = {0};
            if (!looks_like_vec3(ea + g_off.ent_world_pos, wp)) continue;

            int alive = MemRead32(ea + g_off.ent_alive);
            if (alive == 0) continue;

            float hp  = MemReadFloat(ea + g_off.ent_hp);
            float hpm = MemReadFloat(ea + g_off.ent_hp_max);
            if (hpm <= 0.0f) continue;

            e.worldPos    = (simd_float3){ wp[0], wp[1], wp[2] };
            e.hpPercent   = hp / hpm;
            e.team        = (ESPTeam)MemRead32(ea + g_off.ent_team);
            e.kind        = (ESPEntityKind)MemRead32(ea + g_off.ent_kind);
            e.worldHeight = MemReadFloat(ea + g_off.ent_height);
            if (e.worldHeight <= 0.0f) e.worldHeight = 1.8f;

            simd_float3 d = e.worldPos - camPos;
            e.distance = sqrtf(d.x*d.x + d.y*d.y + d.z*d.z);

            out[n++] = e;
            if (n >= maxCount) break;
        }
    } else {
        // 链表式：从 head 跟 next
        uint64_t cur = g_off.entity_list;
        for (int i = 0; i < maxCount * 4 && n < maxCount; i++) {
            if (!cur) break;

            ESPEntity e = {0};
            e.address = cur;

            float wp[3] = {0};
            if (looks_like_vec3(cur + g_off.ent_world_pos, wp)) {
                int alive = MemRead32(cur + g_off.ent_alive);
                float hp  = MemReadFloat(cur + g_off.ent_hp);
                float hpm = MemReadFloat(cur + g_off.ent_hp_max);

                if (alive != 0 && hpm > 0.0f) {
                    e.worldPos    = (simd_float3){ wp[0], wp[1], wp[2] };
                    e.hpPercent   = hp / hpm;
                    e.team        = (ESPTeam)MemRead32(cur + g_off.ent_team);
                    e.kind        = (ESPEntityKind)MemRead32(cur + g_off.ent_kind);
                    e.worldHeight = MemReadFloat(cur + g_off.ent_height);
                    if (e.worldHeight <= 0.0f) e.worldHeight = 1.8f;

                    simd_float3 d = e.worldPos - camPos;
                    e.distance = sqrtf(d.x*d.x + d.y*d.y + d.z*d.z);

                    out[n++] = e;
                }
            }

            uint64_t next = MemRead64(cur + g_off.ent_next);
            cur = KRWStripPtr(next);
        }
    }

    return n;
}
