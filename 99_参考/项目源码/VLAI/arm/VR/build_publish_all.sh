#!/usr/bin/env bash
# =============================================================================
# build_publish_all.sh
# 一键构建与发布脚本
# 生成两个模块的 SDK 发布包：xarm_can + xarm_teleop
#
# 用法：
#   bash build_publish_all.sh              # 构建全部
#   bash build_publish_all.sh xarm_can     # 仅构建 xarm_can
#   bash build_publish_all.sh xarm_teleop  # 仅构建 xarm_teleop
#
# 产物目录：publish/
# =============================================================================

set -euo pipefail

# ─────────────────────────────────────────────
# 颜色与日志辅助
# ─────────────────────────────────────────────
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
BOLD='\033[1m'
NC='\033[0m'  # No Color

log_info()  { echo -e "${BLUE}[INFO]${NC} $*"; }
log_ok()    { echo -e "${GREEN}[OK]${NC} $*"; }
log_warn()  { echo -e "${YELLOW}[WARN]${NC} $*"; }
log_error() { echo -e "${RED}[ERROR]${NC} $*" >&2; }
log_step()  { echo -e "\n${BOLD}${BLUE}==> $*${NC}"; }

# ─────────────────────────────────────────────
# 路径配置（相对于脚本所在目录）
# ─────────────────────────────────────────────
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
XARM_CAN_DIR="${SCRIPT_DIR}/xarm_can"
XARM_TELEOP_DIR="${SCRIPT_DIR}/xarm_teleop"
PUBLISH_DIR="${SCRIPT_DIR}/publish"
PUBLISH_CAN="${PUBLISH_DIR}/xarm_can"
PUBLISH_TELEOP="${PUBLISH_DIR}/xarm_teleop"

# ─────────────────────────────────────────────
# 版本信息
# ─────────────────────────────────────────────
XARM_CAN_VERSION="1.0.0"
XARM_TELEOP_VERSION="1.0.0"
BUILD_DATE="$(date +%Y%m%d)"

# ─────────────────────────────────────────────
# 主函数：构建 xarm_can SDK
# ─────────────────────────────────────────────
build_xarm_can() {
    log_step "构建 xarm_can SDK (v${XARM_CAN_VERSION})"

    # 检查源码目录
    if [[ ! -d "${XARM_CAN_DIR}" ]]; then
        log_error "xarm_can 源码目录不存在: ${XARM_CAN_DIR}"
        return 1
    fi

    local sdk_dir="${XARM_CAN_DIR}/sdk"
    if [[ ! -d "${sdk_dir}" ]]; then
        log_error "xarm_can SDK 构建目录不存在: ${sdk_dir}"
        return 1
    fi

    # 执行 C++ 编译
    log_info "编译 libxarm_can_sdk.so ..."
    local build_script="${sdk_dir}/scripts/build_linux.sh"
    if [[ -f "${build_script}" ]]; then
        bash "${build_script}"
    else
        log_warn "未找到 build_linux.sh，尝试 cmake 直接构建..."
        _build_xarm_can_cmake
    fi

    # 创建发布目录
    log_info "打包发布产物..."
    _package_xarm_can

    log_ok "xarm_can SDK 构建完成 → ${PUBLISH_CAN}"
}

_build_xarm_can_cmake() {
    local build_dir="${XARM_CAN_DIR}/build"
    mkdir -p "${build_dir}"
    cmake -S "${XARM_CAN_DIR}" -B "${build_dir}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SDK=ON
    cmake --build "${build_dir}" --target xarm_can_sdk -j"$(nproc)"
}

