# cython: language_level=3
# cython: boundscheck=False
# cython: wraparound=False
# cython: cdivision=True
"""
xarm_teleop_core — 仿真遥操作核心模块（Cython 编译保护版本）。

包含 TeleopCoreImpl 类，实现基于 MuJoCo + Mink + XR 的双臂遥操作控制循环。

当 Cython 编译产物不存在时，controller.py 会自动回退到原始 Python 实现：
    xarm_teleop/scripts/simulation/xarm_mujoco_teleop_mit.py

编译方法（在 xarm_teleop/ 目录下执行）：
    python setup_cython.py build_ext --inplace
"""
import os
import sys
import time
import threading

import numpy as np
cimport numpy as cnp

import mujoco
import mink
import rclpy
from rclpy.node import Node
from std_msgs.msg import Float64MultiArray
from scipy.spatial.transform import Rotation as R
from loop_rate_limiters import RateLimiter
import meshcat.transformations as tf

from xrobotoolkit_teleop.utils.geometry import (
    R_HEADSET_TO_WORLD,
    apply_delta_pose,
    quat_diff_as_angle_axis,
)


# ---------------------------------------------------------------------------
# 内部工具类（不对外暴露）
# ---------------------------------------------------------------------------

class _RosPublisher(Node):
    """轻量 ROS2 发布节点（仅负责消息发布，无控制逻辑）。"""

    def __init__(self):
        super().__init__('xarm_teleop_core_pub')
        self.ctrl_pub = self.create_publisher(Float64MultiArray, '/dual_xarm/joints', 10)
        self.gripper_pub = self.create_publisher(
            Float64MultiArray, '/dual_xarm/gripperpos', 10
        )

    def publish_joints(self, joints: list) -> None:
        msg = Float64MultiArray()
        msg.data = joints
        self.ctrl_pub.publish(msg)

    def publish_gripper_vals(self, gripper_vals: list) -> None:
        msg = Float64MultiArray()
        msg.data = gripper_vals
        self.gripper_pub.publish(msg)


# ---------------------------------------------------------------------------
# 公开接口类
# ---------------------------------------------------------------------------

