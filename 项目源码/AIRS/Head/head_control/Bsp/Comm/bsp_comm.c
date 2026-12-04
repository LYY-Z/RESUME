/**
  ******************************************************************************
  * @file    bsp_comm.c
  * @brief   串口通信底层驱动实现
  ******************************************************************************
  */
#include "bsp_comm.h"
#include "usart.h"
#include "app_comm.h"

static uint8_t rx_byte;

void BSP_Comm_Init(void) {
    // 开启接收中断
    HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
}

void BSP_Comm_Transmit(uint8_t* data, uint16_t len) {
    HAL_UART_Transmit(&huart1, data, len, 100);
}

/**
 * @brief 重写 HAL 库接收完成回调
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART1) {
        // 将接收到的字节传给应用层
        App_Comm_RxHandler(rx_byte);
        // 继续接收
        HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
    }
}
