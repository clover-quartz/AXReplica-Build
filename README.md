# AXReplica — iOS 游戏透视框架（技术复刻）

> 基于对 AX Pro 1.4.9 的二进制逆向分析，重建其技术架构。
> 本项目是**教学与研究用途的完整框架**，内核层需要接入外部漏洞利用实现。

---

## 一、AX 1.4.9 的技术架构（逆向结论）

从二进制里挖出来的事实：

| 层面 | 组件 | 证据 |
|---|---|---|
| 内核读写 | XPF 框架（80+ 个 `xpf_find_*` 函数） | `xpf_find_allproc` / `xpf_find_phystokv` / `xpf_find_ppl_*` |
| 漏洞类型 | VFS 竞态（`cluster_write_contig`） | 对应 CVE-2025-43520 |
| PAC 绕过 | gadget 链 | `kernelGadget.pacda` / `ml_sign_thread_state` / `exception_return_after_check` |
| PPL 绕过 | PPL routine 调用 | `xpf_find_ppl_enter` / `xpf_find_ppl_routine` / `xpf_find_ppl_handler_table` |
| 进程遍历 | allproc 链表 | `kernelSymbol.allproc` / `kernelSymbol.kernproc` |
| 地址转换 | ptov_table | `kernelSymbol.ptov_table` / `gVirtBase` / `gPhysBase` / `pointer_mask` |
| 绘制 | Metal + MetalKit + CAMetalLayer | 链接框架 + `MTLDevice` / `CAMetalLayer` |
| 离屏渲染 | IOSurface | `_IOSurfaceCreate` / `_IOSurfaceGetBaseAddress` |
| 悬浮窗 | UIWindow + windowLevel | `windowLevel` / `AXHUDCoreAnimation` / `mtkView` |
| 反检测 | vphone 兼容层 | `compat.bundle-layout` / `compat.dyld.index-swap` |
| 完整性 | 封条 | `__axseal`（AXSLV001 + SHA256 + ECDSA）、`__ax_manifest`（段布局清单） |

**关键发现：** 1.4.9 的主程序**没有加密段**（`__TEXT` 熵 6.9、`__DATA` 熵 6.3），
1.5.0 之后才加了 `__AXPAD`（16.5 MB / 熵 7.999）。

---

## 二、项目结构

```
AXReplica/
├── Kernel/                 内核层（需要外部漏洞实现）
│   ├── KRW.h / KRW.c       内核读写接口 + 偏移解析
│   ├── ProcFinder.h / .c   allproc 遍历，按名字找进程
│   └── MemoryReader.h/.c   跨进程读内存（ARM64 三级页表遍历）
│
├── Game/                   游戏数据层（需要按版本校准偏移）
│   ├── GameOffsets.h
│   └── GameOffsets.c       扫描定位 + 读摄像机 + 读实体列表
│
├── ESP/                    绘制层（完整可用，不依赖内核）
│   ├── ESPTypes.h          实体/摄像机/样式数据结构
│   ├── ESPMath.h           世界坐标 → 屏幕坐标投影
│   ├── ESPRenderer.h / .m  Metal 渲染器（线段图元）
│   └── ESPOverlay.h / .m   透明悬浮窗
│
├── Controller/
│   └── ESPController.h/.m  主循环：内核 → 数据 → 绘制
│
└── README.md
```

---

## 三、依赖

### 必选

| 依赖 | 用途 | 获取 |
|---|---|---|
| **XPF**（opa334） | 从 kernelcache 解析内核符号地址 | https://github.com/opa334/XPF |
| **ClearSword**（TheRealClarity） | CVE-2025-43520 的 C 实现，建立 kernel R/W | https://github.com/TheRealClarity/ClearSword |
| **kernelcache** | XPF 的输入（从 ipsw 提取） | `ipsw` 工具 或 `irecovery` |
| Xcode 15+ | 编译 | App Store |

### 可选

| 依赖 | 用途 |
|---|---|
| `ipsw`（blacktop） | 从 ipsw 提取 kernelcache + 符号化 panic log |
| ChOma | XPF 的底层（Mach-O 解析） |

---

## 四、环境门槛（必须先确认）

### 4.1 漏洞可用性

```
CVE-2025-43520（ClearSword）
  支持范围：iOS 15 ~ 26.0.1（作者在 iPhone 17 Pro Max / iOS 26.0.1 上验证过）
  你的设备：iPhone 15 Pro Max / iOS 17.6 / A17 Pro  → 在范围内 ✓
  
  但：Apple 后续版本可能修补，需实测
```

### 4.2 签名要求

