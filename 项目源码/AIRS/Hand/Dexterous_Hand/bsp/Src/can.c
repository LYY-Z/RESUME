/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    can.c
  * @brief   This file provides code for the configuration
  *          of the CAN instances.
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
/* Includes ------------------------------------------------------------------*/
#include "can.h"

/* USER CODE BEGIN 0 */
// 定义ROS命令数据结构和标志位
static ROS_CommandTypeDef ros_command;    // 存储接收到的ROS命令
static uint8_t command_ready = 0;         // 命令就绪标志�?
/* USER CODE END 0 */

CAN_HandleTypeDef hcan;

/* CAN init function */
void MX_CAN_Init(void)
{

  /* USER CODE BEGIN CAN_Init 0 */

  /* USER CODE END CAN_Init 0 */

  /* USER CODE BEGIN CAN_Init 1 */

  /* USER CODE END CAN_Init 1 */
  hcan.Instance = CAN1;
  hcan.Init.Prescaler = 4;
  hcan.Init.Mode = CAN_MODE_NORMAL;
  hcan.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan.Init.TimeSeg1 = CAN_BS1_4TQ;
  hcan.Init.TimeSeg2 = CAN_BS2_4TQ;
  hcan.Init.TimeTriggeredMode = DISABLE;
  hcan.Init.AutoBusOff = DISABLE;
  hcan.Init.AutoWakeUp = DISABLE;
  hcan.Init.AutoRetransmission = DISABLE;
  hcan.Init.ReceiveFifoLocked = DISABLE;
  hcan.Init.TransmitFifoPriority = DISABLE;
  if (HAL_CAN_Init(&hcan) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN CAN_Init 2 */
  // 配置CAN过滤�? - 接收�?有消�?
  CAN_FilterTypeDef filter;
  filter.FilterBank = 0;                           // 使用过滤�?0
  filter.FilterMode = CAN_FILTERMODE_IDMASK;       // 掩码模式
  filter.FilterScale = CAN_FILTERSCALE_32BIT;      // 32位过滤器
  filter.FilterIdHigh = 0x0000;                    // 过滤器ID�?16�?
  filter.FilterIdLow = 0x0000;                     // 过滤器ID�?16�?
  filter.FilterMaskIdHigh = 0x0000;                // 掩码�?16�?
  filter.FilterMaskIdLow = 0x0000;                 // 掩码�?16�?
  filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;  // 使用FIFO0
  filter.FilterActivation = ENABLE;                // 使能过滤�?
  filter.SlaveStartFilterBank = 0;                 // 从过滤器库起始位�?
  
  // 应用过滤器配�?
  HAL_CAN_ConfigFilter(&hcan, &filter);
  
  // 启动CAN通信
  HAL_CAN_Start(&hcan);
  // 使能接收中断
  HAL_CAN_ActivateNotification(&hcan, CAN_IT_RX_FIFO0_MSG_PENDING);
  
  // 打印初始化完成信�?
  printf("CAN Initialized\r\n");
  /* USER CODE END CAN_Init 2 */

}

void HAL_CAN_MspInit(CAN_HandleTypeDef* canHandle)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(canHandle->Instance==CAN1)
  {
  /* USER CODE BEGIN CAN1_MspInit 0 */

  /* USER CODE END CAN1_MspInit 0 */
    /* CAN1 clock enable */
    __HAL_RCC_CAN1_CLK_ENABLE();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    /**CAN GPIO Configuration
    PA11     ------> CAN_RX
    PA12     ------> CAN_TX
    */
    GPIO_InitStruct.Pin = GPIO_PIN_11;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_12;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* CAN1 interrupt Init */
    HAL_NVIC_SetPriority(USB_LP_CAN1_RX0_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(USB_LP_CAN1_RX0_IRQn);
  /* USER CODE BEGIN CAN1_MspInit 1 */

  /* USER CODE END CAN1_MspInit 1 */
  }
}

void HAL_CAN_MspDeInit(CAN_HandleTypeDef* canHandle)
{

  if(canHandle->Instance==CAN1)
  {
  /* USER CODE BEGIN CAN1_MspDeInit 0 */

  /* USER CODE END CAN1_MspDeInit 0 */
    /* Peripheral clock disable */
    __HAL_RCC_CAN1_CLK_DISABLE();

    /**CAN GPIO Configuration
    PA11     ------> CAN_RX
    PA12     ------> CAN_TX
    */
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_11|GPIO_PIN_12);

    /* CAN1 interrupt Deinit */
    HAL_NVIC_DisableIRQ(USB_LP_CAN1_RX0_IRQn);
  /* USER CODE BEGIN CAN1_MspDeInit 1 */

  /* USER CODE END CAN1_MspDeInit 1 */
  }
}

/* USER CODE BEGIN 1 */
/**
  * @brief 发�?�CAN消息
  * @param id: 消息ID
  * @param msg: 消息数据指针
  * @param len: 消息长度
  * @return 0-成功, 1-失败
  */
