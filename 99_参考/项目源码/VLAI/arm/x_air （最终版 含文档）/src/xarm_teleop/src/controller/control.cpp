// Copyright 2025 Enactic, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <string.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <controller/control.hpp>
#include <controller/dynamics.hpp>
#include <iomanip>
#include <thread>

Control::Control(xarm_sdk_handle_t arm, Dynamics* dynamics_l, Dynamics* dynamics_f,
                 std::shared_ptr<RobotSystemState> robot_state, double Ts, int role,
                 size_t arm_motor_num, size_t hand_motor_num)
    : xarm_(arm),
      dynamics_l_(dynamics_l),
      dynamics_f_(dynamics_f),
      robot_state_(robot_state),
      Ts_(Ts),
      role_(role),
      arm_motor_num_(arm_motor_num),
      hand_motor_num_(hand_motor_num) {
    differentiator_ = new Differentiator(Ts);
    xarmjointconverter_ = new XArmJointConverter(arm_motor_num_);
    xarmgripperjointconverter_ = new XArmJGripperJointConverter(hand_motor_num_);
}

Control::Control(xarm_sdk_handle_t arm, Dynamics* dynamics_l, Dynamics* dynamics_f,
                 std::shared_ptr<RobotSystemState> robot_state, double Ts, int role,
                 std::string arm_type, size_t arm_motor_num, size_t hand_motor_num)
    : xarm_(arm),
      dynamics_l_(dynamics_l),
      dynamics_f_(dynamics_f),
      robot_state_(robot_state),
      Ts_(Ts),
      role_(role),
      arm_motor_num_(arm_motor_num),
      hand_motor_num_(hand_motor_num) {
    differentiator_ = new Differentiator(Ts);
    xarmjointconverter_ = new XArmJointConverter(arm_motor_num_);
    xarmgripperjointconverter_ = new XArmJGripperJointConverter(hand_motor_num_);

    arm_type_ = arm_type;
}

Control::~Control() {
    std::cout << "Control destructed " << std::endl;
    delete xarmjointconverter_;
    delete differentiator_;
}

// bool Control::Setup(void)
// {
//         // double motor_position[NMOTORS] = {0.0};

//         // ComputeJointPosition(motor_position, response_->position.data());

//         std::cout << "!control->Setup()  finished "<< std::endl;

//         return true;
// }

void Control::Shutdown(void) {
    std::cout << "control shutdown !!!" << std::endl;

    xarm_sdk_disable_all(xarm_);
}

void Control::SetParameter(const std::vector<double>& Kp, const std::vector<double>& Kd,
                           const std::vector<double>& Fc, const std::vector<double>& k,
                           const std::vector<double>& Fv, const std::vector<double>& Fo) {
    Kp_ = Kp;
    Kd_ = Kd;
    Fc_ = Fc;
    k_ = k;
    Fv_ = Fv;
    Fo_ = Fo;
}

