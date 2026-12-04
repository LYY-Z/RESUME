#ifndef __taihu_MOTOR_H
#define __taihu_MOTOR_H

#include <algorithm>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>

#include "can_bus.h"

namespace taihu_motor {

enum CMD { SET_ZERO = 0x03, COMM_MODE = 0x81, QUERY_ID = 0x82 };

typedef enum AckStatus {
    ACK_STATUS_0 = 0,
    ACK_STATUS_1,
    ACK_STATUS_2,
    ACK_STATUS_3,
    ACK_STATUS_4,
    ACK_STATUS_5,
} AckStatus_e;

enum ControlMode {
    MIT_MODE = 1,         //力位混控
    SERVO_POS_MODE = 2,   //伺服位置 控制模式
    SERVO_VEL_MODE0 = 3,  //伺服速度 控制模式
};

enum TaiHuCMD {
    TH_CMD_GET_MOTOR_ERROR_STATUS = 0x0A,
    TH_CMD_GET_GEAR_RARIO_ = 0x41,
    TH_CMD_GET_MOTOR_RUNNING_MODE_ = 0x03,
    TH_CMD_GET_MOTOR_POS_CNT_ = 0x08,
    TH_CMD_GET_MOTOR_VELOCITY_ = 0x06,
    TH_CMD_SET_MOTOR_ID_ = 0x2E,
    TH_CMD_SET_UPDATE_FLASH_ = 0x0E,
    TH_CMD_GET_ZERO_OFFSET_CNT_ = 0x54,
    TH_CMD_SET_ZERO_OFFSET_CNT_ = 0x53,
    TH_CMD_SET_MOTOR_STOP_MODE_ = 0x02,
    TH_CMD_SET_MOTOR_RUN_TO_POS_CNT_ = 0x1E,
};

#define KP_MIN 0.0f
#define KP_MAX 1000.0f
#define KD_MIN 0.0f
#define KD_MAX 30.0f
#define POS_MIN -12.5f
#define POS_MAX 12.5f
#define SPD_MIN -18.0f
#define SPD_MAX 18.0f
#define T_MAXX 3.3f
#define def_ratio 51
#define def_KT 0.024f
#define T_MINX -3.3f
#define T_MAXX 3.3f
#define I_MINX -2.0f
#define I_MAXX 2.0f

union RV_TypeConvert  // RV_TypeConvert是这个union的 类型名
{
    float to_float;
    int to_int;
    unsigned int to_uint;
    uint8_t buf[4];
} rv_type_convert;

class taihuMotor {
   public:
    taihuMotor(std::shared_ptr<CanBus> bus, uint32_t motor_id,
               int32_t direction)
        : bus_{bus}, motor_id_{motor_id}, direction_{direction} {
        connected_ = false;
    }
    ~taihuMotor(void) {}

    bool connect(void) { return init_motor(); }

    int ti5_float_to_uint(float x, float x_min, float x_max, int bits) {
        float span = x_max - x_min;
        float offset = x_min;
        return (int)((x - offset) * ((float)((1 << bits) - 1)) / span);
    }
    float ti5_uint_to_float(int x_int, float x_min, float x_max, int bits) {
        float span = x_max - x_min;
        float offset = x_min;
        return ((float)x_int) * span / ((float)((1 << bits) - 1)) + offset;
    }

    bool send_command(const struct can_frame& cmd_frame,
                      struct can_frame& resp_frame) {
        try {
            if (!bus_->send(&cmd_frame)) {
                std::cout << "[CAN] Send failed, cmd: 0x" << std::hex
                          << (int)cmd_frame.data[0] << std::dec << std::endl;
                return false;
            }
        }

        catch (...) {
            std::cout << "catch error:..." << std::endl;
            return false;
        }

        do {
            if (!bus_->recv(&resp_frame)) {
                std::cout << "recv time out" << std::endl;
                break;
            }

            if (resp_frame.can_id != motor_id_ ||
                resp_frame.data[0] != cmd_frame.data[0]) {
                // std::cout << "cmd diff resp, command id & resp id: "
                //           << std::showbase << std::hex
                //           << (int)cmd_frame.data[0] << " "
                //           << (int)resp_frame.data[0]
                //           << std::dec << std::endl;
                continue;
            }
            // std::cout << "recv right answer" << std::endl;
            break;
        } while (true);
        return true;
    }