uint8_t CAN_Send_Msg(uint32_t id, uint8_t *msg, uint8_t len)
{
    uint32_t TxMailbox;                    // 发�?�邮�?
    CAN_TxHeaderTypeDef tx_header;         // 发�?�消息头
    
    // 配置发�?�消息头
    tx_header.StdId = id;                  // 标准ID
    tx_header.ExtId = 0;                   // 扩展ID(不使�?)
    tx_header.IDE = CAN_ID_STD;            // 使用标准ID
    tx_header.RTR = CAN_RTR_DATA;          // 数据�?
    tx_header.DLC = len;                   // 数据长度
    tx_header.TransmitGlobalTime = DISABLE;// 禁用全局时间传输

    // 发�?�消息并返回结果
    return (HAL_CAN_AddTxMessage(&hcan, &tx_header, msg, &TxMailbox) == HAL_OK) ? 0 : 1;
}

/**
  * @brief 发�?�数据到ROS
  * @param data: 数据指针
  * @param len: 数据长度
  * @return 0-成功, 1-失败
  */
uint8_t CAN_Send_To_ROS(uint8_t *data, uint8_t len)
{
    return CAN_Send_Msg(ROS_CAN_ID_TX, data, len);  // 使用ROS发�?�ID
}

/**
  * @brief 发�?�成功响应消�?
  * @param finger_id: 手指ID
  * @param freedom_type: 自由度类�?
  * @param value: 数�??
  * @param duration_ms: 持续时间(毫秒)
  */
void CAN_Send_Response(uint8_t finger_id, uint8_t freedom_type, uint8_t value, uint16_t duration_ms)
{
    // 构�?�成功响应数据包
    // 第一个字�?: 0xFF 表示成功
    // 第二个字�?: 手指ID
    // 第三个字�?: 自由度类�?
    // 第四个字�?: 数�??
    // 第五、六个字�?: 持续时间
    // 第七、八个字�?: 0x00
    uint8_t data[8] = {
        RESPONSE_SUCCESS,       // 第一个字�?: 成功标志
        finger_id,              // 第二个字�?: 手指ID
        freedom_type,           // 第三个字�?: 自由度类�?
        value,                  // 第四个字�?: 数�??
        (uint8_t)(duration_ms >> 8),   // 第五个字�?: 持续时间高字�?
        (uint8_t)(duration_ms & 0xFF), // 第六个字�?: 持续时间低字�?
        0x00,                   // 第七个字�?: 保留
        0x00                    // 第八个字�?: 保留
    };
    
    // 发�?�响应并打印信息
    if (CAN_Send_To_ROS(data, 8) == 0) {
        printf("Success Response: Finger=%d, Type=%d, Value=%d, Duration=%dms\r\n", 
               finger_id, freedom_type, value, duration_ms);
    }
}

/**
  * @brief 发�?�错误响应消�?
  * @param error_type: 错误类型
  * @param error_value: 错误�?
  */
void CAN_Send_Error_Response(uint8_t error_type, uint8_t error_value)
{
    // 构�?�错误响应数据包
    // 第一个字�?: 0xFE 表示错误
    // 第二个字�?: 错误�?
    // 后面六个字节: 0x00
    uint8_t data[8] = {
        RESPONSE_ERROR,     // 第一个字�?: 错误标志
        error_value,        // 第二个字�?: 错误�?
        0x00,               // 第三个字�?: 0
        0x00,               // 第四个字�?: 0
        0x00,               // 第五个字�?: 0
        0x00,               // 第六个字�?: 0
        0x00,               // 第七个字�?: 0
        0x00                // 第八个字�?: 0
    };
    
    // 发�?�错误响应并打印信息
    if (CAN_Send_To_ROS(data, 8) == 0) {
        printf("Error Response: Type=0x%02X, Value=0x%02X\r\n", error_type, error_value);
    }
}

/**
  * @brief CAN接收FIFO0消息挂起回调函数
  * @param hcan: CAN句柄指针
  * @note 接收到CAN消息时自动调�?
  */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef rx_header;  // 接收消息�?
    uint8_t rx_data[8];             // 接收数据缓冲�?
    
    // 获取接收到的消息
    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &rx_header, rx_data) == HAL_OK) {
        // �?查是否为ROS命令消息
        if (rx_header.StdId == ROS_CAN_ID_RX && rx_header.DLC >= 6) {
            // 解析命令数据
            ros_command.finger_id = rx_data[0];        // 手指ID
            ros_command.freedom_type = rx_data[1];     // 自由度类�?
            ros_command.value = rx_data[2];            // 数�??
            // 组合持续时间的高低位字节
            ros_command.duration_ms = (rx_data[3] << 8) | rx_data[4];
            command_ready = 1;                         // 设置命令就绪标志
            
            // 打印接收到的命令信息
            printf("Command: Finger=%d, Type=%d, Value=%d, Duration=%dms\r\n",
                   ros_command.finger_id, ros_command.freedom_type, 
                   ros_command.value, ros_command.duration_ms);
        }
    }
}

/**
  * @brief 从ROS接收命令
  * @param command: 命令结构体指�?
  * @return 1-有新命令, 0-无新命令
  */
uint8_t CAN_Receive_From_ROS(ROS_CommandTypeDef *command)
{
    if (command_ready) {
        // 复制命令数据并清除标志位
        memcpy(command, &ros_command, sizeof(ROS_CommandTypeDef));
        command_ready = 0;
        return 1;  // 返回有新命令
    }
    return 0;  // 返回无新命令
}
/* USER CODE END 1 */
