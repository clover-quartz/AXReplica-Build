//
//  ESPTypes.h
//  ESP 数据结构：实体、配置、颜色
//

#ifndef ESPTypes_h
#define ESPTypes_h

#include <simd/simd.h>
#include <stdint.h>

// ── 实体类型（王者荣耀）──
typedef enum : uint8_t {
    ESPEntityUnknown = 0,
    ESPEntityHero    = 1,   // 英雄
    ESPEntityMinion  = 2,   // 小兵
    ESPEntityMonster = 3,   // 野怪
    ESPEntityTower   = 4,   // 防御塔
    ESPEntityWard    = 5,   // 视野（守卫）
    ESPEntityItem    = 6,   // 可拾取物
    ESPEntitySelf    = 7,   // 自己
} ESPEntityKind;

// ── 阵营 ──
typedef enum : uint8_t {
    ESPTeamUnknown = 0,
    ESPTeamBlue    = 1,   // 蓝方
    ESPTeamRed     = 2,   // 红方
} ESPTeam;

// ── 单个实体 ──
typedef struct {
    ESPEntityKind kind;
    ESPTeam       team;

    simd_float3   worldPos;       // 世界坐标（脚底）
    float         worldHeight;    // 角色高度（米）
    float         hpPercent;      // 血量百分比 0~1（画血条用）
    float         distance;       // 到自己距离（米）

    char          name[32];       // 英雄名（如果读得到）
    uint64_t      address;        // 游戏内存里的地址（调试用）
} ESPEntity;

// ── 摄像机 ──
typedef struct {
    simd_float3   position;       // 相机世界坐标
    simd_float3   forward;        // 前方向量
    float         fovY;           // 垂直 FOV（度）
    float         aspect;         // 宽高比
    float         nearZ, farZ;
    float         viewProj[16];   // View-Projection 矩阵（列主序）
} ESPCamera;

// ── 绘制样式 ──
typedef struct {
    // 方框
    int    boxEnabled;
    float  boxWidthScale;      // 宽 = 高 × 该值（角色比例）
    float  boxLineWidth;
    simd_float4 boxColorBlue;  // 蓝方
    simd_float4 boxColorRed;   // 红方
    simd_float4 boxColorSelf;  // 自己

    // 射线（从屏幕底部指向敌人）
    int    lineEnabled;
    simd_float4 lineColor;
    float  lineWidth;

    // 血条
    int    healthEnabled;
    simd_float4 healthBgColor;
    simd_float4 healthFgColor;
    float  healthHeight;

    // 距离文字
    int    distanceEnabled;
    float  distanceMaxView;    // 超过这个距离不画
    simd_float4 distanceColor;

    // 小地图头像
    int    minimapEnabled;

    // 全局
    float  maxDistance;        // 只画这个距离内的
    int    teamFilter;         // 0=全部 1=只蓝 2=只红
} ESPStyle;

// ── 一帧的绘制数据 ──
#define ESP_MAX_ENTITIES 256

typedef struct {
    ESPCamera   camera;
    ESPEntity   entities[ESP_MAX_ENTITIES];
    int         entityCount;
    simd_float2 viewportSize;      // 屏幕像素尺寸
    simd_float4 clearColor;        // 背景（一般全 0 透明）
    ESPStyle    style;
} ESPFrameData;

// 默认样式（模仿 AX 的配色）
static inline ESPStyle ESPDefaultStyle(void)
{
    ESPStyle s = {0};
    s.boxEnabled        = 1;
    s.boxWidthScale     = 0.62f;
    s.boxLineWidth      = 1.6f;
    s.boxColorBlue      = (simd_float4){0.25f, 0.75f, 1.00f, 0.95f};  // 青蓝
    s.boxColorRed       = (simd_float4){1.00f, 0.35f, 0.35f, 0.95f};  // 红
    s.boxColorSelf      = (simd_float4){0.30f, 1.00f, 0.40f, 0.95f};  // 绿

    s.lineEnabled       = 1;
    s.lineColor         = (simd_float4){1.00f, 1.00f, 1.00f, 0.55f};
    s.lineWidth         = 1.0f;

    s.healthEnabled     = 1;
    s.healthBgColor     = (simd_float4){0.10f, 0.10f, 0.10f, 0.80f};
    s.healthFgColor     = (simd_float4){0.20f, 0.95f, 0.35f, 0.95f};
    s.healthHeight      = 4.0f;

    s.distanceEnabled   = 1;
    s.distanceMaxView   = 40.0f;
    s.distanceColor     = (simd_float4){1.00f, 1.00f, 1.00f, 0.90f};

    s.minimapEnabled    = 1;

    s.maxDistance       = 45.0f;
    s.teamFilter        = 0;
    return s;
}

#endif /* ESPTypes_h */
