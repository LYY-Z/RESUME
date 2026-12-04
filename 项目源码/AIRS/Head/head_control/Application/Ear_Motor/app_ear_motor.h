/**
  ******************************************************************************
  * @file    app_ear_motor.h
  * @brief   耳朵舵机应用层接口
  ******************************************************************************
  */
#ifndef __APP_EAR_MOTOR_H
#define __APP_EAR_MOTOR_H

#include "usart.h"
#include <stdint.h>

/**
 * @brief 初始化舵机控制 (归位)
 */
void App_EarMotor_Init(void);

/**
 * @brief 设置舵机运动目标
 * @param ear_id 耳朵ID (0:Left, 1:Right)
 * @param axis_id 轴ID (0:Pitch, 1:Yaw)
 * @param angle 目标角度 (0-100)
 * @param speed 运动速度 (0-100, 0最慢, 100最快)
 */
void App_EarMotor_SetMotion(uint8_t ear_id, uint8_t axis_id, uint8_t angle, uint8_t speed);

/**
 * @brief 舵机运动处理 (主循环调用，非阻塞)
 */
void App_EarMotor_Process(void);

void App_EarMotor_EnterAutoMode(void);

void App_EarMotor_ExitAutoMode(void);

#endif
