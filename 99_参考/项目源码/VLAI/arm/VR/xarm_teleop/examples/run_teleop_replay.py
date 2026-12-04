"""
示例 4：数据回放（无需 VR 设备）。

从之前采集的 .pkl 文件回放历史 VR 数据，
可用于：
  - 离线验证遥操作轨迹
  - 调试 IK 求解效果
  - 在无 VR 设备的环境中测试

运行方式：
    # 先采集数据
    python examples/run_teleop_with_data_collection.py --output my_session.pkl

    # 再回放
    python examples/run_teleop_replay.py --data my_session.pkl
"""

import argparse
import pickle
import sys
import os
import numpy as np

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk import TeleopController, XRPoseProvider


class FileReplayProvider(XRPoseProvider):
    """从 .pkl 文件回放历史 VR 数据。

    文件格式与 run_teleop_with_data_collection.py 采集的格式一致。
    """

    def __init__(self, pkl_path: str, loop: bool = False):
        """初始化回放数据源。

        Args:
            pkl_path: .pkl 数据文件路径
            loop:     是否循环回放（到末尾后重头开始）
        """
        with open(pkl_path, "rb") as f:
            self.frames = pickle.load(f)

        self.loop = loop
        self._idx = 0
        self._total = len(self.frames)

        print(f"[ReplayProvider] 加载 {self._total} 帧数据，时长约 {self._total/200:.1f}s")

    def get_pose(self, device_name: str) -> np.ndarray:
        """返回指定设备在当前帧的姿态。"""
        frame = self._current_frame()
        key = device_name + "_pose" if device_name + "_pose" in frame else None

        if key is None:
            # 回放文件中没有该设备数据，返回中性位姿
            return np.array([0.0, 0.0, 0.5, 0.0, 0.0, 0.0, 1.0])

        pose = frame[key]
        self._advance()
        return np.array(pose)

    def get_analog_value(self, key_name: str) -> float:
        """返回按键值（回放时扳机始终视为激活）。"""
        if "grip" in key_name:
            return 1.0  # 始终激活
        if "trigger" in key_name:
            frame = self._current_frame()
            if key_name == "left_trigger":
                return float(frame.get("left_grip", 0.0))
            elif key_name == "right_trigger":
                return float(frame.get("right_grip", 0.0))
        return 0.0

    def get_button_state(self, button_name: str) -> bool:
        """回放时所有按钮均视为未按下。"""
        return False

    def get_timestamp_ns(self) -> int:
        """返回回放帧的时间戳。"""
        frame = self._current_frame()
        return int(frame.get("timestamp_ns", 0))

    def _current_frame(self) -> dict:
        """获取当前帧数据（不推进索引）。"""
        idx = min(self._idx, self._total - 1)
        return self.frames[idx]

    def _advance(self) -> None:
        """推进到下一帧。"""
        self._idx += 1
        if self._idx >= self._total:
            if self.loop:
                self._idx = 0
                print("[ReplayProvider] 回放完毕，重新循环")
            else:
                self._idx = self._total - 1


def main():
    parser = argparse.ArgumentParser(description="VR 数据回放示例")
    parser.add_argument(
        "--data",
        required=True,
        help=".pkl 数据文件路径",
    )
    parser.add_argument("--config", default=None, help="YAML 配置文件路径")
    parser.add_argument("--loop", action="store_true", help="循环回放")
    args = parser.parse_args()

    if not os.path.exists(args.data):
        print(f"错误：数据文件不存在: {args.data}")
        sys.exit(1)

    print("=" * 55)
    print("  xarm_teleop SDK — 数据回放示例")
    print(f"  数据文件: {args.data}")
    print(f"  循环模式: {'开启' if args.loop else '关闭'}")
    print("  按 Ctrl+C 停止")
    print("=" * 55)

    replay = FileReplayProvider(pkl_path=args.data, loop=args.loop)

    controller = TeleopController(
        config_path=args.config,
        xr_provider=replay,   # 注入回放数据源
    )
    controller.start()

    try:
        controller.wait()
    except KeyboardInterrupt:
        controller.stop()
        controller.wait(timeout=5.0)

    print("回放结束。")


if __name__ == "__main__":
    main()
