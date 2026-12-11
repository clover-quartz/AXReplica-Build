//
//  GameOffsets.h
//  游戏数据读取层
//
//  ⚠ 这一层是唯一「需要针对游戏版本逆向」的部分
//
//  王者荣耀（smoba）是 Unity IL2CPP 游戏，核心数据结构：
//
//    ① 模块基址        libil2cpp.so / UnityFramework 在内存里的加载地址
//    ② 全局根对象      IL2CPP 的 Class / 静态字段
//    ③ 战场管理器      BattleManager / GameScene 单例
//    ④ 实体列表        Hero / Soldier / Monster 的容器
//    ⑤ 每个实体       HP / 坐标 / 阵营 / 血量
//    ⑥ 摄像机          View-Projection 矩阵
//
//  定位方法（三种，从易到难）：
//    A. 特征码扫描：搜 Unity 的固定结构特征
//    B. 指针链：从一个稳定全局指针一层层跟到目标
//    C. 内存遍历：扫 vm_map，找结构体形态
//
//  下面的实现给出的是【框架 + 扫描方法】，具体偏移需要你按版本填 GameOffsets.h
//  里的 kOff* 常量，或者用 GameOffsetsScan() 里的特征码自动定位。
//

#ifndef GameOffsets_h
#define GameOffsets_h

#include <stdint.h>
#include <stdbool.h>
#include "ESPTypes.h"

#ifdef __cplusplus
extern "C" {
#endif

// ── 从游戏里读出来的偏移（每个版本不同，需要逆向或从服务器下发）──
typedef struct {
    // 模块
    uint64_t module_base;          // 游戏主模块加载基址
    uint64_t module_size;

    // 全局管理器（指针链的起点）
    uint64_t battle_manager;       // 战场管理器单例
    uint64_t entity_list;          // 实体列表容器

    // 实体结构体内偏移
    uint32_t ent_world_pos;        // 世界坐标 vec3
    uint32_t ent_height;           // 角色高度 float
    uint32_t ent_hp;               // 当前血量 float
    uint32_t ent_hp_max;           // 最大血量 float
    uint32_t ent_team;             // 阵营 int32
    uint32_t ent_kind;             // 类型 int32
    uint32_t ent_alive;            // 是否存活 int32
    uint32_t ent_next;             // 链表下一个

    // 摄像机
    uint64_t camera_addr;          // 摄像机对象
    uint32_t cam_viewproj;         // View-Projection 矩阵（16 float）
    uint32_t cam_position;         // 相机世界坐标 vec3

    // 实体列表遍历
    uint32_t list_head;            // 列表头偏移
    uint32_t list_count;           // 数量偏移
    uint32_t list_stride;          // 步长（数组式列表用）
    int      list_is_array;        // 1 = 数组，0 = 链表

    // 游戏窗口 / 屏幕
    float    world_scale;          // 游戏单位 → 米（王者荣耀约 1.0）
} GameOffsets;

/// 扫描并定位游戏关键对象
/// @return 1 = 成功
int GameOffsetsScan(void);

/// 当前偏移
const GameOffsets *GameOffsetsGet(void);

/// 游戏模块基址
uint64_t GameOffsetsGetBase(void);

/// 读摄像机
/// @param out  输出
/// @return 1 = 成功
int GameReadCamera(ESPCamera *out);

/// 读实体列表
/// @param out      输出数组
/// @param maxCount 容量
/// @param cam      摄像机（用来算距离）
/// @return 读到几个
int GameReadEntities(ESPEntity *out, int maxCount, const ESPCamera *cam);

/// 手动指定偏移（从配置文件/服务器下发时用）
void GameOffsetsSet(const GameOffsets *off);

#ifdef __cplusplus
}
#endif

#endif /* GameOffsets_h */
