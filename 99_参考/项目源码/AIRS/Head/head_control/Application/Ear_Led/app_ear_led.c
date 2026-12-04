/**
  ******************************************************************************
  * @file    app_ear_led.c
  * @brief   耳朵灯效应用层实现
  ******************************************************************************
  */
#include "app_ear_led.h"
#include "bsp_ear_led.h"
#include "main.h"
#include "app_comm.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

// ==========================================
// 变量定义
// ==========================================
static RegionEffect_t led_states[2]; // Left, Right

// 新增：自动模式相关变量
static bool auto_mode_active = false;               // 自动模式激活标志
static uint32_t auto_mode_start_time = 0;           // 自动模式开始时间
static uint8_t auto_effect_index = 0;               // 当前自动效果索引
static const uint16_t AUTO_EFFECT_DURATION = 6000;  // 每个效果持续时间3秒

// 新增：自动效果结构体定义
typedef struct {
    EffectMode_t mode;   // 效果模式
    uint8_t speed;       // 效果速度
    uint8_t r;           // 红色
    uint8_t g;           // 绿色
    uint8_t b;           // 蓝色
} AutoEffect_t;

// 新增：自动效果定义 - 四种固定效果循环
static const AutoEffect_t auto_effects[] = {
    {EFFECT_RAINBOW,     20, 255, 255, 255},  // 彩虹效果
    {EFFECT_BREATHING,   50, 255, 50,  50},   // 红色呼吸
    {EFFECT_BREATHING,   50, 50,  255, 50},   // 绿色呼吸
    {EFFECT_BREATHING,   50, 50,  50,  255},  // 蓝色呼吸
};
#define AUTO_EFFECT_COUNT (sizeof(auto_effects) / sizeof(auto_effects[0]))

// ==========================================
// 辅助函数 (移植自 led_control)
// ==========================================

// HSV 转 RGB
static RGB_Color_t HSV2RGB(uint8_t h, uint8_t s, uint8_t v) {
    RGB_Color_t rgb;
    uint8_t region, remainder, p, q, t;

    if (s == 0) {
        rgb.R = v;
        rgb.G = v;
        rgb.B = v;
        return rgb;
    }

    region = h / 43;
    remainder = (h - (region * 43)) * 6;

    p = (v * (255 - s)) >> 8;
    q = (v * (255 - ((s * remainder) >> 8))) >> 8;
    t = (v * (255 - ((s * (255 - remainder)) >> 8))) >> 8;

    switch (region) {
        case 0: rgb.R = v; rgb.G = t; rgb.B = p; break;
        case 1: rgb.R = q; rgb.G = v; rgb.B = p; break;
        case 2: rgb.R = p; rgb.G = v; rgb.B = t; break;
        case 3: rgb.R = p; rgb.G = q; rgb.B = v; break;
        case 4: rgb.R = t; rgb.G = p; rgb.B = v; break;
        default: rgb.R = v; rgb.G = p; rgb.B = q; break;
    }
    return rgb;
}

// ==========================================
// 效果实现函数 (移植自 led_control)
// ==========================================

// 实现呼吸效果，速度范围0-100
static void Run_Breathing(LedRegion_t region, RegionEffect_t* state) {
    // 将速度0-100映射到合适的呼吸频率
    float speed_factor = 0.02f + (state->speed * 0.08f / 100.0f); // 0.02-0.1的范围
    float angle = (float)state->tick * speed_factor;
    uint8_t brightness = (uint8_t)((sin(angle) + 1.0f) * 127.0f);

    for (uint16_t i = 0; i < LED_COUNT_PER_EAR; i++) {
        BSP_EarLed_SetPixel(region, i, 
            (state->color.R * brightness) >> 8,
            (state->color.G * brightness) >> 8,
            (state->color.B * brightness) >> 8
        );
    }
}

// 实现流水灯效果，速度范围0-100
static void Run_Flowing(LedRegion_t region, RegionEffect_t* state) {
    // 速度0-100映射到移动间隔：10-1（值越小移动越快）
    uint16_t speed_factor = 10 - (state->speed * 9 / 100); // 10-1的范围
    if (speed_factor < 1) speed_factor = 1; // 确保最小值为1
    
    uint16_t pos = (state->tick / speed_factor) % LED_COUNT_PER_EAR;
    
    for (uint16_t i = 0; i < LED_COUNT_PER_EAR; i++) {
        if (i == pos) {
            BSP_EarLed_SetPixel_RGB(region, i, state->color);
        } else {
            BSP_EarLed_SetPixel(region, i, 0, 0, 0);
        }
    }
}

// 实现跑马灯效果，速度范围0-100
static void Run_Marquee(LedRegion_t region, RegionEffect_t* state) {
    uint16_t speed_factor = 25 - (state->speed * 20 / 100);
    if (speed_factor < 5) speed_factor = 5;
    
    uint16_t offset = (state->tick / speed_factor) % LED_COUNT_PER_EAR;
    
    for (uint16_t i = 0; i < LED_COUNT_PER_EAR; i++) {
        if ((i + offset) % 3 == 0) {
            BSP_EarLed_SetPixel_RGB(region, i, state->color);
        } else {
            BSP_EarLed_SetPixel(region, i, 0, 0, 0);
        }
    }
}

