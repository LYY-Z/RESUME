#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <memory>
#include <fstream>

#include <XmlRpcValue.h>
#include "ros/ros.h"
#include "sensor_msgs/Imu.h"
#include "geometry_msgs/Pose2D.h"
#include "geometry_msgs/Twist.h"
#include "std_msgs/Header.h"
#include "std_msgs/Float64.h"
#include "std_srvs/SetBool.h"
#include "chassis_controller/semotorCommand.h"
#include "sensor_msgs/JointState.h"

// 自定义服务消息头文件
#include "chassis_controller/SetOtherParams.h"

// 包含自定义滤波器和PID控制器
#include <chassis_controller/filters.h>
#include <chassis_controller/pid_controller.h>

// transforms3d功能的替代实现
namespace tf {
    // 从四元数转换为欧拉角 (ZYX顺序)
    void quaternionToEuler(const geometry_msgs::Quaternion& q, double& roll, double& pitch, double& yaw) {
        double sinr_cosp = 2 * (q.w * q.x + q.y * q.z);
        double cosr_cosp = 1 - 2 * (q.x * q.x + q.y * q.y);
        roll = std::atan2(sinr_cosp, cosr_cosp);

        double sinp = 2 * (q.w * q.y - q.z * q.x);
        if (std::abs(sinp) >= 1)
            pitch = std::copysign(M_PI / 2, sinp);
        else
            pitch = std::asin(sinp);

        double siny_cosp = 2 * (q.w * q.z + q.x * q.y);
        double cosy_cosp = 1 - 2 * (q.y * q.y + q.z * q.z);
        yaw = std::atan2(siny_cosp, cosy_cosp);
    }
}

class PIDControllerNode {
private:
    // 配置参数
    double R, r, m_torso, g;  // 机器人模型参数
    std::vector<std::vector<double>> fk;  // 3x3矩阵
    std::vector<std::vector<double>> ik;  // 3x3矩阵

    // PID参数存储
    struct PIDParams {
        double Kp, Ki, Kd;
        double i_clamp, o_clamp;
    };
    
    PIDParams x_pid_params_;
    PIDParams y_pid_params_;
    PIDParams roll_pid_params_;
    PIDParams pitch_pid_params_;
    PIDParams yaw_pid_params_;
    PIDParams wheel_pid_params_;
    
    // 控制参数
    int mode_;  // 0: 导纳 1: 速度 2: 位置
    double freq_, dt_;
    double cmd_freq_, cmd_dt_, cmd_smooth_;
    bool enabled_;
    double K_t2v_, K_tff_g_, K_tff_a_;

    // 目标值
    double x_d_, y_d_, vx_d_, vy_d_, roll_d_, pitch_d_, yaw_d_, yaw_angular_d_;

    // 校正参数
    double roll_bias_, pitch_bias_, yaw_bias_;
    double x_com_, y_com_, vx_com_, vy_com_;

    // 机器人状态
    double roll_, pitch_, yaw_, roll_angular_, pitch_angular_, yaw_angular_;
    double x_, y_, vx_, vy_;

    // ROS通信
    ros::Publisher cmd_pub_, vel_pub_, pos_pub_;
    ros::Subscriber imu_sub_, joint_sub_, cmd_vel_sub_, arm_compensation_pos_sub_, arm_compensation_vel_sub_;
    ros::ServiceServer enable_srv_, set_params_srv_;

    // 时间管理
    ros::Time last_time_;

    // 在这里声明滤波器和PID控制器（在readConfig之后再初始化）
    ImuFilter imu_filter_;
    JointStateFilter wheel_state_filter_;
    SemotorCommandFilter semotor_command_filter_;
    Pose2DFilter pose2d_filter_;
    
