#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
PROJECT_ROOT=$(cd "$SCRIPT_DIR/.." && pwd)
SDK_BUILD_SCRIPT="$PROJECT_ROOT/src/xarm_can/sdk/scripts/build_linux.sh"
SRC_ROOT="$PROJECT_ROOT/src"
PUBLISH_ROOT="$PROJECT_ROOT/publish"
PUBLISH_MODULES_ROOT="$PUBLISH_ROOT/modules"
PUBLISH_CAN_ROOT="$PUBLISH_ROOT/xarm_can/package"

ROS_DISTRO_NAME="${ROS_DISTRO:-humble}"
ROS_SETUP="/opt/ros/${ROS_DISTRO_NAME}/setup.bash"
SRC_SDK_ROOT="$SRC_ROOT/xarm_can/sdk/package"

usage() {
  cat <<'EOF'
Usage: build_publish_all.sh [--skip-sdk-build] [--skip-ros2-build]

One-click pipeline:
1) Build xarm_can SDK package from src.
2) Build ROS2 selected packages from src (including xarm_teleop).
3) Copy SDK to publish/xarm_can/package.
4) Copy modules source to publish/modules.
EOF
}

SKIP_SDK_BUILD=0
SKIP_ROS2_BUILD=0
for arg in "$@"; do
  case "$arg" in
    --skip-sdk-build)
      SKIP_SDK_BUILD=1
      ;;
    --skip-ros2-build)
      SKIP_ROS2_BUILD=1
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown argument: $arg"
      usage
      exit 1
      ;;
  esac
done

if [[ "$SKIP_SDK_BUILD" -eq 0 ]]; then
  if [[ ! -x "$SDK_BUILD_SCRIPT" ]]; then
    echo "SDK build script not found or not executable: $SDK_BUILD_SCRIPT"
    exit 1
  fi
  echo "[1/2] Building SDK from src..."
  "$SDK_BUILD_SCRIPT"
else
  echo "[1/4] Skip SDK build requested."
fi

if [[ ! -f "$ROS_SETUP" ]]; then
  echo "ROS setup not found: $ROS_SETUP"
  exit 1
fi

if [[ "$SKIP_ROS2_BUILD" -eq 0 ]]; then
  echo "[2/4] Building ROS2 packages from src..."
  set +u
  source "$ROS_SETUP"
  set -u
  cd "$PROJECT_ROOT"
  export XARM_SDK_ROOT="$SRC_SDK_ROOT"
  colcon build \
    --base-paths src/xarm_ros2 src/xarm_description src/multi_realsense src/xarm_ik src/xarm_teleop \
    --packages-select xarm xarm_bringup xarm_hardware xarm_description xarm_bimanual_moveit_config multi_realsense xarm_ik xarm_teleop \
    --cmake-args -DXARM_SDK_ROOT="$XARM_SDK_ROOT"
else
  echo "[2/4] Skip ROS2 build requested."
fi

if [[ ! -f "$SRC_SDK_ROOT/lib/libxarm_can_sdk.so" ]]; then
  echo "SDK library not found: $SRC_SDK_ROOT/lib/libxarm_can_sdk.so"
  echo "Build xarm_can SDK first."
  exit 1
fi

echo "[3/4] Copy xarm_can SDK to publish..."
rm -rf "$PUBLISH_CAN_ROOT"
mkdir -p "$PUBLISH_CAN_ROOT"
rsync -a --delete "$SRC_SDK_ROOT/" "$PUBLISH_CAN_ROOT/"

# 兼容运行时 SONAME 查找：某些环境仅导出 libxarm_can_sdk.so。
if [[ -f "$PUBLISH_CAN_ROOT/lib/libxarm_can_sdk.so" ]]; then
  if [[ ! -e "$PUBLISH_CAN_ROOT/lib/libxarm_can_sdk.so.1" ]]; then
    ln -s libxarm_can_sdk.so "$PUBLISH_CAN_ROOT/lib/libxarm_can_sdk.so.1"
  fi
fi

