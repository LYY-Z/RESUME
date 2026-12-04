# 头部控制系统 - STM32软件设计文档

## 1. 系统概述

基于STM32F103C8T6实现机器人头部控制,集成**耳朵LED**、**耳朵舵机**、**鼻子触摸**三大功能。

**硬件配置**

| 模块 | 数量 | 型号/参数 | 接口 |
|------|------|-----------|------|
| 主控 | 1 | STM32F103C8T6 | - |
| 耳朵LED | 2×1 | WS2811F | TIM1_CH2/ TIM3_CH1 PWM+DMA |
| 耳朵舵机 | 4 | SC09串行总线舵机 | UART2, 1Mbps |
| 鼻子传感器 | 1 | 数字触摸 | PA4 GPIO |
| 通信 | 1 | UART1 | PB6/PB7, 115200bps |

**舵机配置** (2×2矩阵)

| 耳朵 | 轴向 | 功能 | 舵机ID |
|------|------|------|--------|
| 左耳 | Pitch | 俯仰(上下) | 0 |
| 左耳 | Yaw | 偏航(左右) | 1 |
| 右耳 | Pitch | 俯仰(上下) | 4 |
| 右耳 | Yaw | 偏航(左右) | 8 |

---

## 2. WS2811协议

### 2.1 时序参数

| 参数 | 数值 | PWM配置 |
|------|------|---------|
| 频率 | 800kHz | 预分频0, 周期90 |
| 0码 | 0.4μs高+0.85μs低 | CCR=28 |
| 1码 | 0.8μs高+0.45μs低 | CCR=61 |
| 颜色顺序 | RGB | 红-绿-蓝 |

### 2.2 DMA缓冲

```c
typedef struct {
    uint16_t reset_head[50];    // 前导复位
    uint16_t led_data[288];     // 12LED×24bit
    uint16_t reset_tail[50];    // 尾部复位
} EarLedBuffer_t;  // 388×2字节=776字节

EarLedBuffer_t left_ear_buffer;   // TIM1_CH2
EarLedBuffer_t right_ear_buffer;  // TIM3_CH1
```

---

## 3. SC09舵机控制

### 3.1 SC09舵机规格

**型号**: SC09串行总线舵机  
**通信协议**: SCSCL（飞特串行舵机通信层协议）  
**物理参数**:
- 分辨率: 1024步 (0-1023)
- 旋转角度: 300°
- 控制角度: 0.293°/步
- 最大速度: 约2048步/秒

**通信参数**:
- 接口: UART2 (PA2-TX, PA3-RX)
- 波特率: 1000000 bps
- 数据格式: 8N1
- 字节序: 大端序（高字节在前）

### 3.2 SCSCL协议

**数据包格式**

```
[0xFF] [0xFF] [ID] [LEN] [CMD] [PARAM...] [CS]
```

| 字段 | 长度 | 说明 |
|------|------|------|
| Header | 2字节 | 固定值 0xFF 0xFF |
| ID | 1字节 | 舵机ID (0-253, 254=广播) |
| LEN | 1字节 | 数据长度 (CMD + PARAM + CS) |
| CMD | 1字节 | 指令码 |
| PARAM | N字节 | 参数数据 |
| CS | 1字节 | 校验和 `~(ID+LEN+CMD+PARAM)` |

**关键寄存器地址**

| 寄存器 | 地址 | 长度 | 说明 |
|--------|------|------|------|
| TORQUE_ENABLE | 0x28 | 1字节 | 扭矩使能 (0=关闭, 1=使能) |
| GOAL_POSITION_L | 0x2A | 2字节 | 目标位置 (0-1023) |
| GOAL_TIME | 0x2C | 2字节 | 运动时间 (0=不限制, 单位ms) |
| GOAL_SPEED | 0x2E | 2字节 | 运动速度 (步/秒) |
| LOCK | 0x30 | 1字节 | EEPROM锁 (0=解锁, 1=锁定) |
| PRESENT_POSITION_L | 0x38 | 2字节 | 当前位置 (只读) |

**写位置指令示例**

```c
// 发送：舵机ID=0, 位置=511, 速度=1000步/秒
// 寄存器顺序：[Pos_H][Pos_L][Time_H][Time_L][Speed_H][Speed_L]
uint8_t params[6] = {0x01, 0xFF, 0x00, 0x00, 0x03, 0xE8};
SC09_SendPacket(0, INST_WRITE, 0x2A, params, 6);
```

