/**
  ******************************************************************************
  * @file    bsp_ear_motor.c
  * @brief   耳朵舵机底层驱动实现 - SC09舵机
  ******************************************************************************
  */
#include "bsp_ear_motor.h"
#include "sc09_protocol.h"
#include <stdio.h>

/* ============================================
 * 舵机配置表
 * ============================================ */
typedef struct {
    uint8_t id;              /* 舵机ID */
    int8_t direction;        /* 方向 (+1: 正向, -1: 反向) */
} ServoConfig_t;

static const ServoConfig_t servo_configs[4] = {
    /* 索引0: 左耳俯仰 */
    {SERVO_ID_LEFT_PITCH,  LEFT_PITCH_DIRECTION},
    /* 索引1: 左耳偏航 */
    {SERVO_ID_LEFT_YAW,    LEFT_YAW_DIRECTION},
    /* 索引2: 右耳俯仰 */
    {SERVO_ID_RIGHT_PITCH, RIGHT_PITCH_DIRECTION},
    /* 索引3: 右耳偏航 */
    {SERVO_ID_RIGHT_YAW,   RIGHT_YAW_DIRECTION}
};

/* ============================================
 * 内部辅助函数
 * ============================================ */

/**
 * @brief 将上层角度(0-100)转换为SC09位置值(0-1023)
 */
static uint16_t Angle_To_SC09Pos(uint8_t servo_idx, uint8_t angle)
{
    const ServoConfig_t* cfg;
    uint32_t pos;
    
    if (angle > 100) angle = 100;
    if (servo_idx >= 4) return 0;

    cfg = &servo_configs[servo_idx];

    /* 0-100 线性映射到 0-1023，再根据方向翻转 */
    pos = (uint32_t)angle * 1023 / 100;  /* 0..1023 */
    if (cfg->direction < 0) {
        pos = 1023 - pos;
    }

    return (uint16_t)pos;
}

/**
 * @brief 将SC09位置值转换为ROS角度(带方向和/3转换)
 */
static uint8_t SC09Pos_To_Angle(uint8_t servo_idx, uint16_t position)
{
    const ServoConfig_t* cfg;
    uint32_t angle;

    if (servo_idx >= 4) return 0;

    if (position > 1023) position = 1023;

    cfg = &servo_configs[servo_idx];

    if (cfg->direction < 0) {
        position = 1023 - position;
    }

    angle = (uint32_t)position * 100 / 1023;
    if (angle > 100) angle = 100;

    return (uint8_t)angle;
}

/**
 * @brief 将上层速度转换为SC09速度值
 */
static uint16_t Speed_To_SC09Speed(uint8_t speed_percent)
{
    uint16_t speed;

    if (speed_percent > 100) speed_percent = 100;

    speed = SPEED_MIN_STEPS_PER_SEC + 
            (uint32_t)speed_percent * (SPEED_MAX_STEPS_PER_SEC - SPEED_MIN_STEPS_PER_SEC) / 100;

    return speed;
}

/**
 * @brief 根据ear_id和axis_id获取舵机索引
 */
static uint8_t Get_Servo_Index(uint8_t ear_id, uint8_t axis_id)
{
    return ear_id * 2 + axis_id;
}

/* ============================================
 * 外部接口实现
 * ============================================ */

/**
 * @brief 初始化舵机系统
 */
void BSP_EarMotor_Init(void)
{
    int i;
    uint8_t servo_ids[4];
    uint16_t mid_pos;
    uint16_t init_speed;
    
    servo_ids[0] = 0;
    servo_ids[1] = 1;
    servo_ids[2] = 4;
    servo_ids[3] = 8;
    
    /* 初始化SC09通信协议 */
    SC09_Init();
    HAL_Delay(100);
    
    /* 初始化总线上的4个舵机 */
    mid_pos = 511;
    init_speed = Speed_To_SC09Speed(50);
    
    for (i = 0; i < 4; i++) {
        SC09_EnableTorque(servo_ids[i], 1);
        HAL_Delay(50);

        /* 软限位设置为全行程0-1023，机械限位由上层动作规划控制 */
        SC09_SetAngleLimit(servo_ids[i], 0, 1023);
        HAL_Delay(50);

        SC09_WritePos(servo_ids[i], mid_pos, init_speed); // 按官方方式直接写目标
        HAL_Delay(50);
    }
    
    HAL_Delay(1500);
}

/**
 * @brief 设置舵机位置和速度
 */
void BSP_EarMotor_SetPosition(uint8_t ear_id, uint8_t axis_id, uint8_t angle, uint8_t speed)
{
    uint8_t servo_idx;
    uint16_t sc09_pos;
    uint16_t sc09_speed;
    
    if (ear_id > 1 || axis_id > 1) return;
    
    servo_idx = Get_Servo_Index(ear_id, axis_id);
    sc09_pos = Angle_To_SC09Pos(servo_idx, angle);

    sc09_speed = Speed_To_SC09Speed(speed);

    /* 直接写位置+速度 */
    SC09_WritePos(servo_configs[servo_idx].id, sc09_pos, sc09_speed);
}

/**
 * @brief 读取舵机当前位置
 */
int BSP_EarMotor_ReadPosition(uint8_t ear_id, uint8_t axis_id)
{
    uint8_t servo_idx;
    int sc09_pos;
    if (ear_id > 1 || axis_id > 1) return -1;
    
    servo_idx = Get_Servo_Index(ear_id, axis_id);
    sc09_pos = SC09_ReadPos(servo_configs[servo_idx].id);
    
    if (sc09_pos < 0) {
        return -1;
    }
    
    return SC09Pos_To_Angle(servo_idx, (uint16_t)sc09_pos);
}

/**
 * @brief 舵机测试程序 - 测试所有4个舵机
 */
void BSP_EarMotor_Test(void)
{
    uint8_t ear, axis;
    int i;
    uint8_t test_angles[4];
    
    test_angles[0] = 0;
    test_angles[1] = 50;
    test_angles[2] = 100;
    test_angles[3] = 50;
    
    printf("\r\n========== SC09 Test (4 Servos) ==========\r\n");
    HAL_Delay(500);
    
    /* 测试4个舵机 */
    for (ear = 0; ear < 2; ear++) {
        for (axis = 0; axis < 2; axis++) {
            printf("Test Servo [%d][%d]:\r\n", ear, axis);
            
            for (i = 0; i < 4; i++) {
                printf("  -> %d%%\r\n", test_angles[i]);
                BSP_EarMotor_SetPosition(ear, axis, test_angles[i], 50);
                HAL_Delay(2000);
            }
            
            printf("  OK\r\n\r\n");
            HAL_Delay(500);
        }
    }
    
    printf("========== Test Complete ==========\r\n\r\n");
}