    PIDController x_controller_;
    PIDController y_controller_;
    PIDController pitch_controller_;
    PIDController roll_controller_;
    PIDController yaw_controller_;
    PIDController wheel_controller_;

public:
    PIDControllerNode(int mode = 1, double freq = 100.0, double cmd_freq = 10.0, double cmd_smooth = 0.25) : 
        mode_(mode), enabled_(false),
        freq_(freq), dt_(1.0 / freq), 
        cmd_freq_(cmd_freq), cmd_dt_(1.0 / cmd_freq), cmd_smooth_(cmd_smooth),
        x_d_(0.0), y_d_(0.0), vx_d_(0.0), vy_d_(0.0),
        roll_d_(0.0), pitch_d_(0.0), yaw_d_(0.0), yaw_angular_d_(0.0),
        roll_bias_(0.0), pitch_bias_(0.0), yaw_bias_(0.0),        
        x_com_(0.0), y_com_(0.0), vx_com_(0.0), vy_com_(0.0),
        roll_(0.0), pitch_(0.0), yaw_(0.0), roll_angular_(0.0), pitch_angular_(0.0), yaw_angular_(0.0),
        x_(0.0), y_(0.0), vx_(0.0), vy_(0.0),
        g(9.81),
        // 初始化PID控制器（临时值，将在readConfig和initializeControllers中被覆盖）
        x_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0),
        y_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0),
        pitch_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0, true),
        roll_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0, true),
        yaw_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0, true),
        wheel_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0),
        // 初始化滤波器（临时值，将在initializeFilters中被覆盖）
        imu_filter_(0.8, 0.0, freq),
        wheel_state_filter_(3, 0.0, 0.8, 0.0, freq),
        semotor_command_filter_(3, 0.0, 0.8, 0.0, freq) {

        // 读取配置参数
        readConfig();

        // 重新初始化PID控制器（因为参数已从配置文件加载）
        initializeControllers();

        // 重新初始化滤波器（因为参数已从配置文件加载）
        initializeFilters();

        // 初始化ROS通信
        initializeROS();
        
        if (mode_ == 0)
            ROS_INFO_STREAM("Controller use IMPEDANCE MODE to control wheels. K_t2v=" << K_t2v_ << ", freq=" << freq_);
        else if (mode_ == 1)
            ROS_INFO_STREAM("Controller use VELOCITY MODE to control wheels. K_t2v=" << K_t2v_ << ", freq=" << freq_);
        else if (mode_ == 2)
            ROS_INFO_STREAM("Controller use POSITION MODE to control wheels. K_t2v=" << K_t2v_ << ", freq=" << freq_);
        else
            ROS_ERROR_STREAM("Controller MODE use wrong number: " << mode_);
    }

