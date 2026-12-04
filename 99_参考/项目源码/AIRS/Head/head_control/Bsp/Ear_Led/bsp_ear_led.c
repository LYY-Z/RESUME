/**
  ******************************************************************************
  * @file    bsp_ear_led.c
  * @brief   耳朵灯带底层驱动实现 (WS2811 PWM+DMA)
  ******************************************************************************
  */
#include "bsp_ear_led.h"
#include "tim.h"
#include <string.h>

// ==========================================
// DMA缓冲区定义
// ==========================================
EarBufferStruct_t LeftEar_DMA_Buffer;
EarBufferStruct_t RightEar_DMA_Buffer;

// ==========================================
// 内部辅助函数
// ==========================================

/**
 * @brief 将RGB颜色转换为PWM数据写入缓冲区
 */
static void Write_Color_To_Buffer(uint8_t* buffer, uint32_t index_offset, 
                                 uint8_t r, uint8_t g, uint8_t b) {
    uint8_t data[3];
    
    // WS2811格式: RGB
    data[0] = r;
    data[1] = g; 
    data[2] = b;

    // 位写入逻辑
    for(int j = 0; j < 8; j++) {
        buffer[index_offset + j]       = (data[0] & (0x80 >> j)) ? WS2811_PWM_BIT_1 : WS2811_PWM_BIT_0;  // G
        buffer[index_offset + j + 8]   = (data[1] & (0x80 >> j)) ? WS2811_PWM_BIT_1 : WS2811_PWM_BIT_0;  // R
        buffer[index_offset + j + 16]  = (data[2] & (0x80 >> j)) ? WS2811_PWM_BIT_1 : WS2811_PWM_BIT_0;  // B
    }
}

// ==========================================
// 外部接口实现
// ==========================================

void BSP_EarLed_Init(void) {
    // 清空DMA缓冲区
    memset(&LeftEar_DMA_Buffer, 0, sizeof(LeftEar_DMA_Buffer));
    memset(&RightEar_DMA_Buffer, 0, sizeof(RightEar_DMA_Buffer));
    
    // 初始化起始和结束数据为0（重要！）
    for(int i = 0; i < 50; i++) {
        LeftEar_DMA_Buffer.StartData[i] = 0;
        LeftEar_DMA_Buffer.EndData[i] = 0;
        RightEar_DMA_Buffer.StartData[i] = 0;
        RightEar_DMA_Buffer.EndData[i] = 0;
    }
}

void BSP_EarLed_SetPixel(LedRegion_t region, uint16_t index, uint8_t r, uint8_t g, uint8_t b) {
    if (index >= LED_COUNT_PER_EAR) return;
    
    uint8_t* target_buffer = NULL;
    
    if (region == REGION_LEFT_EAR) {
        target_buffer = LeftEar_DMA_Buffer.ColorData;
    } else {
        target_buffer = RightEar_DMA_Buffer.ColorData;
    }
    
    // 计算偏移量: index * 24
    uint32_t offset = index * 24;
    Write_Color_To_Buffer(target_buffer, offset, r, g, b);
}

void BSP_EarLed_SetPixel_RGB(LedRegion_t region, uint16_t index, RGB_Color_t color) {
    BSP_EarLed_SetPixel(region, index, color.R, color.G, color.B);
}

void BSP_EarLed_Show(void) {
    // 停止之前的传输
    HAL_TIM_PWM_Stop_DMA(&htim1, TIM_CHANNEL_2);
    HAL_TIM_PWM_Stop_DMA(&htim3, TIM_CHANNEL_1);
    
    // 启动新的传输
    // 左耳: TIM1_CH2 (PA9)
    HAL_TIM_PWM_Start_DMA(&htim1, TIM_CHANNEL_2, (uint32_t*)&LeftEar_DMA_Buffer, sizeof(LeftEar_DMA_Buffer));
    // 右耳: TIM3_CH1 (PA6)
    HAL_TIM_PWM_Start_DMA(&htim3, TIM_CHANNEL_1, (uint32_t*)&RightEar_DMA_Buffer, sizeof(RightEar_DMA_Buffer));
}