    bool send_command_without_res(const struct can_frame& cmd_frame) {
        try {
            if (!bus_->send(&cmd_frame))  //发送并接收成功才返回true
            {
                std::cout << "send_command_without_res failed, command id:"
                          << cmd_frame.data[0] << std::endl;
                return false;
            }
        } catch (...) {
            return false;
        }
        return true;
    }

    bool one_byte_write_command(int32_t command) {
        if (!connected_) return false;
        struct can_frame cmd_frame = {0}, resp_frame = {0};
        cmd_frame.can_id = motor_id_;
        cmd_frame.can_dlc = 1;
        cmd_frame.data[0] = command;
        return send_command_without_res(cmd_frame);
    }

    bool one_byte_read_command(int32_t command, int32_t& res_value) {
        struct can_frame cmd_frame = {0}, resp_frame = {0};
        cmd_frame.can_id = motor_id_;
        cmd_frame.can_dlc = 1;
        cmd_frame.data[0] = command;
        bool res = send_command(cmd_frame, resp_frame);
        if (res == false) {
            return false;
        }
        if (resp_frame.can_dlc != 5) {
            return false;
        }

        res_value = resp_frame.data[1] | (resp_frame.data[2] << 8) |
                    (resp_frame.data[3] << 16) | (resp_frame.data[4] << 24);
        return true;
    }

    bool five_byte_write_command(int32_t command, const int32_t& param) {
        if (!connected_) return false;
        struct can_frame cmd_frame = {0}, resp_frame = {0};
        cmd_frame = {0}, resp_frame = {0};
        cmd_frame.can_id = motor_id_;
        cmd_frame.can_dlc = 5;
        cmd_frame.data[0] = command;
        cmd_frame.data[1] = (uint8_t)(param & 0xFF);
        cmd_frame.data[2] = (uint8_t)((param >> 8) & 0xFF);
        cmd_frame.data[3] = (uint8_t)((param >> 16) & 0xFF);
        cmd_frame.data[4] = (uint8_t)((param >> 24) & 0xFF);
        return send_command_without_res(cmd_frame);
    }

    bool five_byte_read_command(int32_t command, const int32_t& param,
                                int32_t& res_value) {
        if (!connected_) return false;
        struct can_frame cmd_frame = {0}, resp_frame = {0};
        cmd_frame = {0}, resp_frame = {0};
        cmd_frame.can_id = motor_id_;
        cmd_frame.can_dlc = 5;
        cmd_frame.data[0] = command;
        cmd_frame.data[1] = (uint8_t)(param & 0xFF);
        cmd_frame.data[2] = (uint8_t)((param >> 8) & 0xFF);
        cmd_frame.data[3] = (uint8_t)((param >> 16) & 0xFF);
        cmd_frame.data[4] = (uint8_t)((param >> 24) & 0xFF);
        bool res = send_command(cmd_frame, resp_frame);
        if (res == false) {
            return false;
        }
        if (resp_frame.can_dlc != 5) {
            return false;
        }

        res_value = resp_frame.data[1] | (resp_frame.data[2] << 8) |
                    (resp_frame.data[3] << 16) | (resp_frame.data[4] << 24);
        return true;
    }

    bool six_byte_read_command(int32_t command, const int64_t& param,
                               int32_t& res_value) {
        struct can_frame cmd_frame = {0}, resp_frame = {0};
        cmd_frame = {0}, resp_frame = {0};
        cmd_frame.can_id = motor_id_;
        cmd_frame.can_dlc = 6;
        cmd_frame.data[0] = command;
        cmd_frame.data[1] = (uint8_t)(param & 0xFF);
        cmd_frame.data[2] = (uint8_t)((param >> 8) & 0xFF);
        cmd_frame.data[3] = (uint8_t)((param >> 16) & 0xFF);
        cmd_frame.data[4] = (uint8_t)((param >> 24) & 0xFF);
        cmd_frame.data[5] = (uint8_t)((param >> 32) & 0xFF);
        bool res = send_command(cmd_frame, resp_frame);
        if (res == false) {
            return false;
        }
        if (resp_frame.can_dlc != 6) {
            return false;
        }

        res_value =
            (int32_t)((resp_frame.data[2]) | (resp_frame.data[3] << 8) |
                      (resp_frame.data[4] << 16) | (resp_frame.data[5] << 24));
        return true;
    }

