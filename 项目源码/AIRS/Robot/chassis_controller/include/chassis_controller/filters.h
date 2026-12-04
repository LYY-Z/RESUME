#ifndef FILTERS_H
#define FILTERS_H

#include <vector>
#include <memory>
#include <cmath>
#include "sensor_msgs/Imu.h"
#include "sensor_msgs/JointState.h"
#include "chassis_controller/semotorCommand.h"
#include "geometry_msgs/Pose2D.h"


class LowPassFilter {
private:
    double alpha_;
    double y_;  // 滤波器输出
    double cutoff_freq_;  // 低通截断频率 Hz
    double sampling_freq_;  // 传感器采样频率 Hz

public:
    LowPassFilter(double cutoff_freq, double sampling_freq);
    double update(double x);
    void reset(double value = 0.0);
};


class ImuFilter {
private:
    std::unique_ptr<std::vector<LowPassFilter>> gyro_filters_;
    std::unique_ptr<std::vector<LowPassFilter>> acc_filters_;
    sensor_msgs::Imu filtered_msg_;
    bool has_data_;
    sensor_msgs::Imu latest_raw_msg_;

public:
    ImuFilter(double gyro_cutoff = 0.0, double acc_cutoff = 0.0, double sampling_freq = 100.0);
    sensor_msgs::Imu filter_imu(const sensor_msgs::Imu& raw_msg);
    void reset();
    bool hasData() const;
    sensor_msgs::Imu getLastFilteredImu() const;
    sensor_msgs::Imu getLastRawImu() const;
};


class SemotorCommandFilter {
private:
    int size_;
    std::unique_ptr<std::vector<LowPassFilter>> pos_filters_;
    std::unique_ptr<std::vector<LowPassFilter>> vel_filters_;
    std::unique_ptr<std::vector<LowPassFilter>> tff_filters_;
    chassis_controller::semotorCommand filtered_msg_;

public:
    SemotorCommandFilter(int size = 3, double pos_cutoff = 0.0, double vel_cutoff = 0.0, 
                      double tff_cutoff = 0.0, double sampling_freq = 100.0);
    chassis_controller::semotorCommand filter_wheel_cmd(const chassis_controller::semotorCommand& raw_msg);
    void reset();
};


class JointStateFilter {
private:
    int size_;
    std::unique_ptr<std::vector<LowPassFilter>> pos_filters_;
    std::unique_ptr<std::vector<LowPassFilter>> vel_filters_;
    std::unique_ptr<std::vector<LowPassFilter>> eff_filters_;
    sensor_msgs::JointState filtered_msg_;
    bool has_data_;
    sensor_msgs::JointState latest_raw_msg_;

public:
    JointStateFilter(int size = 3, double pos_cutoff = 0.0, double vel_cutoff = 0.0, 
                    double eff_cutoff = 0.0, double sampling_freq = 100.0);
    sensor_msgs::JointState filter_wheel_state(const sensor_msgs::JointState& raw_msg);
    void reset();
    bool hasData() const;
    sensor_msgs::JointState getLastFilteredJointState() const;
    sensor_msgs::JointState getLastRawJointState() const;
};


class Pose2DFilter {
private:
    std::unique_ptr<LowPassFilter> x_filter_;
    std::unique_ptr<LowPassFilter> y_filter_;
    std::unique_ptr<LowPassFilter> theta_filter_;
    geometry_msgs::Pose2D filtered_msg_;
    bool has_data_;
    geometry_msgs::Pose2D latest_raw_msg_;

public:
    Pose2DFilter(double pos_cutoff = 0.0, double theta_cutoff = 0.0, double sampling_freq = 100.0);
    
    geometry_msgs::Pose2D filter_pose2d(const geometry_msgs::Pose2D& raw_msg);
    
    void reset();
    
    bool hasData() const;
    
    geometry_msgs::Pose2D getLastFilteredPose2D() const;
    
    geometry_msgs::Pose2D getLastRawPose2D() const;
};

#endif // FILTERS_H