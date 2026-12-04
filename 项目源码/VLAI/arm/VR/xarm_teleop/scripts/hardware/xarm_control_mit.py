# Copyright 2025 Enactic, Inc.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

import os
import sys
import time
import numpy as np
import rclpy
from rclpy.node import Node
from std_msgs.msg import Float64MultiArray
from enum import Enum

# ── 导入 xarm_can SDK 封装层（C ABI，通过 ctypes 调用 libxarm_can_sdk.so）──
# 兼容 SDK 发布包（xarm_teleop_sdk 已安装）和开发模式（直接运行脚本）
try:
    from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import (
        XArmSDKArm,
        find_sdk_lib,
        MOTOR_TYPE_DM4310,
    )
except ImportError:
    # 开发模式：从脚本目录向上找到 xarm_teleop 包根目录
    _scripts_dir = os.path.dirname(os.path.abspath(__file__))
    _teleop_dir = os.path.abspath(os.path.join(_scripts_dir, "..", ".."))
    if _teleop_dir not in sys.path:
        sys.path.insert(0, _teleop_dir)
    from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import (
        XArmSDKArm,
        find_sdk_lib,
        MOTOR_TYPE_DM4310,
    )

class TeleopState(Enum):
    INIT = 0
    MOVING = 1
    HOLD = 2

