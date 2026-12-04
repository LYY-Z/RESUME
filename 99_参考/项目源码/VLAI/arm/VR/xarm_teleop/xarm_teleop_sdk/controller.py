"""
遥操作控制器 SDK 接口。

TeleopController 封装了完整的遥操作控制循环：
  1. 从 VR 设备获取手柄姿态
  2. 计算末端执行器目标位姿（坐标变换 + 参考系管理）
  3. 调用 IK 求解器得到关节角
  4. 通过 ROS2 Topic 发布关节角到硬件节点

核心控制逻辑在 _core/xarm_teleop_core.so 中（Cython 编译保护），
此文件为公开接口层，负责初始化、配置加载和扩展点注入。
"""

import os
import sys
import threading
import time
from typing import Any, Callable, Dict, List, Optional
import numpy as np

from .config import load_config, get_default_teleop_config, validate_teleop_config
from .ik_base import IKSolverBase, IKResult
from .xr_base import XRPoseProvider


class TeleopController:
    """遥操作控制器 SDK 接口。

    核心控制循环在内部实现（受保护），用户可通过以下方式定制：
      1. 传入自定义 IKSolverBase 实现（替换 IK 求解算法）
      2. 传入自定义 XRPoseProvider 实现（替换 VR 数据源）
      3. 注册 set_step_callback 回调（用于数据采集）
      4. 通过 YAML 配置文件调整全部参数

    快速开始示例：
        from xarm_teleop_sdk import TeleopController

        ctrl = TeleopController(config_path="config/teleop_config.yaml")
        ctrl.start()
        try:
            ctrl.wait()
        except KeyboardInterrupt:
            ctrl.stop()
            ctrl.wait()
    """

    def __init__(
        self,
        config_path: Optional[str] = None,
        ik_solver: Optional[IKSolverBase] = None,
        xr_provider: Optional[XRPoseProvider] = None,
    ):
        """初始化遥操作控制器。

        Args:
            config_path:  YAML 配置文件路径。
                          None 时自动使用默认配置（config/teleop_config.yaml）。
            ik_solver:    IK 求解器实现。
                          None 时使用内置 XarmIKSolverImpl（Cython 编译）。
            xr_provider:  VR 数据源实现。
                          None 时使用内置 XrClientImpl（xrobotoolkit_sdk）。

        Raises:
            FileNotFoundError: 配置文件不存在时
            ValueError:        配置文件格式错误或缺少必要字段时
            RuntimeError:      核心模块（.so）加载失败时
        """
        if config_path is None:
            config_path = get_default_teleop_config()

        self._config_path = os.path.abspath(config_path)
        self._config = load_config(self._config_path)
        validate_teleop_config(self._config)

        self._ik_solver = ik_solver
        self._xr_provider = xr_provider

        self._step_callback: Optional[Callable[[Dict[str, Any]], None]] = None
        self._joint_publish_callback: Optional[Callable[[List[float]], None]] = None

        self._stop_event = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._running = False

        # 延迟初始化核心模块（在 start() 时完成）
        self._core = None

    # ------------------------------------------------------------------
    # 生命周期接口
    # ------------------------------------------------------------------

    def start(self) -> None:
        """启动控制循环（非阻塞，后台线程运行）。

        调用后立即返回，控制循环在独立线程中运行。
        可通过 is_running() 查询状态，wait() 等待结束。

        Raises:
            RuntimeError: 控制器已在运行时重复调用
        """
        if self._running:
            raise RuntimeError("控制器已在运行中，请先调用 stop() 再重新启动。")

        self._stop_event.clear()
        self._running = True
        self._thread = threading.Thread(
            target=self._run_loop,
            name="TeleopControllerLoop",
            daemon=True,
        )
        self._thread.start()

    def stop(self) -> None:
        """请求停止控制循环（非阻塞）。

        发送停止信号后立即返回，不等待控制循环真正结束。
        如需等待完全停止，请调用 wait()。
        """
        self._stop_event.set()

    def wait(self, timeout: Optional[float] = None) -> bool:
        """阻塞等待控制循环完全停止。

        Args:
            timeout: 最大等待时间（秒）。None 表示无限等待。

        Returns:
            True 表示正常结束，False 表示等待超时。
        """
        if self._thread is None:
            return True
        self._thread.join(timeout=timeout)
        return not self._thread.is_alive()

    def is_running(self) -> bool:
        """查询控制循环是否正在运行。

        Returns:
            True 表示运行中，False 表示已停止或未启动。
        """
        return self._running and (
            self._thread is not None and self._thread.is_alive()
        )

    # ------------------------------------------------------------------
    # 扩展点接口
    # ------------------------------------------------------------------

    def set_step_callback(self, cb: Callable[[Dict[str, Any]], None]) -> None:
        """注册每步控制回调（用于数据采集、状态监控）。

        回调在控制循环每步执行后被调用（约每 5ms 一次）。
        回调内应尽量避免耗时操作，以免影响控制频率。

        Args:
            cb: 回调函数，签名为 cb(state: dict)。
                state 字典包含以下键：
                  "timestamp_ns"       : int, 当前时间戳（纳秒）
                  "joint_q"            : np.ndarray, 当前关节角（弧度）
                  "left_target_pos"    : np.ndarray, 左臂目标位置（米）
                  "left_target_quat"   : np.ndarray, 左臂目标四元数（wxyz）
                  "right_target_pos"   : np.ndarray, 右臂目标位置（米）
                  "right_target_quat"  : np.ndarray, 右臂目标四元数（wxyz）
                  "left_grip_trigger"  : float, 左手扳机值 [0,1]
                  "right_grip_trigger" : float, 右手扳机值 [0,1]
        """
        self._step_callback = cb

    def set_joint_publish_callback(
        self, cb: Callable[[List[float]], None]
    ) -> None:
        """注册关节角发布回调（可替代 ROS2 Topic）。

        设置此回调后，内置的 ROS2 Topic 发布将被替换为用户回调。
        适用于不使用 ROS2 的场景（如直接接入自定义通信协议）。

        Args:
            cb: 回调函数，签名为 cb(joints: list)。
                joints 为 18 维浮点列表（左臂9维 + 右臂9维，单位弧度）。
        """
        self._joint_publish_callback = cb

    # ------------------------------------------------------------------
    # 内部实现
    # ------------------------------------------------------------------

    def _run_loop(self) -> None:
        """控制循环主函数（在后台线程中运行）。"""
        try:
            self._init_core()
            self._core_loop()
        except Exception as e:
            import traceback
            print(f"[TeleopController] 控制循环异常退出: {e}")
            traceback.print_exc()
        finally:
            self._running = False
            self._cleanup_core()

    def _init_core(self) -> None:
        """初始化核心模块（优先加载 Cython .so，回退到纯 Python 实现）。"""
        # 尝试加载 Cython 编译的核心模块
        try:
            from ._core import xarm_teleop_core as _core_mod
            self._core = _core_mod.TeleopCoreImpl(
                config=self._config,
                ik_solver=self._ik_solver,
                xr_provider=self._xr_provider,
            )
            print("[TeleopController] 已加载 Cython 核心模块（受保护版本）")
            return
        except ImportError:
            pass

        # 回退到纯 Python 实现（开发/调试用）
        self._init_python_fallback()

    def _init_python_fallback(self) -> None:
        """纯 Python 回退实现（未编译 Cython 时使用）。"""
        import os
        import sys

        # 将 scripts 目录加入路径，以便导入原始脚本
        scripts_sim = os.path.join(
            os.path.dirname(__file__), "..", "scripts", "simulation"
        )
        scripts_sim = os.path.abspath(scripts_sim)
        if scripts_sim not in sys.path:
            sys.path.insert(0, scripts_sim)

        parent_dir = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
        if parent_dir not in sys.path:
            sys.path.insert(0, parent_dir)

        from xarm_mujoco_teleop_mit import OpenarmMujocoTeleopController

        robot_cfg = self._config.get("robot", {})
        ik_cfg = self._config.get("ik", {})
        xr_cfg = self._config.get("xr", {})
        ctrl_cfg = self._config.get("control", {})

        xml_path = robot_cfg.get("xml_path", "")
        if not os.path.isabs(xml_path):
            xml_path = os.path.join(
                os.path.dirname(self._config_path), xml_path
            )

        # 构建 manipulator_config（从 YAML 转换为原始格式）
        manipulator_config = {}
        if "left" in ctrl_cfg:
            left = ctrl_cfg["left"]
            manipulator_config["left"] = {
                "pose_source": left.get("pose_source", "left_controller"),
                "control_trigger": left.get("activate_trigger", "left_grip"),
                "link_name": left.get("ee_link", "openarm_left_hand_tcp"),
                "vis_target": "left_target",
                "control_mode": "pose",
            }
            if "gripper" in left:
                gripper = left["gripper"]
                manipulator_config["left"]["gripper_config"] = {
                    "joint_names": ["openarm_left_finger_joint1",
                                    "openarm_left_finger_joint2"],
                    "trigger": gripper.get("trigger", "left_trigger"),
                    "open_pos": gripper.get("open_pos", [0.0, 0.0]),
                    "close_pos": gripper.get("close_pos", [0.044, 0.044]),
                }

        if "right" in ctrl_cfg:
            right = ctrl_cfg["right"]
            manipulator_config["right"] = {
                "pose_source": right.get("pose_source", "right_controller"),
                "control_trigger": right.get("activate_trigger", "right_grip"),
                "link_name": right.get("ee_link", "openarm_right_hand_tcp"),
                "vis_target": "right_target",
                "control_mode": "pose",
            }

        import numpy as np
        qpos_init_cfg = robot_cfg.get("qpos_init", {})
        qpos_init = None
        if qpos_init_cfg:
            left_q = qpos_init_cfg.get("left", [])
            right_q = qpos_init_cfg.get("right", [])
            if left_q and right_q:
                qpos_init = np.array(left_q + right_q, dtype=float)

        self._core = OpenarmMujocoTeleopController(
            xml_path=xml_path,
            manipulator_config=manipulator_config,
            scale_factor=ctrl_cfg.get("left", {}).get("scale_factor", 1.0),
            mj_qpos_init=qpos_init,
            filter_alpha=xr_cfg.get("filter_alpha", 0.3),
        )

        # 注入自定义 XR provider（如果用户提供）
        if self._xr_provider is not None:
            self._core.xr_client = _XRProviderAdapter(self._xr_provider)

        print("[TeleopController] 已加载 Python 回退实现（开发模式）")

    def _core_loop(self) -> None:
        """执行核心控制循环。"""
        if hasattr(self._core, "run"):
            # Cython 核心的运行接口
            self._core.run(
                stop_event=self._stop_event,
                step_callback=self._step_callback,
                joint_publish_callback=self._joint_publish_callback,
            )
        else:
            # Python 回退实现：调用原始脚本的 run_loop
            self._run_python_loop()

    def _run_python_loop(self) -> None:
        """Python 回退实现的控制循环。"""
        from loop_rate_limiters import RateLimiter
        import mujoco
        import mujoco.viewer

        rate = RateLimiter(frequency=200.0, warn=False)
        ctrl = self._core

        with mujoco.viewer.launch_passive(
            ctrl.mj_model, ctrl.mj_data
        ) as viewer:
            while not self._stop_event.is_set() and viewer.is_running():
                ctrl._update_ik()
                ctrl._check_reset_trigger()
                ctrl._publish_control_data()

                # 执行用户回调
                if self._step_callback is not None:
                    import numpy as np
                    state = {
                        "timestamp_ns": time.time_ns(),
                        "joint_q": ctrl.mj_data.qpos.copy(),
                        "left_target_pos": np.zeros(3),
                        "left_target_quat": np.array([1.0, 0.0, 0.0, 0.0]),
                        "right_target_pos": np.zeros(3),
                        "right_target_quat": np.array([1.0, 0.0, 0.0, 0.0]),
                        "left_grip_trigger": 0.0,
                        "right_grip_trigger": 0.0,
                    }
                    try:
                        self._step_callback(state)
                    except Exception:
                        pass

                viewer.sync()
                rate.sleep()

    def _cleanup_core(self) -> None:
        """清理核心模块资源。"""
        if self._core is not None:
            if hasattr(self._core, "cleanup"):
                self._core.cleanup()
            self._core = None


class _XRProviderAdapter:
    """将 XRPoseProvider ABC 适配到原始 XrClient 接口。"""

    def __init__(self, provider: XRPoseProvider):
        self._provider = provider

    def get_pose_by_name(self, name: str) -> np.ndarray:
        pose = self._provider.get_pose(name)
        # 转换格式：[x,y,z,qx,qy,qz,qw] → 保持不变
        return pose

    def get_key_value_by_name(self, name: str) -> float:
        return self._provider.get_analog_value(name)

    def get_button_state_by_name(self, name: str) -> bool:
        return self._provider.get_button_state(name)

    def get_timestamp_ns(self) -> int:
        return self._provider.get_timestamp_ns()
