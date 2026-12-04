#!/usr/bin/env python3
import argparse
import sys

import yaml
import rospy
from pathlib import Path
from typing import List, Tuple
import numpy as np
from transforms3d import euler, quaternions

# 导入 ROS 相关的消息类型
from sensor_msgs.msg import Imu, JointState
from geometry_msgs.msg import Pose2D, Twist
from mujoco_rl_env.msg import semotorCommand
from std_srvs.srv import SetBool, SetBoolRequest, SetBoolResponse
from chassis_controller.srv import SetOtherParams, SetOtherParamsRequest, SetOtherParamsResponse

# 导入滤波器
from 项目源码.AIRS.Robot.chassis_controller.scripts.filters import ImuFilter, JointStateFilter, SemotorCommandFilter
# from slide_window import SlidingWindowSum

# 导入 PID 控制器
from 项目源码.AIRS.Robot.chassis_controller.scripts.pid_controller import PIDController

# import pinocchio as pin

# ==========================================================
# 1. 导入我们之前验证过的运动学模型
# ==========================================================
# (这部分完全保持不变)


class BalanceControllerNode:
    def __init__(self, freq=100.0):
        """
        初始化控制器
        param: max_vel: 最大速度
        param: freq: 控制频率
        """
        # 读取控制增益
        self.ws_dir = Path(__file__).parent.parent.parent.resolve()
        self.model_params_path = self.ws_dir / 'chassis_controller/config/model_params.yaml'
        self.pid_params_path = self.ws_dir / 'chassis_controller/config/pid_params.yaml'
        with open(self.model_params_path, 'r') as f:
            self.params = yaml.load(f, Loader=yaml.FullLoader)
            self.R = self.params['R']  # 球轮半径
            self.r = self.params['r']  # 全向轮半径
            self.g = 9.81  # 重力加速度
            self.m_torso = self.params['M']  # 机身质量
            self.fk = np.array(self.params['fk'])
            self.ik = np.array(self.params['ik'])
        with open(self.pid_params_path, 'r') as f:
            self.pid_config = yaml.load(f, Loader=yaml.FullLoader)
            x_pid = self.pid_config['controllers']['XLoop']
            y_pid = self.pid_config['controllers']['YLoop']
            roll_pid = self.pid_config['controllers']['RollLoop']
            pitch_pid = self.pid_config['controllers']['PitchLoop']
            yaw_pid = self.pid_config['controllers']['YawLoop']
            wheel_pid = self.pid_config['controllers']['WheelVelocityLoop']
            other_params = self.pid_config['controllers']['Others']

        self.freq = freq
        self.dt = 1.0 / self.freq
        self.enabled  = False
        # --- 可调增益 (Gains) ---

        # 控制X方向的位置速度
        self.x_controller = PIDController(
            x_pid['Kp'], 
            x_pid['Ki'], 
            x_pid['Kd'], 
            self.dt, 
            max_intg=x_pid['i_clamp'], 
            max_output=x_pid['o_clamp'], 
            ros_service_name=f"/XLoop/set_parameters"
        )

        # 控制Y轴转动的角度(pitch)和角速度
        self.pitch_controller = PIDController(
            pitch_pid['Kp'], 
            pitch_pid['Ki'], 
            pitch_pid['Kd'], 
            self.dt, 
            max_intg=pitch_pid['i_clamp'], 
            max_output=pitch_pid['o_clamp'], 
            is_angle=True, 
            ros_service_name=f"/PitchLoop/set_parameters"
        )


        # 控制Y方向的位置速度
        self.y_controller = PIDController(
            y_pid['Kp'], 
            y_pid['Ki'], 
            y_pid['Kd'], 
            self.dt, 
            max_intg=y_pid['i_clamp'], 
            max_output=y_pid['o_clamp'], 
            ros_service_name=f"/YLoop/set_parameters"
        )

        # X轴转动的角度(roll)和角速度
        self.roll_controller = PIDController(
            roll_pid['Kp'], 
            roll_pid['Ki'], 
            roll_pid['Kd'], 
            self.dt, 
            max_intg=roll_pid['i_clamp'], 
            max_output=roll_pid['o_clamp'], 
            is_angle=True, 
            ros_service_name=f"/RollLoop/set_parameters"
        )


        # 偏航环
        self.yaw_controller = PIDController(
            yaw_pid['Kp'], 
            yaw_pid['Ki'], 
            yaw_pid['Kd'], 
            self.dt, 
            max_intg=yaw_pid['i_clamp'], 
            max_output=yaw_pid['o_clamp'], 
            is_angle=True, 
            ros_service_name=f"/YawLoop/set_parameters"
        )

        # 轮子控制
        self.wheel_controller = PIDController(
            wheel_pid['Kp'], 
            wheel_pid['Ki'], 
            wheel_pid['Kd'], 
            self.dt, 
            max_intg=wheel_pid['i_clamp'], 
            max_output=wheel_pid['o_clamp'], 
            ros_service_name=f"/WheelVelocityLoop/set_parameters"
        )

        # K_t2v: 将姿态环输出的抽象控制量(τ)转换为电机期望速度(ω)的比例系数。
        # 如果机器人反应迟钝，增大此值；如果机器人剧烈震荡，减小此值。
        self.K_t2v = other_params['t2v']
        self.K_tff_g = other_params['tff_g']
        self.K_tff_a = other_params['tff_a']

        # 设置一个电机最大速度限制 (单位: rad/s)，防止失控和保护电机。
        rospy.loginfo(f"Controller changed to VELOCITY MODE. K_t2v={self.K_t2v}")
        # 注意: 切换到速度模式后，原有的Kp_ang, Kd_ang等增益可能也需要重新微调。
        
        # --- 目标设定 ---
        self.x_d = 0.0
        self.y_d = 0.0
        self.vx_d = 0.0
        self.vy_d = 0.0
        self.roll_d = 0.0
        self.pitch_d = 0.0
        self.yaw_d = 0.0
        self.yaw_angular_d = 0.0

        # --- IMU 滤波器 ---
        self.gyro_cutoff = 0.8        # Hz, 基于离线分析得到
        # self.acc_cutoff = 0.8        # Hz, 基于离线分析得到
        self.imu_filter = ImuFilter(
            gyro_cutoff=self.gyro_cutoff,
            acc_cutoff=None,  # 不滤波加速度
            sampling_freq=self.freq
        )
        self.wheel_cutoff = 0.8        # Hz
        self.wheel_state_filter = JointStateFilter(
            pos_cutoff=None,  # 不滤波位置
            vel_cutoff=self.wheel_cutoff,
            eff_cutoff=None,  # 不滤波力矩
            sampling_freq=self.freq
        )
        self.wheel_command_filter = SemotorCommandFilter(
            pos_cutoff=None,  # 不滤波位置
            vel_cutoff=None,
            tff_cutoff=None,  # 不滤波力矩
            sampling_freq=self.freq
        )
        self.left_arm_filter = JointStateFilter(
            pos_cutoff=None,  # 不滤波位置
            vel_cutoff=0.8,   # 不滤波速度
            eff_cutoff=None,  # 不滤波力矩
            sampling_freq=self.freq
        )
        self.right_arm_filter = JointStateFilter(
            pos_cutoff=None,  # 不滤波位置
            vel_cutoff=0.8,   # 不滤波速度
            eff_cutoff=None,  # 不滤波力矩
            sampling_freq=self.freq
        )

        # --- IMU 矫正 ---
        self.roll_bias = 0.0
        self.pitch_bias = 0.0
        self.yaw_bias = 0.0

        # --- 机器人状态 ---
        self.roll = 0.0
        self.pitch = 0.0
        self.yaw = 0.0
        self.roll_angular = 0.0
        self.pitch_angular = 0.0
        self.yaw_angular = 0.0
        self.x = 0.0
        self.y = 0.0
        self.vx = 0.0
        self.vy = 0.0
        
        # 缓存关节状态
        self.left_joint_state = None
        self.right_joint_state = None

        # --- ROS 通信 ---
        self.latest_imu_msg = None
        self.latest_joint_msg = None
        
        self.cmd_pub = rospy.Publisher('/chassis_cmd_topic', semotorCommand, queue_size=1)
        self.vel_pub = rospy.Publisher('/controller_vel', Pose2D, queue_size=1)
        self.pos_pub = rospy.Publisher('/controller_pos', Pose2D, queue_size=1)
        rospy.Subscriber('/imu/data', Imu, self._imu_callback)
        rospy.Subscriber('/chassis_state_topic', JointState, self._joint_callback)
        rospy.Subscriber("/cmd_vel", Twist, self._cmd_vel_callback)

        # 订阅关节状态
        rospy.Subscriber('/left/Arm/JointState', JointState, self._left_joint_callback)
        rospy.Subscriber('/right/Arm/JointState', JointState, self._right_joint_callback)
        
        rospy.Service('/enable_controller', SetBool, self._enable_srv_callback)
        rospy.Service('/other/set_parameters', SetOtherParams, self._set_params_srv_callback)


        # self.pin_model = pin.buildModelFromUrdf("/home/nvidia/catkin_ws/src/mujoco_rl_env/ballbotgym/assets/uni.urdf")
        # self.pin_data = self.pin_model.createData()
        # self.pin_q = pin.neutral(self.pin_model)

        # left_arm_joint_names = [f"left_arm_joint_{i+1}" for i in range(4)]
        # right_arm_joint_names = [f"right_arm_joint_{i+1}" for i in range(4)]

        # self.left_arm_pin_indices = self.get_joint_indices_from_names(left_arm_joint_names)
        # self.right_arm_pin_indices = self.get_joint_indices_from_names(right_arm_joint_names)
        
        # self.has_velocity = True

        # 等待所有传感器消息
        # self.enable(True)
    
    def get_joint_indices_from_names(self, joint_names):
        indices = []
        for name in joint_names:
            if name in self.pin_model.names:
                joint_id = self.pin_model.getJointId(name)
                # 获取这个关节在q向量中的起始位置
                idx_q = self.pin_model.joints[joint_id].idx_q
                indices.append(idx_q)
        return indices

    def _imu_callback(self, msg: Imu):
        # self.latest_imu_msg = msg  # 不应用滤波器
        self.latest_imu_msg = self.imu_filter.filter_imu(msg)  # 应用滤波器


    def _joint_callback(self, msg: JointState):
        # self.latest_joint_msg = msg
        self.latest_joint_msg = self.wheel_state_filter.filter_joint_state(msg)  # 应用滤波器

        roll_angular, pitch_angular, yaw_angular = self.R * self.fk @ np.array(self.latest_joint_msg.velocity)
        self.vx, self.vy = -pitch_angular, roll_angular

        if self.roll > 0.5 or self.pitch > 0.5:
            self.reset()
            
        else:
            dx, dy = self._body2world2d(self.vx * self.dt, self.vy * self.dt)
            # dx, dy = self.vx * self.dt, self.vy * self.dt
            self.x += dx
            self.y += dy

        # Publish vel and pos
        vel_msg = Pose2D(x=self.vx, y=self.vy, theta=self.yaw)
        pos_msg = Pose2D(x=self.x, y=self.y, theta=yaw_angular)

        self.vel_pub.publish(vel_msg)
        self.pos_pub.publish(pos_msg)
    
    def _left_joint_callback(self, msg: JointState):
        """左臂关节状态回调"""
        if self.has_velocity:
            self.left_joint_state = msg

        else:
            # 手动差分计算速度
            dt = msg.header.stamp.to_sec() - self.left_joint_state.header.stamp.to_sec()
            for pos, last_pos in zip(msg.position, self.left_joint_state.position):
                msg.velocity = (pos - last_pos) / dt

        self.left_joint_state = self.left_arm_filter.filter_joint_state(msg)

    
    def _right_joint_callback(self, msg: JointState):
        """右臂关节状态回调"""
        if self.has_velocity:
            self.right_joint_state = msg

        else:
            # 手动差分计算速度
            dt = msg.header.stamp.to_sec() - self.right_joint_state.header.stamp.to_sec()
            for pos, last_pos in zip(msg.position, self.right_joint_state.position):
                msg.velocity = (pos - last_pos) / dt

        self.right_joint_state = self.right_arm_filter.filter_joint_state(msg)
        

    def _cmd_vel_callback(self, msg: Twist):
        # 积分角速度更新目标 yaw
        self.yaw_angular_d = msg.angular.z
        self.yaw_d += msg.angular.z * self.dt * 10.0

        # 积分得到理想目标位置
        self.vx_d, self.vy_d = msg.linear.x, msg.linear.y
        dx_d, dy_d = self._body2world2d(self.vx_d * self.dt * 10.0, self.vy_d * self.dt * 10.0)
        # dx, dy = self.vx * self.dt, self.vy * self.dt
        self.x_d += dx_d
        self.y_d += dy_d

    def set_velocity_command(self, velocities: List):
        # 创建semotorCommand消息
        cmd_msg = semotorCommand()
        
        # ========== velocity control ==========
        cmd_msg.v_des = velocities  # 3个关节的速度命令
        cmd_msg.v_kp = [self.wheel_controller.kp] * 3  # 速度控制kp参数
        cmd_msg.v_ki = [self.wheel_controller.ki] * 3  # 速度控制ki参数
        cmd_msg.id = [1, 2, 3]  # 对应关节ID: front motor, left rear motor, right rear motor
        # ========== velocity control ==========

        # ========== impedance control ==========
        # cmd_msg.p_des = [0.0] * 3  # 3个关节的位置命令
        # cmd_msg.v_des = velocities  # 3个关节的速度命令
        # cmd_msg.p_kp = [0.0] * 3  # 位置控制kp参数
        # cmd_msg.p_kd = [self.wheel_controller.kp] * 3  # 速度控制kd参数
        # cmd_msg.t_ff = [0.0] * 3  # 3个关节的力前馈命令
        # cmd_msg.id = [1, 2, 3]  # 对应关节ID: front motor, left rear motor, right rear motor
        # ========== impedance control ==========
        
        # 发布命令
        filterd_wheel_command = self.wheel_command_filter.filter_semotor_cmd(cmd_msg)
        self.cmd_pub.publish(filterd_wheel_command)

    def set_zero_velocity_command(self):
        # 创建semotorCommand消息
        cmd_msg = semotorCommand()
        
        # ========== velocity control ==========
        cmd_msg.v_des = [0.0] * 3  # 3个关节的速度命令
        cmd_msg.v_kp = [0.0] * 3  # 速度控制kp参数
        cmd_msg.v_ki = [0.0] * 3  # 速度控制ki参数
        cmd_msg.id = [1, 2, 3]  # 对应关节ID: front motor, left rear motor, right rear motor
        # ========== velocity control ==========

        # ========== impedance control ==========
        # cmd_msg.p_des = [0.0] * 3  # 3个关节的位置命令
        # cmd_msg.v_des = [0.0] * 3  # 3个关节的速度命令
        # cmd_msg.p_kp = [0.0] * 3  # 位置控制kp参数
        # cmd_msg.p_kd = [0.0] * 3  # 速度控制kd参数
        # cmd_msg.t_ff = [0.0] * 3  # 3个关节的力前馈命令
        # cmd_msg.id = [1, 2, 3]  # 对应关节ID: front motor, left rear motor, right rear motor
        # ========== impedance control ==========

        self.cmd_pub.publish(cmd_msg)

    def _enable_srv_callback(self, req: SetBoolRequest):
        try:
            self.enable(req.data)
            rospy.loginfo(f"Enable service called with data: {req.data}")
            return SetBoolResponse(success=True)

        except Exception as e:
            rospy.logerr(f"Error in enable service callback: {e}")
            return SetBoolResponse(success=False, message=f"Error in enable service callback: {e}")
        
    def _set_params_srv_callback(self, req: SetOtherParamsRequest):
        try:
            self.K_t2v = req.t2v
            self.K_tff_g = req.tff_g
            self.K_tff_a = req.tff_a
            rospy.loginfo(f"Set: t2v={req.t2v}, tff_g={req.tff_g}, tff_a={req.tff_a}")
            return SetOtherParamsResponse(success=True)

        except Exception as e:
            rospy.logerr(f"Error in set params service callback: {e}")
            return SetOtherParamsResponse(success=False, message=f"Error in set params service callback: {e}")
    
    def reset(self):
        self.x = 0.0
        self.y = 0.0
        self.vx = 0.0
        self.vy = 0.0
        self.x_d = 0.0
        self.y_d = 0.0
        self.vx_d = 0.0
        self.vy_d = 0.0
        self.yaw_d = 0.0
        self.yaw_angular_d = 0.0
        self.x_controller.reset()
        self.y_controller.reset()
        self.roll_controller.reset()
        self.pitch_controller.reset()
        self.yaw_controller.reset()
        self.imu_filter.reset()
        self.wheel_state_filter.reset()
        self.wheel_command_filter.reset()

    def enable(self, enable_flag: bool):
        self.reset()

        if enable_flag:            
            rospy.loginfo("Waiting for first IMU and JointState messages...")
            rate = rospy.Rate(self.freq / 10)
            while (self.latest_imu_msg is None or self.latest_joint_msg is None) and not rospy.is_shutdown():
                rate.sleep()
            
            # 第一帧yaw置0
            quat = [
                self.latest_imu_msg.orientation.w, 
                self.latest_imu_msg.orientation.x, 
                self.latest_imu_msg.orientation.y, 
                self.latest_imu_msg.orientation.z
            ]
            _, _, self.yaw_bias = euler.quat2euler(quat)

            self.enabled = True

            rospy.loginfo("All initial messages received. Control loop started.")

        else:
            self.set_zero_velocity_command()
            self.enabled = False
            
            rospy.loginfo("Control loop stopped.")    
        
    def _body2world2d(self, x: float, y: float) -> Tuple[float, float]: 
        s, c = np.sin(self.yaw), np.cos(self.yaw)
        return c * x - s * y, c * y + s * x
    
    def _world2body2d(self, x: float, y: float) -> Tuple[float, float]: 
        s, c = np.sin(self.yaw), np.cos(self.yaw)
        return c * x + s * y, c * y - s * x
    
    # def compute_com(self, q, dq):
    #     """计算整臂的 CoM 位置和速度"""
    #     # 调用 Pinocchio 函数更新 CoM 信息
    #     pin.centerOfMass(self.pin_model, self.pin_data, q, dq)
        
    #     # 提取 CoM 位置和速度
    #     com_pos = self.pin_data.com[0]  # data.com 是一个 3x1 的矩阵，取其 3D 位置向量
    #     com_vel = self.pin_data.vcom[0] # data.vcom 是一个 3x1 的矩阵，取其 3D 速度向量
        
    #     return com_pos, com_vel

    def control_loop(self, event):
        if not rospy.is_shutdown():
            current_time = event.current_real.to_sec()
            if self.last_time is None:
                self.last_time = current_time
                return
            dt = current_time - self.last_time
            self.last_time = current_time

            if not self.enabled:
                return

            if not self.latest_imu_msg or not self.latest_joint_msg:
                rospy.logwarn_once("Waiting for IMU and JointState messages...")
                return

            # 1. 位置环 (外环) -> 计算期望倾斜角度 
            
            # 世界位置转为局部位置
            bx, by = self._world2body2d(self.x, self.y)
            bx_d, by_d = self._world2body2d(self.x_d, self.y_d)

            # 控制Y方向的位置速度 + X轴转动的角度(roll)和角速度，互为相反方向
            roll_d = -self.y_controller(by, self.vy, by_d, self.vy_d)

            # 控制X方向的位置速度 + Y轴转动的角度(pitch)和角速度，互为相同方向
            pitch_d = self.x_controller(bx, self.vx, bx_d, self.vx_d)
            

            # 2. 姿态环 (内环) -> 计算球轮目标力矩 τ
            quat = [
                self.latest_imu_msg.orientation.w, 
                self.latest_imu_msg.orientation.x, 
                self.latest_imu_msg.orientation.y, 
                self.latest_imu_msg.orientation.z
            ]
            
            roll, pitch, yaw = euler.quat2euler(quat)
            
            # 从实时读数中减去静态零偏，得到真实的姿态和角速度
            self.roll = roll - self.roll_bias
            self.pitch = pitch - self.pitch_bias
            self.yaw = yaw - self.yaw_bias

            self.roll_angular = self.latest_imu_msg.angular_velocity.x
            self.pitch_angular = self.latest_imu_msg.angular_velocity.y
            self.yaw_angular = self.latest_imu_msg.angular_velocity.z

            # PD 控制器输出 τ 是球轮力矩
            tau_roll = self.K_t2v * self.roll_controller(self.roll, self.roll_angular, roll_d)
            tau_pitch = self.K_t2v * self.pitch_controller(self.pitch, self.pitch_angular, pitch_d)
            tau_yaw = self.K_t2v * self.yaw_controller(self.yaw, self.yaw_angular, self.yaw_d)

            # 合成角速度
            angular_cmd = np.array([tau_roll, tau_pitch, tau_yaw])

            # 3. 姿态环加一个补偿手臂的重心前馈项            
            # if self.left_joint_state is not None and self.right_joint_state is not None:
            #     self.pin_q[self.left_arm_pin_indices] = self.left_joint_state.position
            #     self.pin_q[self.right_arm_pin_indices] = self.right_joint_state.position

            #     pin.centerOfMass(self.pin_model, self.pin_data, self.pin_q)
            #     com_pos = self.pin_data.com[0]

            #     # rospy.loginfo_throttle(1.0, f'com pos: {com_pos.round(3)}')
            #     tau_att = -self.m_torso * self.g * com_pos  #np.array([-com_pos[1], com_pos[0]])  # x 对应 -roll，y 对应 pitch

            #     angular_cmd[0] -= self.K_tff_g * tau_att[1]  # Y方向 -roll，互为相反方向
            #     angular_cmd[1] += self.K_tff_g * tau_att[0]  # X方向 +pitch，互为相同方向
            #     rospy.loginfo_throttle(1.0, f'tau_att: {(self.K_tff_g * tau_att).round(4)}')

            # 4. 控制分配与发布 (从力矩修改为速度模式)
            # 使用逆运动学计算将抽象的控制作用量转换为期望的电机速度，包含一个增益 K_t2v
            desired_motor_velocities = self.K_t2v * self.ik @ angular_cmd
            
            # 对期望速度进行限幅，保护电机
            desired_motor_spd = np.linalg.norm(desired_motor_velocities)
            if desired_motor_spd > self.wheel_controller.max_output:
                action = desired_motor_velocities / desired_motor_spd * self.wheel_controller.max_output
            else:
                action = desired_motor_velocities

            # 发布速度模式的电机命令
            self.set_velocity_command(action.tolist())

            rospy.loginfo_throttle(1.0, f'kp={self.roll_controller.kp}, ki={self.roll_controller.ki}, kd={self.roll_controller.kd}')


    def run(self):
        # self._imu_calibration()

        self.last_time = rospy.get_time() # 初始化时间
        self.control_timer = rospy.Timer(rospy.Duration(1.0/self.freq), self.control_loop)
        rospy.loginfo("Balance and Position controller node started in VELOCITY mode.")

        rospy.spin()


def main():
    rospy.init_node('pid_controller_node', anonymous=True)
    
    argv = rospy.myargv(argv=sys.argv)    
    parser = argparse.ArgumentParser(description='Balance controller parameters')
    parser.add_argument('--freq', type=float, default=100.0, help='Control frequency in Hz (default: 100.0)')
    
    args = parser.parse_args(argv[1:])

    controller = BalanceControllerNode(freq=args.freq)
    controller.run()


if __name__ == '__main__':
    try:
        main()
        rospy.spin()
    except rospy.ROSInterruptException:
        pass
