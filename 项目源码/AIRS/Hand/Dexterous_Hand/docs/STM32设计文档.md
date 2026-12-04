# Dexterous Hand 灵巧手控制系统 - STM32端软件设计文档

## 1. 软件架构总览

### 1.1 系统架构图
```
┌─────────────────┐    CAN Bus    ┌──────────────────┐
│   ROS Control   │◄─────────────►│   STM32F103      │
│     System      │               │   Controller     │
└─────────────────┘               └──────────────────┘
         │                                │
┌─────────────────┐               ┌──────────────────┐
│   User Interface│               │  Servo Drivers   │
│   (RVIZ/CLI)    │               │  (4x Finger)     │
└─────────────────┘               └──────────────────┘
```

### 1.2 技术栈说明
| 组件 | 技术选型 | 版本/配置 |
|------|----------|-----------|
| **微控制器** | STM32F103C8T6 | ARM Cortex-M3 72MHz |
| **开发框架** | STM32CubeMX + HAL库 |  |
| **开发环境** | Keil MDK-ARM | v5 |
| **编译器** | ARM Compiler | v5 |
| **调试工具** | ST-LINK |  |
| **通信协议** | CAN  | 1Mbps |

## 2. 通信协议详述

### 2.1 CAN通信矩阵
```c
// CAN ID分配表
#define ROS_CAN_ID_RX      0x100  // ROS → STM32 命令帧
#define ROS_CAN_ID_TX      0x101  // STM32 → ROS 响应帧
```

### 2.2 数据帧格式定义

#### 2.2.1 命令帧 (ROS → STM32)
| 字节 | 字段名 | 数据类型 | 描述 | 取值范围 |
|------|--------|----------|------|----------|
| 0 | finger_id | uint8 | 手指ID | 0-3 (拇指,食指,中指,无名指) |
| 1 | freedom_type | uint8 | 自由度类型 | 0:开合, 1:圆周 |
| 2 | value | uint8 | 控制数值 | 0-100 (%) |
| 3 | duration_high | uint8 | 持续时间高字节 | 0-3 |
| 4 | duration_low | uint8 | 持续时间低字节 | 0-232 |
| 5-7 | reserved | uint8 | 保留字节 | 0x00 |

**持续时间计算**: `duration_ms = (duration_high << 8) | duration_low`

#### 2.2.2 响应帧 (STM32 → ROS)

分为**成功响应**和**错误响应**两种格式：

##### 成功响应格式（0xFF）
| 字节 | 字段名 | 数据类型 | 描述 |
|------|--------|----------|------|
| 0 | status | uint8 | 状态标志 (0xFF:成功) |
| 1 | finger_id | uint8 | 手指ID |
| 2 | freedom_type | uint8 | 自由度类型 |
| 3 | value | uint8 | 当前数值 |
| 4 | duration_high | uint8 | 持续时间高字节 |
| 5 | duration_low | uint8 | 持续时间低字节 |
| 6-7 | reserved | uint8 | 保留字节 (0x00) |

##### 错误响应格式（0xFE）
| 字节 | 字段名 | 数据类型 | 描述 |
|------|--------|----------|------|
| 0 | status | uint8 | 状态标志 (0xFE:错误) |
| 1 | error_value | uint8 | 错误值 (0x01:手指ID无效, 0x02:自由度类型无效) |
| 2-7 | reserved | uint8 | 保留字节 (0x00) |

### 2.3 通信状态机
```mermaid
graph TD
    A[CAN初始化] --> B[等待命令]
    B --> C[接收CAN帧]
    C --> D{校验通过?}
    D -->|是| E[执行命令]
    D -->|否| F[发送错误响应]
    E --> G[发送成功响应]
    F --> B
    G --> B
```

## 3. 嵌入式端软件设计

### 3.1 项目目录结构
```
Dexterous_Hand/
├── application/
│   ├── A_Robot/
│   │   ├── main.c/h
│   │   └── ...
│   ├── hand_controller/
│   │   ├── command_process.c/.h
│   │   ├── finger_config.h
│   │   ├── finger_servo.c/.h
│   │   ├── pwm_driver.c/.h
│   │   └── ...
│   ├── communication/
│   │   ├── can.c/.h
│   │   └── ...
│   └── MDK-ARM/
├── /
│   ├── gpio.c
│   ├── stm32f1xx_hal_msp.c
│   ├── tim.c
│   ├── usart.c
│   └── system_stm32f1xx.c
└── Drivers/
    ├── CMSIS/
    └── STM32F1xx_HAL_Driver/
```

