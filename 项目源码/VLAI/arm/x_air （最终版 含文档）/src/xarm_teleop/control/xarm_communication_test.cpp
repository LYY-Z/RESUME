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

#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <xarm_can_sdk.h>
#include <thread>

int main(int argc, char** argv) {
    try {
        std::cout << "=== XArm CAN Example ===" << std::endl;
        std::cout << "This example demonstrates the XArm SDK functionality" << std::endl;

        std::string can_interface = "can0";
        if (argc > 1) {
            can_interface = argv[1];
        }

        std::cout << "[INFO] Using CAN interface: " << can_interface << std::endl;

        // Initialize XArm SDK handle
        xarm_sdk_handle_t xarm = nullptr;
        int ret = xarm_sdk_create(can_interface.c_str(), 1, &xarm);
        if (ret != XARM_SDK_OK || !xarm) {
            char errbuf[256] = {};
            xarm_sdk_get_last_error(errbuf, sizeof(errbuf));
            std::cerr << "Failed to create SDK handle: " << errbuf << std::endl;
            return -1;
        }

        // Initialize arm motors
        const int motor_types[] = {
            XARM_SDK_MOTOR_DM8009, XARM_SDK_MOTOR_DM8009,
            XARM_SDK_MOTOR_DM4340, XARM_SDK_MOTOR_DM4340,
            XARM_SDK_MOTOR_DM4310, XARM_SDK_MOTOR_DM4310,
            XARM_SDK_MOTOR_DM4310};

        const uint32_t send_can_ids[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07};
        const uint32_t recv_can_ids[] = {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
        xarm_sdk_init_arm_motors(xarm, motor_types, send_can_ids, recv_can_ids, 7);

        // Initialize gripper
        std::cout << "Initializing gripper..." << std::endl;
        xarm_sdk_init_gripper_motor(xarm, XARM_SDK_MOTOR_DM4310, 0x08, 0x18);

        // Set callback mode to STATE
        xarm_sdk_set_callback_mode_state_all(xarm);
        xarm_sdk_refresh_all(xarm);
        xarm_sdk_recv_all(xarm, 5000);

        // Enable all motors
        std::cout << "\n=== Enabling Motors ===" << std::endl;
        xarm_sdk_enable_all(xarm);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        xarm_sdk_recv_all(xarm, 5000);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // Send zero MIT commands to all joints
        std::cout << "\n=== Controlling Motors ===" << std::endl;
        xarm_sdk_mit_param_t arm_zero[7] = {};  // zero-initialized
        xarm_sdk_arm_mit_control(xarm, arm_zero, 7);
        xarm_sdk_mit_param_t gripper_zero = {};
        xarm_sdk_gripper_mit_control(xarm, &gripper_zero);
        xarm_sdk_recv_all(xarm, 1000);

        // Display arm states loop
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for (int i = 0; i < 100; i++) {
            xarm_sdk_refresh_all(xarm);
            xarm_sdk_recv_all(xarm, 1000);

            xarm_sdk_joint_state_t arm_states[7] = {};
            xarm_sdk_get_arm_joint_states(xarm, arm_states, 7);
            for (int j = 0; j < 7; ++j) {
                std::cout << "Arm Joint[" << j << "] pos=" << arm_states[j].pos << std::endl;
            }

            xarm_sdk_joint_state_t gripper_state = {};
            xarm_sdk_get_gripper_state(xarm, &gripper_state);
            std::cout << "Gripper pos=" << gripper_state.pos << std::endl;

            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        xarm_sdk_disable_all(xarm);
        xarm_sdk_recv_all(xarm, 1000);
        xarm_sdk_destroy(xarm);

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return -1;
    }

    return 0;
}
