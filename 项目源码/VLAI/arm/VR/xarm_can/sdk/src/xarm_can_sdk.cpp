#include "xarm_can_sdk.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include <xarm/can/socket/xarm.hpp>
#include <xarm/damiao_motor/dm_motor_constants.hpp>
#include <xarm/damiao_motor/dm_motor_control.hpp>

namespace {

struct XArmSdkContext {
    std::unique_ptr<xarm::can::socket::XArm> xarm;
};

thread_local std::string g_last_error;

int set_error(const std::string& msg, int code) {
    g_last_error = msg;
    return code;
}

int set_error(const std::string& msg) { return set_error(msg, XARM_SDK_ERR_EXCEPTION); }

XArmSdkContext* to_context(xarm_sdk_handle_t h) {
    if (!h) {
        set_error("null SDK handle", XARM_SDK_ERR_INVALID_ARGUMENT);
        return nullptr;
    }
    auto* ctx = reinterpret_cast<XArmSdkContext*>(h);
    if (!ctx->xarm) {
        set_error("SDK handle is not initialized", XARM_SDK_ERR_INVALID_STATE);
        return nullptr;
    }
    return ctx;
}

bool is_valid_motor_type(int motor_type) {
    return motor_type >= 0 && motor_type <= 9;
}

xarm::damiao_motor::MotorType to_motor_type(int motor_type) {
    switch (motor_type) {
        case XARM_SDK_MOTOR_DM4310: return xarm::damiao_motor::MotorType::DM4310;
        case XARM_SDK_MOTOR_DM4340: return xarm::damiao_motor::MotorType::DM4340;
        case XARM_SDK_MOTOR_DM6006: return xarm::damiao_motor::MotorType::DM6006;
        case XARM_SDK_MOTOR_DM8006: return xarm::damiao_motor::MotorType::DM8006;
        case XARM_SDK_MOTOR_DM8009: return xarm::damiao_motor::MotorType::DM8009;
        case XARM_SDK_MOTOR_DM10010L: return xarm::damiao_motor::MotorType::DM10010L;
        case XARM_SDK_MOTOR_DM10010: return xarm::damiao_motor::MotorType::DM10010;
        case XARM_SDK_MOTOR_DM1015: return static_cast<xarm::damiao_motor::MotorType>(0); // Unused in new SDK normally
        case XARM_SDK_MOTOR_DMH3510: return xarm::damiao_motor::MotorType::DMH3510;
        case XARM_SDK_MOTOR_DM_J4310_2EC: return xarm::damiao_motor::MotorType::DM4310_48V; // Best guess
        default: return xarm::damiao_motor::MotorType::DM4310;
    }
}

xarm::damiao_motor::MITParam to_mit_param(const xarm_sdk_mit_param_t& param) {
    xarm::damiao_motor::MITParam mit{};
    mit.q = static_cast<double>(param.pos);
    mit.dq = static_cast<double>(param.vel);
    mit.kp = static_cast<double>(param.kp);
    mit.kd = static_cast<double>(param.kd);
    mit.tau = static_cast<double>(param.torque);
    return mit;
}

}  // namespace

extern "C" {

const char* xarm_sdk_get_version(void) { return "1.1.0"; }

int xarm_sdk_create(const char* can_if, int enable_fd, xarm_sdk_handle_t* out) {
    if (!can_if || !out) {
        return set_error("xarm_sdk_create invalid argument", XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    try {
        auto* ctx = new XArmSdkContext();
        ctx->xarm = std::make_unique<xarm::can::socket::XArm>(can_if, enable_fd != 0);
        *out = reinterpret_cast<xarm_sdk_handle_t>(ctx);
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::bad_alloc&) {
        return set_error("xarm_sdk_create out of memory");
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_create exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_create unknown exception");
    }
}

int xarm_sdk_destroy(xarm_sdk_handle_t h) {
    if (!h) {
        return XARM_SDK_OK;
    }

    auto* ctx = reinterpret_cast<XArmSdkContext*>(h);
    delete ctx;
    g_last_error.clear();
    return XARM_SDK_OK;
}

int xarm_sdk_init_arm_motors(xarm_sdk_handle_t h, const int* motor_types, const uint32_t* send_ids,
                             const uint32_t* recv_ids, int count) {
    if (!motor_types || !send_ids || !recv_ids || count <= 0) {
        return set_error("xarm_sdk_init_arm_motors invalid argument",
                         XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        std::vector<xarm::damiao_motor::MotorType> motor_type_vec;
        std::vector<uint32_t> send_id_vec;
        std::vector<uint32_t> recv_id_vec;
        motor_type_vec.reserve(static_cast<size_t>(count));
        send_id_vec.reserve(static_cast<size_t>(count));
        recv_id_vec.reserve(static_cast<size_t>(count));

        for (int i = 0; i < count; ++i) {
            if (!is_valid_motor_type(motor_types[i])) {
                return set_error("xarm_sdk_init_arm_motors invalid motor type at index " +
                                     std::to_string(i),
                                 XARM_SDK_ERR_INVALID_ARGUMENT);
            }
            motor_type_vec.push_back(to_motor_type(motor_types[i]));
            send_id_vec.push_back(send_ids[i]);
            recv_id_vec.push_back(recv_ids[i]);
        }

        ctx->xarm->init_arm_motors(motor_type_vec, send_id_vec, recv_id_vec);
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_init_arm_motors exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_init_arm_motors unknown exception");
    }
}

int xarm_sdk_init_gripper_motor(xarm_sdk_handle_t h, int motor_type, uint32_t send_id,
                                uint32_t recv_id) {
    if (!is_valid_motor_type(motor_type)) {
        return set_error("xarm_sdk_init_gripper_motor invalid motor_type",
                         XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->init_gripper_motor(to_motor_type(motor_type), send_id, recv_id);
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_init_gripper_motor exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_init_gripper_motor unknown exception");
    }
}

int xarm_sdk_enable_all(xarm_sdk_handle_t h) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->enable_all();
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_enable_all exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_enable_all unknown exception");
    }
}

int xarm_sdk_disable_all(xarm_sdk_handle_t h) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->disable_all();
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_disable_all exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_disable_all unknown exception");
    }
}

int xarm_sdk_set_zero_all(xarm_sdk_handle_t h) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->set_zero_all();
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_set_zero_all exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_set_zero_all unknown exception");
    }
}

