#include "finger_servo.h"
#include "finger_config.h"
#include "pwm_driver.h"

// 当前位置存储
static uint16_t current_angles[FINGER_COUNT][2];

/**
 * @brief 手指舵机系统初始化
 */
void FingerServo_Init(void)
{
    for (FingerType finger = FINGER_THUMB; finger < FINGER_COUNT; finger++) {
        const FingerConfig* config = &finger_configs[finger];
        
        // 初始化PWM
        PWM_InitServo(&config->pwm_config);
        
        // 设置初始位置
        current_angles[finger][0] = config->init_angles[0];
        current_angles[finger][1] = config->init_angles[1];
        PWM_SetAngles(&config->pwm_config, current_angles[finger][0], current_angles[finger][1]);
    }
    
    HAL_Delay(800);
}

/**
 * @brief 移动手指到指定角度
 */
void Finger_MoveToAngle(FingerType finger, uint16_t angle1, uint16_t angle2)
{
    const FingerConfig* config = &finger_configs[finger];
    current_angles[finger][0] = angle1;
    current_angles[finger][1] = angle2;
    PWM_SetAngles(&config->pwm_config, angle1, angle2);
}

/**
 * @brief 平滑移动手指
 */
void Finger_MoveSmooth(FingerType finger, uint16_t target_angle1, uint16_t target_angle2, uint16_t duration_ms)
{
    const FingerConfig* config = &finger_configs[finger];
    uint16_t start_angle1 = current_angles[finger][0];
    uint16_t start_angle2 = current_angles[finger][1];
    
    int16_t delta1 = abs((int16_t)target_angle1 - start_angle1);
    int16_t delta2 = abs((int16_t)target_angle2 - start_angle2);
    
    uint16_t steps = (delta1 > delta2 ? delta1 : delta2) * 2;
    if(steps < 20) steps = 20;
    if(steps > 100) steps = 100;
    
    uint16_t step_delay = duration_ms / steps;
    
    for(uint16_t i = 0; i <= steps; i++) {
        float progress = (float)i / steps;
        uint16_t angle1 = start_angle1 + (target_angle1 - start_angle1) * progress;
        uint16_t angle2 = start_angle2 + (target_angle2 - start_angle2) * progress;
        
        PWM_SetAngles(&config->pwm_config, angle1, angle2);
        HAL_Delay(step_delay);
    }
    
    current_angles[finger][0] = target_angle1;
    current_angles[finger][1] = target_angle2;
}

/**
 * @brief 设置手指自由度
 */
void Finger_SetFreedom(FingerType finger, FreedomType freedom_type, uint16_t value, uint16_t duration_ms)
{
    const FingerConfig* config = &finger_configs[finger];
    
    if(value > 100) value = 100;
    float ratio = value / 100.0f;
    
    uint16_t target_angle1, target_angle2;
    
    switch(freedom_type) {
        case FREEDOM_OPEN_CLOSE:
            // 开合自由度：从上位到下位的线性插值
            target_angle1 = config->upper_angles[0] + (config->lower_angles[0] - config->upper_angles[0]) * ratio;
            target_angle2 = config->upper_angles[1] + (config->lower_angles[1] - config->upper_angles[1]) * ratio;
            break;
            
        case FREEDOM_CIRCLE:
            // 圆形自由度：在四个角位置之间插值
            if (value <= 25) {
                // 左上 -> 右上
                ratio = value / 25.0f;
                target_angle1 = config->upper_left_angles[0] + (config->upper_right_angles[0] - config->upper_left_angles[0]) * ratio;
                target_angle2 = config->upper_left_angles[1] + (config->upper_right_angles[1] - config->upper_left_angles[1]) * ratio;
            }
            else if (value <= 50) {
                // 右上 -> 右下
                ratio = (value - 25) / 25.0f;
                target_angle1 = config->upper_right_angles[0] + (config->lower_right_angles[0] - config->upper_right_angles[0]) * ratio;
                target_angle2 = config->upper_right_angles[1] + (config->lower_right_angles[1] - config->upper_right_angles[1]) * ratio;
            }
            else if (value <= 75) {
                // 右下 -> 左下
                ratio = (value - 50) / 25.0f;
                target_angle1 = config->lower_right_angles[0] + (config->lower_left_angles[0] - config->lower_right_angles[0]) * ratio;
                target_angle2 = config->lower_right_angles[1] + (config->lower_left_angles[1] - config->lower_right_angles[1]) * ratio;
            }
            else {
                // 左下 -> 左上
                ratio = (value - 75) / 25.0f;
                target_angle1 = config->lower_left_angles[0] + (config->upper_left_angles[0] - config->lower_left_angles[0]) * ratio;
                target_angle2 = config->lower_left_angles[1] + (config->upper_left_angles[1] - config->lower_left_angles[1]) * ratio;
            }
            break;
    }
    
    if(duration_ms > 0) {
        Finger_MoveSmooth(finger, target_angle1, target_angle2, duration_ms);
    } else {
        Finger_MoveToAngle(finger, target_angle1, target_angle2);
    }
}

/**
 * @brief 测试手指运动序列
 */
void Finger_TestSequence(FingerType finger)
{
    // 测试开合自由度
    Finger_SetFreedom(finger, FREEDOM_OPEN_CLOSE, 0, 300);
    Finger_SetFreedom(finger, FREEDOM_OPEN_CLOSE, 100, 300);
    Finger_SetFreedom(finger, FREEDOM_OPEN_CLOSE, 50, 300);
    
    HAL_Delay(500);
    
    // 测试圆形自由度
    Finger_SetFreedom(finger, FREEDOM_CIRCLE, 0, 300);   // 左上
    Finger_SetFreedom(finger, FREEDOM_CIRCLE, 25, 300);  // 右上  
    Finger_SetFreedom(finger, FREEDOM_CIRCLE, 50, 300);  // 右下
    Finger_SetFreedom(finger, FREEDOM_CIRCLE, 75, 300);  // 左下
    Finger_SetFreedom(finger, FREEDOM_CIRCLE, 100, 300); // 回到左上
    
    HAL_Delay(500);
    
    // 回到初始位置
    const FingerConfig* config = &finger_configs[finger];
    Finger_MoveSmooth(finger, config->init_angles[0], config->init_angles[1], 300);
}