private:
    void readConfig() {
        ros::NodeHandle nh;  // 全局命名空间

        // ===== 读取模型参数 =====

        // 标量参数
        nh.getParam("R", R);
        nh.getParam("r", r);
        nh.getParam("M", m_torso);

        // 使用 XmlRpcValue读取 fk 和 ik
        XmlRpc::XmlRpcValue fk_rpc, ik_rpc;

        if (nh.getParam("fk", fk_rpc) && fk_rpc.getType() == XmlRpc::XmlRpcValue::TypeArray) {
            fk.clear();
            for (int i = 0; i < fk_rpc.size(); ++i) {
                if (fk_rpc[i].getType() != XmlRpc::XmlRpcValue::TypeArray) {
                    ROS_ERROR("fk[%d] is not an array!", i);
                    continue;
                }
                std::vector<double> row;
                for (int j = 0; j < fk_rpc[i].size(); ++j) {
                    if (fk_rpc[i][j].getType() == XmlRpc::XmlRpcValue::TypeDouble ||
                        fk_rpc[i][j].getType() == XmlRpc::XmlRpcValue::TypeInt) {
                        row.push_back(static_cast<double>(fk_rpc[i][j]));
                    } else {
                        ROS_ERROR("fk[%d][%d] is not a number!", i, j);
                        row.push_back(0.0);
                    }
                }
                fk.push_back(row);
            }
            ROS_DEBUG("Loaded fk with %zu rows", fk.size());
        } else {
            ROS_ERROR("Failed to load fk or wrong type");
        }

        if (nh.getParam("ik", ik_rpc) && ik_rpc.getType() == XmlRpc::XmlRpcValue::TypeArray) {
            ik.clear();
            for (int i = 0; i < ik_rpc.size(); ++i) {
                if (ik_rpc[i].getType() != XmlRpc::XmlRpcValue::TypeArray) {
                    ROS_ERROR("ik[%d] is not an array!", i);
                    continue;
                }
                std::vector<double> row;
                for (int j = 0; j < ik_rpc[i].size(); ++j) {
                    if (ik_rpc[i][j].getType() == XmlRpc::XmlRpcValue::TypeDouble ||
                        ik_rpc[i][j].getType() == XmlRpc::XmlRpcValue::TypeInt) {
                        row.push_back(static_cast<double>(ik_rpc[i][j]));
                    } else {
                        ROS_ERROR("ik[%d][%d] is not a number!", i, j);
                        row.push_back(0.0);
                    }
                }
                ik.push_back(row);
            }
            ROS_DEBUG("Loaded ik with %zu rows", ik.size());
        } else {
            ROS_ERROR("Failed to load ik or wrong type");
        }

        // ===== 读取 PID 和其他参数=====
        std::string base = "controllers";

        auto loadPID = [&](const std::string& ctrl_name, auto& pid_struct) {
            nh.getParam(base + "/" + ctrl_name + "/Kp", pid_struct.Kp);
            nh.getParam(base + "/" + ctrl_name + "/Ki", pid_struct.Ki);
            nh.getParam(base + "/" + ctrl_name + "/Kd", pid_struct.Kd);
            nh.getParam(base + "/" + ctrl_name + "/i_clamp", pid_struct.i_clamp);
            nh.getParam(base + "/" + ctrl_name + "/o_clamp", pid_struct.o_clamp);
        };

        loadPID("XLoop", x_pid_params_);
        loadPID("YLoop", y_pid_params_);
        loadPID("RollLoop", roll_pid_params_);
        loadPID("PitchLoop", pitch_pid_params_);
        loadPID("YawLoop", yaw_pid_params_);
        loadPID("WheelVelocityLoop", wheel_pid_params_);

        nh.getParam(base + "/Others/t2v", K_t2v_);
        nh.getParam(base + "/Others/tff_g", K_tff_g_);
        nh.getParam(base + "/Others/tff_a", K_tff_a_);

        ROS_INFO("Config loaded successfully.");
    }

    void initializeControllers() {
        // 使用已读取的参数创建PID控制器
        x_controller_ = PIDController(
            x_pid_params_.Kp, 
            x_pid_params_.Ki, 
            x_pid_params_.Kd, 
            dt_, 
            x_pid_params_.i_clamp, 
            x_pid_params_.o_clamp,
            false,
            "/XLoop/set_parameters"
        );

        y_controller_ = PIDController(
            y_pid_params_.Kp, 
            y_pid_params_.Ki, 
            y_pid_params_.Kd, 
            dt_, 
            y_pid_params_.i_clamp, 
            y_pid_params_.o_clamp,
            false,
            "/YLoop/set_parameters"
        );

        roll_controller_ = PIDController(
            roll_pid_params_.Kp, 
            roll_pid_params_.Ki, 
            roll_pid_params_.Kd, 
            dt_, 
            roll_pid_params_.i_clamp, 
            roll_pid_params_.o_clamp,
            true,
            "/RollLoop/set_parameters"
        );

        pitch_controller_ = PIDController(
            pitch_pid_params_.Kp, 
            pitch_pid_params_.Ki, 
            pitch_pid_params_.Kd, 
            dt_, 
            pitch_pid_params_.i_clamp, 
            pitch_pid_params_.o_clamp,
            true,
            "/PitchLoop/set_parameters"
        );

        yaw_controller_ = PIDController(
            yaw_pid_params_.Kp, 
            yaw_pid_params_.Ki, 
            yaw_pid_params_.Kd, 
            dt_, 
            yaw_pid_params_.i_clamp, 
            yaw_pid_params_.o_clamp,
            true,
            "/YawLoop/set_parameters"
        );

        wheel_controller_ = PIDController(
            wheel_pid_params_.Kp, 
            wheel_pid_params_.Ki, 
            wheel_pid_params_.Kd, 
            dt_, 
            wheel_pid_params_.i_clamp, 
            wheel_pid_params_.o_clamp,
            false,
            "/WheelVelocityLoop/set_parameters"
        );
    }

    void initializeFilters() {
        double gyro_cutoff = 0.8;  // Hz
        double wheel_cutoff = 0.8; // Hz
        double pos_cutoff = 0.8; // Hz
        
        // 重新创建滤波器实例
        imu_filter_ = ImuFilter(gyro_cutoff, 0.0, freq_);
        wheel_state_filter_ = JointStateFilter(3, 0.0, wheel_cutoff, 0.0, freq_);
        semotor_command_filter_ = SemotorCommandFilter(3, 0.0, wheel_cutoff, 0.0, freq_);
        pose2d_filter_ = Pose2DFilter(pos_cutoff, 0.0, freq_);
    }

    void initializeROS() {
        ros::NodeHandle nh;
        
        cmd_pub_ = nh.advertise<chassis_controller::semotorCommand>("/chassis_cmd_topic", 1);
        vel_pub_ = nh.advertise<geometry_msgs::Pose2D>("/controller_vel", 1);
        pos_pub_ = nh.advertise<geometry_msgs::Pose2D>("/controller_pos", 1);
        
        imu_sub_ = nh.subscribe("/imu/data", 1, &PIDControllerNode::imuCallback, this);
        joint_sub_ = nh.subscribe("/chassis_state_topic", 1, &PIDControllerNode::jointCallback, this);
        cmd_vel_sub_ = nh.subscribe("/cmd_vel", 1, &PIDControllerNode::cmdVelCallback, this);
        arm_compensation_pos_sub_ = nh.subscribe("/com_pos", 1, &PIDControllerNode::comPosCallback, this);
        // arm_compensation_vel_sub_ = nh.subscribe("/arm_compensation_vel", 1, &PIDControllerNode::comVelCallback, this);
        
        enable_srv_ = nh.advertiseService("/enable_controller", &PIDControllerNode::enableServiceCallback, this);
        set_params_srv_ = nh.advertiseService("/other/set_parameters", &PIDControllerNode::setParamsServiceCallback, this);

        // 启用控制器
        enable(false);
        // enable(true);
    }

    void imuCallback(const sensor_msgs::Imu::ConstPtr& msg) {
        imu_filter_.filter_imu(*msg);
    }

    void jointCallback(const sensor_msgs::JointState::ConstPtr& msg) {
        wheel_state_filter_.filter_wheel_state(*msg);
    }

    void cmdVelCallback(const geometry_msgs::Twist::ConstPtr& msg) {
        // 更新目标yaw
        // yaw_angular_d_ = msg->angular.z;
        yaw_angular_d_ += cmd_smooth_ * (msg->angular.z - yaw_angular_d_);
        yaw_d_ += msg->angular.z * cmd_dt_;

        // 更新目标速度和位置
        // vx_d_ = msg->linear.x;
        // vy_d_ = msg->linear.y;
        vx_d_ += cmd_smooth_ * (msg->linear.x - vx_d_);
        vy_d_ += cmd_smooth_ * (msg->linear.y - vy_d_);

        std::pair<double, double> body_delta = body2World2D(vx_d_ * cmd_dt_, vy_d_ * cmd_dt_);
        double dx_d = body_delta.first;
        double dy_d = body_delta.second;
        x_d_ += dx_d;
        y_d_ += dy_d;
    }

    void comPosCallback(const geometry_msgs::Pose2D::ConstPtr& msg) {
        // 处理质心位置消息
        geometry_msgs::Pose2D filtered_msg = pose2d_filter_.filter_pose2d(*msg);
        x_com_ = filtered_msg.x;
        y_com_ = filtered_msg.y;
    }

    // void comVelCallback(const geometry_msgs::Pose2D::ConstPtr& msg) {
        // 处理质心速度消息
        // geometry_msgs::Pose2D filtered_msg = pose2d_filter_.filter_pose2d(*msg);
        // vx_com_ = filtered_msg.x;
        // vy_com_ = filtered_msg.y;
    // }

    bool enableServiceCallback(std_srvs::SetBool::Request& req, std_srvs::SetBool::Response& res) {
        try {
            enable(req.data);
            ROS_INFO_STREAM("Enable service called with data: " << req.data);
            res.success = true;
            return true;
        } catch (const std::exception& e) {
            ROS_ERROR_STREAM("Error in enable service callback: " << e.what());
            res.success = false;
            res.message = std::string("Error in enable service callback: ") + e.what();
            return false;
        }
    }

    bool setParamsServiceCallback(chassis_controller::SetOtherParams::Request& req, 
                                 chassis_controller::SetOtherParams::Response& res) {
        try {
            K_t2v_ = req.t2v;
            K_tff_g_ = req.tff_g;
            K_tff_a_ = req.tff_a;
            ROS_INFO_STREAM("Set: t2v=" << req.t2v << ", tff_g=" << req.tff_g << ", tff_a=" << req.tff_a);
            res.success = true;
            return true;
        } catch (const std::exception& e) {
            ROS_ERROR_STREAM("Error in set params service callback: " << e.what());
            res.success = false;
            res.message = std::string("Error in set params service callback: ") + e.what();
            return false;
        }
    }

    void setVelocityCommand(const std::vector<double>& velocities) {
        chassis_controller::semotorCommand cmd_msg;
        
        if (mode_ == 0) {
            // 阻抗控制模式
            cmd_msg.p_des = std::vector<double>(3, 0.0);
            cmd_msg.v_des = velocities;
            cmd_msg.p_kp = std::vector<double>(3, 0.0);
            cmd_msg.p_kd = std::vector<double>(3, wheel_controller_.getKp());
            cmd_msg.t_ff = std::vector<double>(3, 0.0);
            cmd_msg.id = std::vector<int>({1, 2, 3});
        }
        else if (mode_ == 1) {
            // 速度控制模式
            cmd_msg.v_des = velocities;
            cmd_msg.v_kp = std::vector<double>(3, wheel_controller_.getKp());
            cmd_msg.v_ki = std::vector<double>(3, wheel_controller_.getKi());
            cmd_msg.id = std::vector<int>({1, 2, 3});
        }            

        chassis_controller::semotorCommand filtered_cmd = semotor_command_filter_.filter_wheel_cmd(cmd_msg);
        cmd_pub_.publish(filtered_cmd);
    }

    void setZeroVelocityCommand(void) {
        chassis_controller::semotorCommand cmd_msg;
        
        if (mode_ == 0) {
            // 阻抗控制模式
            cmd_msg.p_des = std::vector<double>(3, 0.0);
            cmd_msg.v_des = std::vector<double>(3, 0.0);
            cmd_msg.p_kp = std::vector<double>(3, 0.0);
            cmd_msg.p_kd = std::vector<double>(3, 0.0);
            cmd_msg.t_ff = std::vector<double>(3, 0.0);
            cmd_msg.id = std::vector<int>({1, 2, 3});
        }
        else if (mode_ == 1) {
            // 速度控制模式
            cmd_msg.v_des = std::vector<double>(3, 0.0);
            cmd_msg.v_kp = std::vector<double>(3, 0.0);
            cmd_msg.v_ki = std::vector<double>(3, 0.0);
            cmd_msg.id = std::vector<int>({1, 2, 3});
        }            

        chassis_controller::semotorCommand filtered_cmd = semotor_command_filter_.filter_wheel_cmd(cmd_msg);
        cmd_pub_.publish(filtered_cmd);
    }

    void reset() {
        x_ = y_ = vx_ = vy_ = x_d_ = y_d_ = vx_d_ = vy_d_ = yaw_d_ = yaw_angular_d_ = 0.0;
        x_com_ = y_com_ = vx_com_ = vy_com_ = 0.0;
        
        x_controller_.reset();
        y_controller_.reset();
        roll_controller_.reset();
        pitch_controller_.reset();
        yaw_controller_.reset();
        imu_filter_.reset();
        wheel_state_filter_.reset();
        semotor_command_filter_.reset();
    }

    void enable(bool enable_flag) {
        reset();

        if (enable_flag) {
            ROS_INFO("Waiting for first IMU and JointState messages...");
            ros::Rate rate(freq_ / 10);
            
            // 使用更长时间等待，确保数据到达
            int wait_count = 0;
            const int max_wait = 100; // 最多等待
            
            while ((!imu_filter_.hasData() || !wheel_state_filter_.hasData()) && ros::ok() && wait_count < max_wait) {
                ros::spinOnce();  // 处理回调函数
                rate.sleep();
                wait_count++;
            }
            
            if (!imu_filter_.hasData()) {
                ROS_WARN("No IMU data received after waiting!");
            }
            if (!wheel_state_filter_.hasData()) {
                ROS_WARN("No JointState data received after waiting!");
            }
            
            if (wait_count >= max_wait) {
                ROS_WARN("Timeout waiting for initial data, but continuing anyway...");
            }
            
            // 第一帧yaw置0
            if (imu_filter_.hasData()) {
                sensor_msgs::Imu initial_imu = imu_filter_.getLastFilteredImu();
                double roll, pitch, yaw;
                tf::quaternionToEuler(initial_imu.orientation, roll, pitch, yaw);
                yaw_bias_ = yaw;  // 设置初始偏置
            }

            enabled_ = true;
            ROS_INFO("Control loop started.");
        } else {
            setZeroVelocityCommand();
            enabled_ = false;
            ROS_INFO("Control loop stopped.");
        }
    }

    std::pair<double, double> body2World2D(double x, double y) {
        double s = std::sin(yaw_);
        double c = std::cos(yaw_);
        return std::make_pair(c * x - s * y, c * y + s * x);
    }

    std::pair<double, double> world2Body2D(double x, double y) {
        double s = std::sin(yaw_);
        double c = std::cos(yaw_);
        return std::make_pair(c * x + s * y, c * y - s * x);
    }

