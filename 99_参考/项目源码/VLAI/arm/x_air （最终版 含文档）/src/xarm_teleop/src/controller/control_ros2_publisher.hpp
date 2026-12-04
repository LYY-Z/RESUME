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

#ifndef CONTROL_ROS2_PUBLISHER_HPP_
#define CONTROL_ROS2_PUBLISHER_HPP_

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/joint_state.hpp>
#include <std_msgs/msg/float64_multi_array.hpp>
#include <std_msgs/msg/bool.hpp>
#include <memory>
#include <controller/control.hpp>


class ControlROS2Publisher : public rclcpp::Node {
public:
    ControlROS2Publisher(
        std::shared_ptr<Control> control, 
        std::shared_ptr<RobotSystemState> robot_state,
        const std::string& robot_name = "xarm"
    );

    void publish_states();

private:
    void publish_joint_states(
        const std::vector<JointState>& arm_states,
        const std::vector<JointState>& hand_states
    );
    
    void publish_arm_data(const std::vector<JointState>& arm_states);
    void publish_hand_data(const std::vector<JointState>& hand_states);
    void check_and_publish_vibration(const std::vector<JointState>& arm_states);

    std::shared_ptr<Control> control_;
    std::shared_ptr<RobotSystemState> robot_state_;
    std::string robot_name_;
    
    rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr joint_state_pub_;
    rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr arm_position_pub_;
    rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr arm_velocity_pub_;
    rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr arm_effort_pub_;
    rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr hand_position_pub_;
    rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr hand_velocity_pub_;
    rclcpp::Publisher<std_msgs::msg::Bool>::SharedPtr vibration_pub_;
    
    rclcpp::TimerBase::SharedPtr timer_;
};

#endif  // CONTROL_ROS2_PUBLISHER_HPP_