"""
YAML 配置文件加载工具。

支持：
  - 从文件路径加载配置
  - 配置字段验证
  - 获取默认配置文件路径
"""

import os
from pathlib import Path
from typing import Any, Dict, Optional

try:
    import yaml
    _YAML_AVAILABLE = True
except ImportError:
    _YAML_AVAILABLE = False


def _get_package_dir() -> Path:
    """返回 xarm_teleop_sdk 包所在目录的父目录。"""
    return Path(__file__).parent.parent


def get_default_teleop_config() -> str:
    """返回默认遥操作配置文件的绝对路径。

    Returns:
        teleop_config.yaml 的绝对路径字符串
    """
    config_path = _get_package_dir() / "config" / "teleop_config.yaml"
    if not config_path.exists():
        raise FileNotFoundError(
            f"默认配置文件不存在: {config_path}\n"
            f"请确认 xarm_teleop_sdk 安装完整，或手动指定 config_path 参数。"
        )
    return str(config_path)


def get_default_hw_config() -> str:
    """返回默认硬件配置文件的绝对路径。

    Returns:
        hw_config.yaml 的绝对路径字符串
    """
    config_path = _get_package_dir() / "config" / "hw_config.yaml"
    if not config_path.exists():
        raise FileNotFoundError(
            f"默认硬件配置文件不存在: {config_path}\n"
            f"请确认 xarm_teleop_sdk 安装完整，或手动指定 config_path 参数。"
        )
    return str(config_path)


def load_config(config_path: str) -> Dict[str, Any]:
    """从 YAML 文件加载配置。

    Args:
        config_path: YAML 配置文件路径（绝对路径或相对路径）

    Returns:
        配置字典

    Raises:
        FileNotFoundError: 配置文件不存在
        ImportError:       未安装 pyyaml
        ValueError:        YAML 格式错误
    """
    if not _YAML_AVAILABLE:
        raise ImportError(
            "需要安装 pyyaml 才能使用配置加载功能。\n"
            "请运行：pip install pyyaml"
        )

    config_path = os.path.abspath(config_path)
    if not os.path.exists(config_path):
        raise FileNotFoundError(f"配置文件不存在: {config_path}")

    try:
        with open(config_path, "r", encoding="utf-8") as f:
            config = yaml.safe_load(f)
    except yaml.YAMLError as e:
        raise ValueError(f"YAML 格式错误（{config_path}）: {e}")

    if config is None:
        config = {}

    return config


def validate_teleop_config(config: Dict[str, Any]) -> None:
    """验证遥操作配置文件的必要字段。

    Args:
        config: 由 load_config 加载的配置字典

    Raises:
        ValueError: 缺少必要字段时
    """
    required_sections = ["robot", "ik", "xr", "control"]
    for section in required_sections:
        if section not in config:
            raise ValueError(
                f"配置文件缺少必要节段 [{section}]。\n"
                f"请参考 config/teleop_config.yaml 模板。"
            )

    robot = config["robot"]
    if "xml_path" not in robot:
        raise ValueError("配置 [robot.xml_path] 为必填项（MuJoCo 场景文件路径）。")


def validate_hw_config(config: Dict[str, Any]) -> None:
    """验证硬件配置文件的必要字段。

    Args:
        config: 由 load_config 加载的配置字典

    Raises:
        ValueError: 缺少必要字段时
    """
    required_sections = ["can", "motors", "init_pose"]
    for section in required_sections:
        if section not in config:
            raise ValueError(
                f"硬件配置文件缺少必要节段 [{section}]。\n"
                f"请参考 config/hw_config.yaml 模板。"
            )
