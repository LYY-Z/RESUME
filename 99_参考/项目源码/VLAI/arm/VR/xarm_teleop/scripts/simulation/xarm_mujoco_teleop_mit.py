import os
import sys
PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
if PROJECT_ROOT not in sys.path:
    sys.path.insert(0, PROJECT_ROOT)

import numpy as np
import mujoco
import threading
import rclpy
from rclpy.node import Node
from std_msgs.msg import Float64MultiArray
from scipy.spatial.transform import Rotation as R
import mink
from loop_rate_limiters import RateLimiter
import time
import meshcat.transformations as tf

from 项目源码.VLAI.arm.VR.xarm_teleop.xrobotoolkit_teleop.utils.geometry import (
    R_HEADSET_TO_WORLD,
    apply_delta_pose,
    quat_diff_as_angle_axis,
)
from 项目源码.VLAI.arm.VR.xarm_teleop.xrobotoolkit_teleop.common.xr_client import XrClient
from typing import Any, Dict

class DualArmRosPublisher(Node):
    def __init__(self):
        super().__init__('xarm_mujoco_teleop_pub')
        self.ctrl_pub = self.create_publisher(Float64MultiArray, '/dual_xarm/joints', 10)
        self.gripper_pub = self.create_publisher(Float64MultiArray,'/dual_xarm/gripperpos',10)

    def publish_joints(self, joints):
        msg = Float64MultiArray()
        msg.data = joints
        self.ctrl_pub.publish(msg)

    def publish_gripper_vals(self, gripper_vals):
        msg = Float64MultiArray()
        msg.data = gripper_vals
        self.gripper_pub.publish(msg)

