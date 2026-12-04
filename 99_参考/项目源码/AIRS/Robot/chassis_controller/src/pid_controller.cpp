#include <chassis_controller/pid_controller.h>

// 全局函数实现
double clip(double value, double min_value, double max_value) {
    if (value < min_value) return min_value;
    if (value > max_value) return max_value;
    return value;
}

// PIDController implementation
PIDController::PIDController(double kp, double ki, double kd, double dt, 
                            double max_intg, double max_output, 
                            bool is_angle, const std::string& ros_service_name) 
    : kp_(kp), ki_(ki), kd_(kd), dt_(dt), max_intg_(max_intg), max_output_(max_output),
      is_angle_(is_angle), i_error_(0.0), last_error_(0.0), ros_service_name_(ros_service_name) {
    
    if (!ros_service_name_.empty()) {
        ros::NodeHandle nh;
        service_server_ = nh.advertiseService(ros_service_name_, &PIDController::setPidParams, this);
        ROS_INFO_STREAM("PIDController service server started: " << ros_service_name_);
    }
}

void PIDController::reset() {
    i_error_ = 0.0;
    last_error_ = 0.0;
}

double PIDController::operator()(double x, double xd, double tx, double txd) {
    // Calculate error
    double error = tx - x;
    if (is_angle_) {
        error = std::fmod(error + M_PI, 2 * M_PI);
        if (error < 0) error += 2 * M_PI;
        error -= M_PI;
    }

    // Calculate integral error
    i_error_ += error * dt_;
    i_error_ = clip(i_error_, -max_intg_, max_intg_);

    // Calculate differential error
    double d_error;
    if (xd != 0.0) {
        d_error = txd - xd;
    } else {
        d_error = (error - last_error_) / dt_;
    }
    last_error_ = error;

    // Calculate output
    double output = kp_ * error + ki_ * i_error_ + kd_ * d_error;

    return clip(output, -max_output_, max_output_);
}

bool PIDController::setPidParams(chassis_controller::SetPidParams::Request& req,
                                chassis_controller::SetPidParams::Response& res) {
    try {
        ROS_INFO_STREAM("Received new PID gains: Kp=" << req.p << ", Ki=" << req.i << 
                       ", Kd=" << req.d << ", integral limit=" << req.i_clamp << 
                       ", output limit=" << req.o_clamp);
        
        kp_ = req.p + 1e-9;
        ki_ = req.i;
        kd_ = req.d + 1e-9;
        max_intg_ = req.i_clamp + 1e-9;
        max_output_ = req.o_clamp + 1e-9;
        
        reset();  // Reset integrator and previous error when getting new gains
        
        res.success = true;
        return true;
    } catch (const std::exception& e) {
        res.success = false;
        res.message = std::string(e.what());
        return false;
    }
}

// Getter method implementations
double PIDController::getKp() const { return kp_; }
double PIDController::getKi() const { return ki_; }
double PIDController::getKd() const { return kd_; }
double PIDController::getMaxOutput() const { return max_output_; }
double PIDController::getDt() const { return dt_; }
double PIDController::getMaxIntg() const { return max_intg_; }
bool PIDController::getIsAngle() const { return is_angle_; }