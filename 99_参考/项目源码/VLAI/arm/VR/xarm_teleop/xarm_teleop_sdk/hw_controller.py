"""
真机双臂控制器 SDK 接口。

HardwareController 封装了真机控制的完整流程：
  - EMA 双重滤波（防止关节角突变）
  - INIT / MOVING / HOLD 状态机
  - step_towards 安全限幅（每步最大位移限制）
  - 500Hz MIT 控制循环（via ROS2 Timer）
  - 双臂平滑回零（插值运动）

此模块与仿真节点通过 ROS2 Topic 解耦：
  /dual_xarm/joints      → 接收 18 维关节角目标
  /dual_xarm/gripperpos  → 接收 2 维夹爪扳机值
"""

import os
from typing import List, Optional
from .config import load_config, get_default_hw_config, validate_hw_config


class HardwareController:
    """真机双臂控制器 SDK 接口。

    用法示例：
        from xarm_teleop_sdk import HardwareController

        ctrl = HardwareController(
            left_can="can0",
            right_can="can1",
            config_path="config/hw_config.yaml",
        )
        # 运行 ROS2 节点（阻塞）
        ctrl.spin()
    """

    def __init__(
        self,
        left_can: str = "can0",
        right_can: str = "can1",
        config_path: Optional[str] = None,
        debug: bool = False,
    ):
        """初始化硬件控制器。

        Args:
            left_can:    左臂 CAN 接口名，如 "can0"
            right_can:   右臂 CAN 接口名，如 "can1"
            config_path: 硬件配置 YAML 路径。None 时使用默认配置。
            debug:       是否启用调试日志（电机状态实时打印）

        Raises:
            FileNotFoundError: 配置文件不存在时
            ValueError:        配置格式错误时
            RuntimeError:      CAN 接口初始化失败时
        """
        if config_path is None:
            config_path = get_default_hw_config()

        self._config_path = os.path.abspath(config_path)
        self._config = load_config(self._config_path)
        validate_hw_config(self._config)

        # 命令行参数覆盖配置文件中的 CAN 接口
        self._config.setdefault("can", {})
        if left_can:
            self._config["can"]["left"] = left_can
        if right_can:
            self._config["can"]["right"] = right_can

        self._debug = debug
        self._node = None

    def go_to_init_pose(self) -> None:
        """阻塞执行插值运动到初始位姿。

        双臂同时从当前位置平滑插值到配置文件中的 init_pose。
        运动过程约需 3-5 秒，期间持续发送 MIT 控制指令。

        Raises:
            RuntimeError: 硬件未初始化时调用
        """
        if self._node is None:
            self._ensure_node()
        self._node.go_to_init_pose()

    def set_joint_target(
        self,
        left_joints: List[float],
        right_joints: List[float],
    ) -> None:
        """更新双臂关节角目标（供 ROS2 回调或外部调用）。

        Args:
            left_joints:  左臂 7 维关节角目标（弧度）
            right_joints: 右臂 7 维关节角目标（弧度）

        注意：此方法不直接驱动电机，目标值在下一次 servo_loop 中生效。
        """
        if self._node is None:
            raise RuntimeError("HardwareController 未初始化，请先调用 spin() 或 go_to_init_pose()。")
        self._node.left_target = list(left_joints)
        self._node.right_target = list(right_joints)
        self._node.xarm_ctrl_received = True

    def set_gripper_trigger(
        self,
        left_trigger: float,
        right_trigger: float,
    ) -> None:
        """更新夹爪扳机值。

        Args:
            left_trigger:  左手扳机值，范围 [0.0, 1.0]，0=张开，1=闭合
            right_trigger: 右手扳机值，范围 [0.0, 1.0]

        注意：实际夹爪位置由 trigger_to_gripper_pos 函数映射。
        """
        if self._node is None:
            raise RuntimeError("HardwareController 未初始化。")
        self._node.left_grip_trigger = float(left_trigger)
        self._node.right_grip_trigger = float(right_trigger)
        self._node.gripper_received = True

    def disable_all(self) -> None:
        """安全失能所有电机。

        失能后电机变为无扭矩状态，机械臂会因重力下垂。
        请在关闭前确认机械臂处于安全位置。
        """
        if self._node is not None:
            try:
                self._node.left_xarm.disable_all()
                self._node.right_xarm.disable_all()
            except Exception as e:
                print(f"[HardwareController] 失能异常: {e}")

    def spin(self) -> None:
        """启动 ROS2 节点并阻塞运行。

        此方法会阻塞当前线程直到节点被外部停止（Ctrl+C）。
        节点启动后会自动：
          1. 定位 libxarm_can_sdk.so（优先使用 hw_config.yaml 中的 can.sdk_lib_path）
          2. 初始化硬件连接（接口: libxarm_can_sdk.so C ABI）
          3. 运动到初始位姿
          4. 订阅 ROS2 控制话题
          5. 以 500Hz 运行 servo_loop
        """
        import rclpy

        sdk_lib_path = self._config.get("can", {}).get("sdk_lib_path") or None
        rclpy.init(args=None)
        self._node = self._create_hw_node(sdk_lib_path)
        try:
            rclpy.spin(self._node)
        except KeyboardInterrupt:
            pass
        finally:
            self.disable_all()
            self._node.destroy_node()
            rclpy.shutdown()

    def _ensure_node(self) -> None:
        """确保 ROS2 节点已初始化（懒加载）。"""
        if self._node is not None:
            return
        import rclpy

        sdk_lib_path = self._config.get("can", {}).get("sdk_lib_path") or None
        if not rclpy.ok():
            rclpy.init(args=None)
        self._node = self._create_hw_node(sdk_lib_path)

    def _create_hw_node(self, sdk_lib_path):
        """创建硬件控制节点（优先加载 Cython _core，回退到纯 Python 实现）。"""
        # 优先尝试 Cython 编译的核心模块（代码保护版本）
        try:
            from ._core import xarm_hw_core as _hw_mod
            print("[HardwareController] 已加载 Cython 核心模块（受保护版本）")
            return _hw_mod.DualXArmControllerImpl(
                debug=self._debug,
                sdk_lib_path=sdk_lib_path,
            )
        except ImportError:
            pass

        # 回退到纯 Python 实现
        import os
        import sys
        scripts_hw = os.path.abspath(
            os.path.join(os.path.dirname(__file__), "..", "scripts", "hardware")
        )
        if scripts_hw not in sys.path:
            sys.path.insert(0, scripts_hw)
        parent_dir = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
        if parent_dir not in sys.path:
            sys.path.insert(0, parent_dir)
        from xarm_control_mit import DualXArmController
        print("[HardwareController] 已加载 Python 回退实现（开发模式）")
        return DualXArmController(
            debug=self._debug,
            sdk_lib_path=sdk_lib_path,
        )
