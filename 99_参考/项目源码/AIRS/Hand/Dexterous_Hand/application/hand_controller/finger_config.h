#ifndef __FINGER_CONFIG_H
#define __FINGER_CONFIG_H

#include "finger_servo.h"
#include "pwm_driver.h"

// 机械参数配置 - 修正定时器配置
static const FingerConfig finger_configs[FINGER_COUNT] = {
    [FINGER_THUMB] = {
        .pwm_config = {
            .timer1 = &htim2,              // 大拇指舵机1: PB10 (TIM2_CH3)
            .channel1 = TIM_CHANNEL_3,
            .timer2 = &htim2,              // 大拇指舵机2: PB11 (TIM2_CH4)  
            .channel2 = TIM_CHANNEL_4,
            .servo2_reverse = 1
        },
        .init_angles = {90, 90},
        .upper_angles = {30, 15},
        .lower_angles = {145, 120},
        .upper_left_angles = {90, 15},
        .upper_right_angles = {30, 90},
        .lower_left_angles = {145, 90},
        .lower_right_angles = {90, 120}
    },
    [FINGER_INDEX] = {
        .pwm_config = {
            .timer1 = &htim2,              // 食指舵机1: PA0 (TIM3_CH1)
            .channel1 = TIM_CHANNEL_1,
            .timer2 = &htim2,              // 食指舵机2: PA1 (TIM3_CH2)
            .channel2 = TIM_CHANNEL_2,
            .servo2_reverse = 1
        },
        .init_angles = {90, 80},
        .upper_angles = {20, 15},
        .lower_angles = {150, 110},
        .upper_left_angles = {90, 15},
        .upper_right_angles = {20, 80},
        .lower_left_angles = {150, 80},
        .lower_right_angles = {90, 110}
    },
    [FINGER_MIDDLE] = {
        .pwm_config = {
            .timer1 = &htim3,              // 中指舵机1: PA7 (TIM4_CH2)
            .channel1 = TIM_CHANNEL_2,
            .timer2 = &htim3,              // 中指舵机2: PB0 (TIM3_CH3)
            .channel2 = TIM_CHANNEL_3,
            .servo2_reverse = 1
        },
        .init_angles = {85, 95},
        .upper_angles = {30, 40},
        .lower_angles = {140, 145},
        .upper_left_angles = {85, 40},
        .upper_right_angles = {30, 95},
        .lower_left_angles = {140, 95},
        .lower_right_angles = {85, 145}
    },
    [FINGER_RING] = {
        .pwm_config = {
            .timer1 = &htim3,              // 无名指舵机1: PB1 (TIM3_CH4)
            .channel1 = TIM_CHANNEL_4,
            .timer2 = &htim1,              // 无名指舵机2: PA10 (TIM4_CH3)
            .channel2 = TIM_CHANNEL_3,
            .servo2_reverse = 1
        },
        .init_angles = {85, 90},
        .upper_angles = {15, 25},
        .lower_angles = {125, 140},
        .upper_left_angles = {85, 25},
        .upper_right_angles = {15, 90},
        .lower_left_angles = {125, 90},
        .lower_right_angles = {85, 140}
    }
};

#endif