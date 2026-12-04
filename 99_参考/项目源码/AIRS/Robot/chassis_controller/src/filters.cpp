#include <chassis_controller/filters.h>


// LowPassFilter implementation
LowPassFilter::LowPassFilter(double cutoff_freq, double sampling_freq) 
    : cutoff_freq_(cutoff_freq), sampling_freq_(sampling_freq) {
    double dt = 1.0 / sampling_freq;
    double tau = 1.0 / (2 * M_PI * cutoff_freq);
    alpha_ = dt / (dt + tau);
    y_ = 0.0;
}

double LowPassFilter::update(double x) {
    y_ = alpha_ * x + (1.0 - alpha_) * y_;
    return y_;
}

void LowPassFilter::reset(double value) {
    y_ = value;
}

// ImuFilter implementation
ImuFilter::ImuFilter(double gyro_cutoff, double acc_cutoff, double sampling_freq) 
    : has_data_(false) {
    if (gyro_cutoff > 0) {
        gyro_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < 3; ++i) {
            gyro_filters_->emplace_back(gyro_cutoff, sampling_freq);
        }
    }

    if (acc_cutoff > 0) {
        acc_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < 3; ++i) {
            acc_filters_->emplace_back(acc_cutoff, sampling_freq);
        }
    }
}

sensor_msgs::Imu ImuFilter::filter_imu(const sensor_msgs::Imu& raw_msg) {
    latest_raw_msg_ = raw_msg; // Store raw message to indicate we have data
    has_data_ = true; // Mark that we have received at least one message

    filtered_msg_.orientation = raw_msg.orientation;

    // Filter angular velocity
    if (gyro_filters_ && gyro_filters_->size() >= 3) {
        filtered_msg_.angular_velocity.x = (*gyro_filters_)[0].update(raw_msg.angular_velocity.x);
        filtered_msg_.angular_velocity.y = (*gyro_filters_)[1].update(raw_msg.angular_velocity.y);
        filtered_msg_.angular_velocity.z = (*gyro_filters_)[2].update(raw_msg.angular_velocity.z);
    } else {
        filtered_msg_.angular_velocity = raw_msg.angular_velocity;
    }

    // Filter linear acceleration
    if (acc_filters_ && acc_filters_->size() >= 3) {
        filtered_msg_.linear_acceleration.x = (*acc_filters_)[0].update(raw_msg.linear_acceleration.x);
        filtered_msg_.linear_acceleration.y = (*acc_filters_)[1].update(raw_msg.linear_acceleration.y);
        filtered_msg_.linear_acceleration.z = (*acc_filters_)[2].update(raw_msg.linear_acceleration.z);
    } else {
        filtered_msg_.linear_acceleration = raw_msg.linear_acceleration;
    }

    return filtered_msg_;
}

void ImuFilter::reset() {
    if (gyro_filters_) {
        for (auto& filter : *gyro_filters_) {
            filter.reset();
        }
    }
    if (acc_filters_) {
        for (auto& filter : *acc_filters_) {
            filter.reset();
        }
    }
    filtered_msg_ = sensor_msgs::Imu();
    latest_raw_msg_ = sensor_msgs::Imu();
    has_data_ = false;
}

bool ImuFilter::hasData() const { 
    return has_data_; 
}

sensor_msgs::Imu ImuFilter::getLastFilteredImu() const { 
    return filtered_msg_; 
}

sensor_msgs::Imu ImuFilter::getLastRawImu() const {
    return latest_raw_msg_;
}

// SemotorCommandFilter implementation
SemotorCommandFilter::SemotorCommandFilter(int size, double pos_cutoff, double vel_cutoff, 
                                      double tff_cutoff, double sampling_freq) 
    : size_(size) {
    
    if (pos_cutoff > 0) {
        pos_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < size; ++i) {
            pos_filters_->emplace_back(pos_cutoff, sampling_freq);
        }
    }

    if (vel_cutoff > 0) {
        vel_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < size; ++i) {
            vel_filters_->emplace_back(vel_cutoff, sampling_freq);
        }
    }

    if (tff_cutoff > 0) {
        tff_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < size; ++i) {
            tff_filters_->emplace_back(tff_cutoff, sampling_freq);
        }
    }
}

