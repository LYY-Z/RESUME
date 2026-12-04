"""
示例 1：最简单的开箱即用遥操作。

运行方式（需要真实 VR 设备 + ROS2 环境）：
    python examples/run_teleop_default.py

也可以指定配置文件：
    python examples/run_teleop_default.py --config /path/to/teleop_config.yaml
"""

import argparse
import sys
import os

# 将包根目录加入路径（仅开发环境需要，安装后无需此操作）
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk import TeleopController


def main():
    parser = argparse.ArgumentParser(description="xarm_teleop SDK 遥操作示例")
    parser.add_argument(
        "--config",
        default=None,
        help="YAML 配置文件路径，默认使用 config/teleop_config.yaml",
    )
    args = parser.parse_args()

    print("=" * 50)
    print("  xarm_teleop SDK — 双臂遥操作")
    print("  按 Ctrl+C 退出")
    print("=" * 50)

    # 创建控制器（使用内置 IK 和内置 VR 数据源）
    controller = TeleopController(config_path=args.config)

    # 启动控制循环（非阻塞）
    controller.start()
    print("控制循环已启动，等待结束...")

    try:
        controller.wait()
    except KeyboardInterrupt:
        print("\n收到退出信号，正在停止控制循环...")
        controller.stop()
        controller.wait(timeout=5.0)
        print("控制循环已停止。")


if __name__ == "__main__":
    main()
