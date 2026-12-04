# cython: language_level=3
# cython: boundscheck=False
# cython: wraparound=False
# cython: cdivision=True
"""
xarm_hw_core — 真机硬件控制核心模块（Cython 编译保护版本）。

包含 DualXArmControllerImpl 类，封装了完整的双臂 MIT 模式控制逻辑：
  - EMA 双重滤波（防止关节角突变）
  - INIT / MOVING / HOLD 状态机
  - step_towards 安全限幅
  - 500Hz MIT 控制循环（via ROS2 Timer）
  - 双臂平滑回零（插值运动）

硬件通信通过 xarm_can SDK C ABI（libxarm_can_sdk.so）实现，
由 xarm_teleop_sdk.utils.xarm_can_sdk_wrapper.XArmSDKArm 封装。

当 Cython 编译产物不存在时，hw_controller.py 会自动回退到：
    xarm_teleop/scripts/hardware/xarm_control_mit.py

编译方法（在 xarm_teleop/ 目录下执行）：
    python setup_cython.py build_ext --inplace
"""
import os
import sys
import time

import numpy as np
cimport numpy as cnp

import rclpy
from rclpy.node import Node
from std_msgs.msg import Float64MultiArray
from enum import IntEnum

from xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import (
    XArmSDKArm,
    find_sdk_lib,
    MOTOR_TYPE_DM4310,
)


# ---------------------------------------------------------------------------
# 状态机枚举
# ---------------------------------------------------------------------------

class TeleopState(IntEnum):
    INIT   = 0
    MOVING = 1
    HOLD   = 2


# ---------------------------------------------------------------------------
# 主控制节点
# ---------------------------------------------------------------------------

