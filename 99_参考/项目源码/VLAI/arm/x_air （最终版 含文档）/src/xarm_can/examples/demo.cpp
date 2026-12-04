// Copyright 2025 vlai.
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

#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <xarm/can/socket/xarm.hpp>
#include <xarm/damiao_motor/dm_motor_constants.hpp>
#include <thread>

int main() {
    try {
        std::cout << "=== XArm CAN Example ===" << std::endl;
        std::cout << "This example demonstrates the XArm API functionality" << std::endl;

        // Initialize XArm with CAN interface and enable CAN-FD
        std::cout << "Initializing XArm CAN..." << std::endl;
        xarm::can::socket::XArm xarm("can0", true);  // Use CAN-FD on can0 interface

        // Initialize arm motors
        std::vector<xarm::damiao_motor::MotorType> motor_types = {
            xarm::damiao_motor::MotorType::DM4310, xarm::damiao_motor::MotorType::DM4310};
        std::vector<uint32_t> send_can_ids = {0x01, 0x02};
        std::vector<uint32_t> recv_can_ids = {0x11, 0x12};
        xarm.init_arm_motors(motor_types, send_can_ids, recv_can_ids);

        // Initialize gripper
        std::cout << "Initializing gripper..." << std::endl;
        xarm.init_gripper_motor(xarm::damiao_motor::MotorType::DM4310, 0x08, 0x18);

        // Set callback mode to ignore and enable all motors
        xarm.set_callback_mode_all(xarm::damiao_motor::CallbackMode::IGNORE);

        // Enable all motors
        std::cout << "\n=== Enabling Motors ===" << std::endl;
        xarm.enable_all();
        // Allow time (2ms) for the motors to respond for slow operations like enabling
        xarm.recv_all(2000);

        // Set device mode to param and query motor id
        std::cout << "\n=== Querying Motor Recv IDs ===" << std::endl;
        xarm.set_callback_mode_all(xarm::damiao_motor::CallbackMode::PARAM);
        xarm.query_param_all(static_cast<int>(xarm::damiao_motor::RID::MST_ID));
        // Allow time (2ms) for the motors to respond for slow operations like querying
        // parameter from register
        xarm.recv_all(2000);

        // Access motors through components
        for (const auto& motor : xarm.get_arm().get_motors()) {
            std::cout << "Arm Motor: " << motor.get_send_can_id() << " ID: "
                      << motor.get_param(static_cast<int>(xarm::damiao_motor::RID::MST_ID))
                      << std::endl;
        }
        for (const auto& motor : xarm.get_gripper().get_motors()) {
            std::cout << "Gripper Motor: " << motor.get_send_can_id() << " ID: "
                      << motor.get_param(static_cast<int>(xarm::damiao_motor::RID::MST_ID))
                      << std::endl;
        }

        // Set device mode to state and control motor
        std::cout << "\n=== Controlling Motors ===" << std::endl;
        xarm.set_callback_mode_all(xarm::damiao_motor::CallbackMode::STATE);

        // Control arm motors with position control
        xarm.get_arm().mit_control_all({xarm::damiao_motor::MITParam{2, 1, 0, 0, 0},
                                           xarm::damiao_motor::MITParam{2, 1, 0, 0, 0}});
        xarm.recv_all(500);

        // Control arm motors with torque control
        xarm.get_arm().mit_control_all({xarm::damiao_motor::MITParam{0, 0, 0, 0, 0.1},
                                           xarm::damiao_motor::MITParam{0, 0, 0, 0, 0.1}});
        xarm.recv_all(500);

        // Control gripper
        std::cout << "Closing gripper..." << std::endl;
        xarm.get_gripper().close();
        xarm.recv_all(1000);

        for (int i = 0; i < 10; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

            xarm.refresh_all();
            xarm.recv_all(300);

            // Display arm motor states
            for (const auto& motor : xarm.get_arm().get_motors()) {
                std::cout << "Arm Motor: " << motor.get_send_can_id()
                          << " position: " << motor.get_position() << std::endl;
            }
            // Display gripper state
            for (const auto& motor : xarm.get_gripper().get_motors()) {
                std::cout << "Gripper Motor: " << motor.get_send_can_id()
                          << " position: " << motor.get_position() << std::endl;
            }
        }

        xarm.disable_all();
        xarm.recv_all(1000);

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return -1;
    }

    return 0;
}
