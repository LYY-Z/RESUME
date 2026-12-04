/**
  ******************************************************************************
  * @file    sc09_protocol.c
  * @brief   SC09舵机串行通信协议实现
  * @note    参考STServoBCL_keil_f103中的SC系列协议实现
  *          简化版本：写指令不等待返回包，读指令等待返回包
  ******************************************************************************
  */
#include "sc09_protocol.h"
#include "usart.h"
#include <string.h>

/* 内部变量 */
static uint8_t tx_buffer[32];   // 发送缓冲区
static uint8_t rx_buffer[32];   // 接收缓冲区

/* 内部函数声明 */
static void SC09_Delay_us(uint32_t us);
static void SC09_FlushRx(void);
static void SC09_SendPacket(uint8_t id, uint8_t inst, uint8_t mem_addr, uint8_t *params, uint8_t param_len);
static int SC09_RecvPacket(uint8_t id, uint8_t *data, uint8_t data_len);

/**
 * @brief 初始化SC09通信
 */
void SC09_Init(void) {
    // 串口2已在usart.c中初始化为1000000波特率
    SC09_FlushRx();
}

/**
 * @brief 微秒延时（简单实现）
 */
static void SC09_Delay_us(uint32_t us) {
    // 72MHz系统时钟，约72个指令周期 = 1us
    uint32_t count = us * 15;  // 调整系数以获得更准确的延时
    while(count--) {
        __NOP();
    }
}

/**
 * @brief 清空接收缓冲区
 */
static void SC09_FlushRx(void) {
    SC09_Delay_us(100);  // 参考官方SCDelay，简短延时
    
    // 清空UART接收缓冲区
    uint8_t dummy;
    while(HAL_UART_Receive(&huart2, &dummy, 1, 1) == HAL_OK);
}

/**
 * @brief 发送数据包（不等待返回）
 * @param id: 舵机ID (0xFE为广播地址)
 * @param inst: 指令
 * @param mem_addr: 内存地址（对于WRITE指令）
 * @param params: 参数数据
 * @param param_len: 参数长度
 */
static void SC09_SendPacket(uint8_t id, uint8_t inst, uint8_t mem_addr, uint8_t *params, uint8_t param_len) {
    uint8_t len;
    uint8_t checksum = 0;
    uint8_t idx = 0;
    
    // 计算长度
    if (inst == SC09_INST_WRITE || inst == SC09_INST_REG_WRITE) {
        len = param_len + 3;  // Instruction(1) + MemAddr(1) + Parameters(N) + Checksum(1)
    } else if (inst == SC09_INST_READ) {
        len = 3;  // Instruction(1) + MemAddr(1) + Length(1) + Checksum(1)
    } else {
        len = 2;  // Instruction(1) + Checksum(1)
    }
    
    // 构建数据包: [0xFF] [0xFF] [ID] [Length] [Instruction] [...]
    tx_buffer[idx++] = 0xFF;
    tx_buffer[idx++] = 0xFF;
    tx_buffer[idx++] = id;
    tx_buffer[idx++] = len;
    tx_buffer[idx++] = inst;
    
    // 计算校验和起始值
    checksum = id + len + inst;
    
    // 添加内存地址和参数
    if (inst == SC09_INST_WRITE || inst == SC09_INST_REG_WRITE) {
        uint8_t i;
        tx_buffer[idx++] = mem_addr;
        checksum += mem_addr;
        
        if (params != NULL && param_len > 0) {
            memcpy(&tx_buffer[idx], params, param_len);
            for (i = 0; i < param_len; i++) {
                checksum += params[i];
            }
            idx += param_len;
        }
    } else if (inst == SC09_INST_READ) {
        tx_buffer[idx++] = mem_addr;
        tx_buffer[idx++] = param_len;  // 这里param_len表示要读取的长度
        checksum += mem_addr + param_len;
    }
    
    // 添加校验和
    tx_buffer[idx++] = ~checksum;
    
    // 发送数据包
    HAL_UART_Transmit(&huart2, tx_buffer, idx, 50);
    
    // 等待发送完成
    while(__HAL_UART_GET_FLAG(&huart2, UART_FLAG_TC) == RESET);
}

/**
 * @brief 接收返回包（优化版：减少超时时间）
 * @param id: 期望的舵机ID
 * @param data: 接收数据缓冲区
 * @param data_len: 期望接收的数据长度
 * @retval 0:成功, -1:失败
 */
static int SC09_RecvPacket(uint8_t id, uint8_t *data, uint8_t data_len) {
    uint8_t header[4];
    uint8_t recv_id, recv_len;
    uint8_t checksum_calc, checksum_recv;
    
    // 1. 接收帧头（缩短超时到10ms，避免阻塞）
    HAL_StatusTypeDef status = HAL_UART_Receive(&huart2, header, 4, 10);
    if (status != HAL_OK) {
        return -1;
    }
    
    // 检查帧头
    if (header[0] != 0xFF || header[1] != 0xFF) {
        return -1;
    }
    
    recv_id = header[2];
    recv_len = header[3];
    
    // 检查ID
    if (recv_id != id) {
        return -1;
    }
    
    // 2. 接收数据（应答包通常很短：2字节）
    uint8_t payload_len = recv_len;
    if (payload_len > sizeof(rx_buffer) || payload_len < 2) {
        return -1;
    }
    
    status = HAL_UART_Receive(&huart2, rx_buffer, payload_len, 10);
    if (status != HAL_OK) {
        return -1;
    }
    
    // 3. 校验
    {
        uint8_t i;
        checksum_recv = rx_buffer[payload_len - 1];
        checksum_calc = recv_id + recv_len;
        for (i = 0; i < payload_len - 1; i++) {
            checksum_calc += rx_buffer[i];
        }
        checksum_calc = ~checksum_calc;
    }
    
    if (checksum_calc != checksum_recv) {
        return -1;
    }
    
    // 4. 提取数据（不检查错误码，只要能收到就算成功）
    if (data != NULL && data_len > 0) {
        uint8_t copy_len = (data_len < (payload_len - 2)) ? data_len : (payload_len - 2);
        memcpy(data, &rx_buffer[1], copy_len);
    }
    
    return 0;
}