**关键：ClearSword 是**纯用户态**漏洞（从 WebKit 或 App 触发），不需要特殊 entitlements。**

```
普通签名（全能签 / 企业证书 / Apple ID）→ 可以跑 exploit

但下面这些**需要**特殊权限：
  · 常驻后台（需要 com.apple.private.background 之类）
  · 双进程（游戏 + 悬浮层分离）
  · 读取其他 App 内存的「合法性」由内核原语绕过，不依赖沙盒
```

### 4.3 kernelcache 获取

```bash
# 方法 1：从 ipsw 下载（推荐）
# 查你的设备型号（iPhone15,4 = iPhone 15 Pro Max）
ipsw download ipsw --device iPhone15,4 --version 17.6

# 解压 kernelcache
ipsw extract --kernel ipsw/iPhone15,4_17.6_xxx_Restore.ipsw
# → 得到 kernelcache.release.iPhone15,4
```

**把 kernelcache 放到 App 沙盒的 Documents 下，或者 App Bundle 里。**

---

## 五、编译步骤

### 5.1 建立 Xcode 工程

```
File → New → Project → iOS App
  Product Name: AXReplica
  Interface: Storyboard（或者 SwiftUI，但本项目用 ObjC）
  Language: Objective-C
  Bundle Identifier: com.example.axreplica
```

### 5.2 加入源文件

**把 `AXReplica/Kernel/` `Game/` `ESP/` `Controller/` 全部拖进工程。**

**编译设置：**

```
Build Settings:
  · Objective-C Bridging Header：不需要（全 ObjC/C）
  · C Language Dialect：GNU99 或更高
  · CLANG_ENABLE_MODULES = YES
  
Build Phases → Link Binary With Libraries：
  · Metal.framework
  · MetalKit.framework
  · QuartzCore.framework
  · IOSurface.framework
  · IOKit.framework
  · UIKit.framework
  · Foundation.framework
```

### 5.3 加入 XPF 和 ClearSword

**方式 A：源码引入（推荐）**

```bash
git clone https://github.com/opa334/XPF
git clone https://github.com/TheRealClarity/ClearSword

# 把 XPF/*.c 和 ClearSword/*.c 拖进工程
# 把 XPF/include 和 ClearSword/include 加到 Header Search Paths
```

**方式 B：静态库**

```bash
# 分别编译成 .a，然后 Link Binary With Libraries
```

### 5.4 iOS 17.6 上的特殊处理

```
① 悬浮窗必须绑定 windowScene（iOS 13+），ESPOverlay.m 里已处理
② windowLevel 要足够高（本项目用 20100000）
③ userInteractionEnabled = NO 保证不挡游戏触摸
④ Info.plist 加：
   <key>UIBackgroundModes</key>
   <array><string>audio</string><string>processing</string></array>
⑤ 如果 exploit 需要保持后台，加 audio session
```

---

## 六、运行流程

```
① 启动 App
② ESPController.startWithKernelcache:gameProcessName:
   ↓
③ KRWInit(kernelcachePath)
   → clearsword_init()  触发漏洞，拿 kernel R/W
   → xpf_start_with_kernel_path()  解析内核符号
   → resolve_offsets()  填 KRWOffsets
   ↓
④ ProcFindByName("smoba")
   → 读 allproc → 遍历 proc 链表 → 匹配 p_comm
   → 拿到 proc / task / vm_map
   ↓
⑤ MemReaderAttach()
   → vm_map → pmap → ttep
   ↓
⑥ GameOffsetsScan()
   → 扫 Unity metadata 特征 / il2cpp 字符串
   → 定位模块基址
   → 扫 View-Projection 矩阵特征
   ↓
⑦ ESPOverlay.show()
   → 建透明 UIWindow，绑定 windowScene
   ↓
⑧ CADisplayLink 每帧：
   GameReadCamera() → GameReadEntities() → ESPOverlay.submitFrame()
   ↓
⑨ ESPRenderer 用 Metal 画线段
```

---

## 七、游戏偏移校准（最重要的一步）

**`GameOffsets.c` 里给的是 iOS/Unity 的**通用框架**，具体数值必须按游戏版本校准。**

### 7.1 校准方法

```
① 找你的游戏版本对应的 IL2CPP dump
   工具：Il2CppDumper（https://github.com/Perfare/Il2CppDumper）
   输入：libil2cpp.so / GameAssembly 二进制 + global-metadata.dat
   输出：dump.cs（所有类、字段、方法、偏移）

② 在 dump.cs 里搜：
   · "Hero" / "Soldier" / "Monster"  → 实体类
   · "position" / "m_vPos" / "worldPos"  → 坐标字段
   · "hp" / "m_iHp" / "health"  → 血量
   · "Camp" / "team" / "side"  → 阵营
   · "Camera" / "viewMatrix" / "projectionMatrix"  → 摄像机

③ 把偏移填进 GameOffsets.c 的 g_off 初始化
```

