#ifndef __PWM_DRIVER_H
#define __PWM_DRIVER_H

#include "main.h"
#include "tim.h"

// PWM脉冲宽度定义
#define DEGREES_0_PULSE     50
#define DEGREES_180_PULSE   250

// 舵机PWM配置 - 修改为支持两个独立定时器
typedef struct {
    TIM_HandleTypeDef* timer1;      // 舵机1的定时器
    uint32_t channel1;              // 舵机1的通道
    TIM_HandleTypeDef* timer2;      // 舵机2的定时器
    uint32_t channel2;              // 舵机2的通道
    uint8_t servo2_reverse;         // 舵机2是否反向
} ServoPWMConfig;

// 手指配置结构
typedef struct {
    ServoPWMConfig pwm_config;
    uint16_t init_angles[2];
    uint16_t upper_angles[2];
    uint16_t lower_angles[2];
    uint16_t upper_left_angles[2];
    uint16_t upper_right_angles[2];
    uint16_t lower_left_angles[2];
    uint16_t lower_right_angles[2];
} FingerConfig;

// PWM驱动函数
void PWM_InitServo(const ServoPWMConfig* config);
void PWM_SetAngles(const ServoPWMConfig* config, uint16_t angle1, uint16_t angle2);
uint16_t PWM_AngleToPulse(uint16_t angle);

#endif