int xarm_sdk_refresh_all(xarm_sdk_handle_t h) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->refresh_all();
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_refresh_all exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_refresh_all unknown exception");
    }
}

int xarm_sdk_recv_all(xarm_sdk_handle_t h, int timeout_us) {
    if (timeout_us < 0) {
        return set_error("xarm_sdk_recv_all invalid timeout_us", XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->recv_all(timeout_us);
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_recv_all exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_recv_all unknown exception");
    }
}

int xarm_sdk_set_callback_mode_state_all(xarm_sdk_handle_t h) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->set_callback_mode_all(xarm::damiao_motor::CallbackMode::STATE);
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_set_callback_mode_state_all exception: ") +
                         e.what());
    } catch (...) {
        return set_error("xarm_sdk_set_callback_mode_state_all unknown exception");
    }
}

int xarm_sdk_get_arm_joint_states(xarm_sdk_handle_t h, xarm_sdk_joint_state_t* states,
                                  int count) {
    if (!states || count <= 0) {
        return set_error("xarm_sdk_get_arm_joint_states invalid argument",
                         XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        const auto& motors = ctx->xarm->get_arm().get_motors();
        if (static_cast<size_t>(count) > motors.size()) {
            return set_error("xarm_sdk_get_arm_joint_states count out of range",
                             XARM_SDK_ERR_INVALID_ARGUMENT);
        }
        for (int i = 0; i < count; ++i) {
            states[i].pos = static_cast<float>(motors[static_cast<size_t>(i)].get_position());
            states[i].vel = static_cast<float>(motors[static_cast<size_t>(i)].get_velocity());
            states[i].torque = static_cast<float>(motors[static_cast<size_t>(i)].get_torque());
        }
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_get_arm_joint_states exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_get_arm_joint_states unknown exception");
    }
}

int xarm_sdk_get_gripper_state(xarm_sdk_handle_t h, xarm_sdk_joint_state_t* state) {
    if (!state) {
        return set_error("xarm_sdk_get_gripper_state invalid argument",
                         XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        const auto& motors = ctx->xarm->get_gripper().get_motors();
        if (motors.empty()) {
            return set_error("xarm_sdk_get_gripper_state gripper not initialized",
                             XARM_SDK_ERR_INVALID_STATE);
        }
        state->pos = static_cast<float>(motors[0].get_position());
        state->vel = static_cast<float>(motors[0].get_velocity());
        state->torque = static_cast<float>(motors[0].get_torque());
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_get_gripper_state exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_get_gripper_state unknown exception");
    }
}

int xarm_sdk_gripper_open(xarm_sdk_handle_t h, float kp, float kd) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->get_gripper().open(static_cast<double>(kp), static_cast<double>(kd));
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_gripper_open exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_gripper_open unknown exception");
    }
}

int xarm_sdk_gripper_close(xarm_sdk_handle_t h, float kp, float kd) {
    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->get_gripper().close(static_cast<double>(kp), static_cast<double>(kd));
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_gripper_close exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_gripper_close unknown exception");
    }
}

int xarm_sdk_gripper_mit_control(xarm_sdk_handle_t h, const xarm_sdk_mit_param_t* param) {
    if (!param) {
        return set_error("xarm_sdk_gripper_mit_control invalid argument",
                         XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        ctx->xarm->get_gripper().mit_control_all({to_mit_param(*param)});
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_gripper_mit_control exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_gripper_mit_control unknown exception");
    }
}

int xarm_sdk_arm_mit_control(xarm_sdk_handle_t h, const xarm_sdk_mit_param_t* params, int count) {
    if (!params || count <= 0) {
        return set_error("xarm_sdk_arm_mit_control invalid argument", XARM_SDK_ERR_INVALID_ARGUMENT);
    }

    XArmSdkContext* ctx = to_context(h);
    if (!ctx) {
        return XARM_SDK_ERR_INVALID_STATE;
    }

    try {
        std::vector<xarm::damiao_motor::MITParam> mit_params;
        mit_params.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) {
            mit_params.push_back(to_mit_param(params[i]));
        }

        ctx->xarm->get_arm().mit_control_all(mit_params);
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(std::string("xarm_sdk_arm_mit_control exception: ") + e.what());
    } catch (...) {
        return set_error("xarm_sdk_arm_mit_control unknown exception");
    }
}

int xarm_sdk_get_last_error(char* buffer, int buffer_len) {
    if (!buffer || buffer_len <= 0) {
        return XARM_SDK_ERR_INVALID_ARGUMENT;
    }

    if (g_last_error.empty()) {
        buffer[0] = '\0';
        return XARM_SDK_OK;
    }

    const size_t max_copy = static_cast<size_t>(buffer_len - 1);
    const size_t copy_len = std::min(max_copy, g_last_error.size());
    std::memcpy(buffer, g_last_error.data(), copy_len);
    buffer[copy_len] = '\0';
    return XARM_SDK_OK;
}

}  // extern "C"
