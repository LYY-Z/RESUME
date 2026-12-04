/**
  ******************************************************************************
  * @file    app_ear_led.h
  * @brief   耳朵灯效应用层接口
  ******************************************************************************
  */
#ifndef __APP_EAR_LED_H
#define __APP_EAR_LED_H

#include "protocol.h"
#include "bsp_ear_led.h"
#include "usart.h"
#include <stdint.h>

// ==========================================
// 效果状态结构体
// ==========================================
typedef struct {
    EffectMode_t mode;
    RGB_Color_t color;      // 基础颜色
    uint8_t speed;          // 速度 (0-100)
    uint32_t tick;          // 内部计数器
    uint8_t step;           // 内部状态步进
} RegionEffect_t;

void App_EarLed_Init(void);
void App_EarLed_SetEffect(LedRegion_t region, EffectMode_t mode, uint8_t speed);
void App_EarLed_SetEffectColor(LedRegion_t region, EffectMode_t mode, uint8_t speed, uint8_t r, uint8_t g, uint8_t b);
void App_EarLed_SetRawColors(LedRegion_t region, uint8_t start_idx, uint8_t count, uint8_t* rgb_data);
void App_EarLed_Process(void);

void test_EarLed(void);

// 新增：自动模式控制函数
void App_EarLed_EnterAutoMode(void);  // 进入自动模式
void App_EarLed_ExitAutoMode(void);   // 退出自动模式

#endif
