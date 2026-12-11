#!/bin/bash
#
# build.sh — 本地编译成 IPA（需要 macOS + Xcode）
#
# 用法：
#   chmod +x build.sh
#   ./build.sh
#
# 产出：build/AXReplica.ipa
#

set -e

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"

SCHEME="AXReplica"
CONFIG="Release"
OUT_DIR="$ROOT/build"

echo "════════════════════════════════════════════"
echo " AXReplica 编译"
echo "════════════════════════════════════════════"
echo ""

# ── 环境检查 ──
if ! xcodebuild -version >/dev/null 2>&1; then
    echo "✗ 找不到 xcodebuild，请先装 Xcode"
    exit 1
fi
echo "✓ Xcode: $(xcodebuild -version | head -1)"

if ! command -v xcodegen >/dev/null 2>&1; then
    echo "→ 安装 xcodegen…"
    if command -v brew >/dev/null 2>&1; then
        brew install xcodegen
    else
        echo "✗ 没有 Homebrew，请手动安装 xcodegen："
        echo "  https://github.com/yonaskolb/XcodeGen"
        exit 1
    fi
fi
echo "✓ xcodegen: $(xcodegen --version)"

# ── 依赖 ──
if [ ! -d "Vendor/ClearSword" ] || [ ! -d "Vendor/XPF" ]; then
    echo ""
    echo "→ 拉取依赖…"
    chmod +x setup.sh
    ./setup.sh
fi

# ── 生成工程 ──
echo ""
echo "→ 生成 Xcode 工程…"
xcodegen generate --spec project.yml
echo "✓ 已生成 $SCHEME.xcodeproj"

# ── 编译 ──
echo ""
echo "→ 编译（$CONFIG）…"
rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR"

set -o pipefail
xcodebuild \
    -project "$SCHEME.xcodeproj" \
    -scheme "$SCHEME" \
    -configuration "$CONFIG" \
    -sdk iphoneos \
    -destination 'generic/platform=iOS' \
    -derivedDataPath "$OUT_DIR/DerivedData" \
    CODE_SIGN_IDENTITY="" \
    CODE_SIGNING_REQUIRED=NO \
    CODE_SIGNING_ALLOWED=NO \
    ARCHS=arm64 \
    ONLY_ACTIVE_ARCH=NO \
    ENABLE_BITCODE=NO \
    build 2>&1 | tee "$OUT_DIR/build.log" | \
    grep -E "^(Compile|Link|Ld |error:|warning: .*error|BUILD)" || true

# ── 找 .app ──
APP_PATH=$(find "$OUT_DIR/DerivedData" -name "$SCHEME.app" -type d | head -1)
if [ -z "$APP_PATH" ]; then
    echo ""
    echo "✗ 没找到编译产物，看 $OUT_DIR/build.log"
    exit 1
fi
echo ""
echo "✓ 编译产物: $APP_PATH"

# ── 打 IPA ──
echo ""
echo "→ 打包 IPA…"
rm -rf "$OUT_DIR/Payload"
mkdir -p "$OUT_DIR/Payload"
cp -R "$APP_PATH" "$OUT_DIR/Payload/"
cd "$OUT_DIR"
zip -qry "AXReplica.ipa" Payload
IPA="$OUT_DIR/AXReplica.ipa"

echo ""
echo "════════════════════════════════════════════"
echo " ✓ 完成"
echo "════════════════════════════════════════════"
echo ""
ls -lh "$IPA"
echo ""
echo "下一步："
echo "  1. 用全能签/企业证书签名 $IPA"
echo "  2. 装到设备"
echo "  3. 把 kernelcache 通过「文件」App 放到 AXReplica 的文件夹里"
echo "  4. 打开王者荣耀 → 切到 AXReplica → 点「启动透视」"
echo ""
