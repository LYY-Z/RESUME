#ifndef __FINGER_SERVO_H
#define __FINGER_SERVO_H

#include "main.h"
#include "tim.h"
#include "stdlib.h"

// 手指类型定义
typedef enum {
    FINGER_THUMB = 0,      // 大拇指
    FINGER_INDEX,          // 食指  
    FINGER_MIDDLE,         // 中指
    FINGER_RING,           // 无名指
    FINGER_COUNT           // 手指数量
} FingerType;

// 自由度类型定义
typedef enum {
    FREEDOM_OPEN_CLOSE = 0, // 开合自由度
    FREEDOM_CIRCLE          // 圆形自由度
} FreedomType;

// 初始化函数
void FingerServo_Init(void);

// 基础控制函数
void Finger_MoveToAngle(FingerType finger, uint16_t angle1, uint16_t angle2);
void Finger_MoveSmooth(FingerType finger, uint16_t target_angle1, uint16_t target_angle2, uint16_t duration_ms);

// 高级控制函数
void Finger_SetFreedom(FingerType finger, FreedomType freedom_type, uint16_t value, uint16_t duration_ms);

// 测试函数
void Finger_TestSequence(FingerType finger);

#endif