### 3.2 核心模块说明

#### 3.2.1 PWM舵机控制模块 (`pwm_driver.c/.h`)
**功能**: 提供底层PWM信号生成和舵机角度控制

**关键API**:
```c
// PWM初始化
void PWM_InitServo(const ServoPWMConfig* config);

// 角度转换和控制
uint16_t PWM_AngleToPulse(uint16_t angle);
void PWM_SetAngles(const ServoPWMConfig* config, uint16_t angle1, uint16_t angle2);
```

**PWM配置结构**:
```c
typedef struct {
    TIM_HandleTypeDef* timer1;      // 舵机1的定时器
    uint32_t channel1;              // 舵机1的通道
    TIM_HandleTypeDef* timer2;      // 舵机2的定时器  
    uint32_t channel2;              // 舵机2的通道
    uint8_t servo2_reverse;         // 舵机2是否反向
} ServoPWMConfig;
```

#### 3.2.2 手指舵机控制模块 (`finger_servo.c/.h`)
**功能**: 高级手指运动控制，包括平滑运动和自由度控制

**关键API**:
```c
// 系统初始化
void FingerServo_Init(void);

// 基础控制
void Finger_MoveToAngle(FingerType finger, uint16_t angle1, uint16_t angle2);
void Finger_MoveSmooth(FingerType finger, uint16_t target_angle1, 
                      uint16_t target_angle2, uint16_t duration_ms);

// 高级控制
void Finger_SetFreedom(FingerType finger, FreedomType freedom_type, 
                      uint16_t value, uint16_t duration_ms);

// 测试功能
void Finger_TestSequence(FingerType finger);
```

**手指类型定义**:
```c
typedef enum {
    FINGER_THUMB = 0,      // 大拇指
    FINGER_INDEX,          // 食指  
    FINGER_MIDDLE,         // 中指
    FINGER_RING,           // 无名指
    FINGER_COUNT           // 手指数量
} FingerType;
```

#### 3.2.3 手指配置模块 (`finger_config.h`)
**功能**: 存储所有手指的机械参数和PWM配置

**配置结构**:
```c
typedef struct {
    ServoPWMConfig pwm_config;
    uint16_t init_angles[2];        // 初始角度
    uint16_t upper_angles[2];       // 上位角度
    uint16_t lower_angles[2];       // 下位角度
    uint16_t upper_left_angles[2];  // 左上角度
    uint16_t upper_right_angles[2]; // 右上角度
    uint16_t lower_left_angles[2];  // 左下角度
    uint16_t lower_right_angles[2]; // 右下角度
} FingerConfig;
```

**定时器分配**:
- **TIM2**: 大拇指(PB10-TIM2_CH3, PB11-TIM2_CH4), 食指(PA0-TIM2_CH1, PA1-TIM2_CH2)
- **TIM3**: 中指(PA7-TIM3_CH2, PB0-TIM3_CH3), 无名指(PB1-TIM3_CH4)
- **TIM1**: 无名指舵机2(PA10-TIM1_CH3)

#### 3.2.4 CAN通信模块 (`can.c/.h`)
**功能**: 处理CAN总线通信和协议解析

**关键API**:
```c
// 初始化和配置
void MX_CAN_Init(void);

// 数据收发
uint8_t CAN_Send_To_ROS(uint8_t *data, uint8_t len);
uint8_t CAN_Receive_From_ROS(ROS_CommandTypeDef *command);

// 响应发送
void CAN_Send_Response(uint8_t finger_id, uint8_t freedom_type, 
                      uint8_t value, uint16_t duration_ms);
void CAN_Send_Error_Response(uint8_t error_type, uint8_t error_value);

// 中断回调
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan);
```

#### 3.2.5 命令处理模块 (`command_process.c/.h`)
**功能**: 解析和执行ROS命令，进行参数验证和错误处理