bool Control::bilateral_step() {
    // get motor status via SDK
    std::vector<MotorState> arm_motor_states;
    {
        std::vector<xarm_sdk_joint_state_t> sdk_states(arm_motor_num_);
        xarm_sdk_get_arm_joint_states(xarm_, sdk_states.data(), static_cast<int>(arm_motor_num_));
        for (size_t i = 0; i < arm_motor_num_; ++i) {
            arm_motor_states.push_back({static_cast<double>(sdk_states[i].pos),
                                        static_cast<double>(sdk_states[i].vel), 0.0});
        }
    }

    std::vector<MotorState> gripper_motor_states;
    {
        xarm_sdk_joint_state_t sdk_gripper;
        xarm_sdk_get_gripper_state(xarm_, &sdk_gripper);
        gripper_motor_states.push_back({static_cast<double>(sdk_gripper.pos),
                                        static_cast<double>(sdk_gripper.vel), 0.0});
    }

    // convert joint to motor
    std::vector<JointState> joint_arm_states =
        xarmjointconverter_->motor_to_joint(arm_motor_states);
    std::vector<JointState> joint_gripper_states =
        xarmgripperjointconverter_->motor_to_joint(gripper_motor_states);

    // set reponse
    robot_state_->arm_state().set_all_responses(joint_arm_states);
    robot_state_->hand_state().set_all_responses(joint_gripper_states);

    size_t arm_dof = robot_state_->arm_state().get_size();
    size_t gripper_dof = robot_state_->hand_state().get_size();

    std::vector<double> joint_arm_positions(arm_dof, 0.0);
    std::vector<double> joint_arm_velocities(arm_dof, 0.0);
    std::vector<double> joint_arm_efforts(arm_dof, 0.0);

    std::vector<double> joint_gripper_positions(gripper_dof, 0.0);
    std::vector<double> joint_gripper_velocities(gripper_dof, 0.0);
    std::vector<double> joint_gripper_efforts(gripper_dof, 0.0);

    for (size_t i = 0; i < arm_dof; ++i) {
        joint_arm_positions[i] = joint_arm_states[i].position;
        joint_arm_velocities[i] = joint_arm_states[i].velocity;
    }

    for (size_t i = 0; i < gripper_dof; ++i) {
        joint_gripper_positions[i] = joint_gripper_states[i].position;
        joint_gripper_velocities[i] = joint_gripper_states[i].velocity;
    }

    std::vector<double> gravity(arm_dof, 0.0);
    std::vector<double> coriolis(arm_dof, 0.0);
    std::vector<double> friction(arm_dof + gripper_dof, 0.0);

    std::vector<JointState> joint_arm_states_ref = robot_state_->arm_state().get_all_references();
    std::vector<JointState> joint_gripper_states_ref =
        robot_state_->hand_state().get_all_references();

    std::vector<double> joint_arm_positions_ref(arm_dof);

    for (size_t i = 0; i < arm_dof; ++i) {
        joint_arm_positions_ref[i] = joint_arm_states_ref[i].position;
    }

    if (role_ == ROLE_LEADER) {
        dynamics_l_->GetGravity(joint_arm_positions.data(), gravity.data());
        dynamics_l_->GetCoriolis(joint_arm_positions.data(), joint_arm_velocities.data(),
                                 coriolis.data());

    } else if (role_ == ROLE_FOLLOWER) {
        dynamics_f_->GetGravity(joint_arm_positions.data(), gravity.data());
        dynamics_f_->GetCoriolis(joint_arm_positions.data(), joint_arm_velocities.data(),
                                 coriolis.data());
    }

    // Friction (compute joint friction)
    for (size_t i = 0; i < joint_arm_velocities.size(); ++i)
        ComputeFriction(joint_arm_velocities.data(), friction.data(), i);
    for (size_t i = 0; i < joint_gripper_velocities.size(); ++i)
        ComputeFriction(joint_gripper_velocities.data(), friction.data(),
                        joint_arm_velocities.size() + i);

    // set gravity and friciton comp joint torque value
    for (size_t i = 0; i < arm_dof; i++) {
        joint_arm_states_ref[i].effort = gravity[i] + friction[i];
    }

    for (size_t i = 0; i < gripper_dof; i++) {
        joint_gripper_states_ref[i].effort = friction[i + arm_dof];
    }

    std::vector<MotorState> motor_arm_states =
        xarmjointconverter_->joint_to_motor(joint_arm_states_ref);
    std::vector<MotorState> motor_gripper_states =
        xarmgripperjointconverter_->joint_to_motor(joint_gripper_states_ref);

    // kp kd q dq tau - SDK mit_param order: {pos, vel, kp, kd, torque}
    std::vector<xarm_sdk_mit_param_t> arm_cmds;
    arm_cmds.reserve(arm_dof);
    for (size_t i = 0; i < arm_dof; ++i) {
        xarm_sdk_mit_param_t p = {
            static_cast<float>(motor_arm_states[i].position),
            static_cast<float>(motor_arm_states[i].velocity),
            static_cast<float>(Kp_[i]),
            static_cast<float>(Kd_[i]),
            static_cast<float>(motor_arm_states[i].effort)};
        arm_cmds.push_back(p);
    }

    // gripper command mit param
    xarm_sdk_mit_param_t gripper_cmd = {
        static_cast<float>(motor_gripper_states[0].position),
        static_cast<float>(motor_gripper_states[0].velocity),
        static_cast<float>(Kp_[arm_dof]),
        static_cast<float>(Kd_[arm_dof]),
        static_cast<float>(motor_gripper_states[0].effort)};

    // send command to arm
    xarm_sdk_arm_mit_control(xarm_, arm_cmds.data(), static_cast<int>(arm_cmds.size()));
    // send command to gripper
    xarm_sdk_gripper_mit_control(xarm_, &gripper_cmd);

    std::this_thread::sleep_for(std::chrono::microseconds(200));

    xarm_sdk_recv_all(xarm_, 500);  // 与原始 recv_all() 默认 500µs 超时保持一致

    return true;
}

