/**
  ******************************************************************************
  * @file    bsp_ear_motor.h
  * @brief   耳朵舵机底层驱动 - SC09舵机（300度/1024步）
  ******************************************************************************
  */
#ifndef __BSP_EAR_MOTOR_H
#define __BSP_EAR_MOTOR_H

#include "main.h"
#include <stdint.h>

/* ============================================
 * SC09舵机配置参数
 * SC09: 300度/1024步串行总线舵机
 * ============================================ */

// 舵机ID映射（修改此处调整总线上的ID）
#define SERVO_ID_LEFT_PITCH     0    // 左耳俯仰
#define SERVO_ID_LEFT_YAW       1    // 左耳偏航
#define SERVO_ID_RIGHT_PITCH    4    // 右耳俯仰
#define SERVO_ID_RIGHT_YAW      8    // 右耳偏航

/* ============================================
 * 每个舵机的独立配置
 * 可根据实际机械结构调整以下数值
 * ============================================ */

// 左耳俯仰 (Servo 0)
#define LEFT_PITCH_MIN_POS      0       // 最小位置（对应上层0%）
#define LEFT_PITCH_MAX_POS      1023    // 最大位置（对应上层100%）
#define LEFT_PITCH_DIRECTION    -1       // 方向：1=正向（位置值随角度增大），-1=反向

// 左耳偏航 (Servo 1)
#define LEFT_YAW_MIN_POS        0
#define LEFT_YAW_MAX_POS        1023
#define LEFT_YAW_DIRECTION      1     // 反向示例

// 右耳俯仰 (Servo 2)
#define RIGHT_PITCH_MIN_POS     0
#define RIGHT_PITCH_MAX_POS     1023
#define RIGHT_PITCH_DIRECTION   1

// 右耳偏航 (Servo 3)
#define RIGHT_YAW_MIN_POS       0
#define RIGHT_YAW_MAX_POS       1023
#define RIGHT_YAW_DIRECTION     -1

/* ============================================
 * 速度映射配置
 * SC09规格：0.1sec/60° = 600°/s ≈ 2048步/s（最快）
 * ============================================ */
#define SPEED_MIN_STEPS_PER_SEC  200     // 上层speed=0时的速度（步/秒）
#define SPEED_MAX_STEPS_PER_SEC  1023    // 上层speed=100时的速度（步/秒）

// 运动时间限制（保持与原代码兼容）
#define MIN_DURATION_MS         200     // 最小运动时间 (最快速度)
#define MAX_DURATION_MS         2000    // 最大运动时间 (最慢速度)

/* ============================================
 * 函数接口
 * ============================================ */

/**
 * @brief 初始化舵机系统
 */
void BSP_EarMotor_Init(void);

/**
 * @brief 设置舵机位置和速度
 * @param ear_id: 耳朵ID (0:Left, 1:Right)
 * @param axis_id: 轴ID (0:Pitch, 1:Yaw)
 * @param angle: 目标角度 (0-100)
 * @param speed: 运动速度 (0-100)
 */
void BSP_EarMotor_SetPosition(uint8_t ear_id, uint8_t axis_id, uint8_t angle, uint8_t speed);

/**
 * @brief 读取舵机当前位置
 * @param ear_id: 耳朵ID (0:Left, 1:Right)
 * @param axis_id: 轴ID (0:Pitch, 1:Yaw)
 * @retval 0-100: 当前角度, -1: 读取失败
 */
int BSP_EarMotor_ReadPosition(uint8_t ear_id, uint8_t axis_id);

/**
 * @brief 舵机测试程序
 */
void BSP_EarMotor_Test(void);

#endif // __BSP_EAR_MOTOR_H