public:
    void controlLoop(const ros::TimerEvent&) {
        if (!ros::ok()) return;

        // ===== 1. 先进行各种状态判断 =====
        if (!enabled_) return;

        bool imu_has_data = imu_filter_.hasData();
        bool joint_has_data = wheel_state_filter_.hasData();

        if (!imu_has_data || !joint_has_data) {
            ROS_WARN_THROTTLE(1.0, "Waiting for IMU and JointState messages... IMU: %s, Joint: %s", 
                            imu_has_data ? "OK" : "NO", joint_has_data ? "OK" : "NO");
            // reset();
            return;
        }

        // 获取当前 IMU 和 轮子 状态
        sensor_msgs::Imu imu_data = imu_filter_.getLastFilteredImu();
        sensor_msgs::JointState joint_data = wheel_state_filter_.getLastFilteredJointState();

        // 获取姿态角
        double roll, pitch, yaw;
        tf::quaternionToEuler(imu_data.orientation, roll, pitch, yaw);

        roll_ = roll - roll_bias_;
        pitch_ = pitch - pitch_bias_;
        yaw_ = yaw - yaw_bias_;

        // 判断没有跌倒
        if (std::abs(roll_) > 0.5 || std::abs(pitch_) > 0.5) {
            ROS_WARN_THROTTLE(1.0, "Robot is falling over! roll_: %.3f, pitch_: %.3f", roll_, pitch_);
            reset();
            return;
        }
        
        // ===== 2. 位置和速度状态估计 =====
        // 全向轮角速度
        std::vector<double> joint_velocities(joint_data.velocity.begin(), joint_data.velocity.end());
        std::vector<double> angular(3, 0.0);
        
        // 运动学正解计算球轮角速度
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                angular[i] += fk[i][j] * joint_velocities[j];
            }
        }

        // 根据球轮半径计算线速度
        vx_ = -R * angular[1];
        vy_ = R * angular[0];

        // 将机体速度转为世界系位置差分量，并积分计算位置
        std::pair<double, double> body_delta = body2World2D(vx_ * dt_, vy_ * dt_);
        double dx = body_delta.first;
        double dy = body_delta.second;
        x_ += dx;
        y_ += dy;

        // 发布速度和位置
        geometry_msgs::Pose2D vel_msg, pos_msg;
        vel_msg.x = vx_;
        vel_msg.y = vy_;
        vel_msg.theta = yaw_;  // 此处仍用 IMU 作为偏航角度

        pos_msg.x = x_;
        pos_msg.y = y_;
        pos_msg.theta = R * angular[2];

        vel_pub_.publish(vel_msg);
        pos_pub_.publish(pos_msg);

        // ===== 3. 位置环 (外环) =====
        std::pair<double, double> body_pos = world2Body2D(x_, y_);
        double bx = body_pos.first;
        double by = body_pos.second;
        
        std::pair<double, double> body_target_pos = world2Body2D(x_d_, y_d_);
        double bx_d = body_target_pos.first;
        double by_d = body_target_pos.second;

        roll_d_ = -y_controller_(by, vy_, by_d, vy_d_);
        pitch_d_ = x_controller_(bx, vx_, bx_d, vx_d_);

        // ===== 4. 姿态环 (内环) =====

        roll_angular_ = imu_data.angular_velocity.x;
        pitch_angular_ = imu_data.angular_velocity.y;
        yaw_angular_ = imu_data.angular_velocity.z;

        double tau_roll = K_t2v_ * roll_controller_(roll_, roll_angular_, roll_d_);
        double tau_pitch = K_t2v_ * pitch_controller_(pitch_, pitch_angular_, pitch_d_);
        double tau_yaw = K_t2v_ * yaw_controller_(yaw_, yaw_angular_, yaw_d_);

        // ===== 5. 手臂重力前馈 =====
        tau_roll += K_tff_g_ * m_torso * g * y_com_;  // Y方向 -roll，互为相反方向，补偿负负得正
        tau_pitch -= K_tff_g_ * m_torso * g * x_com_;  // X方向 +pitch，互为相同方向，补偿正负得负

        // ===== 6. 控制分配 =====
        std::vector<double> angular_cmd = {tau_roll, tau_pitch, tau_yaw};

        // 使用逆运动学计算期望电机速度
        std::vector<double> desired_motor_velocities(3, 0.0);
        
        // 简化的矩阵乘法（需要根据实际IK矩阵实现）
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                desired_motor_velocities[i] += ik[i][j] * angular_cmd[j];
            }
        }
        desired_motor_velocities = multiplyVectorByScalar(desired_motor_velocities, K_t2v_);

        // 限幅
        std::vector<double> action = limitVector(desired_motor_velocities, wheel_controller_.getMaxOutput());

        // 发布全向轮控制量
        setVelocityCommand(action);
    }

    void run() {
        ros::NodeHandle nh;
        ros::Timer control_timer = nh.createTimer(ros::Duration(1.0/freq_), 
                                                 &PIDControllerNode::controlLoop, this);
        
        ROS_INFO("PID controller started.");
        ros::spin();
    }