bool Control::unilateral_step() {
    // get motor status via SDK
    std::vector<MotorState> arm_motor_states;
    {
        std::vector<xarm_sdk_joint_state_t> sdk_states(arm_motor_num_);
        xarm_sdk_get_arm_joint_states(xarm_, sdk_states.data(), static_cast<int>(arm_motor_num_));
        for (size_t i = 0; i < arm_motor_num_; ++i) {
            arm_motor_states.push_back({static_cast<double>(sdk_states[i].pos),
                                        static_cast<double>(sdk_states[i].vel), 0.0});
        }
    }

    std::vector<MotorState> gripper_motor_states;
    {
        xarm_sdk_joint_state_t sdk_gripper;
        xarm_sdk_get_gripper_state(xarm_, &sdk_gripper);
        gripper_motor_states.push_back({static_cast<double>(sdk_gripper.pos),
                                        static_cast<double>(sdk_gripper.vel), 0.0});
    }

    // convert joint to motor
    std::vector<JointState> joint_arm_states =
        xarmjointconverter_->motor_to_joint(arm_motor_states);
    std::vector<JointState> joint_gripper_states =
        xarmgripperjointconverter_->motor_to_joint(gripper_motor_states);

    // set reponse
    robot_state_->arm_state().set_all_responses(joint_arm_states);
    robot_state_->hand_state().set_all_responses(joint_gripper_states);

    size_t arm_dof = robot_state_->arm_state().get_size();
    size_t gripper_dof = robot_state_->hand_state().get_size();

    std::vector<double> joint_arm_positions(arm_dof, 0.0);
    std::vector<double> joint_arm_velocities(arm_dof, 0.0);
    std::vector<double> joint_gripper_positions(gripper_dof, 0.0);
    std::vector<double> joint_gripper_velocities(gripper_dof, 0.0);

    for (size_t i = 0; i < arm_dof; ++i) {
        joint_arm_positions[i] = joint_arm_states[i].position;
        joint_arm_velocities[i] = joint_arm_states[i].velocity;
    }

    for (size_t i = 0; i < gripper_dof; ++i) {
        joint_gripper_positions[i] = joint_gripper_states[i].position;
        joint_gripper_velocities[i] = joint_gripper_states[i].velocity;
    }

    std::vector<double> gravity(arm_dof, 0.0);
    std::vector<double> coriolis(arm_dof, 0.0);
    std::vector<double> friction(arm_dof + gripper_dof, 0.0);

    if (role_ == ROLE_LEADER) {
        // calc dynamics
        dynamics_l_->GetGravity(joint_arm_positions.data(), gravity.data());
        dynamics_l_->GetCoriolis(joint_arm_positions.data(), joint_arm_velocities.data(),
                                 coriolis.data());

        for (size_t i = 0; i < joint_arm_velocities.size(); ++i)
            ComputeFriction(joint_arm_velocities.data(), friction.data(), i);

        for (size_t i = 0; i < joint_gripper_velocities.size(); ++i)
            ComputeFriction(joint_gripper_velocities.data(), friction.data(), arm_dof + i);

        // Gravity compensation ratio for each joint
        std::vector<double> gravity_comp_ratio = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.8};

        // arm joint state
        std::vector<JointState> joint_arm_state_torque(arm_dof);
        for (size_t i = 0; i < arm_dof; ++i) {
            joint_arm_state_torque[i].position = joint_arm_positions[i];
            joint_arm_state_torque[i].velocity = joint_arm_velocities[i];
            // joint_arm_state_torque[i].effort = gravity[i] + friction[i] * 0.3 + coriolis[i] * 0.1;
            // if (i == 0) {
            //     joint_arm_state_torque[i].effort = 0.85 * gravity[i];
            // } 
            // else {
            //     joint_arm_state_torque[i].effort = gravity[i];
            // }
            // if (i == 7) {
            //     joint_arm_state_torque[i].effort = 0;
            // } else {
            //     joint_arm_state_torque[i].effort = gravity[i];
            // }
            // joint_arm_state_torque[i].effort = 0;

            joint_arm_state_torque[i].effort = gravity_comp_ratio[i] * gravity[i];
            
            // std::cout << "Joint[" << i << "] ratio=" << gravity_comp_ratio[i] 
            //           << " gravity=" << gravity[i] 
            //           << " effort=" << joint_arm_state_torque[i].effort << std::endl;
    }

        // gripper joint state
        std::vector<JointState> joint_gripper_state_torque(gripper_dof);
        for (size_t i = 0; i < gripper_dof; ++i) {
            joint_gripper_state_torque[i].position = joint_gripper_positions[i];
            joint_gripper_state_torque[i].velocity = joint_gripper_velocities[i];
            joint_gripper_state_torque[i].effort = friction[arm_dof + i] * 0.3;
        }

        std::vector<MotorState> motor_arm_states =
            xarmjointconverter_->joint_to_motor(joint_arm_state_torque);
        std::vector<MotorState> motor_gripper_states =
            xarmgripperjointconverter_->joint_to_motor(joint_gripper_state_torque);

        // arm command mit param (torque-only: pos=0, vel=0, kp=0, kd=0, torque=effort)
        std::vector<xarm_sdk_mit_param_t> arm_cmds;
        arm_cmds.reserve(arm_dof);
        for (size_t i = 0; i < arm_dof; ++i) {
            xarm_sdk_mit_param_t p = {0.0f, 0.0f, 0.0f, 0.0f,
                                      static_cast<float>(motor_arm_states[i].effort)};
            arm_cmds.push_back(p);
        }

        // gripper command mit param
        xarm_sdk_mit_param_t gripper_cmd = {0.0f, 0.0f, 0.0f, 0.0f,
                                             static_cast<float>(motor_gripper_states[0].effort)};

        // send command to arm
        xarm_sdk_arm_mit_control(xarm_, arm_cmds.data(), static_cast<int>(arm_cmds.size()));
        // send command to gripper
        xarm_sdk_gripper_mit_control(xarm_, &gripper_cmd);

        xarm_sdk_recv_all(xarm_, 500);

        return true;

    }

    else if (role_ == ROLE_FOLLOWER) {
        std::vector<JointState> joint_arm_states_ref =
            robot_state_->arm_state().get_all_references();
        std::vector<JointState> joint_hand_states_ref =
            robot_state_->hand_state().get_all_references();

        // Joint → Motor
        std::vector<MotorState> arm_motor_refs =
            xarmjointconverter_->joint_to_motor(joint_arm_states_ref);
        std::vector<MotorState> hand_motor_refs =
            xarmgripperjointconverter_->joint_to_motor(joint_hand_states_ref);

        std::vector<xarm_sdk_mit_param_t> arm_cmds;
        arm_cmds.reserve(arm_motor_refs.size());
        for (size_t i = 0; i < arm_motor_refs.size(); ++i) {
            xarm_sdk_mit_param_t p = {
                static_cast<float>(arm_motor_refs[i].position),
                static_cast<float>(arm_motor_refs[i].velocity),
                static_cast<float>(Kp_[i]),
                static_cast<float>(Kd_[i]),
                0.0f};
            arm_cmds.push_back(p);
        }

        xarm_sdk_mit_param_t hand_cmd = {
            static_cast<float>(hand_motor_refs[0].position),
            static_cast<float>(hand_motor_refs[0].velocity),
            static_cast<float>(Kp_[arm_dof]),
            static_cast<float>(Kd_[arm_dof]),
            0.0f};

        xarm_sdk_arm_mit_control(xarm_, arm_cmds.data(), static_cast<int>(arm_cmds.size()));
        xarm_sdk_gripper_mit_control(xarm_, &hand_cmd);

        xarm_sdk_recv_all(xarm_, 500);

        return true;
    }

    return true;
}