/**
 * @brief Ping指令
 */
int SC09_Ping(uint8_t id) {
    /* 参考官方：发送前清空接收缓冲 */
    SC09_FlushRx();
    
    // 发送Ping指令
    SC09_SendPacket(id, SC09_INST_PING, 0, NULL, 0);
    
    /* 短暂延时，让舵机响应 */
    SC09_Delay_us(500);
    
    // 接收返回包
    return SC09_RecvPacket(id, NULL, 0);
}

/**
 * @brief 写位置指令（带速度）
 * @note 完全参考SCSCL::WritePos官方实现
 *       End=1(大端)：Host2SCS(bBuf+0, bBuf+1, Data) => bBuf[0]=高字节, bBuf[1]=低字节
 */
int SC09_WritePos(uint8_t id, uint16_t position, uint16_t speed) {
    uint8_t bBuf[6];
    uint16_t time = 0;  // 按官方用法：Time=0 表示由舵机内部按照速度执行
    
    // 限位保护
    if (position > SC09_POS_MAX) {
        position = SC09_POS_MAX;
    }
    if (speed > SC09_SPEED_MAX) {
        speed = SC09_SPEED_MAX;
    }
    
    bBuf[0] = (position >> 8) & 0xFF;   // Position高字节
    bBuf[1] = position & 0xFF;          // Position低字节
    bBuf[2] = (time >> 8) & 0xFF;       // Time高字节
    bBuf[3] = time & 0xFF;              // Time低字节
    bBuf[4] = (speed >> 8) & 0xFF;      // Speed高字节
    bBuf[5] = speed & 0xFF;             // Speed低字节
    
    /* 参考官方genWrite: rFlush -> writeBuf -> wFlush -> Ack */
    SC09_FlushRx();  // rFlush
    SC09_SendPacket(id, SC09_INST_WRITE, SC09_REG_GOAL_POSITION_L, bBuf, 6);
    
    if (id != 0xFE) {
        SC09_RecvPacket(id, NULL, 0);  // 读取应答包
    }
    
    return 0;
}

/**
 * @brief 读取当前位置
 */
int SC09_ReadPos(uint8_t id) {
    uint8_t data[2];
    
    /* 参考官方：发送前清空接收缓冲 */
    SC09_FlushRx();
    
    /* 发送读指令（读取2字节位置数据） */
    SC09_SendPacket(id, SC09_INST_READ, SC09_REG_PRESENT_POSITION_L, NULL, 2);
    
    /* 短暂延时，让舵机处理并回复 */
    SC09_Delay_us(500);
    
    /* 接收返回包 */
    if (SC09_RecvPacket(id, data, 2) != 0) {
        return -1;
    }
    
    /* 合成16位位置值（大端序：data[0]=高字节，data[1]=低字节） */
    uint16_t position = (data[0] << 8) | data[1];
    
    return (int)position;
}

/**
 * @brief 使能/失能舵机扭矩
 */
int SC09_EnableTorque(uint8_t id, uint8_t enable) {
    uint8_t param = enable ? 1 : 0;
    SC09_SendPacket(id, SC09_INST_WRITE, SC09_REG_TORQUE_ENABLE, &param, 1);
    return 0;
}

/**
 * @brief 设置角度限制（确保舵机模式，不是电机模式）
 */
int SC09_SetAngleLimit(uint8_t id, uint16_t min_angle, uint16_t max_angle) {
    uint8_t params[4];
    uint8_t lock_val;
    
    // 限位保护
    if (min_angle > SC09_POS_MAX) min_angle = SC09_POS_MAX;
    if (max_angle > SC09_POS_MAX) max_angle = SC09_POS_MAX;
    
    // 解锁EEPROM
    lock_val = 0;
    SC09_SendPacket(id, SC09_INST_WRITE, SC09_REG_LOCK, &lock_val, 1);
    HAL_Delay(50);
    
    // 写入角度限制（大端序）[MinAngle_H] [MinAngle_L] [MaxAngle_H] [MaxAngle_L]
    params[0] = (min_angle >> 8) & 0xFF;
    params[1] = min_angle & 0xFF;
    params[2] = (max_angle >> 8) & 0xFF;
    params[3] = max_angle & 0xFF;
    
    SC09_SendPacket(id, SC09_INST_WRITE, SC09_REG_MIN_ANGLE_LIMIT_L, params, 4);
    HAL_Delay(100);
    
    // 锁定EEPROM
    lock_val = 1;
    SC09_SendPacket(id, SC09_INST_WRITE, SC09_REG_LOCK, &lock_val, 1);
    HAL_Delay(50);
    
    return 0;
}