private:
    std::vector<double> multiplyVectorByScalar(const std::vector<double>& vec, double scalar) {
        std::vector<double> result(vec.size());
        for (size_t i = 0; i < vec.size(); ++i) {
            result[i] = vec[i] * scalar;
        }
        return result;
    }

    double vectorNorm(const std::vector<double>& vec) {
        double sum = 0.0;
        for (double val : vec) {
            sum += val * val;
        }
        return std::sqrt(sum);
    }

    std::vector<double> limitVector(const std::vector<double>& input, double maxMagnitude) {
        // 注意保证 maxMagnitude 严格大于0
        double magnitude = vectorNorm(input);
        std::vector<double> result(input.size(), 0.0);
        
        if (magnitude > maxMagnitude) {
            // 超出限幅，按比例缩放
            double scale = maxMagnitude / magnitude;
            result = multiplyVectorByScalar(input, scale);
        } else {
            // 未超出限幅，直接返回原向量
            result = input;
        }
        
        return result;
    }
};

int main(int argc, char** argv) {
    ros::init(argc, argv, "pid_controller_node");
    
    ros::NodeHandle nh("~");
    int mode = nh.param("mode", 1);
    int freq_int = nh.param("freq", 100);
    double freq = double(freq_int);
    int cmd_freq_int = nh.param("cmd_freq", 10);
    double cmd_freq = double(cmd_freq_int);
    double cmd_smooth = nh.param("cmd_smooth", 0.25);
    
    PIDControllerNode controller(mode, freq, cmd_freq, cmd_smooth);
    controller.run();
    
    return 0;
}