#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <memory>
#include <fstream>

#include <XmlRpcValue.h>
#include "ros/ros.h"
#include "geometry_msgs/Twist.h"
#include "std_msgs/Header.h"
#include "std_msgs/Float64.h"
#include "std_srvs/SetBool.h"
#include "chassis_controller/semotorCommand.h"

// 包含自定义滤波器和PID控制器
#include <chassis_controller/filters.h>
#include <chassis_controller/pid_controller.h>


class OpenLoopControllerNode {
private:
    // 配置参数
    double R, r;
    std::vector<std::vector<double>> fk;  // 3x3矩阵
    std::vector<std::vector<double>> ik;  // 3x3矩阵
    
    // PID参数存储
    struct PIDParams {
        double Kp, Ki, Kd;
        double i_clamp, o_clamp;
    };

    PIDParams wheel_pid_params_;

    // 控制参数
    int mode_;  // 0: 导纳 1: 速度 2: 位置
    double freq_, dt_, scale_;
    bool enabled_;

    // 目标值
    double vx_d_, vy_d_, yaw_angular_d_;

    // ROS通信
    ros::Publisher cmd_pub_;
    ros::Subscriber cmd_vel_sub_, joint_sub_;
    ros::ServiceServer enable_srv_;

    // 在这里声明滤波器和PID控制器（在readConfig之后再初始化）
    JointStateFilter wheel_state_filter_;
    SemotorCommandFilter semotor_command_filter_;

    PIDController wheel_controller_;

public:
    OpenLoopControllerNode(int mode = 1, double freq = 100.0, double scale=15.0) : 
        mode_(mode), freq_(freq), dt_(1.0 / freq), scale_(scale), enabled_(false),
        vx_d_(0.0), vy_d_(0.0), yaw_angular_d_(0.0),        
        // 初始化PID控制器（临时值，将在readConfig和initializeControllers中被覆盖）
        wheel_controller_(1.0, 0.0, 0.0, 0.01, 10000.0, 10000.0),
        // 初始化滤波器（临时值，将在initializeFilters中被覆盖）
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
            ROS_INFO_STREAM("Controller use IMPEDANCE MODE to control wheels.");
        else if (mode_ == 1)
            ROS_INFO_STREAM("Controller use VELOCITY MODE to control wheels.");
        else if (mode_ == 2)
            ROS_INFO_STREAM("Controller use POSITION MODE to control wheels.");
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

        loadPID("WheelVelocityLoop", wheel_pid_params_);

        ROS_INFO("Config loaded successfully.");
    }

    void initializeControllers() {
        // 使用已读取的参数创建PID控制器
        wheel_controller_ = PIDController(
            wheel_pid_params_.Kp, 
            wheel_pid_params_.Ki, 
            wheel_pid_params_.Kd, 
            dt_, 
            wheel_pid_params_.i_clamp, 
            wheel_pid_params_.o_clamp
        );
    }
    
    void initializeFilters() {
        double gyro_cutoff = 0.8;  // Hz
        double wheel_cutoff = 0.8; // Hz
        
        // 重新创建滤波器实例
        wheel_state_filter_ = JointStateFilter(3, 0.0, wheel_cutoff, 0.0, freq_);
        semotor_command_filter_ = SemotorCommandFilter(3, 0.0, wheel_cutoff, 0.0, freq_);
    }

    void initializeROS() {
        ros::NodeHandle nh;
        
        cmd_pub_ = nh.advertise<chassis_controller::semotorCommand>("/chassis_cmd_topic", 1);
        
        joint_sub_ = nh.subscribe("/chassis_state_topic", 1, &OpenLoopControllerNode::jointCallback, this);
        cmd_vel_sub_ = nh.subscribe("/cmd_vel", 1, &OpenLoopControllerNode::cmdVelCallback, this);
        
        enable_srv_ = nh.advertiseService("/enable_controller", &OpenLoopControllerNode::enableServiceCallback, this);

        // 启用控制器
        enable(false);
        // enable(true);
    }

    void jointCallback(const sensor_msgs::JointState::ConstPtr& msg) {
        sensor_msgs::JointState filtered_msg = wheel_state_filter_.filter_wheel_state(*msg);
    }

    void cmdVelCallback(const geometry_msgs::Twist::ConstPtr& msg) {
        // 更新目标yaw
        yaw_angular_d_ = msg->angular.z;

        // 更新目标速度和位置
        vx_d_ = msg->linear.x;
        vy_d_ = msg->linear.y;
    }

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
        vx_d_ = vy_d_ = yaw_angular_d_ = 0.0;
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
            
            while ((wheel_state_filter_.hasData()) && ros::ok() && wait_count < max_wait) {
                ros::spinOnce();  // 处理回调函数
                rate.sleep();
                wait_count++;
            }
            
            if (!wheel_state_filter_.hasData()) {
                ROS_WARN("No JointState data received after waiting!");
            }
            
            if (wait_count >= max_wait) {
                ROS_WARN("Timeout waiting for initial data, but continuing anyway...");
            }
            
            enabled_ = true;
            ROS_INFO("Control loop started.");
        } else {
            setZeroVelocityCommand();
            enabled_ = false;
            ROS_INFO("Control loop stopped.");
        }
    }

public:
    void controlLoop(const ros::TimerEvent&) {
        if (!ros::ok()) return;

        // ===== 1. 先进行各种状态判断 =====
        if (!enabled_) return;

        bool joint_has_data = wheel_state_filter_.hasData();

        if (!joint_has_data) {
            ROS_WARN_THROTTLE(1.0, "Waiting for JointState messages... ");
            return;
        }

        // ===== 2. 控制分配 =====
        std::vector<double> angular_cmd = {vy_d_, -vx_d_, yaw_angular_d_};

        // 使用逆运动学计算期望电机速度
        std::vector<double> desired_motor_velocities(3, 0.0);
        
        // 简化的矩阵乘法（需要根据实际IK矩阵实现）
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                desired_motor_velocities[i] += ik[i][j] * angular_cmd[j];
            }
        }
        desired_motor_velocities = multiplyVectorByScalar(desired_motor_velocities, scale_);

        // 限幅
        double desired_motor_spd = vectorNorm(desired_motor_velocities);
        std::vector<double> action(3, 0.0);
        
        if (desired_motor_spd > wheel_controller_.getMaxOutput()) {
            action = multiplyVectorByScalar(desired_motor_velocities, wheel_controller_.getMaxOutput() / desired_motor_spd);
        } else {
            action = desired_motor_velocities;
        }

        // 发布全向轮控制量
        setVelocityCommand(action);
    }

    void run() {
        ros::NodeHandle nh;
        ros::Timer control_timer = nh.createTimer(ros::Duration(1.0/freq_), 
                                                 &OpenLoopControllerNode::controlLoop, this);
        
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
};

int main(int argc, char** argv) {
    ros::init(argc, argv, "openloop_controller_node");
    
    ros::NodeHandle nh("~");
    int freq_int = nh.param("freq", 100);
    double freq = double(freq_int);
    double scale = nh.param("scale", 15.0);
    int mode = nh.param("mode", 1);
    
    OpenLoopControllerNode controller(mode, freq, scale);
    controller.run();
    
    return 0;
}