**处理流程**:
1. 接收CAN命令帧
2. 参数验证和范围限制
3. 调用相应的控制函数
4. 发送执行响应

**关键函数**:
```c
void Process_ROS_Command(ROS_CommandTypeDef *command);
void Process_All_Commands(void);
```

### 3.3 手指控制算法

#### 3.3.1 平滑运动算法详解

**函数**: `Finger_MoveSmooth`

**算法设计思想**
实现舵机的平滑插值运动，避免机械冲击，提供自然的运动轨迹。通过线性插值和步进控制，确保两个舵机同步协调运动。

**算法流程**

**1. 参数预处理**
```c
// 计算角度变化量
int16_t delta1 = abs((int16_t)target_angle1 - start_angle1);
int16_t delta2 = abs((int16_t)target_angle2 - start_angle2);
```

**2. 运动步数计算**
```c
// 基于最大变化量确定步数
uint16_t steps = (delta1 > delta2 ? delta1 : delta2) * 2;

// 步数优化策略
if(steps < 20) steps = 20;    // 最小步数保证基本平滑
if(steps > 100) steps = 100;  // 最大步数避免过度细分
```

**3. 时间分配**
```c
// 计算每步的时间间隔
uint16_t step_delay = duration_ms / steps;
```

**4. 线性插值运动**
```c
for(uint16_t i = 0; i <= steps; i++) {
    float progress = (float)i / steps;  // 0.0 → 1.0
    
    // 线性插值计算中间位置
    uint16_t angle1 = start_angle1 + (target_angle1 - start_angle1) * progress;
    uint16_t angle2 = start_angle2 + (target_angle2 - start_angle2) * progress;
    
    PWM_SetAngles(&config->pwm_config, angle1, angle2);
    HAL_Delay(step_delay);
}
```

#### 3.3.2 开合自由度控制
```c
// 在Finger_SetFreedom函数中实现
case FREEDOM_OPEN_CLOSE:
    // 开合自由度：从上位到下位的线性插值
    target_angle1 = config->upper_angles[0] + 
                   (config->lower_angles[0] - config->upper_angles[0]) * ratio;
    target_angle2 = config->upper_angles[1] + 
                   (config->lower_angles[1] - config->upper_angles[1]) * ratio;
    break;
```

#### 3.3.3 圆周自由度控制
```c
// 在Finger_SetFreedom函数中实现  
case FREEDOM_CIRCLE:
    // 圆形自由度：在四个角位置之间分段插值
    if (value <= 25) {
        // 左上 -> 右上 (0-25%)
        ratio = value / 25.0f;
        target_angle1 = config->upper_left_angles[0] + 
                       (config->upper_right_angles[0] - config->upper_left_angles[0]) * ratio;
        target_angle2 = config->upper_left_angles[1] + 
                       (config->upper_right_angles[1] - config->upper_left_angles[1]) * ratio;
    }
    // ... 其他象限处理
    break;
```

## 4. 硬件配置与引脚分配

### 4.1 STM32F103C8T6引脚配置

#### 4.1.1 CAN通信引脚
| 功能 | 引脚 | 配置 | 说明 |
|------|------|------|------|
| CAN_RX | PA11 | Alternate Function Push-Pull | CAN接收 |
| CAN_TX | PA12 | Alternate Function Push-Pull | CAN发送 |

#### 4.1.2 PWM舵机控制引脚
| 手指 | 舵机1 | 舵机2 | 定时器 | 说明 |
|------|-------|-------|--------|------|
| 大拇指 | PB10 (TIM2_CH3) | PB11 (TIM2_CH4) | TIM2 | 舵机2反向 |
| 食指 | PA0 (TIM2_CH1) | PA1 (TIM2_CH2) | TIM2 | 舵机2反向 |
| 中指 | PA7 (TIM3_CH2) | PB0 (TIM3_CH3) | TIM3 | 舵机2反向 |
| 无名指 | PB1 (TIM3_CH4) | PA10 (TIM1_CH3) | TIM3+TIM1 | 舵机2反向 |