    bool eight_byte_read_command(float kp, float kd, float pos, float spd,
                                 float tor) {
        int kp_int;
        int kd_int;
        int pos_int;
        int spd_int;
        int tor_int;

        if (kp > KP_MAX)
            kp = KP_MAX;
        else if (kp < KP_MIN)
            kp = KP_MIN;

        if (kd > KD_MAX)
            kd = KD_MAX;
        else if (kd < KD_MIN)
            kd = KD_MIN;

        if (pos > POS_MAX)
            pos = POS_MAX;
        else if (pos < POS_MIN)
            pos = POS_MIN;

        if (spd > SPD_MAX)
            spd = SPD_MAX;
        else if (spd < SPD_MIN)
            spd = SPD_MIN;

        if (tor > T_MAXX)
            tor = T_MAXX;
        else if (tor < T_MINX)
            tor = T_MINX;

        kp_int = ti5_float_to_uint(kp, KP_MIN, KP_MAX, 12);
        kd_int = ti5_float_to_uint(kd, KD_MIN, KD_MAX, 9);
        pos_int = ti5_float_to_uint(pos, POS_MIN, POS_MAX, 16);
        spd_int = ti5_float_to_uint(spd, SPD_MIN, SPD_MAX, 12);
        tor_int = ti5_float_to_uint(tor, T_MINX, T_MAXX, 12);

        struct can_frame cmd_frame = {0}, resp_frame = {0};
        cmd_frame = {0}, resp_frame = {0};
        cmd_frame.can_id = motor_id_;
        cmd_frame.can_dlc = 8;
        cmd_frame.data[0] = 0x00 | (kp_int >> 7);
        cmd_frame.data[1] = ((kp_int & 0X7F) << 1) | ((kd_int & 0X100) >> 8);
        cmd_frame.data[2] = kd_int & 0XFF;
        cmd_frame.data[3] = pos_int >> 8;
        cmd_frame.data[4] = pos_int & 0XFF;
        cmd_frame.data[5] = spd_int >> 4;
        cmd_frame.data[6] = ((spd_int & 0X0F) << 4) | (tor_int >> 8);
        cmd_frame.data[7] = tor_int & 0XFF;
        // std::cout << "send eight command" << std::endl;
        return send_command_without_res(cmd_frame);
    }

    bool init_motor(void) {
        // 查询报错信息
        std::cout << "init_motor" << std::endl;
        int32_t err;
        if (one_byte_read_command(TH_CMD_GET_MOTOR_ERROR_STATUS, err) ==
            false) {
            std::cout << "TH_CMD_GET_MOTOR_ERROR_STATUS error" << std::endl;
            return false;
        }

        if (err == 0) {
            std::cout << "Motor OK" << std::endl;
        } else {
            if (err & (1 << 1)) std::cout << "Over Voltage!" << std::endl;
            if (err & (1 << 2)) std::cout << "Under Voltage!" << std::endl;
            if (err & (1 << 4)) std::cout << "Start Error!" << std::endl;
            if (err & (1 << 5))
                std::cout << "Speed Feedback Error!" << std::endl;
            if (err & (1 << 6)) std::cout << "Over Current!" << std::endl;
            if (err & (1 << 16))
                std::cout << "Encoder Communication Error!" << std::endl;
            if (err & (1 << 17))
                std::cout << "Motor Temperature High!" << std::endl;
            return false;
        }

        // 获取减速比
        int32_t radio = 0;
        if (six_byte_read_command(TH_CMD_GET_GEAR_RARIO_, 0x40, radio) ==
            false) {
            std::cout << "TH_CMD_GET_GEAR_RARIO_ error" << std::endl;
            return false;
        }
        gear_ratio_ = radio;

        connected_ = true;
        return true;
    }

