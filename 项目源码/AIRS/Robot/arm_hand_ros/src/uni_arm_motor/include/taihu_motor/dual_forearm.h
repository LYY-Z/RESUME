#ifndef __DUAL_FOREARM_H
#define __DUAL_FOREARM_H

#include <realtime_tools/realtime_publisher.h>
#include <sensor_msgs/JointState.h>

#include <thread>

#include "taihu_motor/taihu_motor.h"

namespace taihu_motor {
typedef struct MotorParam {
    std::unique_ptr<taihu_motor::taihuMotor> motor;
    int ctrl_mode;
} MotorParam_t;

class DualForearm {
    constexpr static float PI = std::acos(-1.0);

   public:
    DualForearm(ros::NodeHandle nh, ros::NodeHandle nh_private);
    ~DualForearm();
    bool configure(void);
    bool init(void);
    bool run(void);

   private:
    ros::NodeHandle nh_, nh_private_;
    std::thread loop_thread_;

    std::string can_if_;
    std::shared_ptr<CanBus> bus_;
    int pub_freq_;
    int ctrl_mode_;

    MotorParam_t left_motors_[4];
    std::vector<int> left_joint_list_;
    std::vector<int> left_joint_direction_;
    std::string left_cmd_topic_, left_state_topic_;
    std::unique_ptr<realtime_tools::RealtimePublisher<sensor_msgs::JointState>>
        left_state_pub_;
    ros::Subscriber left_cmd_sub_;
    std::vector<sensor_msgs::JointState> left_cmd_vect_;
    std::mutex left_cmd_mutex_;

    MotorParam_t right_motors_[4];
    std::vector<int> right_joint_list_;
    std::vector<int> right_joint_direction_;
    std::string right_cmd_topic_, right_state_topic_;
    std::unique_ptr<realtime_tools::RealtimePublisher<sensor_msgs::JointState>>
        right_state_pub_;
    ros::Subscriber right_cmd_sub_;
    std::vector<sensor_msgs::JointState> right_cmd_vect_;
    std::mutex right_cmd_mutex_;

    void loop_task(void);
    void left_cmd_callback(const sensor_msgs::JointState::ConstPtr& msg);
    void right_cmd_callback(const sensor_msgs::JointState::ConstPtr& msg);
};

};  // namespace taihu_motor

#endif  // __DUAL_FOREARM_H