class DualXArmControllerImpl(Node):
    """
    双臂 MIT 模式硬件控制节点（Cython 受保护版本）。

    ROS2 Topic 接口：
      订阅 /dual_xarm/joints     — Float64MultiArray，14 维关节角（左臂7 + 右臂7）
      订阅 /dual_xarm/gripperpos — Float64MultiArray，2 维扳机值 [left, right]

    硬件接口：
      左臂 CAN 总线：can0（可通过 sdk_lib_path 参数更改 .so 路径）
      右臂 CAN 总线：can1
    """

    # ── 电机 CAN 地址映射 ───────────────────────────────────────────
    LEFT_SEND_IDS  = [0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08]
    LEFT_RECV_IDS  = [0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18]
    RIGHT_SEND_IDS = [0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08]
    RIGHT_RECV_IDS = [0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18]

    # ── 初始位姿 ───────────────────────────────────────────────────
    INIT_LEFT_POSE = [
        0.1413366903181501, -0.14400701915007197,  0.2534905012588702,
        0.8703364614328226, -0.012397955291065799,  0.12722209506370596,
       -0.9061951628900591,
    ]
    INIT_RIGHT_POSE = [
       -0.1413366903181501,  0.14400701915007197, -0.2534905012588702,
        0.8703364614328226,  0.012397955291065799,  0.12722209506370596,
        0.9061951628900591,
    ]

    # ── MIT 控制参数（7 关节 + 1 夹爪） ────────────────────────────
    KP: list = [280.0, 280.0, 240.0, 240.0,  35.0,  35.0,  35.0, 10.0]
    KD: list = [ 20.0,  20.0,  10.0,  20.0,   1.2,   1.2,   1.2,  0.2]

    # ── 夹爪行程 ───────────────────────────────────────────────────
    LEFT_GRIP_OPEN   = -0.85
    LEFT_GRIP_CLOSE  =  0.0
    RIGHT_GRIP_OPEN  = -0.85
    RIGHT_GRIP_CLOSE =  0.0

    def __init__(self, debug: bool = True, sdk_lib_path: str = None):
        super().__init__("dual_xarm_hw_core_node")
        self.get_logger().info("🚀 初始化双臂控制器 (MIT模式 / xarm_can SDK / Cython)")

        # ── 定位 SDK 动态库 ──────────────────────────────────────
        if sdk_lib_path is None:
            sdk_lib_path = find_sdk_lib()
        self.get_logger().info(f"使用 SDK 库: {sdk_lib_path}")
        self.get_logger().info(
            f"xarm_can SDK 版本: {XArmSDKArm.get_sdk_version(sdk_lib_path)}"
        )

        # ── 创建双臂 SDK 句柄 ─────────────────────────────────────
        self.left_xarm  = XArmSDKArm(lib_path=sdk_lib_path, can_if="can0")
        self.right_xarm = XArmSDKArm(lib_path=sdk_lib_path, can_if="can1")

        # ── 初始化电机映射 ────────────────────────────────────────
        arm_types = [MOTOR_TYPE_DM4310] * 7
        self.left_xarm.init_arm_motors(
            arm_types, self.LEFT_SEND_IDS[:7], self.LEFT_RECV_IDS[:7]
        )
        self.left_xarm.init_gripper_motor(
            MOTOR_TYPE_DM4310, self.LEFT_SEND_IDS[7], self.LEFT_RECV_IDS[7]
        )
        self.right_xarm.init_arm_motors(
            arm_types, self.RIGHT_SEND_IDS[:7], self.RIGHT_RECV_IDS[:7]
        )
        self.right_xarm.init_gripper_motor(
            MOTOR_TYPE_DM4310, self.RIGHT_SEND_IDS[7], self.RIGHT_RECV_IDS[7]
        )

        # ── 使能所有电机 ──────────────────────────────────────────
        self.left_xarm.enable_all()
        self.right_xarm.enable_all()
        self.get_logger().info("使能成功，等待 2 秒接收使能响应...")
        for _ in range(20):
            self.left_xarm.recv_all(timeout_us=2000)
            self.right_xarm.recv_all(timeout_us=2000)
            time.sleep(0.1)

        # ── 设置状态回调模式 ─────────────────────────────────────
        self.left_xarm.set_callback_mode_state_all()
        self.right_xarm.set_callback_mode_state_all()
        self.get_logger().info("✅ 左右臂硬件初始化完成 (MIT模式 / SDK)")

        # ── 滤波参数 ────────────────────────────────────────────
        self.filtered_joints  = None
        self.last_ctrl_joints = None
        self.alpha:      double = 0.1       # EMA 系数，越小滤波越强但延迟越大
        self.joints_eps: double = 0.001     # 关节角变化阈值（rad）
        self.digitsnum:  int    = 4         # 有效小数位数

        self.servo_dt: double = 0.002       # 500 Hz 控制周期
        self.max_step: double = 0.08        # 每步最大位移（rad）

        # ── 初始化：运动到初始位姿 ────────────────────────────────
        self.initialization_complete: bint = False
        self.go_to_init_pose()
        self.initialization_complete = True
        self.get_logger().info("✅ 左右臂成功到达初始位置")

        # ── ROS2 控制目标 ────────────────────────────────────────
        self.left_target  = None
        self.right_target = None
        self.left_grip_trigger:  double = 0.0
        self.right_grip_trigger: double = 0.0

        # ── 消息接收标志 ─────────────────────────────────────────
        self.xarm_ctrl_received: bint = False
        self.gripper_received:   bint = False

        # ── 状态机 ───────────────────────────────────────────────
        self.state:            TeleopState = TeleopState.INIT
        self.hold_counter:     int         = 0
        self.hold_enter_count: int         = 10

        # ── 频率统计 ─────────────────────────────────────────────
        self._loop_count: int    = 0
        self._freq_t0:    double = time.time()
        self._freq_window: double = 1.0

        # ── ROS2 订阅 + 定时器 ───────────────────────────────────
        self.create_subscription(
            Float64MultiArray, "/dual_xarm/joints",
            self.openarm_joints_callback, 10,
        )
        self.create_subscription(
            Float64MultiArray, "/dual_xarm/gripperpos",
            self.gripper_position_callback, 10,
        )
        self.create_timer(self.servo_dt, self.servo_loop)

    # ------------------------------------------------------------------
    # ROS2 回调
    # ------------------------------------------------------------------

    def openarm_joints_callback(self, msg) -> None:
        """接收 14 维关节角目标：[left_7, *, right_7, *]（索引 0:7 和 9:16）。"""
        if not self.initialization_complete:
            return
        data = list(msg.data)
        self.xarm_ctrl_received = True
        self.left_target  = data[0:7]
        self.right_target = data[9:16]

        joints_14 = self.left_target + self.right_target
        joints_q  = self._quantize(joints_14, self.digitsnum)
        self.filtered_joints = self._ema_filter(self.filtered_joints, joints_q, self.alpha)
        joints_f = self._quantize(self.filtered_joints, self.digitsnum)

        if self.last_ctrl_joints is None:
            self.state           = TeleopState.MOVING
            self.last_ctrl_joints = joints_f
            return

        if self._judge_changed(self.last_ctrl_joints, joints_f, self.joints_eps):
            self.state        = TeleopState.MOVING
            self.hold_counter = 0
        else:
            self.hold_counter += 1
            if self.hold_counter >= self.hold_enter_count:
                self.state = TeleopState.HOLD

        self.last_ctrl_joints = joints_f
        self.left_target  = joints_f[0:7]
        self.right_target = joints_f[7:14]

    def gripper_position_callback(self, msg) -> None:
        """接收 2 维夹爪扳机值：[left_trigger, right_trigger]。"""
        data = list(msg.data)
        self.left_grip_trigger  = float(data[0])
        self.right_grip_trigger = float(data[1])
        self.gripper_received   = True
        self.get_logger().info(
            f"Gripper triggers: L={self.left_grip_trigger:.3f}, "
            f"R={self.right_grip_trigger:.3f}"
        )

    # ------------------------------------------------------------------
    # 伺服控制循环
    # ------------------------------------------------------------------

    def servo_loop(self) -> None:
        """500Hz 伺服控制循环（ROS2 Timer 回调）。"""
        if self.gripper_received:
            left_grip_pos = self._trigger_to_gripper_pos(
                self.left_grip_trigger, self.LEFT_GRIP_OPEN, self.LEFT_GRIP_CLOSE
            )
            self._move_gripper_mit(self.left_xarm, left_grip_pos)

            right_grip_pos = self._trigger_to_gripper_pos(
                self.right_grip_trigger, self.RIGHT_GRIP_OPEN, self.RIGHT_GRIP_CLOSE
            )
            self._move_gripper_mit(self.right_xarm, right_grip_pos)

        if not self.xarm_ctrl_received or self.left_target is None:
            return

        self._refresh_both_arms()

        if self.state == TeleopState.HOLD:
            if self.last_ctrl_joints is None:
                return
            left_hold  = self.last_ctrl_joints[0:7]
            right_hold = self.last_ctrl_joints[7:14]
            left_vel   = self.left_xarm.get_arm_velocities()
            right_vel  = self.right_xarm.get_arm_velocities()
            self._move_arm_mit(self.left_xarm,  left_hold,  left_vel)
            self._move_arm_mit(self.right_xarm, right_hold, right_vel)
            return

        if self.state == TeleopState.MOVING:
            left_curr  = np.array(self.left_xarm.get_arm_positions(),  dtype=np.float64)
            left_vel   = np.array(self.left_xarm.get_arm_velocities(), dtype=np.float64)
            right_curr = np.array(self.right_xarm.get_arm_positions(),  dtype=np.float64)
            right_vel  = np.array(self.right_xarm.get_arm_velocities(), dtype=np.float64)

            left_tgt   = np.array(self.left_target,  dtype=np.float64)
            right_tgt  = np.array(self.right_target, dtype=np.float64)
            left_next  = self._step_towards(left_curr,  left_tgt,  self.max_step)
            right_next = self._step_towards(right_curr, right_tgt, self.max_step)

            self._move_arm_mit(self.left_xarm,  left_next.tolist(),  left_vel.tolist())
            self._move_arm_mit(self.right_xarm, right_next.tolist(), right_vel.tolist())

        self._log_frequency()

    # ------------------------------------------------------------------
    # 公开控制方法
    # ------------------------------------------------------------------

    def go_to_init_pose(self) -> None:
        """MIT 模式初始化：平滑移动到初始位姿 + 夹爪打开。"""
        self.get_logger().info("MIT 模式 - 移动到初始位姿...")
        self._interpolate_both_arms(
            self.INIT_LEFT_POSE, self.INIT_RIGHT_POSE,
            steps=300, dt=0.005,
        )
        time.sleep(0.5)
        self._move_gripper_mit(self.left_xarm,  self.LEFT_GRIP_OPEN)
        self._move_gripper_mit(self.right_xarm, self.RIGHT_GRIP_OPEN)
        time.sleep(1.0)
        self.get_logger().info("✅ MIT 初始位姿就绪（关节 + 夹爪）")

    def disable_all_motors(self) -> None:
        """安全失能所有电机（关节 + 夹爪）。"""
        self.get_logger().info("⚠️ 正在失能所有电机...")
        try:
            self.left_xarm.recv_all(timeout_us=1000)
            self.right_xarm.recv_all(timeout_us=1000)
            self.left_xarm.disable_all()
            self.right_xarm.disable_all()
        except Exception as e:
            self.get_logger().error(f"失能电机失败: {e}")
        self.get_logger().info("✅ 所有电机已失能")

    def destroy_node(self) -> None:
        """节点关闭时：失能电机并销毁 SDK 句柄。"""
        self.get_logger().info("🛑 节点关闭，准备关闭电机")
        self.disable_all_motors()
        try:
            self.left_xarm.destroy()
            self.right_xarm.destroy()
        except Exception as e:
            self.get_logger().error(f"销毁 SDK 句柄失败: {e}")
        super().destroy_node()

    # ------------------------------------------------------------------
    # 内部辅助（MIT 控制）
    # ------------------------------------------------------------------

    cdef void _move_arm_mit(
        self,
        object xarm,
        list target_positions,
        list current_velocities = None,
    ):
        """MIT 模式控制关节（通过 SDK arm_mit_control 接口）。"""
        cdef int n = len(target_positions)
        if current_velocities is None:
            current_velocities = [0.0] * n
        xarm.arm_mit_control(
            positions=target_positions,
            velocities=current_velocities,
            kp_list=self.KP[:n],
            kd_list=self.KD[:n],
        )

    cdef void _move_gripper_mit(
        self,
        object xarm,
        double target_pos,
        int gripper_idx = 7,
    ):
        """MIT 模式控制夹爪（通过 SDK gripper_mit_control 接口）。"""
        xarm.gripper_mit_control(
            pos=target_pos,
            kp=self.KP[gripper_idx],
            kd=self.KD[gripper_idx],
        )

    def _refresh_both_arms(self, bint left=True, bint right=True) -> bool:
        """刷新双臂 CAN 通信缓冲区并接收最新状态。"""
        try:
            if left:
                self.left_xarm.refresh_all()
                self.left_xarm.recv_all()
            if right:
                self.right_xarm.refresh_all()
                self.right_xarm.recv_all()
            return True
        except Exception as e:
            self.get_logger().error(f"刷新机械臂状态失败: {e}")
            return False

    def _interpolate_both_arms(
        self,
        list left_target,
        list right_target,
        int steps = 200,
        double dt = 0.005,
    ) -> None:
        """MIT 模式双臂平滑插值运动。"""
        cdef cnp.ndarray[cnp.float64_t, ndim=1] lc, rc, lt, rt, li, ri
        cdef int step
        cdef double alpha

        self._refresh_both_arms()
        lc = np.array(self.left_xarm.get_arm_positions(),  dtype=np.float64)
        rc = np.array(self.right_xarm.get_arm_positions(), dtype=np.float64)
        lt = np.array(left_target[:7],  dtype=np.float64)
        rt = np.array(right_target[:7], dtype=np.float64)

        for step in range(steps + 1):
            alpha = step / <double>steps
            li = (1.0 - alpha) * lc + alpha * lt
            ri = (1.0 - alpha) * rc + alpha * rt
            self._move_arm_mit(self.left_xarm,  li.tolist(), [0.0] * 7)
            self._move_arm_mit(self.right_xarm, ri.tolist(), [0.0] * 7)
            time.sleep(dt)

    # ------------------------------------------------------------------
    # 内部辅助（滤波 / 限幅）
    # ------------------------------------------------------------------

    @staticmethod
    cdef bint _judge_changed(list last, list curr, double eps):
        cdef int i
        cdef double diff
        for i in range(len(last)):
            diff = curr[i] - last[i]
            if diff > eps or diff < -eps:
                return True
        return False

    @staticmethod
    cdef list _ema_filter(list prev, list curr, double alpha):
        if prev is None:
            return curr
        return [(1.0 - alpha) * p + alpha * c for p, c in zip(prev, curr)]

    @staticmethod
    cdef list _quantize(list data, int digits):
        return [round(x, digits) for x in data]

    @staticmethod
    cdef cnp.ndarray _step_towards(
        cnp.ndarray[cnp.float64_t, ndim=1] curr,
        cnp.ndarray[cnp.float64_t, ndim=1] target,
        double max_step,
    ):
        cdef cnp.ndarray[cnp.float64_t, ndim=1] delta = target - curr
        delta = np.clip(delta, -max_step, max_step)
        return curr + delta

    @staticmethod
    cdef double _trigger_to_gripper_pos(
        double trigger,
        double open_pos,
        double close_pos,
    ):
        if trigger < 0.0:
            trigger = 0.0
        elif trigger > 1.0:
            trigger = 1.0
        return open_pos + trigger * (close_pos - open_pos)

    def _log_frequency(self) -> None:
        """频率统计日志（每秒打印一次）。"""
        cdef double now, freq
        self._loop_count += 1
        now = time.time()
        if now - self._freq_t0 >= self._freq_window:
            freq = self._loop_count / (now - self._freq_t0)
            self.get_logger().info(f"🔄 servo_loop freq: {freq:.1f} Hz")
            self._loop_count = 0
            self._freq_t0    = now
