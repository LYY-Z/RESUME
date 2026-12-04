/**
  ******************************************************************************
  * @file    protocol.h
  * @brief   通信协议定义与公共枚举
  ******************************************************************************
  */
#ifndef __PROTOCOL_H
#define __PROTOCOL_H

#include <stdint.h>

// ==========================================
// 枚举定义
// ==========================================

// 耳朵 ID
typedef enum {
    EAR_LEFT = 0,
    EAR_RIGHT = 1
} EarId_t;

// 自由度 ID
typedef enum {
    AXIS_PITCH = 0, // 前后运动
    AXIS_YAW   = 1  // 左右运动
} AxisId_t;

// 灯带区域 (对应两个耳朵)
typedef enum {
    REGION_LEFT_EAR  = 0,
    REGION_RIGHT_EAR = 1,
    REGION_ALL_EARS  = 0xFF
} LedRegion_t;

// 灯效模式 (参考 led_control)
typedef enum {
    EFFECT_OFF = 0,
    EFFECT_STATIC = 1,
    EFFECT_BREATHING = 2,
    EFFECT_FLOWING = 3,
    EFFECT_MARQUEE = 4,
    EFFECT_RAINBOW = 5,
    EFFECT_CUSTOM = 0xFF
} EffectMode_t;

// ==========================================
// 指令定义
// ==========================================
#define FRAME_HEADER_1          0xAA
#define FRAME_HEADER_2          0x55

// 下行指令 (ROS -> STM32)
#define CMD_SET_LED_EFFECT      0x01 // [Region] [EffectID] [Speed]
#define CMD_SET_LED_COLOR       0x02 // [Region] [StartIdx] [Count] [R] [G] [B]...
#define CMD_SET_LED_EFFECT_COLOR 0x03 // [Region] [EffectID] [Speed] [R] [G] [B]
#define CMD_SET_MOTOR           0x04 // [EarId] [AxisId] [Angle] [Speed]

// 上行指令 (STM32 -> ROS)
#define CMD_ACK                 0x00 // [Original_CMD] [Status]
#define CMD_REPORT_NOSE         0x10 // [IsPressed]
#define CMD_REPORT_MOTOR        0x11 // [EarId] [AxisId] [CurrentAngle]
#define CMD_REPORT_LED          0x12 // [Region] [CurrentMode]

#endif // __PROTOCOL_H
