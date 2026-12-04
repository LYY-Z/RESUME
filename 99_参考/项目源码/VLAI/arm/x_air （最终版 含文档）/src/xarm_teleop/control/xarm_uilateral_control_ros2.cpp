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

#include <chrono>
#include <csignal>
#include <thread>
#include <xarm_teleop_sdk.h>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/joint_state.hpp>
#include <std_srvs/srv/trigger.hpp>

// ─── 关节状态回调：将 Leader 臂关节位置桥接到 ROS2 话题 ──────────────────────────
struct JointStatePublisherCtx {
    rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr pub;
    std::string arm_side;
};

static void joint_state_cb(const float *positions, int arm_dof,
                            float /*gripper_pos*/, void *user_data) {
    auto *ctx = static_cast<JointStatePublisherCtx *>(user_data);
    if (ctx == nullptr || ctx->pub == nullptr) return;
    sensor_msgs::msg::JointState msg;
    msg.header.stamp = rclcpp::Clock().now();
    const std::string prefix = (ctx->arm_side == "left_arm") ? "xarm_left_" : "xarm_right_";
    for (int i = 0; i < arm_dof; ++i) {
        msg.name.push_back(prefix + "joint" + std::to_string(i + 1));
        msg.position.push_back(static_cast<double>(positions[i]));
    }
    ctx->pub->publish(msg);
}

// ─── ROS2 节点：归位服务 ────────────────────────────────────────────
class UnilateralControlNode : public rclcpp::Node {
public:
    UnilateralControlNode(xarm_teleop_handle_t handle, const std::string &arm_side)
        : Node("unilateral_control_node"), handle_(handle), arm_side_(arm_side) {
        home_service_ = this->create_service<std_srvs::srv::Trigger>(
            "robot_go_home",
            std::bind(&UnilateralControlNode::go_home_cb, this,
                      std::placeholders::_1, std::placeholders::_2));
        RCLCPP_INFO(this->get_logger(), "归位服务已就绪: /robot_go_home");
    }

private:
    void go_home_cb(
        const std::shared_ptr<std_srvs::srv::Trigger::Request> /*req*/,
        std::shared_ptr<std_srvs::srv::Trigger::Response> res) {
        RCLCPP_INFO(this->get_logger(), "执行归位...");
        int ret = xarm_teleop_go_home(handle_);
        if (ret == XARM_TELEOP_OK) {
            res->success = true;
            res->message = "已成功归位";
            RCLCPP_INFO(this->get_logger(), "归位完成");
        } else {
            res->success = false;
            res->message = xarm_teleop_get_last_error();
            RCLCPP_ERROR(this->get_logger(), "归位失败: %s", res->message.c_str());
        }
    }

    rclcpp::Service<std_srvs::srv::Trigger>::SharedPtr home_service_;
    xarm_teleop_handle_t handle_;
    std::string arm_side_;
};

static xarm_teleop_handle_t g_handle = nullptr;
static volatile std::sig_atomic_t g_stop_requested = 0;
static void on_signal(int /*sig*/) { g_stop_requested = 1; }

int main(int argc, char **argv) {
    rclcpp::init(argc, argv);
    std::signal(SIGTERM, on_signal);

    auto param_node = rclcpp::Node::make_shared("unilateral_control_ros2");
    param_node->declare_parameter<std::string>("leader_urdf_path", "");
    param_node->declare_parameter<std::string>("follower_urdf_path", "");
    param_node->declare_parameter<std::string>("arm_side", "right_arm");
    param_node->declare_parameter<std::string>("leader_can_if", "can0");
    param_node->declare_parameter<std::string>("follower_can_if", "can2");
    param_node->declare_parameter<std::string>("config_dir", "config");

    const std::string leader_urdf   = param_node->get_parameter("leader_urdf_path").as_string();
    const std::string follower_urdf = param_node->get_parameter("follower_urdf_path").as_string();
    const std::string arm_side      = param_node->get_parameter("arm_side").as_string();
    const std::string leader_can    = param_node->get_parameter("leader_can_if").as_string();
    const std::string follower_can  = param_node->get_parameter("follower_can_if").as_string();
    const std::string config_dir    = param_node->get_parameter("config_dir").as_string();

    if (leader_urdf.empty() || follower_urdf.empty()) {
        RCLCPP_ERROR(param_node->get_logger(), "leader_urdf_path / follower_urdf_path 不能为空");
        rclcpp::shutdown(); return 1;
    }
    if (arm_side != "left_arm" && arm_side != "right_arm") {
        RCLCPP_ERROR(param_node->get_logger(), "arm_side 无效: %s", arm_side.c_str());
        rclcpp::shutdown(); return 1;
    }

    RCLCPP_INFO(param_node->get_logger(), "=== XArm 单边遥操作 ROS2 (SDK %s) ===",
                xarm_teleop_version());
    RCLCPP_INFO(param_node->get_logger(), "arm_side: %s  leader_can: %s  follower_can: %s",
                arm_side.c_str(), leader_can.c_str(), follower_can.c_str());

    const std::string ns = (arm_side == "left_arm") ? "openarm_left" : "openarm_right";
    auto js_pub = param_node->create_publisher<sensor_msgs::msg::JointState>(
        "/" + ns + "/joint_states", 10);
    JointStatePublisherCtx js_ctx{js_pub, arm_side};

    int ret = xarm_teleop_create_unilateral(
        leader_can.c_str(), follower_can.c_str(),
        leader_urdf.c_str(), follower_urdf.c_str(),
        arm_side.c_str(), config_dir.c_str(), &g_handle);
    if (ret != XARM_TELEOP_OK) {
        RCLCPP_ERROR(param_node->get_logger(), "初始化失败: %s",
                     xarm_teleop_get_last_error());
        rclcpp::shutdown(); return 1;
    }

    xarm_teleop_set_joint_state_callback(g_handle, joint_state_cb, &js_ctx);

    auto control_node = std::make_shared<UnilateralControlNode>(g_handle, arm_side);

    ret = xarm_teleop_start(g_handle);
    if (ret != XARM_TELEOP_OK) {
        RCLCPP_ERROR(param_node->get_logger(), "启动失败: %s",
                     xarm_teleop_get_last_error());
        xarm_teleop_destroy(g_handle);
        rclcpp::shutdown(); return 1;
    }

    RCLCPP_INFO(param_node->get_logger(), "控制循环运行中，按 Ctrl+C 停止...");
    rclcpp::executors::MultiThreadedExecutor executor;
    executor.add_node(param_node);
    executor.add_node(control_node);
    while (rclcpp::ok() && !g_stop_requested) {
        executor.spin_some();
        if (xarm_teleop_is_running(g_handle) != 1) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    executor.cancel();

    if (xarm_teleop_is_running(g_handle) == 1) {
        xarm_teleop_stop(g_handle);
    }
    xarm_teleop_destroy(g_handle);
    g_handle = nullptr;
    rclcpp::shutdown();
    return 0;
}



