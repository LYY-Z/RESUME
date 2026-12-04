/**
  ******************************************************************************
  * @file    sc09_protocol.h
  * @brief   SC09舵机串行通信协议接口
  * @note    SC09是300度/1024步的串行总线舵机，使用类似Dynamixel的通信协议
  ******************************************************************************
  */
#ifndef __SC09_PROTOCOL_H
#define __SC09_PROTOCOL_H

#include "main.h"
#include <stdint.h>

/* SC09参数定义 */
#define SC09_POS_MIN            0       // 最小位置值
#define SC09_POS_MAX            1023    // 最大位置值（对应300度）
#define SC09_SPEED_MAX          32767   // 最大速度值（步/秒）

/* SC09寄存器地址（参考SCSCL系列协议） */
#define SC09_REG_MIN_ANGLE_LIMIT_L  0x09  // 最小角度限制低字节
#define SC09_REG_MIN_ANGLE_LIMIT_H  0x0A  // 最小角度限制高字节
#define SC09_REG_MAX_ANGLE_LIMIT_L  0x0B  // 最大角度限制低字节
#define SC09_REG_MAX_ANGLE_LIMIT_H  0x0C  // 最大角度限制高字节
#define SC09_REG_LOCK               0x30  // EEPROM锁定
#define SC09_REG_TORQUE_ENABLE      0x28  // 扭矩使能
#define SC09_REG_GOAL_POSITION_L    0x2A  // 目标位置低字节
#define SC09_REG_GOAL_POSITION_H    0x2B  // 目标位置高字节
#define SC09_REG_GOAL_TIME_L        0x2C  // 目标时间低字节
#define SC09_REG_GOAL_TIME_H        0x2D  // 目标时间高字节
#define SC09_REG_GOAL_SPEED_L       0x2E  // 目标速度低字节
#define SC09_REG_GOAL_SPEED_H       0x2F  // 目标速度高字节
#define SC09_REG_PRESENT_POSITION_L 0x38  // 当前位置低字节
#define SC09_REG_PRESENT_POSITION_H 0x39  // 当前位置高字节

/* 指令定义 */
#define SC09_INST_PING          0x01    // Ping指令
#define SC09_INST_READ          0x02    // 读指令
#define SC09_INST_WRITE         0x03    // 写指令
#define SC09_INST_REG_WRITE     0x04    // 异步写指令
#define SC09_INST_REG_ACTION    0x05    // 异步写执行指令
#define SC09_INST_SYNC_WRITE    0x83    // 同步写指令

/* 通信超时设置 */
#define SC09_TIMEOUT_MS         50      // 通信超时时间（毫秒）

/**
 * @brief 初始化SC09通信（配置串口2）
 */
void SC09_Init(void);

/**
 * @brief Ping指令 - 测试舵机是否在线
 * @param id: 舵机ID
 * @retval 0:成功, -1:失败
 */
int SC09_Ping(uint8_t id);

/**
 * @brief 写位置指令
 * @param id: 舵机ID
 * @param position: 目标位置 (0-1023)
 * @param speed: 运动速度 (步/秒)
 * @retval 0:成功, -1:失败
 */
int SC09_WritePos(uint8_t id, uint16_t position, uint16_t speed);

/**
 * @brief 使能/失能舵机扭矩
 * @param id: 舵机ID
 * @param enable: 1=使能, 0=失能
 * @retval 0:成功, -1:失败
 */
int SC09_EnableTorque(uint8_t id, uint8_t enable);

/**
 * @brief 设置角度限制（舵机模式）
 * @param id: 舵机ID
 * @param min_angle: 最小角度 (0-1023)
 * @param max_angle: 最大角度 (0-1023)
 * @retval 0:成功, -1:失败
 */
int SC09_SetAngleLimit(uint8_t id, uint16_t min_angle, uint16_t max_angle);

/**
 * @brief 读取当前位置
 * @param id: 舵机ID
 * @retval >=0:位置值, -1:失败
 */
int SC09_ReadPos(uint8_t id);

#endif // __SC09_PROTOCOL_H