chassis_controller::semotorCommand SemotorCommandFilter::filter_wheel_cmd(const chassis_controller::semotorCommand& raw_msg) {
    filtered_msg_.p_kp = raw_msg.p_kp;
    filtered_msg_.p_kd = raw_msg.p_kd;
    filtered_msg_.v_kp = raw_msg.v_kp;
    filtered_msg_.v_ki = raw_msg.v_ki;
    filtered_msg_.t_ff = raw_msg.t_ff;
    filtered_msg_.id = raw_msg.id;

    // Filter position
    if (pos_filters_ && pos_filters_->size() >= size_) {
        filtered_msg_.p_des.resize(size_);
        for (int i = 0; i < size_; ++i) {
            filtered_msg_.p_des[i] = (*pos_filters_)[i].update(raw_msg.p_des[i]);
        }
    } else {
        filtered_msg_.p_des = raw_msg.p_des;
    }

    // Filter velocity
    if (vel_filters_ && vel_filters_->size() >= size_) {
        filtered_msg_.v_des.resize(size_);
        for (int i = 0; i < size_; ++i) {
            filtered_msg_.v_des[i] = (*vel_filters_)[i].update(raw_msg.v_des[i]);
        }
    } else {
        filtered_msg_.v_des = raw_msg.v_des;
    }

    // Filter torque feedforward
    if (tff_filters_ && tff_filters_->size() >= size_) {
        filtered_msg_.t_ff.resize(size_);
        for (int i = 0; i < size_; ++i) {
            filtered_msg_.t_ff[i] = (*tff_filters_)[i].update(raw_msg.t_ff[i]);
        }
    } else {
        filtered_msg_.t_ff = raw_msg.t_ff;
    }

    return filtered_msg_;
}

void SemotorCommandFilter::reset() {
    if (pos_filters_) {
        for (auto& filter : *pos_filters_) {
            filter.reset();
        }
    }
    if (vel_filters_) {
        for (auto& filter : *vel_filters_) {
            filter.reset();
        }
    }
    if (tff_filters_) {
        for (auto& filter : *tff_filters_) {
            filter.reset();
        }
    }
    filtered_msg_ = chassis_controller::semotorCommand();
}

// JointStateFilter implementation
JointStateFilter::JointStateFilter(int size, double pos_cutoff, double vel_cutoff, 
                                  double eff_cutoff, double sampling_freq) 
    : size_(size), has_data_(false) {
    
    if (pos_cutoff > 0) {
        pos_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < size; ++i) {
            pos_filters_->emplace_back(pos_cutoff, sampling_freq);
        }
    }

    if (vel_cutoff > 0) {
        vel_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < size; ++i) {
            vel_filters_->emplace_back(vel_cutoff, sampling_freq);
        }
    }

    if (eff_cutoff > 0) {
        eff_filters_ = std::make_unique<std::vector<LowPassFilter>>();
        for (int i = 0; i < size; ++i) {
            eff_filters_->emplace_back(eff_cutoff, sampling_freq);
        }
    }
}