void Control::ComputeFriction(const double* velocity, double* friction, size_t index) {
    if (TANHFRIC) {
        const double amp_tmp = 1.0;
        const double coef_tmp = 0.1;

        const double v = velocity[index];
        const double Fc = Fc_.at(index);
        const double k = k_.at(index);
        const double Fv = Fv_.at(index);
        const double Fo = Fo_.at(index);

        friction[index] = amp_tmp * Fc * std::tanh(coef_tmp * k * v) + Fv * v + Fo;
    } else {
        friction[index] = velocity[index] * Dn_.at(index);
    }
}

bool Control::AdjustPosition(void) {
    int nstep = 220;
    double alpha;

    std::vector<MotorState> arm_motor_states;
    {
        std::vector<xarm_sdk_joint_state_t> sdk_states(arm_motor_num_);
        xarm_sdk_get_arm_joint_states(xarm_, sdk_states.data(), static_cast<int>(arm_motor_num_));
        for (size_t i = 0; i < arm_motor_num_; ++i) {
            arm_motor_states.push_back({static_cast<double>(sdk_states[i].pos),
                                        static_cast<double>(sdk_states[i].vel), 0.0});
        }
    }

    std::vector<MotorState> gripper_motor_states;
    {
        xarm_sdk_joint_state_t sdk_gripper;
        xarm_sdk_get_gripper_state(xarm_, &sdk_gripper);
        gripper_motor_states.push_back({static_cast<double>(sdk_gripper.pos),
                                        static_cast<double>(sdk_gripper.vel), 0.0});
    }

    std::vector<JointState> joint_arm_now =
        xarmjointconverter_->motor_to_joint(arm_motor_states);
    std::vector<JointState> joint_hand_now =
        xarmgripperjointconverter_->motor_to_joint(gripper_motor_states);

    std::vector<JointState> joint_arm_goal(NMOTORS - 1);
    for (size_t i = 0; i < NMOTORS - 1; ++i) {
        joint_arm_goal[i].position = INITIAL_POSITION[i];
        joint_arm_goal[i].velocity = 0.0;
        joint_arm_goal[i].effort = 0.0;
    }

    std::vector<JointState> joint_hand_goal(joint_hand_now.size());
    for (size_t i = 0; i < joint_hand_goal.size(); ++i) {
        joint_hand_goal[i].position = 0.0;
        joint_hand_goal[i].velocity = 0.0;
        joint_hand_goal[i].effort = 0.0;
    }

    std::vector<double> kp_arm_temp = {240.0, 240.0, 240.0, 240.0, 24.0, 31.0, 25.0, 16.0};
    std::vector<double> kd_arm_temp = {3.0, 3.0, 3.0, 3.0, 0.2, 0.2, 0.2, 0.2};

    std::vector<double> kp_hand_temp = {10.0};
    std::vector<double> kd_hand_temp = {0.5};

    for (int step = 0; step < nstep; ++step) {
        alpha = static_cast<double>(step + 1) / nstep;

        std::vector<JointState> joint_arm_interp(NMOTORS - 1);
        for (size_t i = 0; i < NMOTORS - 1; ++i) {
            joint_arm_interp[i].position =
                joint_arm_goal[i].position * alpha + joint_arm_now[i].position * (1.0 - alpha);
            joint_arm_interp[i].velocity = 0.0;
        }

        std::vector<JointState> joint_hand_interp(joint_hand_goal.size());
        for (size_t i = 0; i < joint_hand_interp.size(); ++i) {
            joint_hand_interp[i].position =
                joint_hand_goal[i].position * alpha + joint_hand_now[i].position * (1.0 - alpha);
            joint_hand_interp[i].velocity = 0.0;
        }

        std::vector<MotorState> arm_motor_refs =
            xarmjointconverter_->joint_to_motor(joint_arm_interp);
        std::vector<MotorState> hand_motor_refs =
            xarmgripperjointconverter_->joint_to_motor(joint_hand_interp);

        std::vector<xarm_sdk_mit_param_t> arm_cmds;
        arm_cmds.reserve(arm_motor_refs.size());
        for (size_t i = 0; i < arm_motor_refs.size(); ++i) {
            xarm_sdk_mit_param_t p = {
                static_cast<float>(arm_motor_refs[i].position),
                static_cast<float>(arm_motor_refs[i].velocity),
                static_cast<float>(kp_arm_temp[i]),
                static_cast<float>(kd_arm_temp[i]),
                0.0f};
            arm_cmds.push_back(p);
        }

        xarm_sdk_mit_param_t hand_cmd = {
            static_cast<float>(hand_motor_refs[0].position),
            static_cast<float>(hand_motor_refs[0].velocity),
            static_cast<float>(kp_hand_temp[0]),
            static_cast<float>(kd_hand_temp[0]),
            0.0f};

        xarm_sdk_arm_mit_control(xarm_, arm_cmds.data(), static_cast<int>(arm_cmds.size()));
        xarm_sdk_gripper_mit_control(xarm_, &hand_cmd);

        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        xarm_sdk_recv_all(xarm_, 500);
    }

    std::vector<MotorState> arm_motor_states_final;
    {
        std::vector<xarm_sdk_joint_state_t> sdk_states(arm_motor_num_);
        xarm_sdk_get_arm_joint_states(xarm_, sdk_states.data(), static_cast<int>(arm_motor_num_));
        for (size_t i = 0; i < arm_motor_num_; ++i) {
            arm_motor_states_final.push_back({static_cast<double>(sdk_states[i].pos),
                                              static_cast<double>(sdk_states[i].vel), 0.0});
        }
    }

    std::vector<MotorState> gripper_motor_states_final;
    {
        xarm_sdk_joint_state_t sdk_gripper;
        xarm_sdk_get_gripper_state(xarm_, &sdk_gripper);
        gripper_motor_states_final.push_back({static_cast<double>(sdk_gripper.pos),
                                              static_cast<double>(sdk_gripper.vel), 0.0});
    }

    std::vector<JointState> joint_arm_final =
        xarmjointconverter_->motor_to_joint(arm_motor_states_final);
    std::vector<JointState> joint_hand_final =
        xarmgripperjointconverter_->motor_to_joint(gripper_motor_states_final);

    robot_state_->arm_state().set_all_references(joint_arm_final);
    robot_state_->hand_state().set_all_references(joint_hand_final);

    // 同时初始化 responses，防止 sync_references 在 leader 首次 unilateral_step 之前
    // 读到全零 response，将 follower 的 reference 瞬间置零引发大力矩过冲失控。
    robot_state_->arm_state().set_all_responses(joint_arm_final);
    robot_state_->hand_state().set_all_responses(joint_hand_final);

    return true;
}

bool Control::DetectVibration(const double* velocity, bool* what_axis) {
    bool vibration_detected = false;

    for (int i = 0; i < NJOINTS; ++i) {
        what_axis[i] = false;

        velocity_buffer_[i].push_back(velocity[i]);
        if (velocity_buffer_[i].size() > VEL_WINDOW_SIZE) velocity_buffer_[i].pop_front();

        if (velocity_buffer_[i].size() < VEL_WINDOW_SIZE) continue;

        double mean = std::accumulate(velocity_buffer_[i].begin(), velocity_buffer_[i].end(), 0.0) /
                      velocity_buffer_[i].size();

        double var = 0.0;
        for (double v : velocity_buffer_[i]) {
            var += (v - mean) * (v - mean);
        }

        double stddev = std::sqrt(var / velocity_buffer_[i].size());

        if (stddev > VIB_THRESHOLD) {
            what_axis[i] = true;
            vibration_detected = true;
            std::cout << "[VIBRATION] Joint " << i << " stddev: " << stddev << std::endl;
        }
    }

    return vibration_detected;
}