#include "taihu_motor/dual_forearm.h"

#include <ros/ros.h>

#include <thread>

namespace taihu_motor {
DualForearm::DualForearm(ros::NodeHandle nh, ros::NodeHandle nh_private)
    : nh_{nh}, nh_private_{nh_private} {}

DualForearm::~DualForearm() {
    for (size_t i = 0; i < sizeof(left_motors_) / sizeof(left_motors_[0]);
         i++) {
        left_motors_[i].motor->set_motor_stop_mode();
    }
    for (size_t i = 0; i < sizeof(right_motors_) / sizeof(right_motors_[0]);
         i++) {
        right_motors_[i].motor->set_motor_stop_mode();
    }
}

bool DualForearm::configure(void) {
    ROS_INFO("%s()", __func__);

    if (!nh_private_.getParam("can_interface", can_if_)) {
        ROS_FATAL("can_interface not defined!");
        return false;
    }
    nh_private_.param("ctrl_mode", ctrl_mode_,
                      1);  // Motor control mode, 1: MIT, 2: Servo position
    nh_private_.param("publish_freq", pub_freq_, 50);

    if (!nh_private_.getParam("left_joints", left_joint_list_)) {
        ROS_FATAL("left_joints not defined!");
        return false;
    }

    if (!nh_private_.getParam("left_joint_directions", left_joint_direction_)) {
        ROS_FATAL("left_joint_directions not defined!");
        return false;
    }

    if (left_joint_list_.size() != left_joint_direction_.size()) {
        ROS_ERROR("Left joint list and directions size mismatch!");
        return false;
    }

    nh_private_.param("left_joint_cmd_topic", left_cmd_topic_,
                      std::string("left_joint_cmd"));  //注意std::string
    nh_private_.param("left_joint_state_topic", left_state_topic_,
                      std::string("left_joint_state"));

    if (!nh_private_.getParam("right_joints", right_joint_list_)) {
        ROS_FATAL("right_joints not defined!");
        return false;
    }

    if (!nh_private_.getParam("right_joint_directions",
                              right_joint_direction_)) {
        ROS_FATAL("right_joint_directions not defined!");
        return false;
    }

    if (right_joint_list_.size() != right_joint_direction_.size()) {
        ROS_ERROR("Left joint list and directions size mismatch!");
        return false;
    }

    nh_private_.param("right_joint_cmd_topic", right_cmd_topic_,
                      std::string("right_joint_cmd"));
    nh_private_.param("right_joint_state_topic", right_state_topic_,
                      std::string("right_joint_state"));

    left_state_pub_.reset(
        new realtime_tools::RealtimePublisher<sensor_msgs::JointState>{
            nh_private_, left_state_topic_, 1});
    left_cmd_sub_ = nh_.subscribe<sensor_msgs::JointState>(
        left_cmd_topic_, 1,
        [this](const sensor_msgs::JointState::ConstPtr& msg) {
            this->left_cmd_callback(msg);
        });

    right_state_pub_.reset(
        new realtime_tools::RealtimePublisher<sensor_msgs::JointState>{
            nh_private_, right_state_topic_, 1});
    right_cmd_sub_ = nh_.subscribe<sensor_msgs::JointState>(
        right_cmd_topic_, 1,
        [this](const sensor_msgs::JointState::ConstPtr& msg) {
            this->right_cmd_callback(msg);
        });

    return true;
}

bool DualForearm::init(void) {
    ROS_INFO("%s()", __func__);
    try {
        bus_.reset(new CanBus{can_if_});
    } catch (std::exception const& ex) {
        ROS_ERROR("init failed!");
        return false;
    }

    bool left_connected = true, right_connected = true;
    for (size_t i = 0; i < sizeof(left_motors_) / sizeof(left_motors_[0]);
         i++) {
        left_motors_[i].motor.reset(new taihu_motor::taihuMotor(
            bus_, (uint32_t)left_joint_list_[i], left_joint_direction_[i]));
        if (left_motors_[i].motor->connect()) {
            ROS_INFO("motor(id=%d) connect successfully.", left_joint_list_[i]);
        } else {
            left_connected = false;
            ROS_WARN("motor(id=%d) failed to connect.", left_joint_list_[i]);
        }
    }
    for (size_t i = 0; i < sizeof(right_motors_) / sizeof(right_motors_[0]);
         i++) {
        right_motors_[i].motor.reset(new taihu_motor::taihuMotor(
            bus_, (uint32_t)right_joint_list_[i], right_joint_direction_[i]));
        if (right_motors_[i].motor->connect()) {
            ROS_INFO("motor(id=%d) connect successfully.",
                     right_joint_list_[i]);
        } else {
            right_connected = false;
            ROS_WARN("motor(id=%d) failed to connect.", right_joint_list_[i]);
        }
    }

    return left_connected & right_connected;
}

bool DualForearm::run(void) {
    if (configure()) {
        do {
            if (init()) {
                loop_thread_ = std::thread(&DualForearm::loop_task, this);
                loop_thread_.join();
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        } while (ros::ok());
    }

    return true;
}

void DualForearm::loop_task(void) {
    const auto timeout_ms = std::chrono::milliseconds(1000 / pub_freq_);
    bool pub_flag = false;

    sensor_msgs::JointState right_cmd;
    std::unique_lock<std::mutex> right_lock(right_cmd_mutex_, std::defer_lock);

    bool right_flag = false, right_mark = false, right_started = false;

    sensor_msgs::JointState left_cmd;
    std::unique_lock<std::mutex> left_lock(left_cmd_mutex_, std::defer_lock);
    bool left_flag = false, left_mark = false, left_started = false;

    ROS_INFO("%s()", __func__);

    while (ros::ok()) {
        static auto last_pub_tp = std::chrono::steady_clock::now();
        auto end_tp = last_pub_tp + timeout_ms;
        bool exit_loop = false;
        do {
            if (right_lock.try_lock()) {
                if (right_cmd_vect_.size() > 0) {
                    right_cmd = right_cmd_vect_[right_cmd_vect_.size() - 1];

                    right_cmd_vect_.clear();
                    right_flag = true;
                    exit_loop = true;
                    right_mark = true;
                    right_started = true;
                }
                right_lock.unlock();
            }
            if (left_lock.try_lock()) {
                if (left_cmd_vect_.size() > 0) {
                    left_cmd = left_cmd_vect_[left_cmd_vect_.size() - 1];

                    left_cmd_vect_.clear();
                    left_flag = true;
                    exit_loop = true;
                    left_mark = true;
                    left_started = true;
                }
                left_lock.unlock();
            }
            if (std::chrono::steady_clock::now() >= end_tp) {
                exit_loop = true;
                pub_flag = true;
            }
            if (!exit_loop) {
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            } else {
                break;
            }
        } while (true);

        // Update timepoint before any operations.
        if (pub_flag) {
            last_pub_tp = std::chrono::steady_clock::now();
        }
        try {
            // Send control command to motor
            if (right_flag || (pub_flag && !right_mark)) {
                right_flag = false;
                switch (ctrl_mode_) {
                    case taihu_motor::SERVO_POS_MODE:
                        if (right_started) {
                            for (size_t i = 0; i < right_cmd.position.size();
                                 i++) {
                                right_motors_[i].motor->control_servo_position(
                                    right_cmd.position[i], 0, 0);
                            }
                        }
                        break;

                    case taihu_motor::MIT_MODE:
                    default:
                        if (right_started) {
                            for (size_t i = 0; i < right_cmd.position.size();
                                 i++) {
                                right_motors_[i].motor->control_mit(
                                    right_cmd.position[i], right_cmd.effort[i]);
                            }
                        }
                        break;
                }
            }
            if (left_flag || (pub_flag && !left_mark)) {
                left_flag = false;
                switch (ctrl_mode_) {
                    case taihu_motor::SERVO_POS_MODE:
                        if (left_started) {
                            for (size_t i = 0; i < left_cmd.position.size();
                                 i++) {
                                left_motors_[i].motor->control_servo_position(
                                    left_cmd.position[i], 0, 0);
                            }
                        }
                        break;

                    case taihu_motor::MIT_MODE:
                    default:
                        if (left_started) {
                            for (size_t i = 0; i < left_cmd.position.size();
                                 i++) {
                                left_motors_[i].motor->control_mit(
                                    left_cmd.position[i], left_cmd.effort[i]);
                            }
                        }
                        break;
                }
            }
        } catch (...) {
            ROS_ERROR("Bus error!");
            break;  //执行 break;，跳出 while (ros::ok()) 循环,loop_task()
                    //结束，线程退出,run函数的loop_thread_.join() 完成
        }

        // Publish motor states
        if (pub_flag) {
            right_mark = false;
            left_mark = false;
            pub_flag = false;

            // Publish current position
            sensor_msgs::JointState right_state_msg;
            right_state_msg.header.stamp = ros::Time::now();
            right_state_msg.name.resize(4);
            right_state_msg.position.resize(4);
            right_state_msg.velocity.resize(4);
            right_state_msg.effort.resize(4);
            right_state_msg.position[0] =
                right_motors_[0].motor->get_position();
            right_state_msg.position[1] =
                right_motors_[1].motor->get_position();
            right_state_msg.position[2] =
                right_motors_[2].motor->get_position();
            right_state_msg.position[3] =
                right_motors_[3].motor->get_position();
            right_state_msg.velocity[0] =
                right_motors_[0].motor->get_velocity();
            right_state_msg.velocity[1] =
                right_motors_[1].motor->get_velocity();
            right_state_msg.velocity[2] =
                right_motors_[2].motor->get_velocity();
            right_state_msg.velocity[3] =
                right_motors_[3].motor->get_velocity();
            right_state_pub_->lock();
            right_state_pub_->msg_ = right_state_msg;
            right_state_pub_->unlockAndPublish();

            sensor_msgs::JointState left_state_msg;
            left_state_msg.name.resize(4);
            left_state_msg.position.resize(4);
            left_state_msg.velocity.resize(4);
            left_state_msg.effort.resize(4);
            left_state_msg.position[0] = left_motors_[0].motor->get_position();
            left_state_msg.position[1] = left_motors_[1].motor->get_position();
            left_state_msg.position[2] = left_motors_[2].motor->get_position();
            left_state_msg.position[3] = left_motors_[3].motor->get_position();
            left_state_msg.velocity[0] = left_motors_[0].motor->get_velocity();
            left_state_msg.velocity[1] = left_motors_[1].motor->get_velocity();
            left_state_msg.velocity[2] = left_motors_[2].motor->get_velocity();
            left_state_msg.velocity[3] = left_motors_[3].motor->get_velocity();
            left_state_pub_->lock();
            left_state_pub_->msg_ = left_state_msg;
            left_state_pub_->unlockAndPublish();
        }

        std::this_thread::sleep_for(std::chrono::microseconds(100));  // 100us
    }
}

void DualForearm::left_cmd_callback(
    const sensor_msgs::JointState::ConstPtr& msg) {
    std::unique_lock<std::mutex> mlock(left_cmd_mutex_);
    left_cmd_vect_.push_back(*msg);
    mlock.unlock();
}

void DualForearm::right_cmd_callback(
    const sensor_msgs::JointState::ConstPtr& msg) {
    std::unique_lock<std::mutex> mlock(right_cmd_mutex_);
    right_cmd_vect_.push_back(*msg);
    mlock.unlock();
}
};  // namespace taihu_motor
