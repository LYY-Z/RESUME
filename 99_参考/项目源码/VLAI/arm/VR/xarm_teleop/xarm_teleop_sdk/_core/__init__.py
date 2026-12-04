"""_core 子包 — Cython 编译的核心 .so 文件目录。

源文件（.pyx）已就绪，编译后此目录将包含：
  xarm_teleop_core.cpython-3xx-*.so  — 主控制循环核心（TeleopCoreImpl）
  xarm_ik_core.cpython-3xx-*.so      — IK 求解核心（XarmIKSolverImpl）
  xarm_hw_core.cpython-3xx-*.so      — 硬件控制核心（DualXArmControllerImpl）

开发环境（未编译 Cython）时，SDK 自动回退到纯 Python 实现：
  controller.py  → scripts/simulation/xarm_mujoco_teleop_mit.py
  hw_controller.py → scripts/hardware/xarm_control_mit.py

编译方法（在 xarm_teleop/ 目录下执行）：
    python setup_cython.py build_ext --inplace
"""

import os as _os
import importlib as _importlib


def _is_compiled() -> bool:
    """检查 Cython 编译产物是否存在。"""
    _dir = _os.path.dirname(__file__)
    for prefix in ("xarm_teleop_core", "xarm_ik_core", "xarm_hw_core"):
        found = any(
            f.startswith(prefix) and f.endswith((".so", ".pyd"))
            for f in _os.listdir(_dir)
        )
        if not found:
            return False
    return True


CYTHON_COMPILED: bool = _is_compiled()

