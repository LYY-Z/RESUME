// Copyright 2025 Enactic, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "control_ros2_publisher.hpp"
#include <algorithm>

ControlROS2Publisher::ControlROS2Publisher(
    std::shared_ptr<Control> control,
    std::shared_ptr<RobotSystemState> robot_state, 
    const std::string& robot_name)
    : Node(robot_name + "_publisher"),
      robot_state_(robot_state),
      robot_name_(robot_name)
{
    // 创建发布器
    joint_state_pub_ = this->create_publisher<sensor_msgs::msg::JointState>(
        robot_name + "/joint_states", 10);
    
    arm_position_pub_ = this->create_publisher<std_msgs::msg::Float64MultiArray>(
        robot_name + "/arm/position", 10);
    
    arm_velocity_pub_ = this->create_publisher<std_msgs::msg::Float64MultiArray>(
        robot_name + "/arm/velocity", 10);
    
    arm_effort_pub_ = this->create_publisher<std_msgs::msg::Float64MultiArray>(
        robot_name + "/arm/effort", 10);
    
    hand_position_pub_ = this->create_publisher<std_msgs::msg::Float64MultiArray>(
        robot_name + "/hand/position", 10);
    
    hand_velocity_pub_ = this->create_publisher<std_msgs::msg::Float64MultiArray>(
        robot_name + "/hand/velocity", 10);
    
    vibration_pub_ = this->create_publisher<std_msgs::msg::Bool>(
        robot_name + "/vibration", 10);

    RCLCPP_INFO(this->get_logger(), "ControlROS2Publisher initialized for %s", robot_name.c_str());
}

void ControlROS2Publisher::publish_states() {
    if (!robot_state_) {
        RCLCPP_WARN_THROTTLE(this->get_logger(), *this->get_clock(), 1000,
                             "Robot state is null, skipping publish");
        return;
    }

    // 获取机械臂和手部状态
    const auto& arm_state = robot_state_->arm_state();
    const auto& hand_state = robot_state_->hand_state();

    // 获取关节状态向量
    std::vector<JointState> arm_joints = arm_state.get_all_responses();
    std::vector<JointState> hand_joints = hand_state.get_all_responses();


    // 发布各种状态
    publish_joint_states(arm_joints, hand_joints);
    publish_arm_data(arm_joints);
    publish_hand_data(hand_joints);
    check_and_publish_vibration(arm_joints);
}

void ControlROS2Publisher::publish_joint_states(
    const std::vector<JointState>& arm_states,
    const std::vector<JointState>& hand_states)
{
    auto msg = sensor_msgs::msg::JointState();
    msg.header.stamp = this->now();
    msg.header.frame_id = robot_name_;

    // 预分配空间
    size_t total_joints = arm_states.size() + hand_states.size();
    msg.name.reserve(total_joints);
    msg.position.reserve(total_joints);
    msg.velocity.reserve(total_joints);
    msg.effort.reserve(total_joints);

    // 添加机械臂关节
    for (size_t i = 0; i < arm_states.size(); ++i) {
        msg.name.push_back("arm_joint_" + std::to_string(i + 1));
        msg.position.push_back(arm_states[i].position);
        msg.velocity.push_back(arm_states[i].velocity);
        msg.effort.push_back(arm_states[i].effort);
    }

    // 添加手部关节
    for (size_t i = 0; i < hand_states.size(); ++i) {
        msg.name.push_back("hand_joint_" + std::to_string(i + 1));
        msg.position.push_back(hand_states[i].position);
        msg.velocity.push_back(hand_states[i].velocity);
        msg.effort.push_back(hand_states[i].effort);
    }

    joint_state_pub_->publish(msg);
}

void ControlROS2Publisher::publish_arm_data(const std::vector<JointState>& arm_states) {
    auto pos_msg = std_msgs::msg::Float64MultiArray();
    auto vel_msg = std_msgs::msg::Float64MultiArray();
    auto eff_msg = std_msgs::msg::Float64MultiArray();

    for (const auto& state : arm_states) {
        pos_msg.data.push_back(state.position);
        vel_msg.data.push_back(state.velocity);
        eff_msg.data.push_back(state.effort);
    }

    arm_position_pub_->publish(pos_msg);
    arm_velocity_pub_->publish(vel_msg);
    arm_effort_pub_->publish(eff_msg);
}

void ControlROS2Publisher::publish_hand_data(const std::vector<JointState>& hand_states) {
    auto pos_msg = std_msgs::msg::Float64MultiArray();
    auto vel_msg = std_msgs::msg::Float64MultiArray();

    for (const auto& state : hand_states) {
        pos_msg.data.push_back(state.position);
        vel_msg.data.push_back(state.velocity);
    }

    hand_position_pub_->publish(pos_msg);
    hand_velocity_pub_->publish(vel_msg);
}

void ControlROS2Publisher::check_and_publish_vibration(const std::vector<JointState>& arm_states) {
    // 检查是否有任何关节超过振动阈值
    const double vibration_threshold = 0.1; // 根据实际情况调整
    
    bool has_vibration = std::any_of(arm_states.begin(), arm_states.end(),
        [vibration_threshold](const JointState& state) {
            return std::abs(state.velocity) > vibration_threshold;
        });

    auto msg = std_msgs::msg::Bool();
    msg.data = has_vibration;
    vibration_pub_->publish(msg);
}