### 3.3 角度映射

**位置映射**

| 上层角度 | SC09位置 | 计算公式 |
|----------|----------|----------|
| 0% | 0或1023 (取决于dir) | `pos = dir>0 ? angle*1023/100 : 1023 - angle*1023/100` |
| 50% | ≈511 | 线性映射中点 |
| 100% | 1023或0 | 与方向相反 | 

**方向控制**: 每个舵机可配置direction参数
- `direction = 1`: 正向 (angle增大→position增大)
- `direction = -1`: 反向 (angle增大→position减小)

**速度映射**

| 上层速度 | SC09速度 | 说明 |
|----------|----------|------|
| 0 | 200步/秒 | 慢速 |
| 50 | ≈611步/秒 | 中速 |
| 100 | 1023步/秒 | 快速上限 |

**角度回传转换** (发送给ROS)

按方向翻转后线性映射：`angle = pos*100/1023` (dir<0 时先用 `pos=1023-pos`)；结果钳位0-100。

### 3.4 配置说明

在 `bsp_ear_motor.h` 中可为每个舵机单独配置：

```c
// 左耳俯仰 (舵机ID=0)
#define LEFT_PITCH_MIN_POS      0       // 最小位置
#define LEFT_PITCH_MAX_POS      1023    // 最大位置
#define LEFT_PITCH_DIRECTION    1       // 方向 (1=正向, -1=反向)

// 其他舵机配置...
```
---

## 4. 通信协议

### 4.1 帧格式

```
[0xAA] [0x55] [CMD] [LEN] [DATA...] [CS]
```

**字段说明**

| 字段 | 长度 | 类型 | 说明 |
|------|------|------|------|
| 帧头1 | 1字节 | 固定值 | 0xAA |
| 帧头2 | 1字节 | 固定值 | 0x55 |
| CMD | 1字节 | uint8_t | 命令ID |
| LEN | 1字节 | uint8_t | 数据长度 |
| DATA | LEN字节 | uint8_t[] | 数据载荷 |
| CS | 1字节 | uint8_t | 校验和 |

**校验和**: `CS = (CMD + LEN + SUM(DATA)) & 0xFF`

### 4.2 命令定义

| 命令 | ID | 方向 | 数据格式 | 说明 |
|------|-----|------|----------|------|
| ACK | 0x00 | TX | `[原始CMD:u8] [状态码:u8]` | 应答 |
| SET_LED_EFFECT | 0x01 | RX | `[区域:u8] [效果:u8] [速度:u8]` | LED效果(默认白色) |
| SET_LED_COLOR | 0x02 | RX | `[区域:u8] [起始:u8] [数量:u8] [RGB...]` | 自定义LED颜色 |
| SET_LED_EFFECT_COLOR | 0x03 | RX | `[区域:u8] [效果:u8] [速度:u8] [R:u8] [G:u8] [B:u8]` | LED效果+颜色 |
| SET_MOTOR | 0x04 | RX | `[耳朵:u8] [轴向:u8] [角度:u8] [速度:u8]` | 舵机控制 |
| REPORT_NOSE | 0x10 | TX | `[状态:u8]` | 鼻子触摸上报 |
| REPORT_MOTOR | 0x11 | TX | `[耳朵:u8] [轴向:u8] [角度:u8]` | 舵机角度上报 (角度值已转换为0-100范围) |
| REPORT_LED | 0x12 | TX | `[区域:u8] [效果:u8]` | LED状态上报 |

### 4.3 参数映射

**耳朵区域 (Region)**

| 名称 | ID | 宏定义 |
|------|-----|--------|
| 左耳 | 0x00 | REGION_LEFT_EAR |
| 右耳 | 0x01 | REGION_RIGHT_EAR |
| 全部 | 0xFF | REGION_ALL_EARS |

**舵机轴向 (Axis)**

| 名称 | ID | 宏定义 | 说明 |
|------|-----|--------|------|
| Pitch | 0x00 | AXIS_PITCH | 俯仰(前后) |
| Yaw | 0x01 | AXIS_YAW | 偏航(左右) |

**LED效果 (Effect)**: 同LED Control系统

