/**
  ******************************************************************************
  * @file    app_ear_motor.c
  * @brief   耳朵舵机应用层实现 
  ******************************************************************************
  */
#include "app_ear_motor.h"
#include "bsp_ear_motor.h"
#include "protocol.h"
#include "main.h" // for HAL_GetTick
#include "app_comm.h"
#include <stdio.h>

// 舵机状态（仅存储最后一次命令值，避免频繁读反馈）
typedef struct {
    uint8_t current_angle;    // 已下发的角度(0-100)
    uint8_t target_angle;     // 目标角度(0-100)
} ServoState_t;

// 4个舵机: [耳朵][轴] = [0:left/1:right][0:pitch/1:yaw]
static ServoState_t servos[2][2];

/* 自动模式相关 */
static bool auto_mode_active = false;                 /* 自动模式标志 */
static uint8_t auto_phase = 0;                        /* 当前自动相位(0-7) */
static const uint8_t AUTO_PHASE_COUNT = 8;            /* 8相位近似圆 */
static const uint16_t AUTO_PHASE_DURATION = 700;      /* 每相位700ms，缓慢画圆 */
static uint32_t auto_phase_timer = 0;                 /* 相位计时 */

/* 自动模式参数：统一速度，简洁可控 */
static const uint8_t  AUTO_SPEED_NORMAL       = 30;   /* 统一速度 */

/* 相位表：绕圈运动 - pitch和yaw形成90度相位差，产生圆周轨迹 */
/* 圆形轨迹：中心50，半径约20%，左右耳对称运动 */
/* [ear][axis]: ear=0左耳/1右耳, axis=0 pitch俯仰/1 yaw偏航 */
static const uint8_t auto_phase_table[8][2][2] = {
    /*        左耳{pitch,yaw}  右耳{pitch,yaw} */
    /* 0 */ {{50, 52},        {50, 52}},  // 中上,  中下
    /* 1 */ {{51, 51},        {51, 51}},  // 右上,  左下
    /* 2 */ {{52, 50},        {52, 50}},  // 右中,  左中
    /* 3 */ {{51, 49},        {51, 49}},  // 右下,  左上
    /* 4 */ {{50, 48},        {50, 48}},  // 中下,  中上
    /* 5 */ {{49, 49},        {49, 49}},  // 左下,  右上
    /* 6 */ {{48, 50},        {48, 50}},  // 左中,  右中
    /* 7 */ {{49, 51},        {49, 51}},  // 左上,  右下
};

// 内部函数声明
static void _SetAllServosForAutoMode(void);
static void _SetServoAngleDirectly(uint8_t ear_id, uint8_t axis_id, uint8_t angle, uint8_t speed);

void App_EarMotor_Init(void) {
    // 初始化所有舵机状态到中间位置 (50)
    for(int i=0; i<2; i++) {
        for(int j=0; j<2; j++) {
            servos[i][j].current_angle = 50;
            servos[i][j].target_angle = 50;
        }
    }
}

void App_EarMotor_SetMotion(uint8_t ear_id, uint8_t axis_id, uint8_t angle, uint8_t speed) {
    if (ear_id > 1 || axis_id > 1) {
        return;
    }
    if (angle > 100) angle = 100;
    if (speed > 100) speed = 100;

    /* 重要：手动控制时，退出自动模式 */
    if (auto_mode_active) {
        auto_mode_active = false;
    }

    ServoState_t* s = &servos[ear_id][axis_id];

    // 记录目标，便于自动模式/反馈同步
    s->current_angle = angle;
    s->target_angle  = angle;

    BSP_EarMotor_SetPosition(ear_id, axis_id, angle, speed);

    /* 读取实际位置并反馈给ROS */
    int actual = BSP_EarMotor_ReadPosition(ear_id, axis_id);
    if (actual >= 0) {
        App_Comm_SendMotorReport(ear_id, axis_id, (uint8_t)actual);
    } else {
        /* 回退发送指令值以保持协议格式 */
        App_Comm_SendMotorReport(ear_id, axis_id, angle);
    }
}

/**
  * @brief  直接设置舵机角度（不改变自动模式标志）
  * @note   自动模式专用，不读取反馈避免总线干扰
  */
static void _SetServoAngleDirectly(uint8_t ear_id, uint8_t axis_id, uint8_t angle, uint8_t speed) {
    if (ear_id > 1 || axis_id > 1) return;

    ServoState_t* s = &servos[ear_id][axis_id];

    // 避免重复发送同角度
    if (s->current_angle == angle) {
        return;
    }

    s->current_angle = angle;
    s->target_angle  = angle;

    BSP_EarMotor_SetPosition(ear_id, axis_id, angle, speed);
}

/**
  * @brief  对称转圈效果
  */
static void _SetAllServosForAutoMode(void) {
    /* 在相位切换时一次性下发目标，带时间窗口，减少持续写指令导致的抖动 */
    for (uint8_t ear = 0; ear < 2; ear++) {
        for (uint8_t axis = 0; axis < 2; axis++) {
            uint8_t angle = auto_phase_table[auto_phase][ear][axis];
            uint8_t spd = AUTO_SPEED_NORMAL;

            servos[ear][axis].current_angle = angle;
            servos[ear][axis].target_angle  = angle;

            /* 调用底层，底层会使用时间参数做平滑 */
            BSP_EarMotor_SetPosition(ear, axis, angle, spd);
        }
    }
}

/**
 * @brief 自动模式分步驱动，降低一次性大角度跳变导致的抖动
 */
/* 去除周期分步写，改为相位切换时单次下发，依赖底层时间参数完成平滑 */

/**
  * @brief  自动模式处理函数
  */
static void _ProcessAutoMode(void) {
    uint32_t current_time;

    if (!auto_mode_active) return;

    current_time = HAL_GetTick();

    /* 相位切换：仅在切换时下发一次带时间的目标 */
    if (current_time - auto_phase_timer >= AUTO_PHASE_DURATION) {
        auto_phase = (auto_phase + 1) % AUTO_PHASE_COUNT;  // 0-7循环
        auto_phase_timer = current_time;
        _SetAllServosForAutoMode();
    }
}

void App_EarMotor_EnterAutoMode(void) {
    auto_mode_active = true;
    auto_phase_timer = HAL_GetTick();
    auto_phase = 0;

    // 设定首相位目标，并触发一次平滑驱动
    _SetAllServosForAutoMode();
}

void App_EarMotor_ExitAutoMode(void) {
    auto_mode_active = false;
}

void App_EarMotor_Process(void) {
    /* 只处理自动模式，不再定时读取位置 */
    /* 位置反馈改为“按需反馈”：ROS命令后立即读取一次 */
    _ProcessAutoMode();
}
