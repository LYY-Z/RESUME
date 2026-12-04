/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    can.h
  * @brief   This file contains all the function prototypes for
  *          the can.c file
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __CAN_H__
#define __CAN_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#include "string.h"
#include "usart.h"

// CAN消息ID定义
#define ROS_CAN_ID_RX      0x100  // ROS到STM32的接收ID
#define ROS_CAN_ID_TX      0x101  // STM32到ROS的发送ID

// 响应类型定义
#define RESPONSE_SUCCESS   0xFF   // 成功响应
#define RESPONSE_ERROR     0xFE   // 错误响应

// 错误类型定义
#define ERROR_INVALID_FINGER_ID   0x01  // 手指ID无效
#define ERROR_INVALID_FREEDOM_TYPE 0x02 // 自由度类型无�?

// ROS命令数据结构定义
typedef struct {
    uint8_t finger_id;      // 手指ID
    uint8_t freedom_type;   // 自由度类�?
    uint8_t value;          // 数�?? (0-255)
    uint16_t duration_ms;   // 持续时间 (0-1000ms)
} ROS_CommandTypeDef;
/* USER CODE END Includes */

extern CAN_HandleTypeDef hcan;

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

void MX_CAN_Init(void);

/* USER CODE BEGIN Prototypes */
// CAN通信函数声明
uint8_t CAN_Send_To_ROS(uint8_t *data, uint8_t len);                              // 发�?�数据到ROS
uint8_t CAN_Receive_From_ROS(ROS_CommandTypeDef *command);                        // 从ROS接收命令
void CAN_Send_Response(uint8_t finger_id, uint8_t freedom_type, uint8_t value, uint16_t duration_ms); // 发�?�成功响�?
void CAN_Send_Error_Response(uint8_t error_type, uint8_t error_value);           // 发�?�错误响�?
/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif

#endif /* __CAN_H__ */

