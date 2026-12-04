"""
VR 设备数据源抽象接口。

二次开发者可继承 XRPoseProvider 来接入不同数据源：
  - 其他品牌 VR 设备（HTC Vive、Valve Index 等）
  - 数据回放（从 .pkl 文件读取历史记录）
  - 手部追踪系统
  - 模拟/测试用的虚拟数据源
"""

from abc import ABC, abstractmethod
from typing import Optional
import numpy as np


class XRPoseProvider(ABC):
    """VR 设备数据源抽象接口。

    所有方法均为实时调用，应尽量保证低延迟（< 1ms）。

    默认实现 XrClientImpl 使用 xrobotoolkit_sdk，
    当需要接入其他设备时继承此类并实现所有抽象方法。

    示例（数据回放）：
        class ReplayProvider(XRPoseProvider):
            def __init__(self, pkl_path):
                import pickle
                with open(pkl_path, "rb") as f:
                    self.frames = pickle.load(f)
                self._idx = 0

            def get_pose(self, device_name):
                frame = self.frames[min(self._idx, len(self.frames)-1)]
                self._idx += 1
                return frame[device_name + "_pose"]

            def get_analog_value(self, key_name):
                return 1.0  # 回放时始终激活

            def get_button_state(self, button_name):
                return False
    """

    @abstractmethod
    def get_pose(self, device_name: str) -> np.ndarray:
        """返回指定设备的 7D 姿态。

        Args:
            device_name: 设备名称，有效值：
                         "left_controller"、"right_controller"、"headset"

        Returns:
            shape=(7,) 的数组 [x, y, z, qx, qy, qz, qw]，
            坐标单位为米，四元数为标准化格式。

        Raises:
            ValueError: 设备名称无效时
        """
        ...

    @abstractmethod
    def get_analog_value(self, key_name: str) -> float:
        """返回模拟输入值（扳机/握力）。

        Args:
            key_name: 按键名称，有效值：
                      "left_trigger"、"right_trigger"、
                      "left_grip"、"right_grip"

        Returns:
            float，范围 [0.0, 1.0]，0=未按，1=完全按下
        """
        ...

    @abstractmethod
    def get_button_state(self, button_name: str) -> bool:
        """返回数字按钮的按下状态。

        Args:
            button_name: 按钮名称，有效值：
                         "A"、"B"、"X"、"Y"、
                         "left_menu_button"、"right_menu_button"、
                         "left_axis_click"、"right_axis_click"

        Returns:
            bool，True=按下，False=未按
        """
        ...

    def get_timestamp_ns(self) -> int:
        """返回当前时间戳（纳秒）。

        默认实现使用 Python time 模块，
        精确时间戳可以在子类中用硬件 API 覆盖。
        """
        import time
        return time.time_ns()

    def get_joystick(self, controller: str) -> np.ndarray:
        """返回摇杆轴值（可选实现）。

        Args:
            controller: "left" 或 "right"

        Returns:
            shape=(2,) 的数组 [x, y]，范围 [-1.0, 1.0]
        """
        return np.zeros(2)