// 实现彩虹效果
static void Run_Rainbow(LedRegion_t region, RegionEffect_t* state) {
    uint8_t speed = state->speed;
    if (speed == 0) speed = 1;
    
    for (uint16_t i = 0; i < LED_COUNT_PER_EAR; i++) {
        // 计算色相：时间偏移 + 空间偏移
        uint8_t hue = (state->tick * speed / 10) + (i * 255 / LED_COUNT_PER_EAR);
        RGB_Color_t color = HSV2RGB(hue, 255, 255);
        BSP_EarLed_SetPixel_RGB(region, i, color);
    }
}

// ==========================================
// 外部接口实现
// ==========================================

/**
  * @brief  LED初始化
  * @retval None
  */
void App_EarLed_Init(void) {
    // 默认效果：呼吸灯，白色
    for(int i=0; i<2; i++) {
        led_states[i].mode = EFFECT_BREATHING;
        led_states[i].speed = 50;
        led_states[i].color.R = 50;
        led_states[i].color.G = 50;
        led_states[i].color.B = 50;
        led_states[i].tick = 0;
    }
    
    // 新增：初始化自动模式标志
    auto_mode_active = false;
    auto_effect_index = 0;
}

/**
  * @brief  进入自动模式
  * @retval None
  */
void App_EarLed_EnterAutoMode(void) {
    auto_mode_active = true;
    auto_mode_start_time = HAL_GetTick();
    auto_effect_index = 0;
    
    // 不再调用 App_EarLed_SetEffectColor，而是直接设置效果
    // 效果切换会在 App_EarLed_Process() 中处理
    const AutoEffect_t *effect = &auto_effects[auto_effect_index];
    
    // 直接设置LED状态
    for (int i = 0; i < 2; i++) {
        led_states[i].mode = effect->mode;
        led_states[i].speed = effect->speed;
        led_states[i].color.R = effect->r;
        led_states[i].color.G = effect->g;
        led_states[i].color.B = effect->b;
    }
    
    // 发送状态报告
    App_Comm_SendLedReport(REGION_ALL_EARS, effect->mode);
}

/**
  * @brief  退出自动模式
  * @retval None
  */
void App_EarLed_ExitAutoMode(void) {
    auto_mode_active = false;
}


/**
  * @brief  设置LED效果
  * @param  region: LED区域
  * @param  mode: 效果模式
  * @param  speed: 效果速度
  * @retval None
  */
void App_EarLed_SetEffect(LedRegion_t region, EffectMode_t mode, uint8_t speed) {
    // 进入手动控制模式，退出自动模式
    auto_mode_active = false;

    if (region == REGION_ALL_EARS) {
        for (int i = 0; i < 2; i++) {
            led_states[i].mode = mode;
            led_states[i].speed = speed;
            led_states[i].color.R = 255;
            led_states[i].color.G = 255;
            led_states[i].color.B = 255;
            led_states[i].tick = 0;  // 重置计数器
        }
        // 发送状态报告 (二进制) - 报告 ALL
        App_Comm_SendLedReport(REGION_ALL_EARS, mode);
    } else if (region <= REGION_RIGHT_EAR) {
        led_states[region].mode = mode;
        led_states[region].speed = speed;
        led_states[region].color.R = 255;
        led_states[region].color.G = 255;
        led_states[region].color.B = 255;
        led_states[region].tick = 0;  // 重置计数器
        
        // 发送状态报告 (二进制)
        App_Comm_SendLedReport(region, mode);
    }
}

/**
  * @brief  设置LED效果（带颜色）
  * @param  region: LED区域
  * @param  mode: 效果模式
  * @param  speed: 效果速度
  * @param  r: 红色值
  * @param  g: 绿色值
  * @param  b: 蓝色值
  * @retval None
  */
void App_EarLed_SetEffectColor(LedRegion_t region, EffectMode_t mode, uint8_t speed, uint8_t r, uint8_t g, uint8_t b) {
    // 进入手动控制模式，退出自动模式
    auto_mode_active = false;
    
    if (region == REGION_ALL_EARS) {
        for (int i = 0; i < 2; i++) {
            led_states[i].mode = mode;
            led_states[i].speed = speed;
            led_states[i].color.R = r;
            led_states[i].color.G = g;
            led_states[i].color.B = b;
            led_states[i].tick = 0;  // 重置计数器
        }
        // 发送状态报告 (二进制)
        App_Comm_SendLedReport(REGION_ALL_EARS, mode);
    } else if (region <= REGION_RIGHT_EAR) {
        led_states[region].mode = mode;
        led_states[region].speed = speed;
        led_states[region].color.R = r;
        led_states[region].color.G = g;
        led_states[region].color.B = b;
        led_states[region].tick = 0;  // 重置计数器
        
        // 发送状态报告 (二进制)
        App_Comm_SendLedReport(region, mode);
    }
}

