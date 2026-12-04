"""
示例 5：独立运行硬件控制节点（真机模式）。

此节点仅负责：
  - 初始化双臂硬件连接
  - 订阅 ROS2 控制话题
  - 以 500Hz 执行 MIT 伺服控制

通常与仿真节点配合使用，通过 ROS2 Topic 通信：
  /dual_xarm/joints      ← 仿真节点发布
  /dual_xarm/gripperpos  ← 仿真节点发布

运行方式（真机模式）：
    # 终端 1：启动仿真节点
    python examples/run_teleop_default.py

    # 终端 2：启动硬件节点
    python examples/run_hw_controller.py

也可以通过 launch 文件同时启动：
    ros2 launch ros2/launch/teleop.launch.py
"""

import argparse
import sys
import os

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk import HardwareController


def main():
    parser = argparse.ArgumentParser(description="硬件控制节点示例")
    parser.add_argument(
        "--left-can", default="can0", help="左臂 CAN 接口（默认: can0）"
    )
    parser.add_argument(
        "--right-can", default="can1", help="右臂 CAN 接口（默认: can1）"
    )
    parser.add_argument("--config", default=None, help="硬件配置 YAML 路径")
    parser.add_argument("--debug", action="store_true", help="启用调试日志")
    args = parser.parse_args()

    print("=" * 55)
    print("  xarm_teleop SDK — 硬件控制节点")
    print(f"  左臂: {args.left_can}  右臂: {args.right_can}")
    print("  等待仿真节点的 ROS2 消息...")
    print("  按 Ctrl+C 退出并失能电机")
    print("=" * 55)

    ctrl = HardwareController(
        left_can=args.left_can,
        right_can=args.right_can,
        config_path=args.config,
        debug=args.debug,
    )

    # spin() 会阻塞直到 Ctrl+C
    ctrl.spin()


if __name__ == "__main__":
    main()
