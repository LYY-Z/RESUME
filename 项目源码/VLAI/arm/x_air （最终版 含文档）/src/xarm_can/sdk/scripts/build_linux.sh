#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR=$(cd "$(dirname "$0")/../.." && pwd)
X_AIR_ROOT=$(cd "$ROOT_DIR/../.." && pwd)
SDK_PACKAGE_DIR="$ROOT_DIR/sdk/package"
PUBLISH_PACKAGE_DIR="$X_AIR_ROOT/publish/xarm_sdk/package"
cd "$ROOT_DIR"

slim_package_dir() {
	local pkg_dir="$1"
	local lib_dir="$pkg_dir/lib"

	mkdir -p "$pkg_dir/include" "$pkg_dir/lib" "$pkg_dir/libexec" "$pkg_dir/examples"

	if [[ -L "$lib_dir/libxarm_can_sdk.so" ]]; then
		local real_so
		real_so=$(readlink -f "$lib_dir/libxarm_can_sdk.so")
		cp -f "$real_so" "$lib_dir/libxarm_can_sdk.so.real"
		mv -f "$lib_dir/libxarm_can_sdk.so.real" "$lib_dir/libxarm_can_sdk.so"
	fi

	rm -rf "$lib_dir/cmake" "$lib_dir/pkgconfig"
	rm -f "$lib_dir"/*.a
	rm -f "$lib_dir"/libxarm_can_sdk.so.*
	rm -f "$lib_dir"/libxarm_can.so* "$lib_dir"/libxarm_can.a

	# 创建 SONAME 软链接（libxarm_can_sdk.so 的 SONAME 是 .so.1，运行时必须能找到 .so.1）
	ln -sf libxarm_can_sdk.so "$lib_dir/libxarm_can_sdk.so.1"
}

rm -rf "$SDK_PACKAGE_DIR" "$PUBLISH_PACKAGE_DIR"

cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux -j
cmake --install build/linux --prefix "$SDK_PACKAGE_DIR"

slim_package_dir "$SDK_PACKAGE_DIR"

mkdir -p "$(dirname "$PUBLISH_PACKAGE_DIR")"
cp -r "$SDK_PACKAGE_DIR" "$PUBLISH_PACKAGE_DIR"
slim_package_dir "$PUBLISH_PACKAGE_DIR"

echo "Linux SDK build finished"
echo "SDK package: $SDK_PACKAGE_DIR"
echo "Publish package: $PUBLISH_PACKAGE_DIR"