class OpenarmMujocoTeleopController():
    def __init__(
        self,
        xml_path: str,
        manipulator_config: Dict[str, Dict[str, Any]],
        R_headset_world=R_HEADSET_TO_WORLD,
        scale_factor=1.0,
        mj_qpos_init=None,
        filter_alpha=0.3,  
    ):
        self.manipulator_config = manipulator_config
        self.R_headset_world = R_headset_world
        self.scale_factor = scale_factor
        self.rate = RateLimiter(frequency=200.0, warn=False)
        self.dt = self.rate.dt
        self.xr_client = XrClient()

        self.filter_alpha = filter_alpha
        self.filtered_controller_state = {
            "left_controller": {"pos": None, "quat": None},
            "right_controller": {"pos": None, "quat": None},
            "headset":{"pos":None,"quat":None}
        }

        self.target_mocap_idx = {name: -1 for name in manipulator_config.keys()}
        self.ref_ee_xyz = {name: None for name in manipulator_config}
        self.ref_ee_quat = {name: None for name in manipulator_config}
        self.ref_controller_xyz = {name: None for name in manipulator_config}
        self.ref_controller_quat = {name: None for name in manipulator_config}

        self.effector_control_mode = {
            name: cfg.get("control_mode", "pose")
            for name, cfg in manipulator_config.items()
        }

        self.gripper_pos_target = {}
        for name, config in manipulator_config.items():
            if "gripper_config" in config:
                gripper = config["gripper_config"]
                self.gripper_pos_target[name] = {
                    joint: pos
                    for joint, pos in zip(
                        gripper["joint_names"],
                        gripper["open_pos"]
                    )
                }
        
        self._stop_event = threading.Event()
        self.xml_path = xml_path
        self.mj_qpos_init = mj_qpos_init
        self.mj_model = None
        self.mj_data = None
        
        # ROS2 初始化
        rclpy.init(args=None)
        self.ros_node = DualArmRosPublisher()
        
        # 机器人模型加载
        self._robot_setup()
        
        # Mink 求解器初始化
        self.configuration = mink.Configuration(self.mj_model)
        self.left_ee_task = mink.FrameTask(
            frame_name="openarm_left_hand_tcp",
            frame_type="body",
            position_cost=1,
            orientation_cost=0.5,
            lm_damping=0.05,
        )
        self.right_ee_task = mink.FrameTask(
            frame_name="openarm_right_hand_tcp",
            frame_type="body",
            position_cost=1,
            orientation_cost=0.5,
            lm_damping=0.05,
        )
        self.posture_task = mink.PostureTask(model=self.mj_model, cost=0.01)
        self.solver = "osqp"

        
        self.last_published_arm_joints = None
        self.last_published_gripper_pos = None
        self.gripper_change_threshold = 0.01 

        # 按键状态监测
        self.last_a_button_state = False
        self.last_reset_time = 0
        self.reset_cooldown = 0.5
        self.teleop_enabled = False
        self.data_lock = threading.Lock()
        
    def _robot_setup(self):
        self.mj_model = mujoco.MjModel.from_xml_path(self.xml_path)
        self.mj_data = mujoco.MjData(self.mj_model)

        self.mj_model.opt.gravity[:] = [0.0, 0.0, 0.0]
        
        # Configure scene lighting
        self.mj_model.vis.headlight.ambient = [0.4, 0.4, 0.4]
        self.mj_model.vis.headlight.diffuse = [0.8, 0.8, 0.8]
        self.mj_model.vis.headlight.specular = [0.6, 0.6, 0.6]
        mujoco.mj_resetData(self.mj_model, self.mj_data)

        if self.mj_qpos_init is None:
            self.mj_qpos_init = np.array([
                0.1413366903181501, -0.14400701915007197, 0.2534905012588702, 0.8703364614328226, 
                -0.012397955291065799, 0.12722209506370596, -0.9061951628900591, 0, 0, # left
                -0.1413366903181501, 0.14400701915007197, -0.2534905012588702, 0.8703364614328226, 
                0.012397955291065799, 0.12722209506370596, 0.9061951628900591, 0, 0  # right
            ])
        self.mj_data.qpos[:] = self.mj_qpos_init
        self.mj_data.ctrl[:] = self.mj_qpos_init
        mujoco.mj_forward(self.mj_model, self.mj_data)
        
        for name, config in self.manipulator_config.items():
            if "vis_target" not in config:
                continue
            vis_target = config["vis_target"]
            mocap_id = mujoco.mj_name2id(self.mj_model, mujoco.mjtObj.mjOBJ_BODY, vis_target)
            if mocap_id == -1 or self.mj_model.body_mocapid[mocap_id] == -1:
                raise ValueError(f"Mocap body '{vis_target}' not found or not configured.")
            self.target_mocap_idx[name] = self.mj_model.body_mocapid[mocap_id]

        self.left_target_id = mujoco.mj_name2id(self.mj_model, mujoco.mjtObj.mjOBJ_BODY, "left_target")
        self.right_target_id = mujoco.mj_name2id(self.mj_model, mujoco.mjtObj.mjOBJ_BODY, "right_target")
        self.left_target_mocpid = self.mj_model.body_mocapid[self.left_target_id]
        self.right_target_mocpid = self.mj_model.body_mocapid[self.right_target_id]
    
    def _get_link_pose(self, link_name):
        body_id = mujoco.mj_name2id(self.mj_model, mujoco.mjtObj.mjOBJ_BODY, link_name)
        pos = self.mj_data.xpos[body_id].copy()
        quat = self.mj_data.xquat[body_id].copy()
        return pos, quat

    def _process_xr_pose(self, xr_pose, src_name):
        """处理 XR 姿态数据（滤波、坐标变换）"""
        controller_xyz = np.array([xr_pose[0], xr_pose[1], xr_pose[2]])
        controller_quat = np.array([xr_pose[6], xr_pose[3], xr_pose[4], xr_pose[5]])  # wxyz

        controller_xyz = self.R_headset_world @ controller_xyz
        R_transform = np.eye(4)
        R_transform[:3, :3] = self.R_headset_world
        R_quat = tf.quaternion_from_matrix(R_transform)
        controller_quat = tf.quaternion_multiply(
            tf.quaternion_multiply(R_quat, controller_quat),
            tf.quaternion_conjugate(R_quat),
        )

        device_name = self.manipulator_config[src_name]["pose_source"]
        
        if device_name in ["left_controller", "right_controller", "headset"]:
            device_key = device_name if device_name in self.filtered_controller_state else "headset"
            if self.filtered_controller_state[device_key]["pos"] is None:
                self.filtered_controller_state[device_key]["pos"] = controller_xyz.copy()
                self.filtered_controller_state[device_key]["quat"] = controller_quat.copy()
            else:
                filtered_pos = (
                    self.filter_alpha * controller_xyz + 
                    (1 - self.filter_alpha) * self.filtered_controller_state[device_key]["pos"]
                )
                filtered_quat = (
                    self.filter_alpha * controller_quat + 
                    (1 - self.filter_alpha) * self.filtered_controller_state[device_key]["quat"]
                )
                filtered_quat = filtered_quat / np.linalg.norm(filtered_quat)
                
                self.filtered_controller_state[device_key]["pos"] = filtered_pos
                self.filtered_controller_state[device_key]["quat"] = filtered_quat
                controller_xyz = filtered_pos
                controller_quat = filtered_quat

        if self.ref_controller_xyz[src_name] is None:
            self.ref_controller_xyz[src_name] = controller_xyz
            self.ref_controller_quat[src_name] = controller_quat
            return np.zeros(3), np.zeros(3)

        delta_xyz = (controller_xyz - self.ref_controller_xyz[src_name]) * self.scale_factor
        delta_rot = quat_diff_as_angle_axis(self.ref_controller_quat[src_name], controller_quat)
        return delta_xyz, delta_rot

    # =========================================================
    # 核心功能封装 (Refactored Core Functions)
    # =========================================================

    def _compute_ik_targets(self):
        """
        计算双臂的目标位姿。
        负责：XR 数据读取、触发判断、参考系管理、Delta 计算。
        返回：dict { "left": (pos, rot_matrix), "right": (pos, rot_matrix) }
        """
        targets = {}
        mujoco.mj_forward(self.mj_model, self.mj_data)

        for src_name, config in self.manipulator_config.items():
            if "control_trigger" not in config:
                continue
            
            try:
                xr_grip_val = self.xr_client.get_key_value_by_name(config["control_trigger"])
                is_active = xr_grip_val is not None and xr_grip_val > 0.9

                if is_active:
                    # 1. 初始化参考系 (首次按下时)
                    if self.ref_ee_xyz[src_name] is None:
                        print(f"{src_name} activated")
                        self.ref_ee_xyz[src_name], self.ref_ee_quat[src_name] = self._get_link_pose(config["link_name"])
                        
                        xr_pose = self.xr_client.get_pose_by_name(config["pose_source"])
                        if xr_pose and len(xr_pose) >= 7:
                            # 处理初始控制器姿态逻辑 (简化版，复用 _process_xr_pose 的逻辑)
                            # 注意：这里为了逻辑清晰，直接调用 _process_xr_pose 获取 delta 为 0 的状态
                            self._process_xr_pose(xr_pose, src_name) 
                        else:
                            self.ref_controller_xyz[src_name] = self.ref_ee_xyz[src_name]
                            self.ref_controller_quat[src_name] = self.ref_ee_quat[src_name]

                    # 2. 获取当前姿态并计算目标
                    xr_pose = self.xr_client.get_pose_by_name(config["pose_source"])
                    if xr_pose is None:
                        continue
                    
                    delta_xyz, delta_rot = self._process_xr_pose(xr_pose, src_name)

                    if self.effector_control_mode[src_name] == "position":
                        target_pos = self.ref_ee_xyz[src_name] + delta_xyz
                        target_rot_matrix = R.from_quat(self.ref_ee_quat[[1,2,3,0]]).as_matrix()
                    else:
                        target_pos, target_quat_wxyz = apply_delta_pose(
                            self.ref_ee_xyz[src_name],
                            self.ref_ee_quat[src_name],
                            delta_xyz,
                            delta_rot,
                        )
                        # 转换为旋转矩阵
                        target_rot_matrix = R.from_quat(target_quat_wxyz[[1,2,3,0]]).as_matrix()

                    targets[src_name] = (target_pos, target_rot_matrix)

                else:
                    # 非激活状态，清除参考
                    if self.ref_ee_xyz[src_name] is not None:
                        print(f"{src_name} deactivated")
                        self.ref_ee_xyz[src_name] = None
                        self.ref_controller_xyz[src_name] = None

            except Exception as e:
                print(f"Error computing target for {src_name}: {e}")
                continue
        
        return targets

    def _solve_and_apply_ik(self, targets):
        """
        执行 Mink IK 求解并更新 MuJoCo 控制信号。
        负责：配置 Mink 任务、求解、更新 self.mj_data.ctrl
        """
        if not targets:
            return

        try:
            current_q = self.mj_data.qpos.copy()
            self.configuration.update(current_q)
            self.posture_task.set_target(current_q)

            tasks = [self.posture_task]
            
            # 配置左臂任务
            if "left" in targets:
                pos, rot = targets["left"]
                T_left = np.eye(4)
                T_left[:3, :3] = rot
                T_left[:3, 3] = pos
                self.left_ee_task.set_target(mink.SE3.from_matrix(T_left))
                tasks.append(self.left_ee_task)
            
            # 配置右臂任务
            if "right" in targets:
                pos, rot = targets["right"]
                T_right = np.eye(4)
                T_right[:3, :3] = rot
                T_right[:3, 3] = pos
                self.right_ee_task.set_target(mink.SE3.from_matrix(T_right))
                tasks.append(self.right_ee_task)

            # 求解
            vel = mink.solve_ik(
                self.configuration,
                tasks=tasks,
                dt=self.dt,
                solver=self.solver,
            )
            self.configuration.integrate_inplace(vel, self.dt)
            
            # 应用结果
            self.mj_data.ctrl[:] = self.configuration.q
            
        except Exception as e:
            print(f"[Mink IK Solver] Failed: {e}")

    def _update_mocap_visuals(self, targets):
        """
        更新 MuJoCo 中的 Mocap 可视化物体。
        """
        for src_name, (target_pos, target_rot) in targets.items():
            mocap_idx = self.target_mocap_idx.get(src_name, -1)
            if mocap_idx != -1:
                self.mj_data.mocap_pos[mocap_idx] = target_pos
                # 构建变换矩阵用于转换四元数
                T_vis = np.eye(4)
                T_vis[:3, :3] = target_rot
                T_vis[:3, 3] = target_pos
                quat_wxyz = tf.quaternion_from_matrix(T_vis)
                self.mj_data.mocap_quat[mocap_idx] = quat_wxyz

    def _check_reset_trigger(self):
        """
        检测复位按键逻辑。
        """
        try:
            # 检测右手 A 键
            right_a_pressed = self.xr_client.get_button_state_by_name("A")
            
            # 上升沿检测 + 冷却时间
            if right_a_pressed and not self.last_a_button_state:
                current_time = time.time()
                if current_time - self.last_reset_time > self.reset_cooldown:
                    self.reset_robot()
                    print("🎮 检测到右手 A 键按下，执行复位")
                    self.last_reset_time = current_time
            
            self.last_a_button_state = right_a_pressed
        except Exception as e:
            if "Invalid name" not in str(e):
                print(f"⚠️ A 键检测异常：{e}")

    def _publish_control_data(self):
        """
        发布控制数据到 ROS2 并同步 MuJoCo 状态。
        """
        # 1. 获取当前控制信号
        xarm_ctrl = self.mj_data.ctrl.copy()
        
        # 2. 发布关节
        self.ros_node.publish_joints(xarm_ctrl.tolist())
        self.last_published_arm_joints = xarm_ctrl.copy()
        
        # 3. 处理夹爪
        left_trigger = self.xr_client.get_key_value_by_name("left_trigger")
        right_trigger = self.xr_client.get_key_value_by_name("right_trigger")
        gripper_vals = np.array([left_trigger or 0.0, right_trigger or 0.0])

        gripper_should_publish = False
        if self.last_published_gripper_pos is None:
            gripper_should_publish = True
        elif np.any(np.abs(gripper_vals - self.last_published_gripper_pos) > self.gripper_change_threshold):
            gripper_should_publish = True

        if gripper_should_publish:
            self.ros_node.publish_gripper_vals(gripper_vals.tolist())
            self.last_published_gripper_pos = gripper_vals.copy()
            
        # 4. ROS Spin
        rclpy.spin_once(self.ros_node, timeout_sec=0.0)

    def _update_ik(self):
        """
        协调器：按顺序调用计算、求解、可视化更新。
        """
        with self.data_lock:
            # 1. 计算目标位姿
            targets = self._compute_ik_targets()
            
            # 2. 求解逆运动学
            self._solve_and_apply_ik(targets)
            
            # 3. 更新可视化
            self._update_mocap_visuals(targets)
            
            # 4. MuJoCo 物理步进
            mujoco.mj_step(self.mj_model, self.mj_data)

    def smoothstep(self,x):
        return x * x * (3.0 - 2.0 * x)

    def smooth_joint_reset(self, duration=3.0):
        print(f"🟢 开始平滑复位，时长 {duration:.2f}s")
        with self.data_lock:
            q_start = self.mj_data.qpos.copy()
            q_target = self.mj_qpos_init.copy()
            dt = self.dt
            steps = max(1, int(duration / dt))

            for i in range(steps):
                s = (i + 1) / steps
                s = self.smoothstep(s)
                q_interp = (1.0 - s) * q_start + s * q_target

                self.mj_data.ctrl[:] = q_interp
                mujoco.mj_forward(self.mj_model, self.mj_data)
                self.ros_node.publish_joints(q_interp.tolist())
                self.last_published_arm_joints = q_interp.copy()
                time.sleep(dt)
        print("✅ 平滑复位完成")

    def reset_robot(self):
        """安全复位机械臂到初始位置"""
        print("\n" + "=" * 50)
        print("🔄 执行【平滑】机器人复位")
        print("=" * 50)

        self.teleop_enabled = False
        
        # 清空 IK / XR 参考
        for arm in ["left", "right"]:
            self.ref_ee_xyz[arm] = None
            self.ref_ee_quat[arm] = None
            self.ref_controller_xyz[arm] = None
            self.ref_controller_quat[arm] = None

        # 清空滤波器状态
        for device in ["left_controller", "right_controller", "headset"]:
            self.filtered_controller_state[device]["pos"] = None
            self.filtered_controller_state[device]["quat"] = None

        self.smooth_joint_reset(duration=3.0)

        # 强制同步 MuJoCo 状态
        self.mj_data.qpos[:] = self.mj_qpos_init
        self.mj_data.ctrl[:] = self.mj_qpos_init
        mujoco.mj_forward(self.mj_model, self.mj_data)

        # 同步 mocap
        for arm in ["left", "right"]:
            if arm in self.manipulator_config:
                link_name = self.manipulator_config[arm]["link_name"]
                pos, quat = self._get_link_pose(link_name)
                mocap_idx = self.target_mocap_idx.get(arm, -1)
                if mocap_idx != -1:
                    self.mj_data.mocap_pos[mocap_idx] = pos
                    self.mj_data.mocap_quat[mocap_idx] = quat

        # 打开夹爪
        gripper_vals = [0.0, 0.0]
        self.ros_node.publish_gripper_vals(gripper_vals)
        self.last_published_gripper_pos = np.array(gripper_vals)

        self.teleop_enabled = True
        print("✅ 机器人已【无冲击】复位完成")
        print("=" * 50 + "\n")

    def run_dual_threaded(self):
        print("🚀 Control loop started")
        try:
            while not self._stop_event.is_set():
                loop_start = time.time()
                self._check_reset_trigger()
                self._update_ik()
                self._publish_control_data()
                if hasattr(self, "rate"):
                    self.rate.sleep()
                else:
                    dt = time.time() - loop_start
                    if dt < 0.005:
                        time.sleep(0.005 - dt)

        except KeyboardInterrupt:
            print("\n🛑 Teleoperation stopped by user")
        finally:
            print("🔄 Stopping threads...")
            self._stop_event.set()
            print("✅ Dual-threaded MuJoCo stopped")