class TeleopCoreImpl:
    """
    仿真遥操作核心实现（Cython 受保护版本）。

    封装了完整的双臂仿真遥操作控制逻辑：
      - XR 设备数据读取（通过 XRPoseProvider 接口或内置 XrClient）
      - EMA 姿态滤波
      - Delta 位姿计算与参考系管理
      - Mink IK 求解
      - ROS2 关节角发布
      - MuJoCo 仿真可视化

    与 controller.py 的协同方式：
        core = TeleopCoreImpl(config=..., ik_solver=..., xr_provider=...)
        core.run(stop_event=evt, step_callback=cb, joint_publish_callback=jcb)
    """

    def __init__(self, config: dict, ik_solver=None, xr_provider=None):
        """
        Args:
            config:       已解析的配置字典（来自 teleop_config.yaml）
            ik_solver:    IKSolverBase 实例，None 时使用内置 mink 求解器
            xr_provider:  XRPoseProvider 实例，None 时使用内置 XrClient
        """
        self._config = config
        self._external_ik_solver = ik_solver
        self._xr_provider = xr_provider

        robot_cfg  = config.get("robot",   {})
        xr_cfg     = config.get("xr",      {})
        ctrl_cfg   = config.get("control", {})

        # ── MuJoCo 模型路径 ─────────────────────────────────────────────
        self._xml_path: str = robot_cfg.get("xml_path", "")

        # ── 控制参数 ────────────────────────────────────────────────────
        self._scale_factor: float = float(
            ctrl_cfg.get("left", {}).get("scale_factor", 1.0)
        )
        self._filter_alpha: float = float(xr_cfg.get("filter_alpha", 0.3))

        # ── 操纵器配置（从 YAML ctrl_cfg 构建） ──────────────────────────
        self._manipulator_config = self._build_manipulator_config(ctrl_cfg)

        # ── 初始关节角 ──────────────────────────────────────────────────
        qpos_cfg = robot_cfg.get("qpos_init", {})
        self._qpos_init: cnp.ndarray = None
        if qpos_cfg:
            left_q  = qpos_cfg.get("left",  [])
            right_q = qpos_cfg.get("right", [])
            if left_q and right_q:
                self._qpos_init = np.array(left_q + right_q, dtype=np.float64)

        # ── 运行时状态（在 run() 内初始化） ────────────────────────────
        self._mj_model  = None
        self._mj_data   = None
        self._ros_node  = None
        self._xr_client = None
        self._mink_cfg  = None

    # ------------------------------------------------------------------
    # 公开接口
    # ------------------------------------------------------------------

    def run(
        self,
        stop_event,
        step_callback=None,
        joint_publish_callback=None,
    ) -> None:
        """
        启动控制循环（阻塞，直到 stop_event 被触发或用户关闭 MuJoCo 窗口）。

        Args:
            stop_event:              threading.Event，触发后循环退出
            step_callback:           每步回调 cb(state: dict)，可为 None
            joint_publish_callback:  关节发布回调 cb(joints: list)，可为 None
        """
        self._setup()
        rate = RateLimiter(frequency=200.0, warn=False)

        import mujoco.viewer as _mjv
        with _mjv.launch_passive(self._mj_model, self._mj_data) as viewer:
            while not stop_event.is_set() and viewer.is_running():
                # 1. 计算 IK 目标
                targets = self._compute_ik_targets()

                # 2. 求解逆运动学并更新控制信号
                self._solve_and_apply_ik(targets)

                # 3. 更新 Mocap 可视化
                self._update_mocap_visuals(targets)

                # 4. MuJoCo 物理步进
                mujoco.mj_step(self._mj_model, self._mj_data)

                # 5. 发布 / 回调
                self._publish_or_callback(
                    joint_publish_callback=joint_publish_callback,
                    step_callback=step_callback,
                )

                # 6. 检测复位按键
                self._check_reset_trigger()

                # 7. 同步 MuJoCo 视图
                viewer.sync()
                rate.sleep()

        self._cleanup()

    # ------------------------------------------------------------------
    # 内部初始化
    # ------------------------------------------------------------------

    def _setup(self) -> None:
        """延迟初始化：加载 MuJoCo 模型、mink、ROS2、XR 客户端。"""
        # ── 模型 ─────────────────────────────────────────────────────
        self._mj_model = mujoco.MjModel.from_xml_path(self._xml_path)
        self._mj_data  = mujoco.MjData(self._mj_model)
        self._mj_model.opt.gravity[:] = [0.0, 0.0, 0.0]

        if self._qpos_init is not None:
            self._mj_data.qpos[:] = self._qpos_init
            self._mj_data.ctrl[:] = self._qpos_init
        mujoco.mj_forward(self._mj_model, self._mj_data)

        # ── Mocap 目标索引 ─────────────────────────────────────────
        self._target_mocap_idx = {}
        for name, cfg in self._manipulator_config.items():
            vis = cfg.get("vis_target")
            if vis is None:
                self._target_mocap_idx[name] = -1
                continue
            body_id = mujoco.mj_name2id(
                self._mj_model, mujoco.mjtObj.mjOBJ_BODY, vis
            )
            if body_id == -1 or self._mj_model.body_mocapid[body_id] == -1:
                self._target_mocap_idx[name] = -1
            else:
                self._target_mocap_idx[name] = self._mj_model.body_mocapid[body_id]

        # ── mink 配置 ─────────────────────────────────────────────
        self._mink_cfg = mink.Configuration(self._mj_model)
        self._left_ee_task = mink.FrameTask(
            frame_name="openarm_left_hand_tcp",
            frame_type="body",
            position_cost=1.0,
            orientation_cost=0.5,
            lm_damping=0.05,
        )
        self._right_ee_task = mink.FrameTask(
            frame_name="openarm_right_hand_tcp",
            frame_type="body",
            position_cost=1.0,
            orientation_cost=0.5,
            lm_damping=0.05,
        )
        self._posture_task = mink.PostureTask(model=self._mj_model, cost=0.01)
        self._solver = "osqp"

        # ── ROS2 ────────────────────────────────────────────────────
        if not rclpy.ok():
            rclpy.init(args=None)
        self._ros_node = _RosPublisher()

        # ── XR 客户端 ───────────────────────────────────────────────
        if self._xr_provider is not None:
            self._xr_client = self._xr_provider  # 用户注入的接口
        else:
            from xrobotoolkit_teleop.common.xr_client import XrClient
            self._xr_client = XrClient()

        # ── XR 状态 ─────────────────────────────────────────────────
        self._ref_ee_xyz      = {n: None for n in self._manipulator_config}
        self._ref_ee_quat     = {n: None for n in self._manipulator_config}
        self._ref_ctrl_xyz    = {n: None for n in self._manipulator_config}
        self._ref_ctrl_quat   = {n: None for n in self._manipulator_config}
        self._filtered_state  = {
            k: {"pos": None, "quat": None}
            for k in ("left_controller", "right_controller", "headset")
        }

        # ── 夹爪目标 ────────────────────────────────────────────────
        self._gripper_pos_target = {}
        for name, cfg in self._manipulator_config.items():
            gcfg = cfg.get("gripper_config")
            if gcfg:
                self._gripper_pos_target[name] = dict(
                    zip(gcfg["joint_names"], gcfg["open_pos"])
                )

        # ── 发布缓存 ────────────────────────────────────────────────
        self._last_joints:  cnp.ndarray = None
        self._last_gripper: cnp.ndarray = None
        self._gripper_change_threshold: float = 0.01

        # ── 复位按键状态 ───────────────────────────────────────────
        self._last_a_state:  bint = False
        self._last_reset_t:  double = 0.0
        self._reset_cooldown: double = 0.5

        self._data_lock = threading.Lock()
        self._dt: double = 1.0 / 200.0

    def _cleanup(self) -> None:
        """释放 ROS2 资源。"""
        if self._ros_node is not None:
            try:
                self._ros_node.destroy_node()
            except Exception:
                pass
        if rclpy.ok():
            rclpy.shutdown()

    # ------------------------------------------------------------------
    # 控制核心
    # ------------------------------------------------------------------

    cdef dict _compute_ik_targets(self):
        """计算双臂 IK 目标位姿，返回 {name: (pos, rot_matrix)}。"""
        cdef dict targets = {}
        cdef int body_id
        cdef cnp.ndarray[cnp.float64_t, ndim=1] controller_xyz, controller_quat
        cdef cnp.ndarray[cnp.float64_t, ndim=1] delta_xyz, delta_rot
        cdef double[:] R_hw = self._R_headset_world.ravel()

        mujoco.mj_forward(self._mj_model, self._mj_data)

        for src_name, cfg in self._manipulator_config.items():
            trigger = cfg.get("control_trigger")
            if trigger is None:
                continue
            try:
                val = self._xr_client_get_val(cfg.get("control_trigger", ""))
                is_active: bint = (val is not None and val > 0.9)

                if is_active:
                    if self._ref_ee_xyz[src_name] is None:
                        pos, quat = self._get_link_pose(cfg["link_name"])
                        self._ref_ee_xyz[src_name]  = pos
                        self._ref_ee_quat[src_name] = quat
                        xr_pose = self._xr_client_get_pose(cfg.get("pose_source", ""))
                        if xr_pose is not None and len(xr_pose) >= 7:
                            self._process_xr_pose(xr_pose, src_name)
                        else:
                            self._ref_ctrl_xyz[src_name]  = pos.copy()
                            self._ref_ctrl_quat[src_name] = quat.copy()

                    xr_pose = self._xr_client_get_pose(cfg.get("pose_source", ""))
                    if xr_pose is None:
                        continue

                    d_xyz, d_rot = self._process_xr_pose(xr_pose, src_name)

                    if cfg.get("control_mode", "pose") == "position":
                        tgt_pos = self._ref_ee_xyz[src_name] + d_xyz
                        tgt_rot = R.from_quat(
                            self._ref_ee_quat[src_name][[1, 2, 3, 0]]
                        ).as_matrix()
                    else:
                        tgt_pos, tgt_quat_wxyz = apply_delta_pose(
                            self._ref_ee_xyz[src_name],
                            self._ref_ee_quat[src_name],
                            d_xyz,
                            d_rot,
                        )
                        tgt_rot = R.from_quat(tgt_quat_wxyz[[1, 2, 3, 0]]).as_matrix()

                    targets[src_name] = (tgt_pos, tgt_rot)
                else:
                    if self._ref_ee_xyz[src_name] is not None:
                        self._ref_ee_xyz[src_name]   = None
                        self._ref_ctrl_xyz[src_name]  = None

            except Exception as e:
                continue

        return targets

    cdef void _solve_and_apply_ik(self, dict targets):
        """执行 Mink IK 求解并更新 mj_data.ctrl。"""
        if not targets:
            return
        cdef cnp.ndarray[cnp.float64_t, ndim=1] current_q, vel
        cdef cnp.ndarray[cnp.float64_t, ndim=2] T
        try:
            current_q = self._mj_data.qpos.copy()
            self._mink_cfg.update(current_q)
            self._posture_task.set_target(current_q)
            tasks = [self._posture_task]

            if "left" in targets:
                pos, rot = targets["left"]
                T = np.eye(4, dtype=np.float64)
                T[:3, :3] = rot
                T[:3,  3] = pos
                self._left_ee_task.set_target(mink.SE3.from_matrix(T))
                tasks.append(self._left_ee_task)

            if "right" in targets:
                pos, rot = targets["right"]
                T = np.eye(4, dtype=np.float64)
                T[:3, :3] = rot
                T[:3,  3] = pos
                self._right_ee_task.set_target(mink.SE3.from_matrix(T))
                tasks.append(self._right_ee_task)

            vel = mink.solve_ik(
                self._mink_cfg,
                tasks=tasks,
                dt=self._dt,
                solver=self._solver,
            )
            self._mink_cfg.integrate_inplace(vel, self._dt)
            self._mj_data.ctrl[:] = self._mink_cfg.q
        except Exception as e:
            pass  # 求解失败时保持当前控制信号不变

    cdef void _update_mocap_visuals(self, dict targets):
        """更新 MuJoCo mocap 可视化物体位姿。"""
        cdef int mocap_idx
        cdef cnp.ndarray[cnp.float64_t, ndim=2] T_vis
        for src_name, (target_pos, target_rot) in targets.items():
            mocap_idx = self._target_mocap_idx.get(src_name, -1)
            if mocap_idx == -1:
                continue
            self._mj_data.mocap_pos[mocap_idx] = target_pos
            T_vis = np.eye(4, dtype=np.float64)
            T_vis[:3, :3] = target_rot
            T_vis[:3,  3] = target_pos
            self._mj_data.mocap_quat[mocap_idx] = tf.quaternion_from_matrix(T_vis)

    def _publish_or_callback(self, joint_publish_callback, step_callback) -> None:
        """发布关节角到 ROS2 或用户回调。"""
        cdef cnp.ndarray[cnp.float64_t, ndim=1] xarm_ctrl, gripper_vals
        xarm_ctrl = self._mj_data.ctrl.copy()

        if joint_publish_callback is not None:
            joint_publish_callback(xarm_ctrl.tolist())
        else:
            self._ros_node.publish_joints(xarm_ctrl.tolist())
            rclpy.spin_once(self._ros_node, timeout_sec=0.0)

        self._last_joints = xarm_ctrl

        # 夹爪
        left_trigger  = self._xr_client_get_val("left_trigger")  or 0.0
        right_trigger = self._xr_client_get_val("right_trigger") or 0.0
        gripper_vals  = np.array([left_trigger, right_trigger], dtype=np.float64)

        should_pub: bint = False
        if self._last_gripper is None:
            should_pub = True
        elif np.any(np.abs(gripper_vals - self._last_gripper) > self._gripper_change_threshold):
            should_pub = True

        if should_pub:
            self._ros_node.publish_gripper_vals(gripper_vals.tolist())
            self._last_gripper = gripper_vals.copy()

        if step_callback is not None:
            try:
                step_callback({
                    "timestamp_ns":      int(time.time_ns()),
                    "joint_q":           xarm_ctrl,
                    "left_target_pos":   np.zeros(3),
                    "left_target_quat":  np.array([1.0, 0.0, 0.0, 0.0]),
                    "right_target_pos":  np.zeros(3),
                    "right_target_quat": np.array([1.0, 0.0, 0.0, 0.0]),
                    "left_grip_trigger":  left_trigger,
                    "right_grip_trigger": right_trigger,
                })
            except Exception:
                pass

    def _check_reset_trigger(self) -> None:
        """检测右手 A 键按下，触发平滑复位。"""
        try:
            pressed: bint = self._xr_client_get_button("A")
            if pressed and not self._last_a_state:
                now: double = time.time()
                if now - self._last_reset_t > self._reset_cooldown:
                    self._reset_robot()
                    self._last_reset_t = now
            self._last_a_state = pressed
        except Exception:
            pass

    def _reset_robot(self) -> None:
        """平滑复位双臂到初始位置。"""
        cdef cnp.ndarray[cnp.float64_t, ndim=1] q_start, q_target, q_interp
        cdef int steps, i
        cdef double s, duration = 3.0

        with self._data_lock:
            q_start  = self._mj_data.qpos.copy()
            q_target = (
                self._qpos_init.copy()
                if self._qpos_init is not None
                else q_start.copy()
            )
            steps = max(1, int(duration / self._dt))
            for i in range(steps):
                s = (i + 1) / steps
                s = s * s * (3.0 - 2.0 * s)  # smoothstep
                q_interp = (1.0 - s) * q_start + s * q_target
                self._mj_data.ctrl[:] = q_interp
                mujoco.mj_forward(self._mj_model, self._mj_data)
                self._ros_node.publish_joints(q_interp.tolist())
                time.sleep(self._dt)

        # 强制同步
        self._mj_data.qpos[:] = self._qpos_init if self._qpos_init is not None else q_target
        self._mj_data.ctrl[:] = self._mj_data.qpos
        mujoco.mj_forward(self._mj_model, self._mj_data)

        # 清空 XR 参考系
        for arm in self._ref_ee_xyz:
            self._ref_ee_xyz[arm]   = None
            self._ref_ctrl_xyz[arm] = None
        for dev in self._filtered_state:
            self._filtered_state[dev]["pos"]  = None
            self._filtered_state[dev]["quat"] = None

    # ------------------------------------------------------------------
    # XR 辅助（支持 XRPoseProvider 和原始 XrClient 两种接口）
    # ------------------------------------------------------------------

    cdef object _xr_client_get_pose(self, str name):
        """统一读取 XR 设备位姿，兼容两种接口。"""
        try:
            if hasattr(self._xr_client, "get_pose"):
                return self._xr_client.get_pose(name)
            return self._xr_client.get_pose_by_name(name)
        except Exception:
            return None

    cdef object _xr_client_get_val(self, str name):
        """统一读取模拟量（扳机值等），兼容两种接口。"""
        try:
            if hasattr(self._xr_client, "get_analog_value"):
                return self._xr_client.get_analog_value(name)
            return self._xr_client.get_key_value_by_name(name)
        except Exception:
            return None

    cdef bint _xr_client_get_button(self, str name):
        """统一读取按键状态，兼容两种接口。"""
        try:
            if hasattr(self._xr_client, "get_button_state"):
                return bool(self._xr_client.get_button_state(name))
            return bool(self._xr_client.get_button_state_by_name(name))
        except Exception:
            return False

    # ------------------------------------------------------------------
    # MuJoCo / IK 辅助
    # ------------------------------------------------------------------

    cdef tuple _get_link_pose(self, str link_name):
        """读取 MuJoCo body 位姿 (pos wxyz)。"""
        cdef int body_id = mujoco.mj_name2id(
            self._mj_model, mujoco.mjtObj.mjOBJ_BODY, link_name
        )
        pos  = self._mj_data.xpos[body_id].copy()
        quat = self._mj_data.xquat[body_id].copy()
        return pos, quat

    cdef tuple _process_xr_pose(
        self,
        xr_pose,
        str src_name,
    ):
        """
        处理 XR 姿态数据：坐标变换、EMA 滤波、Delta 计算。
        返回 (delta_xyz, delta_rot_angle_axis)。
        """
        cdef cnp.ndarray[cnp.float64_t, ndim=1] c_xyz, c_quat
        cdef cnp.ndarray[cnp.float64_t, ndim=1] f_pos, f_quat
        cdef double norm

        R_hw = np.array(R_HEADSET_TO_WORLD, dtype=np.float64)
        c_xyz  = R_hw @ np.array([xr_pose[0], xr_pose[1], xr_pose[2]], dtype=np.float64)
        c_quat = np.array([xr_pose[6], xr_pose[3], xr_pose[4], xr_pose[5]], dtype=np.float64)  # wxyz

        R4 = np.eye(4, dtype=np.float64)
        R4[:3, :3] = R_hw
        R_q = tf.quaternion_from_matrix(R4)
        c_quat = tf.quaternion_multiply(
            tf.quaternion_multiply(R_q, c_quat),
            tf.quaternion_conjugate(R_q),
        )

        dev = self._manipulator_config[src_name].get("pose_source", "")
        if dev in self._filtered_state:
            st = self._filtered_state[dev]
            if st["pos"] is None:
                st["pos"]  = c_xyz.copy()
                st["quat"] = c_quat.copy()
            else:
                alpha = self._filter_alpha
                f_pos  = alpha * c_xyz  + (1 - alpha) * st["pos"]
                f_quat = alpha * c_quat + (1 - alpha) * st["quat"]
                norm   = np.linalg.norm(f_quat)
                if norm > 1e-9:
                    f_quat /= norm
                st["pos"]  = f_pos
                st["quat"] = f_quat
                c_xyz  = f_pos
                c_quat = f_quat

        if self._ref_ctrl_xyz[src_name] is None:
            self._ref_ctrl_xyz[src_name]  = c_xyz.copy()
            self._ref_ctrl_quat[src_name] = c_quat.copy()
            return np.zeros(3, dtype=np.float64), np.zeros(3, dtype=np.float64)

        d_xyz = (c_xyz - self._ref_ctrl_xyz[src_name]) * self._scale_factor
        d_rot = quat_diff_as_angle_axis(self._ref_ctrl_quat[src_name], c_quat)
        return d_xyz, d_rot

    # ------------------------------------------------------------------
    # 配置构建
    # ------------------------------------------------------------------

    @staticmethod
    def _build_manipulator_config(ctrl_cfg: dict) -> dict:
        """从 YAML 控制配置构建 manipulator_config 字典。"""
        cfg = {}
        for side in ("left", "right"):
            side_cfg = ctrl_cfg.get(side)
            if side_cfg is None:
                continue
            entry = {
                "pose_source":     side_cfg.get("pose_source",     f"{side}_controller"),
                "control_trigger": side_cfg.get("activate_trigger", f"{side}_grip"),
                "link_name":       side_cfg.get("ee_link",          f"openarm_{side}_hand_tcp"),
                "vis_target":      f"{side}_target",
                "control_mode":    "pose",
            }
            g = side_cfg.get("gripper")
            if g:
                entry["gripper_config"] = {
                    "joint_names": [
                        f"openarm_{side}_finger_joint1",
                        f"openarm_{side}_finger_joint2",
                    ],
                    "trigger":   g.get("trigger",   f"{side}_trigger"),
                    "open_pos":  g.get("open_pos",  [0.0, 0.0]),
                    "close_pos": g.get("close_pos", [0.044, 0.044]),
                }
            cfg[side] = entry
        return cfg

    @property
    def mj_model(self):
        return self._mj_model

    @property
    def mj_data(self):
        return self._mj_data
