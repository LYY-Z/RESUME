#include <thread>
#include <ros/ros.h>

#include "chassis.h"

namespace semotor
{
  Chassis::Chassis(ros::NodeHandle nh, ros::NodeHandle nh_private) : nh_{ nh }, nh_private_{ nh_private }   
{
}

Chassis::~Chassis()
{
}

bool Chassis::configure(void)
{
  ROS_INFO("%s()", __func__);

  
  if (!nh_private_.getParam("can_interface", can_if_))
  {
    ROS_FATAL("can_interface not defined!");
    return false;
  }
  
  nh_private_.param("publish_freq", pub_freq_, 50);

  if (!nh_private_.getParam("chassis_motors", chassis_motors_list_))
  {
    ROS_FATAL("chassis_motors not defined!");
    return false;
  }
  // resize 容器，确保后面 chassis_motors_[i] 不越界
  chassis_motors_.resize(chassis_motors_list_.size());

  nh_private_.param("chassis_cmd_topic", chassis_cmd_topic_, std::string("chassis_cmd_topic")); 
  nh_private_.param("chassis_state_topic", chassis_state_topic_, std::string("chassis_state_topic"));

  chassis_state_pub_.reset(
    new realtime_tools::RealtimePublisher<sensor_msgs::JointState>{ nh_private_, chassis_state_topic_, 1 });
  chassis_cmd_sub_ = nh_.subscribe<my_robot::semotorCommand>(
  chassis_cmd_topic_, 1, [this](const my_robot::semotorCommandConstPtr& msg) { this->chassis_cmd_callback(msg); });

  return true;
}

bool Chassis::init(void)
{
  ROS_INFO("%s()", __func__);
  try
  {
    bus_.reset(new CanBus{ can_if_ }); 
  }
  catch (std::exception const& ex)
  {
    ROS_ERROR("init failed: %s", ex.what());
    return false;
  }

///[251030] 发模式->延时1ms->发使能->根据需要发位置/速度值
bool chassis_connected = true;
for (size_t i = 0; i < chassis_motors_list_.size(); i++)
{
  //每个 SEMOTOR 对象表示一台电机
  chassis_motors_[i].motor.reset(new semotor::SEMOTOR{ bus_, (uint32_t)chassis_motors_list_[i] });
  // if (chassis_motors_[i].motor->connect())
  // {
  //   ROS_INFO("motor(id=%d) connect successfully.", chassis_motors_list_[i]);
  // }
  // else
  // {
  //   chassis_connected = false;
  //   ROS_WARN("motor(id=%d) failed to connect.", chassis_motors_list_[i]);
  // }
  // std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

nh_private_.param("mode", mode_, IMPEDANCE);

for (size_t i = 0; i < chassis_motors_list_.size(); i++)
{
  switch(mode_)
  {
    case IMPEDANCE:
      chassis_motors_[i].motor->set_mode(IMPEDANCE);
      break;
    case SPEED:
      chassis_motors_[i].motor->set_mode(SPEED);
      break;
    case POSITION:
      chassis_motors_[i].motor->set_mode(POSITION);
      break;
    default:
      std::cerr << "Invalid mode!" << std::endl;
      break;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

bool chassis_enabled = true;
for (size_t i = 0; i < chassis_motors_list_.size(); i++)
{
  //每个 SEMOTOR 对象表示一台电机
  //chassis_motors_[i].motor.reset(new semotor::SEMOTOR{ bus_, (uint32_t)chassis_motors_list_[i] });
  if (chassis_motors_[i].motor->enable())
  {
    ROS_INFO("motor(id=%d) eable successfully.", chassis_motors_list_[i]);
  }
  else
  {
    chassis_enabled = false;
    ROS_WARN("motor(id=%d) failed to enable.", chassis_motors_list_[i]);
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

return true; 
}

bool Chassis::run(void)
{
  if (configure())
  {
    do
    {
      if (init()) //循环连接设备，提升稳定性
      {
        loop_thread_ = std::thread(&Chassis::loop_task, this); 
        loop_thread_.join(); 
    }
      std::this_thread::sleep_for(std::chrono::seconds(1));
    } while (ros::ok()); 
  }

  return true;
}

void Chassis::loop_task(void)
{
  const auto timeout_ms = std::chrono::milliseconds(1000 / pub_freq_);
  bool pub_flag = false;  //达到发布周期

  my_robot::semotorCommand semotor_cmd; //保存本次要发送到电机的命令（最后一个/最新的命令）
  std::unique_lock<std::mutex> chassis_cmd_lock(chassis_cmd_mutex_, std::defer_lock); 

  bool chassis_flag = false; //本轮有新命令需下发
  bool chassis_mark = false; //本轮已处理过一次命令，避免重复发送
  // bool chassis_started = false; //是否曾发送过命令，判断发保持 or 全0

  ROS_INFO("%s()", __func__);

  while (ros::ok()) 
  {
    
    static auto last_pub_tp = std::chrono::steady_clock::now();
    auto end_tp = last_pub_tp + timeout_ms;
    bool exit_loop = false;
    do //有收到控制命令，或 到时间需要发布状态，才会跳出循环
    {
      if (chassis_cmd_lock.try_lock()) 
      {
        if (chassis_cmd_vect_.size() > 0) //判断命令缓存中是否有未处理的命令,若有 → 执行提取 + 清空 + 设置标志
        {

          semotor_cmd = chassis_cmd_vect_[chassis_cmd_vect_.size() - 1]; //取出最新指令

          chassis_cmd_vect_.clear(); //清空缓存队列(不处理积压命令)
          chassis_flag = true; 
          exit_loop = true;
          chassis_mark = true;
          // chassis_started = true; 
        }
        chassis_cmd_lock.unlock(); 
      }

      if (std::chrono::steady_clock::now() >= end_tp) //到达发布周期
      {
        exit_loop = true;
        pub_flag = true; //需要更新时间戳
      }

      if (!exit_loop)
      {
        std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
      else
      {
        break;
      }

    } while (true);

    if (pub_flag) //到达发布周期
    {
      last_pub_tp = std::chrono::steady_clock::now(); //更新时间戳
    }
    try
    {
      // ROS_INFO("OK!!!!!!!!!!!");
      // Send control command to motor
      if (chassis_flag) //本轮有收到消息
      {
        chassis_flag = false;
        for (size_t i = 0; i < chassis_motors_list_.size(); i++)
        {
          // chassis_motors_[i].motor->set_motor_para_bt(semotor_cmd.p1,semotor_cmd.p2,semotor_cmd.p3,semotor_cmd.p4,semotor_cmd.p5,semotor_cmd.mode,semotor_cmd.id);

          switch(mode_)
          {
            case IMPEDANCE:
              chassis_motors_[i].motor->set_motor_para_bt(
                semotor_cmd.p_des[i], semotor_cmd.v_des[i], semotor_cmd.p_kp[i], semotor_cmd.p_kd[i], semotor_cmd.t_ff[i], mode_, semotor_cmd.id[i]);
              break;
            case SPEED:
              chassis_motors_[i].motor->set_motor_para_bt(
                semotor_cmd.v_des[i], semotor_cmd.v_kp[i], NAN, NAN, semotor_cmd.v_ki[i], mode_, semotor_cmd.id[i]);
              break;
            case POSITION:
              chassis_motors_[i].motor->set_motor_para_bt(
                semotor_cmd.p_des[i], semotor_cmd.v_kp[i], semotor_cmd.p_kp[i], semotor_cmd.p_kd[i], semotor_cmd.v_ki[i], mode_, semotor_cmd.id[i]);
              break;
          }
        }
        
      }

    }
    catch (...)
    {
      ROS_ERROR("Bus error!");
      break; //执行 break;，跳出 while (ros::ok()) 循环,loop_task() 结束，线程退出,run函数的loop_thread_.join() 完成
    }

    // Publish motor states
    if (pub_flag)
    {
      // right_mark = false;
      // left_mark = false;
      pub_flag = false;

      sensor_msgs::JointState chassis_state_msg;
      chassis_state_msg.name.clear();
      chassis_state_msg.position.clear();
      chassis_state_msg.velocity.clear();
      chassis_state_msg.effort.clear();
      
      int idx = 1;
      for (auto& m : chassis_motors_) 
      {
        chassis_state_msg.header.stamp =  ros::Time::now();
        chassis_state_msg.name.push_back("motor_" + std::to_string(idx++));
        chassis_state_msg.position.push_back(static_cast<double>(m.motor->get_position()));
        chassis_state_msg.velocity.push_back(static_cast<double>(m.motor->get_velocity()));
        chassis_state_msg.effort.push_back(static_cast<double>(m.motor->get_torque()));
      }
      
      chassis_state_pub_->trylock();
      chassis_state_pub_->msg_ = chassis_state_msg;
      chassis_state_pub_->unlockAndPublish();
    }

    std::this_thread::sleep_for(std::chrono::microseconds(100)); //100us
  }
}

void Chassis::chassis_cmd_callback(const my_robot::semotorCommandConstPtr& msg)
{
  my_robot::semotorCommand temp_msg;
  temp_msg = *msg;

  std::unique_lock<std::mutex> mlock(chassis_cmd_mutex_);
  chassis_cmd_vect_.push_back(temp_msg);
  mlock.unlock();

  // ROS_INFO("chassis_cmd_recv, p_des:%f, v_des:%f, p_kp:%f, p_kd:%f, v_kp:%f, v_ki:%f, t_ff:%f, mode:%d, id:%d",
  //   msg->p_des[0], msg->v_des[0], msg->p_kp[0], msg->p_kd[0], msg->v_kp[0], msg->v_ki[0], msg->t_ff[0], msg->mode[0], msg->id[0]);
  // ROS_INFO("chassis_cmd_recv, p_des:%f, v_des:%f, p_kp:%f, p_kd:%f, v_kp:%f, v_ki:%f, t_ff:%f, mode:%d, id:%d",
  //   msg->p_des[1], msg->v_des[1], msg->p_kp[1], msg->p_kd[1], msg->v_kp[1], msg->v_ki[1], msg->t_ff[1], msg->mode[1], msg->id[1]);
  // ROS_INFO("chassis_cmd_recv, p_des:%f, v_des:%f, p_kp:%f, p_kd:%f, v_kp:%f, v_ki:%f, t_ff:%f, mode:%d, id:%d",
  //   msg->p_des[2], msg->v_des[2], msg->p_kp[2], msg->p_kd[2], msg->v_kp[2], msg->v_ki[2], msg->t_ff[2], msg->mode[2], msg->id[2]);
}

};  // namespace semotor