sensor_msgs::JointState JointStateFilter::filter_wheel_state(const sensor_msgs::JointState& raw_msg) {
    latest_raw_msg_ = raw_msg; // Store raw message to indicate we have data
    has_data_ = true; // Mark that we have received at least one message

    filtered_msg_.name = raw_msg.name;
    filtered_msg_.header = raw_msg.header;

    // Filter position
    if (pos_filters_ && pos_filters_->size() >= size_) {
        filtered_msg_.position.resize(size_);
        for (int i = 0; i < size_ && i < static_cast<int>(raw_msg.position.size()); ++i) {
            filtered_msg_.position[i] = (*pos_filters_)[i].update(raw_msg.position[i]);
        }
    } else {
        filtered_msg_.position = raw_msg.position;
    }

    // Filter velocity
    if (vel_filters_ && vel_filters_->size() >= size_) {
        filtered_msg_.velocity.resize(size_);
        for (int i = 0; i < size_ && i < static_cast<int>(raw_msg.velocity.size()); ++i) {
            filtered_msg_.velocity[i] = (*vel_filters_)[i].update(raw_msg.velocity[i]);
        }
    } else {
        filtered_msg_.velocity = raw_msg.velocity;
    }

    // Filter effort
    if (eff_filters_ && eff_filters_->size() >= size_) {
        filtered_msg_.effort.resize(size_);
        for (int i = 0; i < size_ && i < static_cast<int>(raw_msg.effort.size()); ++i) {
            filtered_msg_.effort[i] = (*eff_filters_)[i].update(raw_msg.effort[i]);
        }
    } else {
        filtered_msg_.effort = raw_msg.effort;
    }

    return filtered_msg_;
}

void JointStateFilter::reset() {
    if (pos_filters_) {
        for (auto& filter : *pos_filters_) {
            filter.reset();
        }
    }
    if (vel_filters_) {
        for (auto& filter : *vel_filters_) {
            filter.reset();
        }
    }
    if (eff_filters_) {
        for (auto& filter : *eff_filters_) {
            filter.reset();
        }
    }
    filtered_msg_ = sensor_msgs::JointState();
    latest_raw_msg_ = sensor_msgs::JointState();
    has_data_ = false;
}

bool JointStateFilter::hasData() const { 
    return has_data_; 
}

sensor_msgs::JointState JointStateFilter::getLastFilteredJointState() const { 
    return filtered_msg_; 
}

sensor_msgs::JointState JointStateFilter::getLastRawJointState() const {
    return latest_raw_msg_;
}


// Pose2DFilter implementation
Pose2DFilter::Pose2DFilter(double pos_cutoff, double theta_cutoff, double sampling_freq)
    : has_data_(false) {
    // Initialize x and y filters if pos_cutoff > 0
    if (pos_cutoff > 0.0) {
        x_filter_ = std::make_unique<LowPassFilter>(pos_cutoff, sampling_freq);
        y_filter_ = std::make_unique<LowPassFilter>(pos_cutoff, sampling_freq);
    }

    // Initialize theta filter if theta_cutoff > 0
    if (theta_cutoff > 0.0) {
        theta_filter_ = std::make_unique<LowPassFilter>(theta_cutoff, sampling_freq);
    }
}

geometry_msgs::Pose2D Pose2DFilter::filter_pose2d(const geometry_msgs::Pose2D& raw_msg) {
    latest_raw_msg_ = raw_msg;
    has_data_ = true;

    // Filter x
    if (x_filter_) {
        filtered_msg_.x = x_filter_->update(raw_msg.x);
    } else {
        filtered_msg_.x = raw_msg.x;
    }

    // Filter y
    if (y_filter_) {
        filtered_msg_.y = y_filter_->update(raw_msg.y);
    } else {
        filtered_msg_.y = raw_msg.y;
    }

    // Filter theta
    if (theta_filter_) {
        filtered_msg_.theta = theta_filter_->update(raw_msg.theta);
    } else {
        filtered_msg_.theta = raw_msg.theta;
    }

    return filtered_msg_;
}

void Pose2DFilter::reset() {
    if (x_filter_) x_filter_->reset();
    if (y_filter_) y_filter_->reset();
    if (theta_filter_) theta_filter_->reset();

    filtered_msg_ = geometry_msgs::Pose2D();
    latest_raw_msg_ = geometry_msgs::Pose2D();
    has_data_ = false;
}

bool Pose2DFilter::hasData() const {
    return has_data_;
}

geometry_msgs::Pose2D Pose2DFilter::getLastFilteredPose2D() const {
    return filtered_msg_;
}

geometry_msgs::Pose2D Pose2DFilter::getLastRawPose2D() const {
    return latest_raw_msg_;
}