    bool set_motor_stop_mode(void) {
        if (one_byte_write_command(TH_CMD_SET_MOTOR_STOP_MODE_) == false) {
            std::cout << "TH_CMD_SET_MOTOR_STOP_MODE_ error" << std::endl;
            return false;
        }

        int motor_mode = 0;
        do {
            if (one_byte_read_command(TH_CMD_GET_MOTOR_RUNNING_MODE_,
                                      motor_mode) == false) {
                std::cout << "TH_CMD_GET_MOTOR_RUNNING_MODE_ error"
                          << std::endl;
                return false;
            }

            if (motor_mode == 0) {
                std::cout << "motor stop success" << std::endl;
                break;
            }

            std::cout << "motor running: " << motor_mode
                      << ", stop and try again" << std::endl;
            std::this_thread::sleep_for(std::chrono::microseconds(1));
        } while (true);
        return true;
    }

    // 电机零点设置
    bool set_zero_position(void) {
        if (set_motor_stop_mode() == false) {
            std::cout << "set_motor_stop_mode error" << std::endl;
            return false;
        }

        int32_t current_cnt = 0;
        if (one_byte_read_command(TH_CMD_GET_MOTOR_POS_CNT_, current_cnt) ==
            false) {
            std::cout << "TH_CMD_GET_MOTOR_POS_CNT_ error" << std::endl;
            return false;
        }

        int32_t zero_cnt = 0;
        if (one_byte_read_command(TH_CMD_GET_ZERO_OFFSET_CNT_, zero_cnt) ==
            false) {
            std::cout << "TH_CMD_GET_MOTOR_POS_CNT_ error" << std::endl;
            return false;
        }

        int32_t new_zero_cnt = current_cnt + zero_cnt;
        if (five_byte_write_command(TH_CMD_SET_ZERO_OFFSET_CNT_,
                                    new_zero_cnt) == false) {
            std::cout << "TH_CMD_SET_ZERO_OFFSET_CNT_ error" << std::endl;
            return false;
        }

        if (one_byte_write_command(TH_CMD_SET_UPDATE_FLASH_) == false) {
            std::cout << "TH_CMD_SET_UPDATE_FLASH_ error" << std::endl;
            return false;
        }

        return true;
    }

    bool clear_zero_offset(void) {
        if (set_motor_stop_mode() == false) {
            std::cout << "set_motor_stop_mode error" << std::endl;
            return false;
        }

        int32_t new_zero_cnt = 0;
        if (five_byte_write_command(TH_CMD_SET_ZERO_OFFSET_CNT_,
                                    new_zero_cnt) == false) {
            std::cout << "TH_CMD_SET_ZERO_OFFSET_CNT_ error" << std::endl;
            return false;
        }

        if (one_byte_write_command(TH_CMD_SET_UPDATE_FLASH_) == false) {
            std::cout << "TH_CMD_SET_UPDATE_FLASH_ error" << std::endl;
            return false;
        }

        // int32_t pos_cnt = 0;
        // if (five_byte_write_command(TH_CMD_SET_MOTOR_RUN_TO_POS_CNT_,
        // pos_cnt) == false)
        // {
        //     std::cout << "TH_CMD_SET_MOTOR_RUN_TO_POS_CNT_ error" <<
        //     std::endl; return false;
        // }

        return update_current_pos_rad();
    }

    // 设置新ID
    bool set_new_id(uint32_t new_id) {
        if (five_byte_write_command(TH_CMD_SET_MOTOR_ID_, new_id) == false) {
            std::cout << "TH_CMD_SET_MOTOR_ID_ error" << std::endl;
            return false;
        }

        motor_id_ = new_id;
        if (one_byte_write_command(TH_CMD_SET_UPDATE_FLASH_) == false) {
            std::cout << "TH_CMD_SET_UPDATE_FLASH_ error" << std::endl;
            return false;
        }
        return true;
    }

    // 力位混控
    bool control_mit(float pos, float tor) {
        float kp = 64.0f;
        float kd = 16.f;
        float spd = 0.0f;
        eight_byte_read_command(kp, kd, pos * direction_, spd * direction_,
                                tor * direction_);
        update_current_pos_rad();
        update_current_velocity_rad();
        return true;
    }

