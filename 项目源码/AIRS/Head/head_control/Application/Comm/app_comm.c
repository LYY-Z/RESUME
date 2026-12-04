/**
  ******************************************************************************
  * @file    app_comm.c
  * @brief   通信应用层实现 (协议解析与分发)
  ******************************************************************************
  */
#include "app_comm.h"
#include "protocol.h"
#include "bsp_comm.h"
#include "app_ear_motor.h"
#include "app_ear_led.h"
#include "main.h"

// 状态机状态
typedef enum {
    STATE_WAIT_HEADER_1,
    STATE_WAIT_HEADER_2,
    STATE_WAIT_CMD,
    STATE_WAIT_LEN,
    STATE_WAIT_DATA,
    STATE_WAIT_CS
} CommState_t;

static CommState_t rx_state = STATE_WAIT_HEADER_1;
static uint8_t rx_cmd;
static uint8_t rx_len;
static uint8_t rx_data_idx;
static uint8_t rx_buffer[64];
static uint8_t rx_checksum;

// 接收包缓存
static uint8_t packet_cmd;
static uint8_t packet_len;
static uint8_t packet_data[64];
static volatile bool packet_received = false;

// 新增：超时检测相关变量
static uint32_t last_rx_time = 0;                 // 最后收到数据的时间
static bool auto_play_mode = false;               // 是否处于自动播放模式
static const uint32_t AUTO_MODE_TIMEOUT = 30000;  // 30秒无通信进入自动模式



/**
  * @brief  通信接收处理函数
  * @param  byte: 接收到的字节
  * @retval None
  */
void App_Comm_RxHandler(uint8_t byte) {
    // 原有的状态机处理逻辑
    switch (rx_state) {
        case STATE_WAIT_HEADER_1:
            if (byte == FRAME_HEADER_1) {
                rx_state = STATE_WAIT_HEADER_2;
                // 更新最后接收时间
                last_rx_time = HAL_GetTick();
                
                // 如果有串口数据，立即退出自动模式
                if (auto_play_mode) {
                    auto_play_mode = false;
                    App_EarLed_ExitAutoMode();  // 通知LED模块退出自动模式
                    App_EarMotor_ExitAutoMode();  // 通知舵机模块退出自动模式
                }
            }
            break;
        case STATE_WAIT_HEADER_2:
            if (byte == FRAME_HEADER_2) {
                rx_state = STATE_WAIT_CMD;
                rx_checksum = 0;
            } else {
                rx_state = STATE_WAIT_HEADER_1;
            }
            break;
        case STATE_WAIT_CMD:
            rx_cmd = byte;
            rx_checksum += byte;
            rx_state = STATE_WAIT_LEN;
            break;
        case STATE_WAIT_LEN:
            rx_len = byte;
            rx_checksum += byte;
            rx_data_idx = 0;
            if (rx_len == 0) rx_state = STATE_WAIT_CS;
            else rx_state = STATE_WAIT_DATA;
            break;
        case STATE_WAIT_DATA:
            rx_buffer[rx_data_idx++] = byte;
            rx_checksum += byte;
            if (rx_data_idx >= rx_len) rx_state = STATE_WAIT_CS;
            break;
        case STATE_WAIT_CS:
            if (byte == rx_checksum) {
                // 校验通过，如果上一包已处理完，则保存新包
                if (!packet_received) {
                    packet_cmd = rx_cmd;
                    packet_len = rx_len;
                    for(int i=0; i<rx_len; i++) packet_data[i] = rx_buffer[i];
                    packet_received = true;
                }
            }
            rx_state = STATE_WAIT_HEADER_1;
            break;
    }
}

/**
  * @brief  通信主处理函数
  * @retval None
  */
