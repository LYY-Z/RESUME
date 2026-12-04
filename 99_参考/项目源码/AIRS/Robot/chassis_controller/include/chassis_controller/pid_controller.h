#ifndef PID_CONTROLLER_H
#define PID_CONTROLLER_H

#include <cmath>
#include <algorithm>
#include "ros/ros.h"
#include "chassis_controller/SetPidParams.h"

// 全局函数声明
double clip(double value, double min_value, double max_value);

class PIDController {
private:
    double kp_, ki_, kd_, dt_, max_intg_, max_output_;
    bool is_angle_;
    double i_error_, last_error_;
    std::string ros_service_name_;
    ros::ServiceServer service_server_;

public:
    PIDController(double kp, double ki = 0.0, double kd = 0.0, double dt = 0.01, 
                 double max_intg = 10000.0, double max_output = 10000.0, 
                 bool is_angle = false, const std::string& ros_service_name = "");
    
    void reset();
    double operator()(double x, double xd = 0.0, double tx = 0.0, double txd = 0.0);
    bool setPidParams(chassis_controller::SetPidParams::Request& req,
                     chassis_controller::SetPidParams::Response& res);

    // Getter methods
    double getKp() const;
    double getKi() const;
    double getKd() const;
    double getMaxOutput() const;
    double getDt() const;
    double getMaxIntg() const;
    bool getIsAngle() const;
};

#endif // PID_CONTROLLER_H