"""
xarm_teleop_sdk — 双臂遥操作 Python SDK

对外公开接口：
  TeleopController   — 遥操作控制器（开箱即用）
  IKSolverBase       — IK 求解器抽象基类（可替换）
  IKResult           — IK 求解结果数据类
  XRPoseProvider     — VR 数据源抽象基类（可替换）
  HardwareController — 真机双臂控制器
  load_config        — YAML 配置加载工具

版本：v1.0.0
"""

from .controller import TeleopController
from .ik_base import IKSolverBase, IKResult
from .xr_base import XRPoseProvider
from .hw_controller import HardwareController
from .config import load_config, get_default_teleop_config, get_default_hw_config

__version__ = "1.0.0"
__all__ = [
    "TeleopController",
    "IKSolverBase",
    "IKResult",
    "XRPoseProvider",
    "HardwareController",
    "load_config",
    "get_default_teleop_config",
    "get_default_hw_config",
]