if __name__ == "__main__":
    manipulator_config = {
        "left": {
            "pose_source": "left_controller",
            "control_trigger": "left_grip",
            "link_name": "openarm_left_hand_tcp",
            "vis_target": "left_target",
            "control_mode": "pose",
            "gripper_config": {
                "type": "parallel",
                "gripper_trigger": "left_trigger",
                "joint_names": ["openarm_left_finger_joint1", "openarm_left_finger_joint2"],
                "open_pos": [0.0, 0.0],
                "close_pos": [0.044, 0.044]
            }
        },
        "right": {
            "pose_source": "right_controller",
            "control_trigger": "right_grip",
            "link_name": "openarm_right_hand_tcp",
            "vis_target": "right_target",
            "control_mode": "pose",
            "gripper_config": {
                "type": "parallel",
                "gripper_trigger": "right_trigger",
                "joint_names": ["openarm_right_finger_joint1", "openarm_right_finger_joint2"],
                "open_pos": [0.0, 0.0],
                "close_pos": [0.044, 0.044]
            }
        }
    }
    # 注意：原代码中 head 配置没有 control_trigger，在 _compute_ik_targets 中会被跳过，符合预期
    # manipulator_config["head"] = {
    #     "pose_source": "headset",
    #     "vis_target": "headset",
    # }
    xml_path = os.path.join(PROJECT_ROOT, "openarm", "scene.xml")zhe'l
    controller = OpenarmMujocoTeleopController(
        xml_path=xml_path,
        manipulator_config=manipulator_config,
        scale_factor=1,
        filter_alpha=0.5,
    )
    controller.run_dual_threaded()