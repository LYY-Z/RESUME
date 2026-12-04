/**
  ******************************************************************************
  * @file    bsp_comm.h
  * @brief   串口通信底层驱动
  ******************************************************************************
  */
#ifndef __BSP_COMM_H
#define __BSP_COMM_H

#include "main.h"

/**
 * @brief 初始化通信模块 (开启中断)
 */
void BSP_Comm_Init(void);

/**
 * @brief 发送数据
 * @param data 数据指针
 * @param len 数据长度
 */
void BSP_Comm_Transmit(uint8_t* data, uint16_t len);

#endif
