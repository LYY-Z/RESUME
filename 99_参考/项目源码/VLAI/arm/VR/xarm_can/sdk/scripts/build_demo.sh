#!/usr/bin/env bash
# build_demo.sh — 编译 SDK C++ demo 可执行文件
# 用法: bash build_demo.sh [输出目录]
# 示例: bash build_demo.sh /tmp
set -euo pipefail

ROOT_DIR=$(cd "$(dirname "$0")/../.." && pwd)
PKG_DIR="$ROOT_DIR/sdk/package"
INCLUDE_DIR="$PKG_DIR/include"
LIB_DIR="$PKG_DIR/lib"
DEMO_SRC="$ROOT_DIR/sdk/examples/sdk_cpp_basic_test.cpp"
OUT_DIR="${1:-/tmp}"
OUT_BIN="$OUT_DIR/sdk_cpp_basic_test"

echo "[build_demo] 源文件:  $DEMO_SRC"
echo "[build_demo] SDK库目录: $LIB_DIR"
echo "[build_demo] 输出文件: $OUT_BIN"

# 检查 libxarm_can_sdk.so.1 是否存在（运行时必须）
if [[ ! -e "$LIB_DIR/libxarm_can_sdk.so.1" ]]; then
    echo "[build_demo] 警告: $LIB_DIR/libxarm_can_sdk.so.1 不存在，正在创建软链接..."
    ln -sf libxarm_can_sdk.so "$LIB_DIR/libxarm_can_sdk.so.1"
fi

g++ -std=c++17 -O2 \
    -I "$INCLUDE_DIR" \
    "$DEMO_SRC" \
    -L "$LIB_DIR" -lxarm_can_sdk \
    -Wl,-rpath,"$LIB_DIR" \
    -o "$OUT_BIN"

echo "[build_demo] 编译完成: $OUT_BIN"
echo ""
echo "运行方式:"
echo "  $OUT_BIN can0 0 12 0.20"
echo "  $OUT_BIN can1 0 12 0.20"
echo "  $OUT_BIN can0 1 12 0.20   # CAN-FD 模式"
echo ""
echo "参数说明: [CAN接口] [是否FD:0|1] [演示秒数] [正弦幅值(rad)]"
