//
//  ESPMath.h
//  世界坐标 → 屏幕坐标 投影计算
//
//  原理：
//    游戏里的角色有世界坐标 (x, y, z)
//    摄像机有 View-Projection 矩阵（4x4）
//    投影：clip = MVP * vec4(world, 1.0)
//          ndc  = clip.xyz / clip.w
//          screen.x = (ndc.x * 0.5 + 0.5) * width
//          screen.y = (1.0 - (ndc.y * 0.5 + 0.5)) * height
//
//  可见性判断：clip.w > 0（在摄像机前方）+ ndc.z 在 [0, 1]
//

#ifndef ESPMath_h
#define ESPMath_h

#include <simd/simd.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float m[16];   // 列主序 4x4
} ESPMatrix4x4;

typedef struct {
    simd_float3 world;      // 世界坐标
    simd_float3 headOffset; // 头顶偏移（用于画框上沿）
} ESPWorldPos;

typedef struct {
    simd_float2 screen;     // 屏幕坐标（像素）
    float       depth;      // 深度（用于判断远近、排序）
    int         visible;    // 1 = 可见
} ESPScreenPos;

/// 把世界坐标投影到屏幕坐标
/// @param world    世界坐标
/// @param mvp      View-Projection 矩阵
/// @param viewport 屏幕尺寸
static inline ESPScreenPos ESPProject(simd_float3 world,
                                      const ESPMatrix4x4 *mvp,
                                      simd_float2 viewport)
{
    ESPScreenPos out = { .screen = {0,0}, .depth = 0, .visible = 0 };

    const float *m = mvp->m;
    // 列主序矩阵 × 列向量
    float cx = m[0]*world.x + m[4]*world.y + m[8] *world.z + m[12];
    float cy = m[1]*world.x + m[5]*world.y + m[9] *world.z + m[13];
    float cz = m[2]*world.x + m[6]*world.y + m[10]*world.z + m[14];
    float cw = m[3]*world.x + m[7]*world.y + m[11]*world.z + m[15];

    // 在摄像机后方
    if (cw <= 0.001f) return out;

    float ndcX = cx / cw;
    float ndcY = cy / cw;
    float ndcZ = cz / cw;

    out.depth = cw;

    // 屏幕外剔除（留 10% 余量，避免边缘闪）
    if (ndcX < -1.1f || ndcX > 1.1f || ndcY < -1.1f || ndcY > 1.1f) {
        return out;
    }
    // 近远平面剔除
    if (ndcZ < -0.1f || ndcZ > 1.1f) {
        return out;
    }

    out.screen.x = (ndcX * 0.5f + 0.5f) * viewport.x;
    out.screen.y = (1.0f - (ndcY * 0.5f + 0.5f)) * viewport.y;
    out.visible = 1;
    return out;
}

/// 根据深度算方框高度（模拟透视：越远越矮）
/// @param depth     投影得到的 w（米）
/// @param baseH     基准高度（比如 1 米处的高度）
static inline float ESPBoxHeight(float depth, float baseH)
{
    if (depth < 0.1f) depth = 0.1f;
    float h = baseH / depth;
    if (h < 8.0f)   h = 8.0f;    // 最小 8px，别小到看不见
    if (h > 600.0f) h = 600.0f;  // 最大 600px
    return h;
}

/// 三点画框：给头顶和脚底两个屏幕点，推出方框
typedef struct {
    simd_float2 topLeft;
    simd_float2 topRight;
    simd_float2 botLeft;
    simd_float2 botRight;
} ESPBox2D;

static inline ESPBox2D ESPMakeBox(ESPScreenPos head, ESPScreenPos feet, float widthScale)
{
    ESPBox2D b;
    float h = feet.screen.y - head.screen.y;
    if (h < 1.0f) h = 1.0f;
    float w = h * widthScale;      // 王者荣耀角色比例大约 1:1.6
    float cx = (head.screen.x + feet.screen.x) * 0.5f;

    b.topLeft  = (simd_float2){ cx - w*0.5f, head.screen.y };
    b.topRight = (simd_float2){ cx + w*0.5f, head.screen.y };
    b.botLeft  = (simd_float2){ cx - w*0.5f, feet.screen.y };
    b.botRight = (simd_float2){ cx + w*0.5f, feet.screen.y };
    return b;
}

#ifdef __cplusplus
}
#endif

#endif /* ESPMath_h */