    // 伺服位置控制
    bool control_servo_position(float pos, uint16_t spd, uint16_t cur,
                                AckStatus_e ack = ACK_STATUS_1) {
        int32_t pos_cnt =
            static_cast<int32_t>(pos * direction_ * 262144.0f / 2 / M_PI);
        // std::cout << "control_servo_position:" << pos_cnt << std::endl;
        if (five_byte_write_command(TH_CMD_SET_MOTOR_RUN_TO_POS_CNT_,
                                    pos_cnt) == false) {
            std::cout << "TH_CMD_SET_MOTOR_RUN_TO_POS_CNT_ error" << std::endl;
            return false;
        }

        return true;
    }

    bool update_current_pos_rad() {
        int32_t current_cnt = 0;
        if (one_byte_read_command(TH_CMD_GET_MOTOR_POS_CNT_, current_cnt) ==
            false) {
            std::cout << "TH_CMD_GET_MOTOR_POS_CNT_ error" << std::endl;
            return false;
        }

        angle_actual_rad = (current_cnt * 2 * M_PI / 262144.0f) * direction_;
        return true;
    }

    bool update_current_velocity_rad() {
        int32_t current_cnt = 0;
        if (one_byte_read_command(TH_CMD_GET_MOTOR_VELOCITY_, current_cnt) ==
            false) {
            std::cout << "TH_CMD_GET_MOTOR_POS_CNT_ error" << std::endl;
            return false;
        }
        // std::cout << "speed cnt:" << current_cnt << std::endl;
        speed_actual_rad = (current_cnt * 360 / 6 / 100 / gear_ratio_) * 2 *
                           M_PI / 60 * direction_;
        // speed_actual_rad = current_cnt;
        return true;
    }

    bool control_servo_speed(float spd, uint16_t cur,
                             AckStatus_e ack = ACK_STATUS_1) {
        return true;
    }

    bool control_servo_cur_tor(int16_t cur_tor, uint8_t ctrl_type,
                               AckStatus_e ack = ACK_STATUS_1) {
        return true;
    }

    float get_position(AckStatus_e ack = ACK_STATUS_1) {
        update_current_pos_rad();
        return angle_actual_rad;
    }

    float get_velocity(AckStatus_e ack = ACK_STATUS_1) {
        return speed_actual_rad;
    }

    float get_current(AckStatus_e ack = ACK_STATUS_1) {
        return current_actual_float;
    }

    float get_temperature(void) { return 1.0f * temperature; }

    uint32_t get_motor_id(void) { return motor_id_; }

   private:
    std::shared_ptr<CanBus> bus_;
    uint32_t motor_id_;
    bool connected_;

    uint16_t angle_actual_int;
    uint16_t angle_desired_int;
    int16_t speed_actual_int;
    int16_t speed_desired_int;
    int16_t current_actual_int;
    int16_t current_desired_int;
    float speed_actual_rad;
    float speed_desired_rad;
    float angle_actual_rad;
    float angle_desired_rad;
    uint8_t temperature;
    uint8_t mos_temperature;
    uint8_t error;
    float angle_actual_float;
    float speed_actual_float;
    float current_actual_float;
    float angle_desired_float;
    float speed_desired_float;
    float current_desired_float;
    float power;
    uint16_t acceleration;
    uint16_t linkage_KP;
    uint16_t speed_KI;
    uint16_t feedback_KP;
    uint16_t feedback_KD;
    int32_t gear_ratio_;
    int32_t direction_;

    uint16_t float_to_uint(float x, float x_min, float x_max, int bits) {
        // Converts a float to an unsigned int, given range and number of bits
        x = std::clamp(x, x_min, x_max);
        float span = x_max - x_min;
        float offset = x_min;
        return (uint16_t)((x - offset) * ((float)((1 << bits) - 1)) / span);
    }

    float uint_to_float(int x_int, float x_min, float x_max, int bits) {
        // converts unsigned int to float, given range and number of bits
        float span = x_max - x_min;
        float offset = x_min;
        return ((float)x_int) * span / ((float)(1 << bits)) + offset;
    }

    bool parse_resp_frame(struct can_frame* resp_frame, AckStatus_e ack) {
        return true;
    }
};
};  // namespace taihu_motor

#endif  // __taihu_MOTOR_H
