# 编译指南（Windows 用户看这个）

你在 Windows 上，编不了 iOS。两条路：

- **路线 A：GitHub Actions 自动编译（推荐，0 成本）**
- **路线 B：找台 Mac / 装 macOS 虚拟机**

下面详细写路线 A。

---

## 路线 A：GitHub Actions（Windows 上也能出 IPA）

### 第 1 步：注册 GitHub 账号

如果已有，跳过。没有就去 https://github.com/signup

### 第 2 步：创建仓库

```
① 登录 GitHub → 右上角 + → New repository
② Repository name: AXReplica
③ 选 Public（Private 也行，但 Actions 免费额度不同）
   → Public 仓库 Actions 完全免费无限量
④ 不要勾 "Add a README file"
⑤ 点 Create repository
```

### 第 3 步：上传项目文件

**方法 1：网页上传（最简单）**

```
① 在新建的仓库页面，点 "uploading an existing file"
② 把 AXReplica 文件夹里的所有文件和子文件夹拖进去
   ⚠ 注意：.github 文件夹也要上传（这是 workflow）
③ 填 commit message，点 Commit changes
```

**方法 2：用 Git 命令行**

```bash
cd AXReplica
git init
git add .
git commit -m "init"
git branch -M main
git remote add origin https://github.com/<你的用户名>/AXReplica.git
git push -u origin main
```

**方法 3：用 GitHub Desktop**

```
① 装 GitHub Desktop
② File → Add local repository → 选 AXReplica 文件夹
③ Publish repository
```

### 第 4 步：等编译

```
① 仓库页面 → Actions 标签
② 会看到一个 running 的 workflow "Build IPA"
③ 点进去看实时日志
④ 大约 5-15 分钟（第一次要拉依赖，慢一点）
```

### 第 5 步：下载 IPA

```
① 编译完成（绿色 ✓）后，点进那次 workflow run
② 页面底部 "Artifacts" 区域
③ 下载 "AXReplica-ipa"（是个 zip）
④ 解压得到 AXReplica.ipa
```

### 第 6 步：签名安装

```
① 用全能签打开这个 IPA
② 签名
③ 装到手机
```

### 第 7 步：准备 kernelcache

**这是让 exploit 能工作的关键。**

```bash
# 在任意一台电脑上（Windows 也行）
# 1. 装 ipsw 工具
#    Windows: 从 https://github.com/blacktop/ipsw/releases 下载

# 2. 查你的设备型号
#    iPhone 15 Pro Max = iPhone15,4
#    iPhone 15 Pro     = iPhone15,3
#    iPhone 15         = iPhone15,2
#    iPhone 14 系列    = iPhone14,x

# 3. 下载对应 iOS 版本的 ipsw
ipsw download ipsw --device iPhone15,4 --version 17.6

# 4. 从 ipsw 提取 kernelcache
ipsw extract --kernel <下载的.ipsw>

# 5. 会得到 kernelcache.release.iPhone15,4 这样的文件
```

**把这个文件改名成 `kernelcache`，然后传到手机。**

### 第 8 步：把 kernelcache 放进 App

```
① 手机上装好 App 后，打开「文件」App
② 我的 iPhone → AXReplica
③ 把 kernelcache 拷进去（可以用 AirDrop / iCloud 云盘 / 数据线）
```

**App 设置了 `UIFileSharingEnabled`，所以可以直接拖文件进去。**

### 第 9 步：运行

```
① 打开王者荣耀，进到对局
② 切到 AXReplica（不用杀游戏）
③ 点「启动透视」
④ 看日志区有没有出现：
     "✓ kernel R/W 原语已建立"
     "找到游戏：pid=xxx"
     "扫描完成 base=0x..."
     "悬浮窗已显示"
⑤ 切回游戏，应该能看到方框
```

---

## 路线 B：Mac 本地编译

### 如果有 Mac

```bash
# 1. 装 Homebrew（如果没装）
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"

# 2. 装 xcodegen
brew install xcodegen

# 3. 进项目目录
cd AXReplica

# 4. 一键编译
chmod +x setup.sh build.sh
./build.sh

# 5. 产出在 build/AXReplica.ipa
```

### 如果没 Mac

```
选项 1：租云 Mac（MacStadium / MacinCloud，约 $1/小时）
选项 2：VMware 装 macOS（需要 AMD CPU 或打补丁）
选项 3：用 GitHub Actions（就是路线 A，完全够用）
```

---

## 常见编译错误

### 错误 1：`xcodegen: command not found`

```bash
brew install xcodegen
# 或者在 GitHub Actions 里已经自动装了
```

### 错误 2：`Vendor/ClearSword not found`

```bash
# 手动拉
git clone https://github.com/TheRealClarity/ClearSword Vendor/ClearSword
git clone https://github.com/opa334/XPF Vendor/XPF
git clone https://github.com/opa334/ChOma Vendor/ChOma
```

### 错误 3：`'xxx.h' file not found`

**改 `project.yml` 的 `HEADER_SEARCH_PATHS`，加上那个头文件所在目录。**

### 错误 4：`undefined symbol: _clearsword_init`

**说明 ClearSword 的源码没编进来，或者函数名不对。**

检查：
```bash
grep -rn "clearsword_init" Vendor/ClearSword/
# 看实际的函数名是什么，然后改 Kernel/clearsword_bridge.c 里的声明
```

### 错误 5：`Undefined symbols for architecture arm64`

**通常是第三方库缺文件。在 `project.yml` 的 `sources` 里加更多 include 规则。**

### 错误 6：编译成功但装不上

```
① 检查 IPA 里的 Info.plist 的 MinimumOSVersion
② 检查 arm64 架构（不要 i386/x86_64）
③ 用 `unzip -l AXReplica.ipa` 看结构对不对
```

---

## 编译产物的验证

```bash
# 看 IPA 结构
unzip -l build/AXReplica.ipa

# 应该是：
#   Payload/AXReplica.app/
#   Payload/AXReplica.app/AXReplica      ← 主程序
#   Payload/AXReplica.app/Info.plist

# 看主程序架构
file build/Payload/AXReplica.app/AXReplica
# 应该输出：Mach-O 64-bit executable arm64
```

---

## 运行后的日志对照

**App 里会显示这些日志，按顺序判断卡在哪：**

| 日志 | 含义 | 卡住怎么办 |
|---|---|---|
| `✓ kernel R/W 原语已建立` | exploit 成功 | — |
| `✗ ClearSword 初始化失败` | 漏洞不可用 | 换 iOS 版本 / 换设备 / 换 exploit |
| `内核就绪，slide=0x...` | XPF 解析成功 | — |
| `✗ XPF 启动失败` | kernelcache 不对 | 重新提取 kernelcache |
| `找到游戏：pid=xxx` | 进程找到了 | — |
| `找不到进程 smoba` | 游戏没跑 | 先把游戏开起来 |
| `内存读取初始化失败` | pmap 遍历失败 | 检查 KRWOffsets 里的结构体偏移 |
| `扫描完成 base=0x...` | 找到模块 | — |
| `✗ 没找到 Unity 特征` | 扫描范围不对 | 检查游戏是否在前台 |
| `悬浮窗已显示` | 绘制层 OK | — |
| 画面有方框 | 全通 | 🎯 |

---

## 如果你卡在某一步

**把 App 日志区的完整内容发我，我能判断卡在哪一层。**

**特别是这两个关键行：**

```
[KRW] ✓ kernel R/W 原语已建立
[GameOffsets] ✓ 找到 Mach-O 头 @0x...
```

**这两行出现，说明最难的两关过了，剩下的只是校准偏移。**
