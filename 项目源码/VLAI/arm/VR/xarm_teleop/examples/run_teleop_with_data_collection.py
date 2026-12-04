"""
示例 2：带数据采集 Hook 的遥操作。

每步控制循环执行后，将状态帧写入内存，最终保存为 .pkl 文件。
采集的数据可用于 LeRobot 机器人学习训练。

运行方式：
    python examples/run_teleop_with_data_collection.py
    python examples/run_teleop_with_data_collection.py --output my_session.pkl
"""

import argparse
import pickle
import sys
import os
import time
from typing import Any, Dict, List

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk import TeleopController


def main():
    parser = argparse.ArgumentParser(description="带数据采集的遥操作示例")
    parser.add_argument("--config", default=None, help="YAML 配置文件路径")
    parser.add_argument(
        "--output",
        default=f"teleop_session_{int(time.time())}.pkl",
        help="数据保存路径（.pkl）",
    )
    parser.add_argument(
        "--max-frames",
        type=int,
        default=0,
        help="最大采集帧数（0=不限制）",
    )
    args = parser.parse_args()

    frames: List[Dict[str, Any]] = []
    max_frames = args.max_frames

    def on_step(state: Dict[str, Any]) -> None:
        """每步控制回调：记录状态帧。

        此函数每 5ms 被调用一次（200Hz 控制循环）。
        """
        import numpy as np

        frames.append(
            {
                "timestamp_ns": state["timestamp_ns"],
                "joint_q": state["joint_q"].copy(),
                "left_target_pos": state["left_target_pos"].copy(),
                "left_target_quat": state["left_target_quat"].copy(),
                "right_target_pos": state["right_target_pos"].copy(),
                "right_target_quat": state["right_target_quat"].copy(),
                "left_grip": state["left_grip_trigger"],
                "right_grip": state["right_grip_trigger"],
            }
        )

        # 打印进度（每 200 帧 = 约 1 秒）
        if len(frames) % 200 == 0:
            duration_sec = len(frames) / 200.0
            print(f"\r已采集 {len(frames)} 帧 ({duration_sec:.1f}s)", end="", flush=True)

    print("=" * 55)
    print("  xarm_teleop SDK — 带数据采集的遥操作")
    print(f"  数据将保存到: {args.output}")
    print("  按 Ctrl+C 结束采集并保存")
    print("=" * 55)

    controller = TeleopController(config_path=args.config)
    controller.set_step_callback(on_step)
    controller.start()

    try:
        controller.wait()
    except KeyboardInterrupt:
        print(f"\n\n收到退出信号，已采集 {len(frames)} 帧")
        controller.stop()
        controller.wait(timeout=5.0)

    # 保存数据
    if frames:
        output_path = os.path.abspath(args.output)
        with open(output_path, "wb") as f:
            pickle.dump(frames, f)
        duration_sec = len(frames) / 200.0
        print(f"已保存 {len(frames)} 帧数据到 {output_path}")
        print(f"采集时长约 {duration_sec:.1f} 秒")
    else:
        print("未采集到任何帧，跳过保存。")


if __name__ == "__main__":
    main()