/**
  * @brief  设置原始RGB颜色
  * @param  region: LED区域
  * @param  start_idx: 起始索引
  * @param  count: LED数量
  * @param  rgb_data: RGB数据指针
  * @retval None
  */
void App_EarLed_SetRawColors(LedRegion_t region, uint8_t start_idx, uint8_t count, uint8_t* rgb_data) {
    // 进入手动控制模式，退出自动模式
    auto_mode_active = false;
    
    if (region == REGION_ALL_EARS) {
        for (int ear = 0; ear < 2; ear++) {
            // 切换到自定义模式，防止 Run_Effect 覆盖颜色
            led_states[ear].mode = EFFECT_CUSTOM;
            led_states[ear].tick = 0;  // 重置计数器
            
            for(int i=0; i<count; i++) {
                uint16_t led_idx = start_idx + i;
                if (led_idx >= LED_COUNT_PER_EAR) break;
                
                uint8_t red = rgb_data[i*3 + 0];
                uint8_t green = rgb_data[i*3 + 1];
                uint8_t blue = rgb_data[i*3 + 2];
                
                BSP_EarLed_SetPixel(ear, led_idx, red, green, blue);
            }
        }
        // 发送状态报告 (二进制)
        App_Comm_SendLedReport(REGION_ALL_EARS, EFFECT_CUSTOM);
    } else if (region <= REGION_RIGHT_EAR) {
        // 切换到自定义模式，防止 Run_Effect 覆盖颜色
        led_states[region].mode = EFFECT_CUSTOM;
        led_states[region].tick = 0;  // 重置计数器
        
        for(int i=0; i<count; i++) {
            uint16_t led_idx = start_idx + i;
            if (led_idx >= LED_COUNT_PER_EAR) break;
            
            uint8_t red = rgb_data[i*3 + 0];
            uint8_t green = rgb_data[i*3 + 1];
            uint8_t blue = rgb_data[i*3 + 2];
            
            BSP_EarLed_SetPixel(region, led_idx, red, green, blue);
        }
        
        // 发送状态报告 (二进制)
        App_Comm_SendLedReport(region, EFFECT_CUSTOM);
    }
}

/**
  * @brief  LED主处理函数
  * @retval None
  */
void App_EarLed_Process(void) {
    static uint32_t last_tick = 0;
    if (HAL_GetTick() - last_tick < 20) return; // 50Hz 刷新率
    last_tick = HAL_GetTick();
    
    // 新增：自动模式效果切换
    if (auto_mode_active) {
        uint32_t elapsed = HAL_GetTick() - auto_mode_start_time;
        
        // 每个效果持续指定时间后切换到下一个
        if (elapsed >= AUTO_EFFECT_DURATION) {
            auto_effect_index = (auto_effect_index + 1) % AUTO_EFFECT_COUNT;
            auto_mode_start_time = HAL_GetTick();
            
            // 直接设置效果，不调用App_EarLed_SetEffectColor
            const AutoEffect_t *effect = &auto_effects[auto_effect_index];
            for (int i = 0; i < 2; i++) {
                led_states[i].mode = effect->mode;
                led_states[i].speed = effect->speed;
                led_states[i].color.R = effect->r;
                led_states[i].color.G = effect->g;
                led_states[i].color.B = effect->b;
            }
            
            // 发送状态报告
            App_Comm_SendLedReport(REGION_ALL_EARS, effect->mode);
        }
    }
    
    // 原有的效果处理逻辑
    for(int i=0; i<2; i++) {
        LedRegion_t region = (LedRegion_t)i;
        RegionEffect_t* s = &led_states[i];
        
        // 如果是自定义模式，不运行自动效果
        if (s->mode == EFFECT_CUSTOM) continue;
        
        s->tick++;
        
        switch (s->mode) {
            case EFFECT_OFF:
                for(int j=0; j<LED_COUNT_PER_EAR; j++) 
                    BSP_EarLed_SetPixel(region, j, 0, 0, 0);
                break;
            case EFFECT_STATIC:
                for(int j=0; j<LED_COUNT_PER_EAR; j++) 
                    BSP_EarLed_SetPixel_RGB(region, j, s->color);
                break;
            case EFFECT_BREATHING:
                Run_Breathing(region, s);
                break;
            case EFFECT_FLOWING:
                Run_Flowing(region, s);
                break;
            case EFFECT_MARQUEE:
                Run_Marquee(region, s);
                break;
            case EFFECT_RAINBOW:
                Run_Rainbow(region, s);
                break;
            default:
                break;
        }
    }
    
    BSP_EarLed_Show();
}

/**
  * @brief  LED测试函数
  * @retval None
  */
void test_EarLed(void) {
    App_EarLed_SetEffectColor(REGION_LEFT_EAR, EFFECT_BREATHING, 50, 0, 0, 255);
    App_EarLed_SetEffectColor(REGION_RIGHT_EAR, EFFECT_BREATHING, 50, 0, 255, 0);
    BSP_EarLed_Show();
}