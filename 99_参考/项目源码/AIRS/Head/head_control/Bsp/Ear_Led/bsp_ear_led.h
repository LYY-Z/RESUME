/**
  ******************************************************************************
  * @file    bsp_ear_led.h
  * @brief   耳朵灯带底层驱动
  ******************************************************************************
  */
#ifndef __BSP_EAR_LED_H
#define __BSP_EAR_LED_H

#include <stdint.h>
#include "main.h"
#include "protocol.h"

// ==========================================
// 时序参数 (ARR=89)
// ==========================================
#define WS2811_PWM_BIT_1    61  // 1码: ~68% 占空比
#define WS2811_PWM_BIT_0    28  // 0码: ~31% 占空比
#define RESET_SLOTS         50  // 复位信号长度

// ==========================================
// LED数量定义
// ==========================================
#define LED_COUNT_PER_EAR    1  // 每个耳朵1个灯珠
#define LED_TOTAL_COUNT     (LED_COUNT_PER_EAR * 2)

// ==========================================
// 缓冲区大小计算
// ==========================================
#define BITS_PER_LED        24

// ==========================================
// 颜色结构体
// ==========================================
typedef struct {
    uint8_t R;
    uint8_t G;
    uint8_t B;
} RGB_Color_t;

// ==========================================
// DMA缓冲区结构体
// ==========================================
typedef struct {
    uint8_t StartData[50];                    // 50个0等待PWM稳定
    uint8_t ColorData[LED_COUNT_PER_EAR * 24]; // 实际颜色数据
    uint8_t EndData[50];                      // 结束位为0
} EarBufferStruct_t;

// ==========================================
// 函数声明
// ==========================================
void BSP_EarLed_Init(void);
void BSP_EarLed_SetPixel(LedRegion_t region, uint16_t index, uint8_t r, uint8_t g, uint8_t b);
void BSP_EarLed_SetPixel_RGB(LedRegion_t region, uint16_t index, RGB_Color_t color);
void BSP_EarLed_Show(void);

#endif
