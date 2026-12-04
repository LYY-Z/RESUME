#!/usr/bin/env python

import rospy
import csv
import os
from chassis_controller.msg import semotorCommand
from sensor_msgs.msg import JointState, Imu
from geometry_msgs.msg import Pose2D
import time
from collections import deque
from transforms3d import euler
from 项目源码.AIRS.Robot.chassis_controller.scripts.filters import ImuFilter, JointStateFilter
import yaml
from pathlib import Path
import numpy as np


class DataCollector:
    def __init__(self):
        rospy.init_node('data_collector', anonymous=True)

        # 从launch文件获取参数
        self.csv_directory = rospy.get_param('~csv_directory', os.getcwd()) # 默认为当前工作目录
        self.freq = rospy.get_param('~freq', 100) # 数据采集频率，默认100Hz
        self.arm_joint_num = rospy.get_param('~arm_joint_num', 4) # 默认4个关节
        self.chassis_joint_num = rospy.get_param('~chassis_joint_num', 3) # 默认3个底盘关节
        model_params_path = Path(rospy.get_param('~model_params_path', './src/chassis_controller/config/model_params.yaml'))
        if model_params_path.is_file():
            with open(model_params_path, 'r') as f:
                model_params = yaml.safe_load(f)
                self.fk = np.array(model_params.get('fk', None))

        # 初始化数据存储
        self.start_time = time.time()
        self.left_joint_state = None
        self.right_joint_state = None
        self.base_vel = None
        self.base_pos = None
        self.imu = None
        self.chassis_joint_state = None
        self.stopped_recently = deque(maxlen=100) # 记录最近100次检查的停止状态 (100次 * 0.01s = 1s)
        self.all_data_received = False # 标志位，确保所有数据都已收到

        # 滤波器
        gyro_cutoff = 0.8
        arm_vel_cutoff = 0.8
        chassis_vel_cutoff = 0.8
        chassis_tq_cutoff = 0.8
        self.left_arm_filter = JointStateFilter(size=self.arm_joint_num, vel_cutoff=arm_vel_cutoff)
        self.right_arm_filter = JointStateFilter(size=self.arm_joint_num, vel_cutoff=arm_vel_cutoff)
        self.imu_filter = ImuFilter(gyro_cutoff=gyro_cutoff)
        self.chassis_filter = JointStateFilter(size=self.chassis_joint_num, vel_cutoff=chassis_vel_cutoff, eff_cutoff=chassis_tq_cutoff)

        # 确保CSV目录存在
        os.makedirs(self.csv_directory, exist_ok=True)
        # CSV文件
        self.csv_filename = os.path.join(self.csv_directory, f"robot_data_{int(self.start_time)}.csv")
        self.csv_file = open(self.csv_filename, 'w', newline='')
        self.csv_writer = csv.writer(self.csv_file)
        # 写入CSV头部
        # 动态生成包含指定数量关节列的头部
        header = ['timestamp'] # 统一时间戳
        # 左臂关节: position (num_joints列) + velocity (num_joints列)
        header.extend([f'left_joint_pos_{i+1}' for i in range(self.arm_joint_num)])
        header.extend([f'left_joint_vel_{i+1}' for i in range(self.arm_joint_num)])
        # 右臂关节: position (num_joints列) + velocity (num_joints列)
        header.extend([f'right_joint_pos_{i+1}' for i in range(self.arm_joint_num)])
        header.extend([f'right_joint_vel_{i+1}' for i in range(self.arm_joint_num)])
        # 基座速度
        header.extend(['base_vel_x', 'base_vel_y'])
        # 基座位置
        header.extend(['base_pos_x', 'base_pos_y'])
        # IMU数据
        header.extend(['imu_ori_r', 'imu_ori_p', 'imu_ori_y', 'imu_ang_vel_x', 'imu_ang_vel_y', 'imu_ang_vel_z'])
        # 底盘状态
        header.extend([f'chassis_vel_{i+1}' for i in range(self.chassis_joint_num)])
        # header.extend([f'chassis_eff_{i+1}' for i in range(self.chassis_joint_num)])
        header.extend(['chassis_tq_x', 'chassis_tq_y', 'chassis_tq_z'])
        
        self.csv_writer.writerow(header)

        # 订阅话题
        rospy.Subscriber("/left/Arm/JointState", JointState, self.joint_state_left_callback)
        rospy.Subscriber("/right/Arm/JointState", JointState, self.joint_state_right_callback)
        rospy.Subscriber("/controller_vel", Pose2D, self.base_vel_callback)
        rospy.Subscriber("/controller_pos", Pose2D, self.base_pos_callback)
        rospy.Subscriber("/imu/data", Imu, self.imu_callback)
        rospy.Subscriber("/chassis_state_topic", JointState, self.chassis_state_callback)

        rospy.loginfo(f"Data collection started. Saving to: {self.csv_filename}")
        rospy.loginfo(f"Expected {self.arm_joint_num} joints per arm.")

    def joint_state_left_callback(self, msg: JointState):
        if len(msg.position) >= self.arm_joint_num and len(msg.velocity) >= self.arm_joint_num:
            self.left_joint_state = self.left_arm_filter.filter_joint_state(msg)

    def joint_state_right_callback(self, msg: JointState):
        if len(msg.position) >= self.arm_joint_num and len(msg.velocity) >= self.arm_joint_num:
            self.right_joint_state = self.right_arm_filter.filter_joint_state(msg)

    def base_vel_callback(self, msg: Pose2D):
        self.base_vel = msg

    def base_pos_callback(self, msg: Pose2D):
        self.base_pos = msg

    def imu_callback(self, msg: Imu):
        self.imu = self.imu_filter.filter_imu(msg)

    def chassis_state_callback(self, msg: JointState):
        if len(msg.velocity) >= self.chassis_joint_num and len(msg.effort) >= self.chassis_joint_num:
            self.chassis_joint_state = self.chassis_filter.filter_joint_state(msg)

    def check_all_data_received(self):
        """检查是否所有必需的数据都已收到"""
        if not self.all_data_received:
            if self.left_joint_state and self.right_joint_state and self.base_pos and self.base_vel and self.imu and self.chassis_joint_state:
                self.all_data_received = True
                rospy.loginfo("All required data sources received. Starting to record data.")
            elif self.left_joint_state is None:
                rospy.logwarn_throttle(10, "Waiting for left arm joint state...")
            elif self.right_joint_state is None:
                rospy.logwarn_throttle(10, "Waiting for right arm joint state...")
            elif self.base_pos is None:
                rospy.logwarn_throttle(10, "Waiting for base position...")
            elif self.base_vel is None:
                rospy.logwarn_throttle(10, "Waiting for base velocity...")
            elif self.imu is None:
                rospy.logwarn_throttle(10, "Waiting for IMU data...")
            elif self.chassis_joint_state is None:
                rospy.logwarn_throttle(10, "Waiting for chassis joint state...")

    def run(self):
        rate = rospy.Rate(self.freq) # 使用参数设置的频率
        self.start_time = time.time()
        while not rospy.is_shutdown():
            # 检查停止条件
            self.check_all_data_received()

            # 只有在所有数据都收到后才开始记录
            if self.all_data_received:
                # 准备写入的数据行
                row = [time.time()] # 使用当前系统时间作为统一时间戳

                # 处理左侧关节状态
                if self.left_joint_state and len(self.left_joint_state.position) >= self.arm_joint_num and len(self.left_joint_state.velocity) >= self.arm_joint_num:
                # if self.left_joint_state and len(self.left_joint_state.position) >= self.num_joints:
                    row.extend(self.left_joint_state.position[:self.arm_joint_num]) # 取前num_joints个值
                    row.extend(self.left_joint_state.velocity[:self.arm_joint_num])
                else:
                    # 如果数据不足，填充空值
                    row.extend([''] * (self.arm_joint_num * 2))

                # 处理右侧关节状态
                if self.right_joint_state and len(self.right_joint_state.position) >= self.arm_joint_num and len(self.right_joint_state.velocity) >= self.arm_joint_num:
                # if self.right_joint_state and len(self.right_joint_state.position) >= self.num_joints:
                    row.extend(self.right_joint_state.position[:self.arm_joint_num])
                    row.extend(self.right_joint_state.velocity[:self.arm_joint_num])
                else:
                    # 如果数据不足，填充空值
                    row.extend([''] * (self.arm_joint_num * 2))

                # 处理基座速度
                if self.base_vel:
                    # row.extend([self.base_vel.x, self.base_vel.y, self.base_vel.theta])
                    row.extend([self.base_vel.x, self.base_vel.y])
                else:
                    # row.extend(['', '', ''])
                    row.extend(['', ''])

                # 处理基座位置
                if self.base_pos:
                    # row.extend([self.base_pos.x, self.base_pos.y, self.base_pos.theta])
                    row.extend([self.base_pos.x, self.base_pos.y])
                else:
                    # row.extend(['', '', ''])
                    row.extend(['', ''])

                # 处理IMU数据
                if self.imu:
                    # 姿态四元数转换为欧拉角
                    euler_angles = euler.quat2euler([
                        self.imu.orientation.w, 
                        self.imu.orientation.x, 
                        self.imu.orientation.y, 
                        self.imu.orientation.z
                    ])
                    row.extend(euler_angles) # r, p, y
                    row.extend([
                        self.imu.angular_velocity.x,
                        self.imu.angular_velocity.y,
                        self.imu.angular_velocity.z
                    ])

                # 处理底盘状态
                if self.chassis_joint_state and len(self.chassis_joint_state.velocity) >= self.chassis_joint_num and len(self.chassis_joint_state.effort) >= self.chassis_joint_num:
                    row.extend(self.chassis_joint_state.velocity[:self.chassis_joint_num])

                    # 计算底盘扭矩在x,y,z方向的分量
                    efforts = np.array(self.chassis_joint_state.effort[:self.chassis_joint_num])
                    chassis_torque = self.fk @ efforts
                    row.extend(chassis_torque.tolist())
                else:
                    row.extend([''] * (self.chassis_joint_num * 2))

                # 写入CSV行
                self.csv_writer.writerow(row)

            rate.sleep()

        # 确保文件被关闭
        self.csv_file.close()
        rospy.loginfo(f"Data collection finished. Data saved to {self.csv_filename}")


if __name__ == '__main__':
    try:
        collector = DataCollector()
        collector.run()
    except rospy.ROSInterruptException:
        pass
    finally:
        if 'collector' in locals():
            collector.csv_file.close()  