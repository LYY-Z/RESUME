#ifndef __CHASSIS_H
#define __CHASSIS_H

#include <thread>
#include <realtime_tools/realtime_publisher.h>
#include "can_bus.h"  // CanBus 类

#include "semotor.h"
#include <sensor_msgs/JointState.h>
#include <my_robot/semotorCommand.h>

namespace semotor
{
typedef struct MotorParam
{
  std::unique_ptr<semotor::SEMOTOR> motor;
  // int ctrl_mode;
  // float kp;
  // float kd;
  // float dq;
  // float tau;
  // uint16_t sp_spd;  // *10RPM
  // uint16_t sp_cur;  // *10A
} MotorParam_t; 

class Chassis
{
  constexpr static float PI = std::acos(-1.0);

public:
Chassis(ros::NodeHandle nh, ros::NodeHandle nh_private);
  ~Chassis();
  bool configure(void);
  bool init(void);
  bool run(void);

private:
  ros::NodeHandle nh_, nh_private_;
  std::thread loop_thread_; 

  //
  std::string can_if_;
  int mode_;
  std::shared_ptr<CanBus> bus_; //定义一个智能指针 bus_，它可以指向一个 CanBus 类型的对象，并且是共享所有权的
  int pub_freq_;
  // int ctrl_mode_;

  // 控制类中相关成员变量的汇总定义
  ///MotorParam_t chassis_motors_[3];
  std::vector<MotorParam_t> chassis_motors_;
  std::vector<int> chassis_motors_list_; 
  std::string chassis_cmd_topic_, chassis_state_topic_;
  std::unique_ptr<realtime_tools::RealtimePublisher<sensor_msgs::JointState>> chassis_state_pub_; 
  ros::Subscriber chassis_cmd_sub_; 
  std::vector<my_robot::semotorCommand> chassis_cmd_vect_; //命令缓存
  std::mutex chassis_cmd_mutex_; 

  void loop_task(void);
  void chassis_cmd_callback(const my_robot::semotorCommandConstPtr& msg);
};

};  // namespace semotor

#endif  // __CHASSIS_H