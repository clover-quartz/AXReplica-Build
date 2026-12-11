#!/bin/bash
#
# setup.sh — 拉取并准备所有依赖
#
# 用法：
#   chmod +x setup.sh && ./setup.sh
#
# 做完这一步，工程就可以直接编译了
#

set -e

ROOT="$(cd "$(dirname "$0")" && pwd)"
VENDOR="$ROOT/Vendor"

echo "=========================================="
echo " AXReplica 依赖准备"
echo "=========================================="
echo "工程根目录: $ROOT"
echo ""

mkdir -p "$VENDOR"
cd "$VENDOR"

# ─────────────────────────────────────────────
# 1. ClearSword —— CVE-2025-43520 内核利用
#    覆盖 iOS 15.0 ~ 18.7.1 + 26.0~26.0.1
# ─────────────────────────────────────────────
if [ ! -d "ClearSword" ]; then
    echo "[1/3] 拉取 ClearSword…"
    git clone --depth 1 https://github.com/TheRealClarity/ClearSword.git
else
    echo "[1/3] ClearSword 已存在，跳过"
fi

# ─────────────────────────────────────────────
# 2. XPF —— XNU Patch Finder（内核符号解析）
# ─────────────────────────────────────────────
if [ ! -d "XPF" ]; then
    echo "[2/3] 拉取 XPF…"
    git clone --depth 1 https://github.com/opa334/XPF.git
else
    echo "[2/3] XPF 已存在，跳过"
fi

# XPF 依赖 ChOma（Mach-O 解析库）
if [ ! -d "ChOma" ]; then
    echo "      拉取 ChOma（XPF 的依赖）…"
    git clone --depth 1 https://github.com/opa334/ChOma.git || \
        echo "      ⚠ ChOma 拉取失败，可能需要手动处理"
else
    echo "      ChOma 已存在，跳过"
fi

# ─────────────────────────────────────────────
# 3. libplist / libgeneral（XPF 可能用到）
# ─────────────────────────────────────────────
for repo in "libplist" "libgeneral"; do
    if [ ! -d "$repo" ]; then
        echo "[3/3] 拉取 $repo…"
        git clone --depth 1 "https://github.com/tihmstar/${repo}.git" 2>/dev/null || \
            echo "      ⚠ $repo 拉取失败（可能不需要）"
    fi
done

echo ""
echo "=========================================="
echo " 依赖准备完成"
echo "=========================================="
echo ""
echo "目录结构："
ls -la "$VENDOR"
echo ""
echo "下一步："
echo "  · 如果你想在 Mac 上直接编译：  ./build.sh"
echo "  · 如果你想用 GitHub Actions：  推到 GitHub，Actions 会自动编译"
echo ""
echo "⚠ 重要：编译前必须准备 kernelcache"
echo "  1. 确认你的设备型号（iPhone15,4 = iPhone 15 Pro Max）"
echo "  2. 下载对应 iOS 版本的 ipsw"
echo "  3. 从 ipsw 提取 kernelcache"
echo "  4. 放到 AXReplica/Resources/kernelcache"
echo ""
echo "  用 ipsw 工具："
echo "    ipsw download ipsw --device iPhone15,4 --version 17.6"
echo "    ipsw extract --kernel <下载的.ipsw>"
echo "    cp kernelcache.release.* AXReplica/Resources/kernelcache"
echo ""