echo "[4/4] Copy modules source to publish..."
rm -rf "$PUBLISH_ROOT/xarm_ws" "$PUBLISH_ROOT/xarm_sdk"
rm -rf "$PUBLISH_MODULES_ROOT"
mkdir -p "$PUBLISH_MODULES_ROOT/src"

modules_to_copy=(
  xarm_ros2
  xarm_description
  xarm_teleop
  multi_realsense
)

for module in "${modules_to_copy[@]}"; do
  src_path="$SRC_ROOT/$module"
  dst_path="$PUBLISH_MODULES_ROOT/src/$module"
  if [[ ! -d "$src_path" ]]; then
    echo "Warning: module not found, skip: $module"
    continue
  fi
  rsync -a --delete "$src_path/" "$dst_path/"
done

# ── xarm_teleop 发布裁剪：保留 prebuilt .so，仅保留 SDK 入口源码 ─────────
# 需求：publish/modules/src/xarm_teleop 下保留 prebuilt，
# 且清理 build/install/log/.vscode，src/ 下只保留 xarm_teleop_sdk_impl.cpp。
TELEOP_DST="$PUBLISH_MODULES_ROOT/src/xarm_teleop"
TELEOP_PREBUILT_DST="$TELEOP_DST/prebuilt/xarm_teleop/lib"
teleop_prebuilt_candidates=(
  "$PROJECT_ROOT/install/xarm_teleop/lib/libxarm_teleop_lib.so"
  "$SRC_ROOT/xarm_teleop/install/xarm_teleop/lib/libxarm_teleop_lib.so"
  "$PROJECT_ROOT/build/xarm_teleop/libxarm_teleop_lib.so"
  "$SRC_ROOT/xarm_teleop/build/xarm_teleop/libxarm_teleop_lib.so"
)

teleop_prebuilt_src=""
for candidate in "${teleop_prebuilt_candidates[@]}"; do
  if [[ -f "$candidate" ]]; then
    teleop_prebuilt_src="$candidate"
    break
  fi
done

if [[ -z "$teleop_prebuilt_src" ]]; then
  echo "xarm_teleop prebuilt library not found. Expected one of:"
  printf '  %s\n' "${teleop_prebuilt_candidates[@]}"
  exit 1
fi

mkdir -p "$TELEOP_PREBUILT_DST"
cp -f "$teleop_prebuilt_src" "$TELEOP_PREBUILT_DST/libxarm_teleop_lib.so"

if [[ -d "$TELEOP_DST/src" ]]; then
  # src 下仅保留 SDK 入口实现文件
  find "$TELEOP_DST/src" -type f ! -name "xarm_teleop_sdk_impl.cpp" -delete

  # 显式移除要求不保留的源码目录
  rm -rf "$TELEOP_DST/src/controller" "$TELEOP_DST/src/xarm_port"

  # 移除模块内编译产物与编辑器配置
  rm -rf "$TELEOP_DST/build" "$TELEOP_DST/install" "$TELEOP_DST/log" "$TELEOP_DST/.vscode"

  # 清理 src 下空目录，确保目录形态最小化
  find "$TELEOP_DST/src" -type d -empty -delete

  echo "[OK] xarm_teleop: kept prebuilt, removed build/install/log/.vscode, and kept only src/xarm_teleop_sdk_impl.cpp"
else
  echo "[WARN] xarm_teleop: $TELEOP_DST/src not found, skip teleop pruning"
fi

if [[ -d "$TELEOP_DST/script" ]]; then
  find "$TELEOP_DST/script" -type f \
    ! -name "launch_unilateral.sh" \
    ! -name "launch_unilateral_ros2.sh" \
    -delete
  find "$TELEOP_DST/script" -type d -empty -delete
fi

if [[ -d "$TELEOP_DST/control" ]]; then
  find "$TELEOP_DST/control" -type f \
    ! -name "xarm_unilateral_control.cpp" \
    ! -name "xarm_uilateral_control_ros2.cpp" \
    -delete
  find "$TELEOP_DST/control" -type d -empty -delete
fi

