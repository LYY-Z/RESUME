#include "command_process.h"
#include "can.h"
#include "finger_servo.h"
#include "stdio.h"

/**
  * @brief  处理ROS命令
  */
void Process_ROS_Command(ROS_CommandTypeDef *command)
{
    // 验证手指ID
    if (command->finger_id >= FINGER_COUNT) {
        // 发送错误响应：手指ID无效
        CAN_Send_Error_Response(ERROR_INVALID_FINGER_ID, command->finger_id);
        printf("Error: Invalid finger ID %d\r\n", command->finger_id);
        return;
    }
    
    // 验证自由度类型
    if (command->freedom_type > FREEDOM_CIRCLE) {
        // 发送错误响应：自由度类型无效
        CAN_Send_Error_Response(ERROR_INVALID_FREEDOM_TYPE, command->freedom_type);
        printf("Error: Invalid freedom type %d\r\n", command->freedom_type);
        return;
    }
    
    // 限制数值范围
    if (command->value > 100) {
        command->value = 100; // 限制最大值
    }

    // 限制持续时间范围 (0-1000ms)
    if (command->duration_ms > 1000) {
        command->duration_ms = 1000; // 限制最大持续时间为1000ms
    }
    
    // 执行控制
    FingerType finger = (FingerType)command->finger_id;
    FreedomType freedom_type = (FreedomType)command->freedom_type;
    
    // 使用持续时间参数控制运动平滑度
    Finger_SetFreedom(finger, freedom_type, command->value, command->duration_ms);
    
    // 发送成功响应
    CAN_Send_Response(command->finger_id, command->freedom_type, command->value, command->duration_ms);
}

/**
  * @brief  处理所有待处理命令
  */
void Process_All_Commands(void)
{
    ROS_CommandTypeDef command;
    uint8_t processed_count = 0;
    
    // 处理所有待处理命令
    while (CAN_Receive_From_ROS(&command)) {
        Process_ROS_Command(&command);
        processed_count++;
    }
}
