/**
  ******************************************************************************
  * @file    bsp_nose.c
  * @brief   鼻子按键底层驱动实现
  ******************************************************************************
  */
#include "bsp_nose.h"
#include "gpio.h"

void BSP_Nose_Init(void) {
    // GPIO 初始化已在 main.c 的 MX_GPIO_Init 中完成
    // PA4 Input
}

bool BSP_Nose_Read(void) {
    // 按下为高电平
    return (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == GPIO_PIN_SET);
}
