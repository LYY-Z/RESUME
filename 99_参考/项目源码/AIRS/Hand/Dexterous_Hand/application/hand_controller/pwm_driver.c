#include "pwm_driver.h"
#include <stdlib.h>

/**
 * @brief 初始化舵机PWM输出
 */
void PWM_InitServo(const ServoPWMConfig* config)
{
    // 启动舵机1的PWM
    HAL_TIM_PWM_Start(config->timer1, config->channel1);
    // 启动舵机2的PWM
    HAL_TIM_PWM_Start(config->timer2, config->channel2);
}

/**
 * @brief 角度转PWM脉冲宽度
 */
uint16_t PWM_AngleToPulse(uint16_t angle)
{
    if(angle > 180) angle = 180;
    return DEGREES_0_PULSE + (angle * (DEGREES_180_PULSE - DEGREES_0_PULSE)) / 180;
}

/**
 * @brief 设置两个舵机角度
 */
void PWM_SetAngles(const ServoPWMConfig* config, uint16_t angle1, uint16_t angle2)
{
    // 设置舵机1角度
    uint16_t pulse1 = PWM_AngleToPulse(angle1);
    __HAL_TIM_SET_COMPARE(config->timer1, config->channel1, pulse1);
    
    // 设置舵机2角度（考虑反向）
    uint16_t angle2_adj = config->servo2_reverse ? (180 - angle2) : angle2;
    uint16_t pulse2 = PWM_AngleToPulse(angle2_adj);
    __HAL_TIM_SET_COMPARE(config->timer2, config->channel2, pulse2);
}