class DualXArmController(Node):
    LEFT_SEND_IDS = [0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08]
    LEFT_RECV_IDS = [0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18]
    RIGHT_SEND_IDS = [0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08]
    RIGHT_RECV_IDS = [0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18]

    INIT_LEFT_POSE = [0.1413366903181501, -0.14400701915007197, 0.2534905012588702, 0.8703364614328226, 
                      -0.012397955291065799, 0.12722209506370596, -0.9061951628900591]
    INIT_RIGHT_POSE = [-0.1413366903181501, 0.14400701915007197, -0.2534905012588702, 0.8703364614328226, 
                        0.012397955291065799, 0.12722209506370596, 0.9061951628900591]

    KP = [280.0, 280.0, 240.0, 240.0, 35.0, 35.0, 35.0, 10.0]  # 7关节+1夹爪
    KD = [20.0, 20.0, 10.0, 20.0, 1.2, 1.2, 1.2, 0.2]
    FC = [0.306, 0.306, 0.40, 0.166, 0.050, 0.083, 0.172, 0.0512]  # 库仑摩擦
    FV = [0.063, 0.063, 0.604, 0.813, 0.029, 0.072, 0.084, 0.084]  # 粘滞摩擦
    FO = [0.088, 0.088, 0.008, -0.058, 0.005, 0.009, -0.059, -0.050]  # 零漂补偿

    LEFT_GRIP_OPEN = -0.85
    LEFT_GRIP_CLOSE = 0.0
    RIGHT_GRIP_OPEN = -0.85
    RIGHT_GRIP_CLOSE = 0.0

    def __init__(self, debug=True, sdk_lib_path=None):
        super().__init__('dual_xarm_controller')
        self.get_logger().info("🚀 初始化双臂控制器 (MIT模式 / xarm_can SDK)")

        # ── 定位 SDK 动态库 ──────────────────────────────────────
        if sdk_lib_path is None:
            sdk_lib_path = find_sdk_lib()
        self.get_logger().info(f"使用 SDK 库: {sdk_lib_path}")
        self.get_logger().info(f"xarm_can SDK 版本: {XArmSDKArm.get_sdk_version(sdk_lib_path)}")

        # ── 创建双臂 SDK 句柄 ────────────────────────────────────
        # 保持 left_xarm / right_xarm 属性名，确保 hw_controller.py 兼容
        self.left_xarm  = XArmSDKArm(lib_path=sdk_lib_path, can_if="can0")
        self.right_xarm = XArmSDKArm(lib_path=sdk_lib_path, can_if="can1")

        # ── 初始化电机映射 ────────────────────────────────────────
        arm_motor_types = [MOTOR_TYPE_DM4310] * 7
        self.left_xarm.init_arm_motors(arm_motor_types, self.LEFT_SEND_IDS[:7], self.LEFT_RECV_IDS[:7])
        self.left_xarm.init_gripper_motor(MOTOR_TYPE_DM4310, self.LEFT_SEND_IDS[7], self.LEFT_RECV_IDS[7])
        self.right_xarm.init_arm_motors(arm_motor_types, self.RIGHT_SEND_IDS[:7], self.RIGHT_RECV_IDS[:7])
        self.right_xarm.init_gripper_motor(MOTOR_TYPE_DM4310, self.RIGHT_SEND_IDS[7], self.RIGHT_RECV_IDS[7])

        # ── 使能所有电机（SDK enable_all 同时使能关节+夹爪） ─────
        self.left_xarm.enable_all()
        self.right_xarm.enable_all()
        self.get_logger().info("使能成功，等待 2 秒接收使能响应...")
        for _ in range(20):
            self.left_xarm.recv_all(timeout_us=2000)
            self.right_xarm.recv_all(timeout_us=2000)
            time.sleep(0.1)

        # ── 设置状态回调模式 ──────────────────────────────────────
        self.left_xarm.set_callback_mode_state_all()
        self.right_xarm.set_callback_mode_state_all()
        self.get_logger().info("✅ 左右臂硬件初始化完成 (MIT模式 / SDK)")
        #******滤波部分参数******#
        self.filtered_joints = None
        self.last_ctrl_joints = None
        self.alpha = 0.1 ## 数值越小滤波效果越好但会延迟
        self.joints_eps = 0.001 ##角度变化阈值
        self.digitsnum = 4    ##设置有效数字位数
        
        self.servo_dt = 0.002  
        self.max_step = 0.08  
        
        self.initialization_complete = False
        self.go_to_init_pose()
        self.initialization_complete = True
        self.get_logger().info("✅ 左右臂成功到达初始位置")

        #消息解算得到左臂右臂，夹爪目标值
        self.left_target = None
        self.right_target = None
        self.left_grip_trigger = 0.0 
        self.right_grip_trigger = 0.0 
        
        #ros2消息接收判断
        self.xarm_ctrl_received = False  
        self.gripper_received = False  

        # 控制状态机
        self.state = TeleopState.INIT 
        self.hold_counter = 0 
        self.hold_enter_count = 10
        # ===== 频率统计 =====
        self._loop_count = 0
        self._freq_t0 = time.time()
        self._freq_window = 1.0  # 秒

        self.create_subscription(Float64MultiArray, '/dual_xarm/joints', self.openarm_joints_callback, 10)
        self.create_subscription(Float64MultiArray, '/dual_xarm/gripperpos', self.gripper_position_callback, 10)
        self.create_timer(self.servo_dt, self.servo_loop) 

    def judge_changed(self, last, curr, eps):
        """前后数值变化判断"""
        if last is None:
            return True
        for l, c in zip(last, curr):
            if abs(c - l) > eps:
                return True
        return False

    def ema_filter(self, prev, curr, alpha):
        """ema滤波函数"""
        if prev is None:
            return curr
        return [(1 - alpha) * p + alpha * c for p, c in zip(prev, curr)]

    def quantize(self, data, digits=4):
        """"自定义保留数值小数点位数"""
        return [round(x, digits) for x in data]

    def openarm_joints_callback(self, msg):
        """接收 14 维机械臂关节角度触发值：[left_target, right_target]"""
        if not self.initialization_complete:
            return      ##防止机械臂初始化与VR数据碰撞
        data = list(msg.data)
        self.xarm_ctrl_received = True
        self.left_target = data[0:7]
        self.right_target = data[9:16]

        joints_14 = self.left_target + self.right_target
        joints_q = self.quantize(joints_14, digits=self.digitsnum)
        self.filtered_joints = self.ema_filter(self.filtered_joints, joints_q, self.alpha)
        joints_f = self.quantize(self.filtered_joints, digits=self.digitsnum)

        if self.last_ctrl_joints is None:
            self.state = TeleopState.MOVING
            self.last_ctrl_joints = joints_f
            return
    
        if self.judge_changed(self.last_ctrl_joints, joints_f, self.joints_eps):
            self.state = TeleopState.MOVING
            self.hold_counter = 0
        else:
            self.hold_counter += 1
            if self.hold_counter >= self.hold_enter_count:
                self.state = TeleopState.HOLD

        self.last_ctrl_joints = joints_f
        # print("joints_f",joints_f)
        self.left_target = joints_f[0:7]
        self.right_target = joints_f[7:14]

    
        # self.get_logger().info(f"state: {self.state}")
        # self.get_logger().info(f"MIT Control - Left: {self.left_target}, Right: {self.right_target}")

    def gripper_position_callback(self, msg):
        """接收 2 维夹爪触发值：[left_trigger, right_trigger]"""
        data = list(msg.data)
        self.left_grip_trigger = float(data[0])
        self.right_grip_trigger = float(data[1])
        self.gripper_received = True
        self.get_logger().info(f"Gripper triggers: L={self.left_grip_trigger:.3f}, R={self.right_grip_trigger:.3f}")

    def step_towards(self, curr, target, max_step):
        delta = target - curr
        delta = np.clip(delta, -max_step, max_step)
        return curr + delta

    def trigger_to_gripper_pos(self, trigger, open_pos, close_pos):
        trigger = np.clip(trigger, 0.0, 1.0)
        return open_pos + trigger * (close_pos - open_pos)

    def move_xarm_to_positions_mit(self, xarm: XArmSDKArm, target_positions, current_velocities=None):
        """MIT 模式控制关节 —— 通过 SDK arm_mit_control 接口发送指令。"""
        n = len(target_positions)
        if current_velocities is None:
            current_velocities = [0.0] * n
        xarm.arm_mit_control(
            positions=target_positions,
            velocities=current_velocities,
            kp_list=self.KP[:n],
            kd_list=self.KD[:n],
        )

    def move_gripper_mit(self, xarm: XArmSDKArm, target_pos, gripper_idx=7):
        """MIT 模式控制夹爪 —— 通过 SDK gripper_mit_control 接口发送指令。"""
        xarm.gripper_mit_control(
            pos=target_pos,
            kp=self.KP[gripper_idx],
            kd=self.KD[gripper_idx],
        )

    def get_frequency(self):
        # ===== 频率测量 =====
        self._loop_count += 1
        now = time.time()
        if now - self._freq_t0 >= self._freq_window:
            freq = self._loop_count / (now - self._freq_t0)
            self.get_logger().info(f"🔄 servo_loop freq: {freq:.1f} Hz")
            self._loop_count = 0
            self._freq_t0 = now

    def _refresh_both_arms(self, left: bool = True, right: bool = True) -> bool:
        """
        刷新双臂的 CAN 通信缓冲区并接收最新状态。
        
        Args:
            left:  是否刷新左臂
            right: 是否刷新右臂
            
        Returns:
            bool: 是否全部刷新成功
        """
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
    def servo_loop(self):
        """500Hz 伺服控制循环（ROS2 Timer 回调）。"""

        if self.gripper_received:
            left_grip_pos = self.trigger_to_gripper_pos(
                self.left_grip_trigger, self.LEFT_GRIP_OPEN, self.LEFT_GRIP_CLOSE
            )
            self.move_gripper_mit(self.left_xarm, left_grip_pos)

            right_grip_pos = self.trigger_to_gripper_pos(
                self.right_grip_trigger, self.RIGHT_GRIP_OPEN, self.RIGHT_GRIP_CLOSE
            )
            self.move_gripper_mit(self.right_xarm, right_grip_pos)

        if not self.xarm_ctrl_received or self.left_target is None:
            return
        
        self._refresh_both_arms()

        if self.state == TeleopState.HOLD:
            if self.last_ctrl_joints is None:
                return
            left_target_hold  = self.last_ctrl_joints[0:7]
            right_target_hold = self.last_ctrl_joints[7:14]
            # SDK 接口：直接读取关节速度，不再遍历 motor 对象
            left_vel  = self.left_xarm.get_arm_velocities()
            right_vel = self.right_xarm.get_arm_velocities()
            self.move_xarm_to_positions_mit(self.left_xarm,  left_target_hold,  left_vel)
            self.move_xarm_to_positions_mit(self.right_xarm, right_target_hold, right_vel)
            return

        if self.state == TeleopState.MOVING:
            # SDK 接口：直接读取关节位置 / 速度，不再遍历 motor 对象
            left_curr  = np.array(self.left_xarm.get_arm_positions())
            left_vel   = np.array(self.left_xarm.get_arm_velocities())
            right_curr = np.array(self.right_xarm.get_arm_positions())
            right_vel  = np.array(self.right_xarm.get_arm_velocities())

            left_tgt   = np.array(self.left_target)
            right_tgt  = np.array(self.right_target)
            left_next  = self.step_towards(left_curr,  left_tgt,  self.max_step)
            right_next = self.step_towards(right_curr, right_tgt, self.max_step)

            self.move_xarm_to_positions_mit(self.left_xarm,  left_next.tolist(),  left_vel.tolist())
            self.move_xarm_to_positions_mit(self.right_xarm, right_next.tolist(), right_vel.tolist())

        self.get_frequency()

    def interpolate_both_xarms_mit(self, left_target, right_target, steps=200, dt=0.005):
        """MIT 模式双臂平滑插值运动（通过 SDK 接口读取状态和发送指令）。"""
        # 刷新获取当前状态
        self._refresh_both_arms()
        # SDK 接口：直接读取关节角度列表，不再遍历 motor 对象
        left_current  = np.array(self.left_xarm.get_arm_positions())
        right_current = np.array(self.right_xarm.get_arm_positions())
        left_target = np.array(left_target[:7])
        right_target = np.array(right_target[:7])
        # 执行插值
        for step in range(steps + 1):
            alpha = step / steps
            left_interp = (1 - alpha) * left_current + alpha * left_target
            right_interp = (1 - alpha) * right_current + alpha * right_target
            # MIT控制（插值运动使用0速度前馈）
            self.move_xarm_to_positions_mit(self.left_xarm, left_interp.tolist(), [0.0]*7)
            self.move_xarm_to_positions_mit(self.right_xarm, right_interp.tolist(), [0.0]*7)
            time.sleep(dt)

        print("✅ 双臂MIT插值完成")

    def go_to_init_pose(self):
        """MIT模式初始化：平滑移动到初始位姿 + 夹爪打开"""
        print("MIT模式 - 移动到初始位姿（带摩擦补偿）...")
        
        self.interpolate_both_xarms_mit(
            self.INIT_LEFT_POSE,
            self.INIT_RIGHT_POSE,
            steps=300,  # 更平滑的插值
            dt=0.005
        )
        time.sleep(0.5)  # 等待关节稳定
        self.move_gripper_mit(self.left_xarm, self.LEFT_GRIP_OPEN)
        self.move_gripper_mit(self.right_xarm, self.RIGHT_GRIP_OPEN)
        time.sleep(1.0)  # 等待夹爪到位
        
        print("✅ MIT初始位姿就绪（关节+夹爪）")
    
    def disable_all_motors(self):
        """安全失能所有电机（关节 + 夹爪）。

        SDK enable_all / disable_all 一次调用同时操作关节和夹爪，
        无需像旧版本那样分别调用 get_gripper().disable_all()。
        """
        self.get_logger().info("⚠️ 正在失能所有电机...")
        try:
            # 先接收最后一帧状态，避免 CAN 帧积压
            self.left_xarm.recv_all(timeout_us=1000)
            self.right_xarm.recv_all(timeout_us=1000)
            self.left_xarm.disable_all()   # 一次调用失能左臂关节 + 夹爪
            self.right_xarm.disable_all()  # 一次调用失能右臂关节 + 夹爪
        except Exception as e:
            self.get_logger().error(f"失能电机失败: {e}")
        self.get_logger().info("✅ 所有电机已失能")
    
    def destroy_node(self):
        """节点关闭时：失能电机并销毁 SDK 句柄。"""
        self.get_logger().info("🛑 节点关闭，准备关闭电机")
        self.disable_all_motors()
        # 销毁 SDK 句柄，释放 CAN 连接资源
        try:
            self.left_xarm.destroy()
            self.right_xarm.destroy()
        except Exception as e:
            self.get_logger().error(f"销毁 SDK 句柄失败: {e}")
        super().destroy_node()
        
def main():
    rclpy.init()
    node = DualXArmController(debug=True)
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        node.get_logger().info("ctrl+c detected")
    finally:
        node.disable_all_motors()
        node.destroy_node()
        rclpy.shutdown()

if __name__ == "__main__":
    main()