| 效果 | ID | 需要颜色 | 需要速度 |
|------|-----|----------|----------|
| 关闭 | 0x00 | - | - |
| 纯色 | 0x01 | ✓ | - |
| 呼吸 | 0x02 | ✓ | ✓ |
| 流水 | 0x03 | ✓ | ✓ |
| 跑马灯 | 0x04 | ✓ | ✓ |
| 彩虹 | 0x05 | - | ✓ |
| 自定义 | 0xFF | ✓ | - |

**其他参数**

| 参数 | 类型 | 范围 | 说明 |
|------|------|------|------|
| 角度 | uint8_t | 0-100 | 舵机角度 |
| 速度 | uint8_t | 0-100 | 0最慢, 100最快 |
| RGB | uint8_t | 0-255 | 颜色分量 |
| 鼻子状态 | uint8_t | 0/1 | 0未触摸, 1触摸 |

### 4.4 协议示例

**示例1**: 左耳蓝色呼吸,速度50

```
接收: AA 55 03 06 00 02 32 00 00 FF 34
```

| 字段 | 值(十六进制) | 说明 |
|------|--------------|------|
| CMD | 03 | SET_LED_EFFECT_COLOR |
| LEN | 06 | 6字节数据 |
| 区域 | 00 | 左耳 |
| 效果 | 02 | 呼吸 |
| 速度 | 32 | 50 |
| R | 00 | 红=0 |
| G | 00 | 绿=0 |
| B | FF | 蓝=255 |
| CS | 34 | 校验和 |

**示例2**: 左耳Pitch轴转到90%的位置,速度60

```
接收: AA 55 04 04 00 00 5A 3C 8E
```

| 字段 | 值 | 说明 |
|------|-----|------|
| CMD | 04 | SET_MOTOR |
| LEN | 04 | 4字节 |
| 耳朵 | 00 | 左耳 |
| 轴向 | 00 | Pitch |
| 角度 | 5A | 90% |
| 速度 | 3C | 60 |
| CS | 8E | 校验和 |

**示例3**: 鼻子触摸上报

```
发送: AA 55 10 01 01 12
```

| 字段 | 值 | 说明 |
|------|-----|------|
| CMD | 10 | REPORT_NOSE |
| LEN | 01 | 1字节 |
| 状态 | 01 | 触摸中 |
| CS | 12 | 校验和 |

---

## 5. 软件架构

### 5.1 分层设计

| 层级 | 职责 | 主要文件 |
|------|------|----------|
| Application | 效果算法+协议解析+传感器监测 | `app_ear_led.c` `app_ear_motor.c` `app_nose.c` `app_comm.c` |
| BSP | SC09驱动+LED驱动+GPIO读取 | `bsp_ear_motor.c` `bsp_ear_led.c` `bsp_nose.c` |
| Protocol | SC09协议实现 | `sc09_protocol.c` |
| HAL | 硬件抽象层 | STM32 HAL库 |

### 5.2 核心函数

| 函数 | 所属模块 | 功能 |
|------|----------|------|
| `App_EarLed_SetEffect()` | Ear_Led | 设置LED效果 |
| `App_EarMotor_SetMotion()` | Ear_Motor | 设置舵机目标角度和速度 |
| `App_Nose_GetState()` | Nose | 读取鼻子状态 |
| `App_Comm_Process()` | Comm | 串口协议解析 |
| `SC09_WritePos()` | SC09_Protocol | 发送舵机位置指令 |
| `SC09_ReadPos()` | SC09_Protocol | 读取舵机当前位置 |

---

## 6. 主程序流程

```
初始化
 ├─ HAL_Init()
 ├─ SystemClock_Config()
 ├─ MX_GPIO_Init()
 ├─ MX_DMA_Init()
 ├─ MX_TIM_Init()
 ├─ MX_USART1_UART_Init() (115200, ROS通信)
 ├─ MX_USART2_UART_Init() (1000000, SC09通信)
 ├─ BSP_EarLed_Init()
 ├─ BSP_EarMotor_Init()     // 初始化4个舵机到50%位置
 ├─ BSP_Nose_Init()
 └─ App初始化

主循环 (while(1))
 ├─ App_Comm_Process()          // ROS串口处理
 ├─ App_EarLed_Update()         // LED效果更新
 ├─ App_EarMotor_Process()      // 舵机状态上报(500ms周期)
 └─ App_Nose_Update()           // 鼻子检测
```

---

