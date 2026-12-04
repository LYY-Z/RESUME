/**
  ******************************************************************************
  * @file    app_comm.h
  * @brief   通信应用层接口
  ******************************************************************************
  */
#ifndef __APP_COMM_H
#define __APP_COMM_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief 接收字节处理 (中断调用)
 */
void App_Comm_RxHandler(uint8_t byte);

/**
 * @brief 通信任务处理 (主循环调用)
 */
void App_Comm_Process(void);

/**
 * @brief 发送鼻子状态
 */
void App_Comm_SendNoseState(bool is_pressed);

/**
 * @brief 发送通用ACK
 */
void App_Comm_SendAck(uint8_t original_cmd, uint8_t status);

/**
 * @brief 发送舵机状态报告
 */
void App_Comm_SendMotorReport(uint8_t ear_id, uint8_t axis_id, uint8_t angle);

/**
 * @brief 发送灯效状态报告
 */
void App_Comm_SendLedReport(uint8_t region, uint8_t mode);

#endif
