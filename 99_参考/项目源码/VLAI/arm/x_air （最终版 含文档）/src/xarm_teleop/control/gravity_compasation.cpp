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

#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>
#include <xarm_teleop_sdk.h>

static xarm_teleop_handle_t g_handle = nullptr;
static volatile std::sig_atomic_t g_stop_requested = 0;

static void on_signal(int /*sig*/) {
    g_stop_requested = 1;
}

static void print_usage(const char *prog) {
    fprintf(stderr,
            "用法: %s <arm_side> <can_if> <urdf_path> [config_dir]\n"
            "  arm_side   : right_arm | left_arm\n"
            "  can_if     : CAN 接口，如 can0\n"
            "  urdf_path  : 机械臂 URDF 文件路径\n"
            "  config_dir : 配置目录（默认: config）\n",
            prog);
}

int main(int argc, char **argv) {
    if (argc < 4) {
        print_usage(argv[0]);
        return 1;
    }

    const char *arm_side   = argv[1];
    const char *can_if     = argv[2];
    const char *urdf_path  = argv[3];
    const char *config_dir = (argc >= 5) ? argv[4] : "config";

    fprintf(stdout,
            "=== XArm 重力补偿 (SDK %s) ===\n"
            "  arm_side   : %s\n"
            "  can_if     : %s\n"
            "  urdf_path  : %s\n"
            "  config_dir : %s\n",
            xarm_teleop_version(), arm_side, can_if, urdf_path, config_dir);

    int ret = xarm_teleop_create_gravity_comp(can_if, urdf_path, config_dir, &g_handle);
    if (ret != XARM_TELEOP_OK) {
        fprintf(stderr, "[ERROR] 初始化失败: %s\n", xarm_teleop_get_last_error());
        return 1;
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    ret = xarm_teleop_start(g_handle);
    if (ret != XARM_TELEOP_OK) {
        fprintf(stderr, "[ERROR] 启动失败: %s\n", xarm_teleop_get_last_error());
        xarm_teleop_destroy(g_handle);
        return 1;
    }

    fprintf(stdout, "重力补偿运行中，按 Ctrl+C 停止...\n");
    while (!g_stop_requested && xarm_teleop_is_running(g_handle) == 1) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    if (xarm_teleop_is_running(g_handle) == 1) {
        xarm_teleop_stop(g_handle);
    }
    xarm_teleop_destroy(g_handle);
    g_handle = nullptr;
    fprintf(stdout, "已停止。\n");
    return 0;
}