_package_xarm_can() {
    # 清理旧产物
    rm -rf "${PUBLISH_CAN}"
    mkdir -p "${PUBLISH_CAN}/package/include"
    mkdir -p "${PUBLISH_CAN}/package/lib"
    mkdir -p "${PUBLISH_CAN}/package/libexec"
    mkdir -p "${PUBLISH_CAN}/package/examples"

    # 头文件
    local inc_src="${XARM_CAN_DIR}/sdk/include"
    if [[ -d "${inc_src}" ]]; then
        cp -r "${inc_src}/." "${PUBLISH_CAN}/package/include/"
        log_info "复制头文件: ${inc_src}"
    fi

    # 动态库
    local lib_so=""
    for search_path in \
        "${XARM_CAN_DIR}/sdk/package/lib" \
        "${XARM_CAN_DIR}/build" \
        "${XARM_CAN_DIR}/sdk/build"; do
        if [[ -f "${search_path}/libxarm_can_sdk.so" ]]; then
            lib_so="${search_path}/libxarm_can_sdk.so"
            break
        fi
    done

    if [[ -n "${lib_so}" ]]; then
        cp "${lib_so}" "${PUBLISH_CAN}/package/lib/libxarm_can_sdk.so"
        # 创建 SONAME 软链接（运行时 dlopen 必须存在）
        (cd "${PUBLISH_CAN}/package/lib" && \
            ln -sf libxarm_can_sdk.so "libxarm_can_sdk.so.1")
        log_info "复制动态库: ${lib_so}"
    else
        log_warn "未找到 libxarm_can_sdk.so，发布包中将缺少动态库"
    fi

    # 辅助脚本
    local setup_dir="${XARM_CAN_DIR}/setup"
    if [[ -d "${setup_dir}" ]]; then
        cp "${setup_dir}"/*.sh "${PUBLISH_CAN}/package/libexec/" 2>/dev/null || true
        cp "${setup_dir}"/*.py "${PUBLISH_CAN}/package/libexec/" 2>/dev/null || true
        chmod +x "${PUBLISH_CAN}/package/libexec"/*.sh 2>/dev/null || true
        log_info "复制辅助脚本: ${setup_dir}"
    fi

    # SDK 产物目录中的脚本（优先级更高）
    local sdk_pkg="${XARM_CAN_DIR}/sdk/package/libexec"
    if [[ -d "${sdk_pkg}" ]]; then
        cp -r "${sdk_pkg}/." "${PUBLISH_CAN}/package/libexec/"
    fi

    # 示例代码
    local examples_src="${XARM_CAN_DIR}/sdk/examples"
    if [[ ! -d "${examples_src}" ]]; then
        examples_src="${XARM_CAN_DIR}/examples"
    fi
    if [[ -d "${examples_src}" ]]; then
        cp -r "${examples_src}/." "${PUBLISH_CAN}/package/examples/"
        log_info "复制示例: ${examples_src}"
    fi

    # 写入版本文件
    cat > "${PUBLISH_CAN}/VERSION" << EOF
xarm_can SDK
Version: ${XARM_CAN_VERSION}
Build Date: ${BUILD_DATE}
EOF

    # 写入 README
    cat > "${PUBLISH_CAN}/README.md" << EOF
# xarm_can SDK v${XARM_CAN_VERSION}

发布日期: ${BUILD_DATE}

## 目录结构

\`\`\`
package/
├── include/          ← C ABI 头文件（二次开发关注此目录）
│   ├── xarm_can_sdk.h
│   └── xarm_sdk_export.h
├── lib/
│   ├── libxarm_can_sdk.so    ← SDK 主库
│   └── libxarm_can_sdk.so.1  ← SONAME 软链接
├── libexec/          ← CAN 接口配置脚本
└── examples/         ← C++ / Python 使用示例
\`\`\`

## 快速上手

请参考 \`docs/01_xarm_can_SDK使用文档.md\`。
EOF

    log_ok "xarm_can 发布包已打包"
}

# ─────────────────────────────────────────────
# 主函数：构建 xarm_teleop SDK
# ─────────────────────────────────────────────
build_xarm_teleop() {
    log_step "构建 xarm_teleop SDK (v${XARM_TELEOP_VERSION})"

    # 检查源码目录
    if [[ ! -d "${XARM_TELEOP_DIR}" ]]; then
        log_error "xarm_teleop 源码目录不存在: ${XARM_TELEOP_DIR}"
        return 1
    fi

    # 检查 Python 环境
    if ! command -v python3 &>/dev/null; then
        log_error "未找到 python3，无法构建 xarm_teleop SDK"
        return 1
    fi

    # 创建发布目录
    rm -rf "${PUBLISH_TELEOP}"
    mkdir -p "${PUBLISH_TELEOP}"

    # 尝试 Cython 编译（如果 Cython 可用）
    _try_cython_build

    # 打包 SDK 目录
    _package_xarm_teleop

    log_ok "xarm_teleop SDK 构建完成 → ${PUBLISH_TELEOP}"
}

_try_cython_build() {
    log_info "检查 Cython 可用性..."

    if ! python3 -c "import Cython" 2>/dev/null; then
        log_warn "未安装 Cython，核心模块将以纯 Python 形式发布（无源码保护）"
        log_warn "如需编译保护版本，请运行：pip install cython"
        return 0
    fi

    local setup_py="${XARM_TELEOP_DIR}/setup_cython.py"
    if [[ ! -f "${setup_py}" ]]; then
        log_warn "未找到 setup_cython.py，跳过 Cython 编译"
        return 0
    fi

    # 检查是否有 .pyx 源文件
    local pyx_count
    pyx_count=$(find "${XARM_TELEOP_DIR}/xarm_teleop_sdk/_core" -name "*.pyx" 2>/dev/null | wc -l)
    if [[ "${pyx_count}" -eq 0 ]]; then
        log_warn "未找到 .pyx 源文件，跳过 Cython 编译（当前为纯 Python 版本）"
        return 0
    fi

    log_info "编译 Cython 核心模块..."
    (
        cd "${XARM_TELEOP_DIR}"
        python3 setup_cython.py build_ext --inplace 2>&1 | \
            grep -E "^(building|error|warning|Compiling)" || true
    )
    log_ok "Cython 编译完成"
}

_package_xarm_teleop() {
    log_info "打包 xarm_teleop SDK 发布产物..."

    local dst="${PUBLISH_TELEOP}"

    # ── SDK Python 包 ──
    mkdir -p "${dst}/xarm_teleop_sdk/_core"
    mkdir -p "${dst}/xarm_teleop_sdk/utils"

    local sdk_src="${XARM_TELEOP_DIR}/xarm_teleop_sdk"

    # 复制接口层（完整源码，公开接口）
    for f in __init__.py controller.py ik_base.py xr_base.py hw_controller.py config.py; do
        if [[ -f "${sdk_src}/${f}" ]]; then
            cp "${sdk_src}/${f}" "${dst}/xarm_teleop_sdk/${f}"
        fi
    done

    # utils 子包（开放源码）
    if [[ -d "${sdk_src}/utils" ]]; then
        cp -r "${sdk_src}/utils/." "${dst}/xarm_teleop_sdk/utils/"
    fi

    # _core：优先复制编译后的 .so，否则仅复制 __init__.py
    if [[ -f "${sdk_src}/_core/__init__.py" ]]; then
        cp "${sdk_src}/_core/__init__.py" "${dst}/xarm_teleop_sdk/_core/__init__.py"
    fi
    # 复制 Cython 编译产物（如果存在）
    find "${sdk_src}/_core" -name "*.so" -o -name "*.pyd" 2>/dev/null | \
        while read -r so_file; do
            cp "${so_file}" "${dst}/xarm_teleop_sdk/_core/"
            log_info "复制核心库: $(basename "${so_file}")"
        done

    # ── 配置文件 ──
    mkdir -p "${dst}/config"
    if [[ -d "${XARM_TELEOP_DIR}/config" ]]; then
        cp -r "${XARM_TELEOP_DIR}/config/." "${dst}/config/"
    fi

    # ── 示例脚本 ──
    mkdir -p "${dst}/examples"
    if [[ -d "${XARM_TELEOP_DIR}/examples" ]]; then
        cp -r "${XARM_TELEOP_DIR}/examples/." "${dst}/examples/"
    fi

    # ── ROS2 启动文件 ──
    mkdir -p "${dst}/ros2/launch"
    local ros2_src="${XARM_TELEOP_DIR}/ros2"
    if [[ -d "${ros2_src}" ]]; then
        cp -r "${ros2_src}/." "${dst}/ros2/"
    else
        _generate_ros2_launch_files "${dst}/ros2"
    fi

    # ── 机器人模型文件 ──
    if [[ -d "${XARM_TELEOP_DIR}/openarm" ]]; then
        cp -r "${XARM_TELEOP_DIR}/openarm" "${dst}/openarm"
        log_info "复制机器人模型: openarm/"
    fi

    # ── 快速启动脚本 ──
    mkdir -p "${dst}/scripts"
    _generate_launch_scripts "${dst}/scripts"

    # ── pyproject.toml（pip 安装支持）──
    if [[ -f "${XARM_TELEOP_DIR}/pyproject_sdk.toml" ]]; then
        cp "${XARM_TELEOP_DIR}/pyproject_sdk.toml" "${dst}/pyproject.toml"
    else
        _generate_pyproject_toml "${dst}"
    fi

    # ── 版本与 README ──
    cat > "${dst}/VERSION" << EOF
xarm_teleop SDK
Version: ${XARM_TELEOP_VERSION}
Build Date: ${BUILD_DATE}
EOF

    _generate_teleop_readme "${dst}"

    log_ok "xarm_teleop 发布包已打包"
}

_generate_ros2_launch_files() {
    local ros2_dir="$1"
    mkdir -p "${ros2_dir}/launch"

    cat > "${ros2_dir}/xarm_teleop_sim_node.py" << 'PYEOF'
#!/usr/bin/env python3
"""仿真进程 ROS2 节点包装（xarm_teleop SDK）。"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import argparse
from xarm_teleop_sdk import TeleopController

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", default=None)
    args = parser.parse_args()
    ctrl = TeleopController(config_path=args.config)
    ctrl.start()
    try:
        ctrl.wait()
    except KeyboardInterrupt:
        ctrl.stop()
        ctrl.wait(timeout=5.0)

if __name__ == "__main__":
    main()
PYEOF

    cat > "${ros2_dir}/xarm_teleop_hw_node.py" << 'PYEOF'
#!/usr/bin/env python3
"""硬件进程 ROS2 节点包装（xarm_teleop SDK）。"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import argparse
from xarm_teleop_sdk import HardwareController

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--left-can", default="can0")
    parser.add_argument("--right-can", default="can1")
    parser.add_argument("--config", default=None)
    args = parser.parse_args()
    ctrl = HardwareController(
        left_can=args.left_can,
        right_can=args.right_can,
        config_path=args.config,
    )
    ctrl.spin()

if __name__ == "__main__":
    main()
PYEOF

    cat > "${ros2_dir}/launch/teleop.launch.py" << 'PYEOF'
"""ROS2 Launch：同时启动仿真节点和硬件节点。"""
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node

def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument("config", default_value=""),
        DeclareLaunchArgument("left_can", default_value="can0"),
        DeclareLaunchArgument("right_can", default_value="can1"),
        Node(
            package="xarm_teleop_sdk",
            executable="xarm-teleop-sim",
            name="xarm_teleop_sim",
            output="screen",
            parameters=[{"config": LaunchConfiguration("config")}],
        ),
        Node(
            package="xarm_teleop_sdk",
            executable="xarm-teleop-hw",
            name="xarm_teleop_hw",
            output="screen",
            parameters=[{
                "left_can": LaunchConfiguration("left_can"),
                "right_can": LaunchConfiguration("right_can"),
                "config": LaunchConfiguration("config"),
            }],
        ),
    ])
PYEOF
    chmod +x "${ros2_dir}/xarm_teleop_sim_node.py"
    chmod +x "${ros2_dir}/xarm_teleop_hw_node.py"
}

_generate_launch_scripts() {
    local scripts_dir="$1"

    # 完整遥操作（仿真+硬件）
    cat > "${scripts_dir}/launch_teleop.sh" << 'EOF'
#!/usr/bin/env bash
# 完整遥操作模式：同时启动仿真节点和硬件节点
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PUBLISH_DIR="$(dirname "${SCRIPT_DIR}")"

source /opt/ros/humble/setup.bash

# 终端 1：仿真节点（后台）
python3 "${PUBLISH_DIR}/ros2/xarm_teleop_sim_node.py" &
SIM_PID=$!
echo "[launch_teleop] 仿真节点 PID=${SIM_PID}"

sleep 2  # 等待仿真节点就绪

# 终端 2：硬件节点（前台，Ctrl+C 会同时停止）
trap "kill ${SIM_PID} 2>/dev/null; exit" INT TERM
python3 "${PUBLISH_DIR}/ros2/xarm_teleop_hw_node.py" "$@"

kill "${SIM_PID}" 2>/dev/null
echo "[launch_teleop] 已退出"
EOF
    chmod +x "${scripts_dir}/launch_teleop.sh"

    # 仅仿真（调试用）
    cat > "${scripts_dir}/launch_sim_only.sh" << 'EOF'
#!/usr/bin/env bash
# 仅启动仿真节点（不需要真机，用于调试 IK 和轨迹）
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PUBLISH_DIR="$(dirname "${SCRIPT_DIR}")"

source /opt/ros/humble/setup.bash
python3 "${PUBLISH_DIR}/ros2/xarm_teleop_sim_node.py" "$@"
EOF
    chmod +x "${scripts_dir}/launch_sim_only.sh"

    # 仅硬件（联调用）
    cat > "${scripts_dir}/launch_hw_only.sh" << 'EOF'
#!/usr/bin/env bash
# 仅启动硬件控制节点（需要仿真节点已在另一台机器或另一个终端运行）
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PUBLISH_DIR="$(dirname "${SCRIPT_DIR}")"

source /opt/ros/humble/setup.bash
python3 "${PUBLISH_DIR}/ros2/xarm_teleop_hw_node.py" "$@"
EOF
    chmod +x "${scripts_dir}/launch_hw_only.sh"
}

_generate_pyproject_toml() {
    local dst="$1"
    cat > "${dst}/pyproject.toml" << EOF
[build-system]
requires = ["setuptools>=61", "wheel"]
build-backend = "setuptools.build_meta"

[project]
name = "xarm_teleop_sdk"
version = "${XARM_TELEOP_VERSION}"
description = "xarm_teleop SDK — 双臂遥操作 Python SDK"
requires-python = ">=3.10"
license = {text = "Apache-2.0"}
dependencies = [
    "numpy>=1.24",
    "scipy>=1.10",
    "pyyaml>=6.0",
    "mujoco>=3.0",
    "mink>=0.3",
    "loop-rate-limiters>=0.3",
]

[tool.setuptools]
packages = ["xarm_teleop_sdk", "xarm_teleop_sdk.utils", "xarm_teleop_sdk._core"]

[tool.setuptools.package-data]
"xarm_teleop_sdk._core" = ["*.so", "*.pyd"]
EOF
}

_generate_teleop_readme() {
    local dst="$1"
    cat > "${dst}/README.md" << EOF
# xarm_teleop SDK v${XARM_TELEOP_VERSION}

发布日期: ${BUILD_DATE}

## 目录结构

\`\`\`
xarm_teleop/
├── xarm_teleop_sdk/        ← Python SDK 包（pip 可安装）
│   ├── __init__.py         ← 对外接口统一导出
│   ├── controller.py       ← TeleopController
│   ├── ik_base.py          ← IKSolverBase + IKResult
│   ├── xr_base.py          ← XRPoseProvider
│   ├── hw_controller.py    ← HardwareController
│   ├── config.py           ← 配置加载工具
│   ├── utils/              ← 几何工具（开放源码）
│   └── _core/              ← Cython 编译核心（保护）
├── config/                 ← 参考配置文件
│   ├── teleop_config.yaml  ← 仿真遥操作配置
│   └── hw_config.yaml      ← 硬件控制配置
├── examples/               ← 使用示例脚本
├── ros2/                   ← ROS2 适配层
├── openarm/                ← 机器人模型文件
├── scripts/                ← 快速启动脚本
└── pyproject.toml
\`\`\`

## 安装

\`\`\`bash
pip install .
\`\`\`

## 快速上手

\`\`\`python
from xarm_teleop_sdk import TeleopController

ctrl = TeleopController(config_path="config/teleop_config.yaml")
ctrl.start()
try:
    ctrl.wait()
except KeyboardInterrupt:
    ctrl.stop()
    ctrl.wait()
\`\`\`

更多示例请查看 \`examples/\` 目录，详细文档请参考 \`docs/07_xarm_teleop_SDK使用文档.md\`。
EOF
}

# ─────────────────────────────────────────────
# 验证发布产物
# ─────────────────────────────────────────────
verify_publish() {
    log_step "验证发布产物"

    local has_error=0

    # 验证 xarm_can
    if [[ -d "${PUBLISH_CAN}" ]]; then
        if [[ -f "${PUBLISH_CAN}/package/include/xarm_can_sdk.h" ]]; then
            log_ok "xarm_can: 头文件存在"
        else
            log_warn "xarm_can: 缺少 xarm_can_sdk.h（可能是构建未完成）"
        fi

        if [[ -f "${PUBLISH_CAN}/package/lib/libxarm_can_sdk.so" ]]; then
            log_ok "xarm_can: 动态库存在"
        else
            log_warn "xarm_can: 缺少 libxarm_can_sdk.so"
        fi

        if [[ -L "${PUBLISH_CAN}/package/lib/libxarm_can_sdk.so.1" ]]; then
            log_ok "xarm_can: SONAME 软链接存在"
        else
            log_warn "xarm_can: 缺少 SONAME 软链接（运行时可能报 not found）"
        fi
    else
        log_warn "xarm_can 发布目录不存在（未构建）"
    fi

    # 验证 xarm_teleop
    if [[ -d "${PUBLISH_TELEOP}" ]]; then
        if [[ -f "${PUBLISH_TELEOP}/xarm_teleop_sdk/__init__.py" ]]; then
            log_ok "xarm_teleop: SDK 包存在"
        else
            log_warn "xarm_teleop: 缺少 SDK 包"
            has_error=1
        fi

        if [[ -f "${PUBLISH_TELEOP}/config/teleop_config.yaml" ]]; then
            log_ok "xarm_teleop: 配置文件存在"
        else
            log_warn "xarm_teleop: 缺少默认配置文件"
        fi

        # 验证 Python 导入（如果安装了依赖）
        if python3 -c "import sys; sys.path.insert(0, '${PUBLISH_TELEOP}'); \
            from xarm_teleop_sdk import TeleopController, IKSolverBase, XRPoseProvider; \
            print('Python 导入测试通过')" 2>/dev/null; then
            log_ok "xarm_teleop: Python 导入测试通过"
        else
            log_warn "xarm_teleop: Python 导入测试失败（可能缺少依赖，运行时可能报错）"
        fi
    else
        log_warn "xarm_teleop 发布目录不存在（未构建）"
    fi

    echo ""
    if [[ "${has_error}" -eq 0 ]]; then
        log_ok "验证完成，发布产物基本完整"
    else
        log_warn "验证发现问题，请检查上方警告信息"
    fi
}

# ─────────────────────────────────────────────
# 打印发布目录结构
# ─────────────────────────────────────────────
print_summary() {
    log_step "发布产物目录"

    echo ""
    echo -e "${BOLD}publish/${NC}"

    if [[ -d "${PUBLISH_CAN}" ]]; then
        echo -e "  ${GREEN}xarm_can/${NC}"
        echo "    package/include/         ← C ABI 头文件"
        echo "    package/lib/             ← 动态库"
        echo "    package/libexec/         ← CAN 配置脚本"
        echo "    package/examples/        ← 使用示例"
        echo "    VERSION"
    fi

    if [[ -d "${PUBLISH_TELEOP}" ]]; then
        echo -e "  ${GREEN}xarm_teleop/${NC}"
        echo "    xarm_teleop_sdk/         ← Python SDK 包"
        echo "    config/                  ← 参考配置文件"
        echo "    examples/                ← 使用示例脚本"
        echo "    ros2/                    ← ROS2 适配层"
        echo "    openarm/                 ← 机器人模型"
        echo "    scripts/                 ← 快速启动脚本"
        echo "    pyproject.toml"
        echo "    VERSION"
    fi

    echo ""
    log_info "可通过以下命令将 xarm_teleop SDK 安装到 Python 环境："
    echo "    pip install ${PUBLISH_TELEOP}"
    echo ""
    log_info "可通过以下命令验证安装："
    echo "    python3 -c \"from xarm_teleop_sdk import TeleopController; print('OK')\""
}

# ─────────────────────────────────────────────
# 入口
# ─────────────────────────────────────────────
main() {
    local target="${1:-all}"

    echo ""
    echo -e "${BOLD}=========================================${NC}"
    echo -e "${BOLD}  xarm SDK 构建与发布系统 v2.0           ${NC}"
    echo -e "${BOLD}  日期: ${BUILD_DATE}                    ${NC}"
    echo -e "${BOLD}=========================================${NC}"

    mkdir -p "${PUBLISH_DIR}"

    case "${target}" in
        xarm_can)
            build_xarm_can
            ;;
        xarm_teleop)
            build_xarm_teleop
            ;;
        all)
            build_xarm_can || log_warn "xarm_can 构建失败，继续构建 xarm_teleop"
            build_xarm_teleop
            ;;
        verify)
            verify_publish
            ;;
        *)
            log_error "未知目标: ${target}"
            echo "用法: $0 [all|xarm_can|xarm_teleop|verify]"
            exit 1
            ;;
    esac

    verify_publish
    print_summary

    echo ""
    log_ok "全部完成！"
}

main "$@"