void App_Comm_Process(void) {
    uint32_t current_time = HAL_GetTick();
    
    // 检查是否超时进入自动模式
    if (!auto_play_mode && (current_time - last_rx_time > AUTO_MODE_TIMEOUT)) {
        auto_play_mode = true;
        App_EarLed_EnterAutoMode();
        App_EarMotor_EnterAutoMode();
    }
    
    // 处理接收到的数据包
    if (packet_received) {
        uint8_t status = 0x00;

        switch (packet_cmd) {
            case CMD_SET_MOTOR:
                // [EarId] [AxisId] [Angle] [Speed]
                if (packet_len >= 4) {
                    uint8_t ear = packet_data[0];
                    uint8_t axis = packet_data[1];
                    uint8_t angle = packet_data[2];
                    uint8_t spd = packet_data[3];
                    
                    App_EarMotor_SetMotion(ear, axis, angle, spd);
                } else {
                    status = 0x02;
                }
                break;
                
            case CMD_SET_LED_EFFECT:
                // [Region] [EffectID] [Speed]
                if (packet_len >= 3) {
                    App_EarLed_SetEffect((LedRegion_t)packet_data[0], (EffectMode_t)packet_data[1], packet_data[2]);
                } else {
                    status = 0x02;
                }
                break;
                
            case CMD_SET_LED_COLOR:
                // [Region] [StartIdx] [Count] [R] [G] [B]...
                if (packet_len >= 3) {
                    uint8_t region = packet_data[0];
                    uint8_t start_idx = packet_data[1];
                    uint8_t count = packet_data[2];
                    
                    if (packet_len >= (3 + count * 3)) {
                        App_EarLed_SetRawColors((LedRegion_t)region, start_idx, count, &packet_data[3]);
                    } else {
                        status = 0x02;
                    }
                } else {
                    status = 0x02;
                }
                break;
                
            case CMD_SET_LED_EFFECT_COLOR:
                // [Region] [EffectID] [Speed] [R] [G] [B]
                if (packet_len >= 6) {
                    App_EarLed_SetEffectColor((LedRegion_t)packet_data[0], (EffectMode_t)packet_data[1], packet_data[2], packet_data[3], packet_data[4], packet_data[5]);
                } else {
                    status = 0x02;
                }
                break;
            
            default:
                status = 0x03;
                break;
        }
        
        // 发送ACK
        App_Comm_SendAck(packet_cmd, status);
        
        packet_received = false;
    }
}

/**
  * @brief  发送ACK应答
  * @param  original_cmd: 原始命令
  * @param  status: 状态码
  * @retval None
  */
void App_Comm_SendAck(uint8_t original_cmd, uint8_t status) {
    uint8_t frame[6];
    frame[0] = FRAME_HEADER_1;
    frame[1] = FRAME_HEADER_2;
    frame[2] = CMD_ACK;
    frame[3] = 2; // Len
    frame[4] = original_cmd;
    frame[5] = status;
    uint8_t cs = frame[2] + frame[3] + frame[4] + frame[5];
    
    BSP_Comm_Transmit(frame, 6);
    BSP_Comm_Transmit(&cs, 1);
}

/**
  * @brief  发送电机状态报告
  * @param  ear_id: 耳朵ID
  * @param  axis_id: 轴ID
  * @param  angle: 角度值
  * @retval None
  */
void App_Comm_SendMotorReport(uint8_t ear_id, uint8_t axis_id, uint8_t angle) {
    uint8_t frame[7];
    frame[0] = FRAME_HEADER_1;
    frame[1] = FRAME_HEADER_2;
    frame[2] = CMD_REPORT_MOTOR;
    frame[3] = 3; // Len
    frame[4] = ear_id;
    frame[5] = axis_id;
    frame[6] = angle;
    uint8_t cs = frame[2] + frame[3] + frame[4] + frame[5] + frame[6];
    
    BSP_Comm_Transmit(frame, 7);
    BSP_Comm_Transmit(&cs, 1);
}

/**
  * @brief  发送LED状态报告
  * @param  region: 区域
  * @param  mode: 模式
  * @retval None
  */
void App_Comm_SendLedReport(uint8_t region, uint8_t mode) {
    uint8_t frame[6];
    frame[0] = FRAME_HEADER_1;
    frame[1] = FRAME_HEADER_2;
    frame[2] = CMD_REPORT_LED;
    frame[3] = 2; // Len
    frame[4] = region;
    frame[5] = mode;
    uint8_t cs = frame[2] + frame[3] + frame[4] + frame[5];
    
    BSP_Comm_Transmit(frame, 6);
    BSP_Comm_Transmit(&cs, 1);
}

/**
  * @brief  发送鼻子状态报告
  * @param  is_pressed: 是否按下
  * @retval None
  */
void App_Comm_SendNoseState(bool is_pressed) {
    uint8_t frame[5];
    frame[0] = FRAME_HEADER_1;
    frame[1] = FRAME_HEADER_2;
    frame[2] = CMD_REPORT_NOSE;
    frame[3] = 1; // Len
    frame[4] = is_pressed ? 1 : 0; // Data
    uint8_t cs = frame[2] + frame[3] + frame[4];
    
    BSP_Comm_Transmit(frame, 5);
    BSP_Comm_Transmit(&cs, 1);
}