# 保证 publish/modules/src/xarm_teleop 下入口脚本可直接执行
if [[ -d "$PUBLISH_MODULES_ROOT/src/xarm_teleop/script" ]]; then
  chmod +x "$PUBLISH_MODULES_ROOT/src/xarm_teleop/start_xarm_teleop.sh" 2>/dev/null || true
  chmod +x "$PUBLISH_MODULES_ROOT/src/xarm_teleop/script"/*.sh 2>/dev/null || true
fi

if [[ -f "$PUBLISH_MODULES_ROOT/src/xarm_ros2/start_xarm_ros2.sh" ]]; then
  chmod +x "$PUBLISH_MODULES_ROOT/src/xarm_ros2/start_xarm_ros2.sh" 2>/dev/null || true
fi

# xarm_teleop 与 xarm_ros2 等模块统一发布到 publish/modules/src，
# 由用户在 publish/modules 下统一 colcon build 生成 install。

# Guardrail: prevent non-xarm_ik modules from importing solver implementation directly.
if command -v rg >/dev/null 2>&1; then
  set +e
  solver_refs=$(rg -n "from\s+xarm_ik\.solver\s+import|import\s+xarm_ik\.solver" \
    "$SRC_ROOT" \
    --glob "*.py" \
    --glob "!xarm_ik/**")
  rg_status=$?
  set -e
  if [[ $rg_status -eq 0 && -n "$solver_refs" ]]; then
    echo "Error: direct xarm_ik.solver import is not allowed outside src/xarm_ik."
    echo "$solver_refs"
    exit 1
  fi
fi

rm -rf "$PUBLISH_ROOT/manifests"

# ── 发布 lerobot_collector ──────────────────────────────────────────────
LEROBOT_SRC="$SRC_ROOT/lerobot_collector"
LEROBOT_DST="$PUBLISH_ROOT/lerobot_collector"

if [[ -d "$LEROBOT_SRC" ]]; then
  echo "[5/5] Publishing lerobot_collector..."
  rm -rf "$LEROBOT_DST"
  mkdir -p "$LEROBOT_DST/lib"

  # 仅复制 Python 脚本（直接 python3 <脚本> 运行）
  for f in xarm_deploy_direct.py xarm_ros2_record.py visualize_episode.py; do
    if [[ -f "$LEROBOT_SRC/$f" ]]; then
      cp -f "$LEROBOT_SRC/$f" "$LEROBOT_DST/$f"
    fi
  done

  # 打包 xarm_can Python 扩展二进制（隐藏源码，随目录发布）
  # 优先使用系统已安装的版本（pip install 产物）
  XARM_CAN_PY_SO=""
  # 搜索当前 Python 对应的 site-packages
  for candidate in \
    "$(python3 -c 'import site; print(site.getsitepackages()[0])' 2>/dev/null)/xarm_can.cpython-310-aarch64-linux-gnu.so" \
    "/home/nvidia/.local/lib/python3.10/site-packages/xarm_can.cpython-310-aarch64-linux-gnu.so" \
    ; do
    if [[ -f "$candidate" ]]; then
      XARM_CAN_PY_SO="$candidate"
      break
    fi
  done

  if [[ -n "$XARM_CAN_PY_SO" ]]; then
    cp -f "$XARM_CAN_PY_SO" "$LEROBOT_DST/lib/"
    echo "[OK] lerobot_collector: bundled $(basename "$XARM_CAN_PY_SO")"
  else
    echo "[WARN] xarm_can Python .so not found; xarm_deploy_direct.py will use system-installed xarm_can"
  fi

  # 赋予 Python 脚本可执行权限
  chmod +x "$LEROBOT_DST"/*.py 2>/dev/null || true

  echo "[OK] lerobot_collector published to $LEROBOT_DST"
else
  echo "[WARN] lerobot_collector src not found, skipping: $LEROBOT_SRC"
fi

echo "All publish artifacts are generated under: $PUBLISH_ROOT"
echo "Note: publish/modules/src keeps xarm_ros2, xarm_description, xarm_teleop, multi_realsense."
echo "Note: xarm_teleop keeps only unilateral runtime entries plus the prebuilt libxarm_teleop_lib.so."
echo "Note: lerobot_collector is published to publish/lerobot_collector with bundled xarm_can .so."