#### 4.1.3 调试接口
| 功能 | 引脚 | 配置 | 说明 |
|------|------|------|------|
| USART1_TX | PB6 | Alternate Function | 调试输出 |
| USART1_RX | PB7 | Input | 调试输入 |

#### 4.1.4 系统配置
| 功能 | 配置 | 说明 |
|------|------|------|
| 系统时钟 | 72MHz | 外部8MHz晶振倍频 |
| CAN波特率 | 1 Mbps | Prescaler=4, BS1=4TQ, BS2=4TQ |
| PWM频率 | 50Hz | 20ms周期，1MHz计时器 |

### 4.2 PWM参数配置
```c
// PWM脉冲宽度定义 (基于1MHz计时器)
#define DEGREES_0_PULSE     50    // 0.5ms @ 1MHz
#define DEGREES_180_PULSE   250   // 2.5ms @ 1MHz
```

## 5. 软件工作流程

### 5.1 系统初始化流程
```c
// main.c中的初始化序列
int main(void) {
    // HAL库初始化
    HAL_Init();
    
    // 系统时钟配置
    SystemClock_Config();
    
    // 外设初始化
    MX_GPIO_Init();
    MX_TIM_Init();      // PWM定时器初始化
    MX_USART1_UART_Init();    // 调试串口
    MX_CAN_Init();      // CAN通信初始化
    
    // 应用层初始化
    FingerServo_Init(); // 手指舵机系统初始化
    
    // 主循环
    while (1) {
        Process_All_Commands();  // 处理所有待处理命令
        HAL_Delay(10);           // 10ms周期
    }
}
```

### 5.2 命令处理状态机
```mermaid
graph TD
    A[主循环] --> B{有新命令?}
    B -->|是| C[解析命令参数]
    B -->|否| A
    C --> D{参数有效?}
    D -->|是| E[执行手指控制]
    D -->|否| F[发送错误响应]
    E --> G[发送成功响应]
    F --> A
    G --> A
```

## 6. 调试与测试

### 6.1 调试接口
**串口调试输出** (USART1, 115200bps):
```c
// 在command_process.c中
printf("Command: Finger=%d, Type=%d, Value=%d, Duration=%dms\r\n",
       command->finger_id, command->freedom_type, 
       command->value, command->duration_ms);

// 在can.c中  
printf("Success Response: Finger=%d, Type=%d, Value=%d, Duration=%dms\r\n", 
       finger_id, freedom_type, value, duration_ms);

// 错误响应
printf("Error Response: Type=0x%02X, Value=0x%02X\r\n", error_type, error_value);
```

### 6.2 测试功能

#### 6.2.1 手指测试序列
```c
void Finger_TestSequence(FingerType finger) {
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
```

#### 6.2.2 单元测试用例
```c
// 舵机控制测试
void Test_Servo_Movement(void) {
    // 测试每个手指的全范围运动
    for(FingerType finger = FINGER_THUMB; finger < FINGER_COUNT; finger++) {
        Finger_TestSequence(finger);
        HAL_Delay(1000);
    }
}

// CAN通信测试  
void Test_CAN_Communication(void) {
    // 测试命令收发循环
    uint8_t test_data[] = {0, 0, 50, 0x00, 0x64};
    CAN_Send_To_ROS(test_data, 5);
}
```

## 7. 故障排除与维护

### 7.1 常见问题及解决方案

#### 7.1.1 CAN通信问题
**症状**: 无法接收ROS命令
- 检查CAN总线终端电阻
- 验证CAN_ID配置 (0x100/0x101)
- 检查波特率设置 (1Mbps)

#### 7.1.2 舵机控制问题  
**症状**: 舵机不运动或运动异常
- 检查PWM信号输出
- 验证舵机电源供应
- 检查机械限位设置

#### 7.1.3 参数配置问题
**症状**: 手指运动范围不正确
- 检查finger_config.h中的角度参数
- 验证舵机反向设置
- 调整机械参数配置

### 7.2 系统维护

#### 7.2.1 固件更新
1. 通过ST-LINK下载新固件
2. 验证所有功能正常
3. 更新文档记录版本信息

#### 7.2.2 参数校准
1. 调整各手指的机械参数
2. 更新finger_config.h配置

