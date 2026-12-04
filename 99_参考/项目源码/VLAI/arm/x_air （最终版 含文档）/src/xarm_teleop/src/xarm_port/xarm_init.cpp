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

#include "xarm_init.hpp"

#include "../xarm_constants.hpp"

namespace xarm_init {

xarm_sdk_handle_t XArmInitializer::initialize_xarm(const std::string &can_device,
                                                    bool enable_fd) {
    MotorConfig config = DEFAULT_MOTOR_CONFIG;
    return initialize_xarm(can_device, config, enable_fd);
}

xarm_sdk_handle_t XArmInitializer::initialize_xarm(const std::string &can_device,
                                                    const MotorConfig &config,
                                                    bool enable_fd) {
    xarm_sdk_handle_t h = nullptr;
    int ret = xarm_sdk_create(can_device.c_str(), enable_fd ? 1 : 0, &h);
    if (ret != XARM_SDK_OK || h == nullptr) {
        char errbuf[256] = {};
        xarm_sdk_get_last_error(errbuf, sizeof(errbuf));
        throw std::runtime_error(std::string("xarm_sdk_create failed on ") +
                                 can_device + ": " + errbuf);
    }

    initialize_(h, config, enable_fd);
    return h;
}

void XArmInitializer::initialize_(xarm_sdk_handle_t h,
                                   const MotorConfig &config, bool enable_fd) {
    if (enable_fd) {
        std::cout << "Initializing arm motors..." << std::endl;
    }

    // Initialize arm motors
    xarm_sdk_init_arm_motors(h,
                              config.arm_motor_types.data(),
                              config.arm_send_can_ids.data(),
                              config.arm_recv_can_ids.data(),
                              static_cast<int>(config.arm_motor_types.size()));

    if (enable_fd) {
        std::cout << "Initializing gripper motor..." << std::endl;
    }

    // Initialize gripper motor
    xarm_sdk_init_gripper_motor(h,
                                 config.gripper_motor_type,
                                 config.gripper_send_can_id,
                                 config.gripper_recv_can_id);

    // Set callback mode for all motors to STATE
    xarm_sdk_set_callback_mode_state_all(h);

    if (enable_fd) {
        std::cout << "Enabling motors..." << std::endl;
    }

    // Enable all motors with appropriate delays
    xarm_sdk_enable_all(h);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    xarm_sdk_recv_all(h, 5000);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    if (enable_fd) {
        std::cout << "Arm motor count: " << config.arm_motor_types.size() << std::endl;
        std::cout << "Gripper motor count: 1" << std::endl;
    }
}

}  // namespace xarm_init