### 7.2 运行时定位（自动化）

**`GameOffsetsScan()` 里用的是特征码扫描，可以自动找：**

```c
// Unity IL2CPP metadata 魔数
static const uint8_t kUnityMetaMagic[] = { 0xAF, 0x1B, 0xB1, 0xFA };

// Mach-O 头
static const uint8_t kMachOMagic[] = { 0xCF, 0xFA, 0xED, 0xFE };

// View-Projection 矩阵特征（m[15] ≈ 0 或 1，m[11] ≈ -1）
```

**实体列表的定位需要更精细：**

```
思路：
  ① 先找到一个稳定的全局指针（比如 BattleManager 单例）
  ② 从它按固定偏移链跟到实体容器
  ③ 在容器上验证：长度合理、元素都是活着的角色

验证函数：
  looks_like_vec3()     —— 坐标在 ±1000 米内
  looks_like_viewproj() —— 矩阵结构对
```

---

## 八、已实现 vs 待实现

### ✅ 完整实现（可直接编译运行）

```
ESP/ESPTypes.h          实体/摄像机/样式定义
ESP/ESPMath.h           投影计算（含可见性剔除、深度排序）
ESP/ESPRenderer.h/.m    Metal 渲染器（着色器字符串内嵌，无需 .metal 文件）
ESP/ESPOverlay.h/.m     透明悬浮窗（windowScene 绑定、windowLevel、触摸穿透）
Kernel/KRW.h            内核读写接口（完整）
Kernel/ProcFinder.h/.c  allproc 遍历（完整算法）
Kernel/MemoryReader.h/.c ARM64 三级页表遍历（完整算法）
Game/GameOffsets.h      数据结构（完整）
Game/GameOffsets.c      扫描框架 + 读取逻辑（框架完整，偏移需校准）
Controller/ESPController.m  主循环（完整）
```

### ⚠ 需要外部接入

```
Kernel/KRW.c            clearsword_init / kread / kwrite 三个函数
                        需要从 ClearSword 引入实际实现
                        
                        （KRW.c 里用 weak 声明，缺失时编译通过、
                          运行返回 KRW_ERR_NOT_READY）
```

### ⚠ 需要按版本校准

```
Game/GameOffsets.c 里的：
  · 实体结构体字段偏移（ent_world_pos / ent_hp / ent_team ...）
  · 实体列表的定位方式（数组 or 链表）
  · 摄像机对象地址

校准依据：Il2CppDumper 导出的 dump.cs
```

---

## 九、为什么 AX 需要服务器

**这是理解整件事的关键：**

```
AX 客户端  ←→  服务器
              ↓
         下发这些内容：
           · resource_key（加密资源/配置的密钥）
           · resource_id（版本标识）
           · 每个 iOS 版本对应的内核符号偏移
           · 每个游戏版本对应的实体结构偏移
           · 授权状态
```

**所以：**

```
38.34.15.91 一关服
  → 1.4.9 / 1.5.0 / 1.5.1 全部报废
  → 因为它们拿不到新版偏移和密钥
  → 客户端代码再完整也没用（偏移一变全崩）
```

**这也是为什么这个项目里 `GameOffsets.c` 的偏移必须**你自己校准** —— 没有服务器给你下发。**

---

## 十、法律与使用边界

**这个项目复刻的技术原理是公开的：**
- CVE-2025-43520 是公开 CVE
- XPF 是 opa334 开源的
- ClearSword 是 TheRealClarity 开源的
- Metal 绘制是 Apple 公开 API

**但「用这些技术去作弊」和「研究这些技术」是两件事。**

**你拿它做什么，你自己负责。**

---

## 十一、参考

- [Into the Dark — DarkSword Kernel Exploit Writeup](https://therealclarity.github.io/blog/clearsword/)
- [ClearSword 源码](https://github.com/TheRealClarity/ClearSword)
- [XPF — XNU Patch Finder](https://github.com/opa334/XPF)
- [DarkSword 技术分析](https://github.com/AntonioCiolino/DarkSword-Analysis)
- [Google Cloud — DarkSword 报告](https://cloud.google.com/blog/topics/threat-intelligence/darksword-ios-exploit-chain)
- [Il2CppDumper](https://github.com/Perfare/Il2CppDumper)
- [ipsw 工具](https://github.com/blacktop/ipsw)
