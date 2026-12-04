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

#pragma once

#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#include "../xarm_constants.hpp"

namespace xarm_init {

class XArmInitializer {
public:
    /**
     * @brief Initialize XArm via SDK with default configuration
     * @param can_device CAN device name (e.g., "can0", "can1")
     * @param enable_fd Enable CAN-FD mode (also enables debug output)
     * @return Initialized SDK handle (caller must call xarm_sdk_destroy to free)
     */
    static xarm_sdk_handle_t initialize_xarm(const std::string &can_device,
                                              bool enable_fd = true);

    /**
     * @brief Initialize XArm via SDK with custom motor configuration
     * @param can_device CAN device name
     * @param config Custom motor configuration
     * @param enable_fd Enable CAN-FD mode
     * @return Initialized SDK handle (caller must call xarm_sdk_destroy to free)
     */
    static xarm_sdk_handle_t initialize_xarm(const std::string &can_device,
                                              const MotorConfig &config,
                                              bool enable_fd = true);

private:
    /**
     * @brief Common initialization steps after creating SDK handle
     */
    static void initialize_(xarm_sdk_handle_t h, const MotorConfig &config, bool enable_fd);
};

}  // namespace xarm_init
