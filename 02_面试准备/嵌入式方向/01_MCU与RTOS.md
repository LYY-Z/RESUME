# 嵌入式方向 · 01 · MCU 与 RTOS

> **覆盖简历条目**：AIRS 灵巧手/头部/灯光固件、VLAI STM32H7 底盘控制、RoboMaster 电控系统
> **难度**：⭐⭐⭐ 必须掌握，面试必考

---

## 目录

- [一、STM32 架构基础](#一stm32-架构基础)
- [二、GPIO / 中断 / 定时器](#二gpio--中断--定时器)
- [三、DMA —— 最重要的外设之一](#三dma最重要的外设之一)
- [四、PWM 驱动电机和灯带](#四pwm-驱动电机和灯带)
- [五、WS2812 灯带驱动原理](#五ws2812-灯带驱动原理)
- [六、FreeRTOS 操作系统](#六freertos-操作系统)
- [七、EZ_RTOS —— 自研轻量调度器](#七ez_rtos自研轻量调度器)
- [八、Bootloader 与 OTA 升级](#八bootloader-与-ota-升级)
- [九、看门狗与故障恢复](#九看门狗与故障恢复)
- [十、低功耗设计](#十低功耗设计)
- [十一、STM32H7 特性](#十一stm32h7-特性)
- [十二、层次化状态机（HSM）](#十二层次化状态机hsm)
- [十三、面试高频问答](#十三面试高频问答)

---

## 一、STM32 架构基础

### 1.1 为什么选 STM32？

STM32 是意法半导体（ST）基于 ARM Cortex-M 内核的微控制器系列，市场占有率极高，是嵌入式开发的事实标准之一。

```
Cortex-M 内核系列对比：
┌──────────┬──────────┬──────────────────────────────┐
│ 内核     │ 特点     │ 典型型号                      │
├──────────┼──────────┼──────────────────────────────┤
│ Cortex-M0│ 超低功耗 │ STM32F0                      │
│ Cortex-M3│ 性能均衡 │ STM32F103（你用的灵巧手主控） │
│ Cortex-M4│ 带FPU   │ STM32F407（你的RoboMaster）   │
│ Cortex-M7│ 高性能  │ STM32H7（你的VLAI底盘）       │
└──────────┴──────────┴──────────────────────────────┘
```

### 1.2 STM32 存储器结构（必须背）

```
STM32F103C8T6 存储器映射：

地址空间（4GB）：
0x0000_0000 ~ 0x1FFF_FFFF  代码区（Flash映射到此）
0x2000_0000 ~ 0x3FFF_FFFF  SRAM区
0x4000_0000 ~ 0x5FFF_FFFF  外设区（APB/AHB总线）
0xE000_0000 ~ 0xE00F_FFFF  内核外设（NVIC/SysTick等）

Flash（程序存储）：
  起始地址：0x0800_0000
  大小：64KB（C8T6）
  
SRAM（运行内存）：
  起始地址：0x2000_0000
  大小：20KB
```

**面试常问：程序在 STM32 上的运行流程？**

```
上电/复位 → 从 Flash 0x0800_0000 取复位向量
         → 跳转到 Reset_Handler
         → 执行 SystemInit()（配置时钟）
         → 将 .data 段从 Flash 复制到 SRAM
         → 将 .bss 段清零
         → 调用 main()
         → 进入 while(1) 超级循环
```

### 1.3 时钟系统（重要）

```c
// STM32F103 时钟树简化版：
HSI (8MHz内部RC振荡器)  ─┐
HSE (外部晶振，通常8MHz) ─┤→ PLL倍频 → 72MHz (最大系统时钟)
                          └→ SYSCLK → AHB(72MHz) → APB1(36MHz) → APB2(72MHz)

// 配置示例（HAL库）：
RCC_OscInitTypeDef RCC_OscInitStruct = {0};
RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
RCC_OscInitStruct.HSEState = RCC_HSE_ON;
RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;  // 8MHz × 9 = 72MHz
HAL_RCC_OscConfig(&RCC_OscInitStruct);
```

**面试常问：HSI 和 HSE 的区别？**
- HSI：内部 RC 振荡器，精度差（±1%），上电即可用，无需外部器件
- HSE：外部晶振，精度高（±50ppm），需要几毫秒稳定时间
- **实际项目中**：需要精准通信（CAN/UART）时必须用 HSE；省引脚场景可用 HSI

---

## 二、GPIO / 中断 / 定时器

### 2.1 GPIO 八种模式

```c
// GPIO 输出模式（你用于控制 LED、舵机使能等）
typedef enum {
  GPIO_MODE_INPUT           = 0x00,  // 输入：浮空/上拉/下拉
  GPIO_MODE_OUTPUT_PP       = 0x01,  // 输出推挽（最常用）
  GPIO_MODE_OUTPUT_OD       = 0x11,  // 输出开漏（I2C总线用）
  GPIO_MODE_AF_PP           = 0x02,  // 复用推挽（UART/SPI/CAN引脚）
  GPIO_MODE_AF_OD           = 0x12,  // 复用开漏（I2C复用）
  GPIO_MODE_ANALOG          = 0x03,  // 模拟（ADC输入）
  GPIO_MODE_IT_RISING       = 0x10110000U, // 外部中断，上升沿触发
  GPIO_MODE_IT_FALLING      = 0x10210000U, // 外部中断，下降沿触发
} GPIO_ModeTypeDef;

// 配置示例
GPIO_InitTypeDef GPIO_InitStruct = {0};
__HAL_RCC_GPIOA_CLK_ENABLE();          // 先开时钟！忘了这步是常见BUG
GPIO_InitStruct.Pin = GPIO_PIN_5;
GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
GPIO_InitStruct.Pull = GPIO_NOPULL;
GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);  // 输出高电平
```

### 2.2 中断系统（NVIC）

**中断是 MCU 最核心的机制**，理解它才能理解所有外设。

```
中断执行流程：

外设产生中断请求 → NVIC仲裁优先级 → 保存现场（压栈）
               → 跳转到中断向量表对应的ISR
               → 执行 ISR（中断服务例程）
               → 恢复现场（出栈）→ 继续主程序
               
保存的现场（自动压栈的8个寄存器）：
  xPSR, PC, LR, r12, r3, r2, r1, r0
```

```c
// 中断优先级配置（非常重要！）
// STM32 使用 4 位表示优先级，分为"抢占优先级"和"子优先级"
// 优先级分组（通常选 NVIC_PRIORITYGROUP_4，全部给抢占优先级）

HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
// 数字越小，优先级越高！
HAL_NVIC_SetPriority(CAN1_RX0_IRQn, 0, 0);  // CAN接收，最高优先级
HAL_NVIC_SetPriority(TIM3_IRQn, 1, 0);       // 定时器中断，次优先级
HAL_NVIC_SetPriority(USART1_IRQn, 2, 0);     // 串口，较低优先级
HAL_NVIC_EnableIRQ(CAN1_RX0_IRQn);

// 中断服务例程示例（CAN接收）
void CAN1_RX0_IRQHandler(void) {
    HAL_CAN_IRQHandler(&hcan1);  // 调用HAL库处理函数
}

// HAL库回调函数（在HAL_CAN_IRQHandler中被调用）
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan) {
    CAN_RxHeaderTypeDef rx_header;
    uint8_t rx_data[8];
    HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &rx_header, rx_data);
    // 处理接收到的数据...
}
```

**你在项目中的实际使用：**
- 灵巧手：CAN 接收中断（优先级最高），UART 接收中断（头部触控）
- RoboMaster：CAN 接收中断（电机反馈），UART DMA 空闲中断（遥控器）

### 2.3 定时器（Timer）

STM32 的定时器极其强大，用途广泛。

```
定时器类型：
- 基本定时器（TIM6/7）：仅计数，无输出，用于 DAC 触发
- 通用定时器（TIM2-5）：计数 + 输入捕获 + 输出比较 + PWM
- 高级定时器（TIM1/8）：通用功能 + 互补 PWM + 死区控制（用于电机驱动）

定时周期计算公式：
定时时间 = (PSC + 1) × (ARR + 1) / 定时器时钟频率

例：系统时钟 72MHz，PSC=71，ARR=999
定时时间 = (71+1) × (999+1) / 72,000,000 = 1ms
```

```c
// 基础定时器配置（1ms 中断）
TIM_HandleTypeDef htim3;
htim3.Instance = TIM3;
htim3.Init.Prescaler = 71;    // 72MHz / (71+1) = 1MHz
htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
htim3.Init.Period = 999;      // 1MHz / (999+1) = 1kHz = 1ms
htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
HAL_TIM_Base_Init(&htim3);
HAL_TIM_Base_Start_IT(&htim3);  // 启动并使能中断

// 定时器回调
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM3) {
        // 每 1ms 执行一次
        control_loop_1ms();  // 控制环调用
    }
}
```

---

## 三、DMA——最重要的外设之一

### 3.1 什么是 DMA？为什么用它？

DMA（Direct Memory Access，直接存储器访问）允许外设**不经过 CPU** 直接与内存交换数据。

```
没有 DMA 时（CPU 搬数据）：
CPU → 从外设寄存器读数据 → 写到内存 → 循环 N 次
问题：CPU 忙于搬砖，无法做其他事；大数据量时 CPU 占用率很高

有 DMA 时：
CPU 配置好 DMA 参数 → DMA 自动搬数据 → 完成后触发中断通知 CPU
好处：CPU 解放出来做控制运算；传输速度更快
```

### 3.2 DMA 传输模式

```
传输方向：
- 外设 → 内存（最常用，如 ADC/UART/SPI 接收）
- 内存 → 外设（如 DAC/UART/SPI 发送）
- 内存 → 内存（数据复制）

传输模式：
- 普通模式：传输完成后 DMA 停止
- 循环模式：传输完成后自动从头开始（ADC连续采样、UART持续接收）

传输宽度：Byte(8bit) / HalfWord(16bit) / Word(32bit)
```

### 3.3 UART + DMA 空闲中断（SBUS 解析的核心）

这是你在 VLAI 项目中用到的技术，面试必须能说清楚。

```
为什么 SBUS 用空闲中断而不是普通 UART 中断？

SBUS 帧长度固定 25 字节，但波特率 100000，普通 DMA 需要提前知道帧长度。
关键问题：帧与帧之间有一个短暂的总线空闲时间（>3.5个字符时间）
解决方案：UART 空闲中断 —— 总线空闲时触发中断，此时 DMA 必然接收了完整一帧！
```

```c
// UART + DMA + 空闲中断实现 SBUS 解析
#define SBUS_FRAME_LEN 25
uint8_t sbus_buf[SBUS_FRAME_LEN * 2];  // 双缓冲

// 初始化：启动 DMA 接收
HAL_UARTEx_ReceiveToIdle_DMA(&huart5, sbus_buf, SBUS_FRAME_LEN * 2);
__HAL_DMA_DISABLE_IT(&hdma_usart5_rx, DMA_IT_HT);  // 禁止半满中断

// 空闲中断回调（每收到一帧完整 SBUS 数据触发）
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size) {
    if (huart->Instance == UART5) {
        if (Size == SBUS_FRAME_LEN) {
            // 解析 SBUS 帧
            sbus_decode(sbus_buf, &rc_data);
        }
        // 重启 DMA 接收
        HAL_UARTEx_ReceiveToIdle_DMA(&huart5, sbus_buf, SBUS_FRAME_LEN * 2);
        __HAL_DMA_DISABLE_IT(&hdma_usart5_rx, DMA_IT_HT);
    }
}

// SBUS 解码函数（SBUS 协议：11bit 通道，位打包格式）
void sbus_decode(uint8_t *buf, RC_Data_t *rc) {
    // SBUS 字节1是 0x0F（起始字节），字节24是 0x00（结束字节）
    if (buf[0] != 0x0F || buf[24] != 0x00) return;
    
    // 通道1解析（11bit，跨字节）
    rc->ch[0] = ((buf[1] | buf[2] << 8) & 0x07FF);
    rc->ch[1] = ((buf[2] >> 3 | buf[3] << 5) & 0x07FF);
    // ... 以此类推，共16个通道
}
```

### 3.4 PWM + DMA 驱动 WS2812（你的 AIRS 项目）

```
WS2812 时序要求：
- 逻辑 "1"：高电平 0.8μs + 低电平 0.45μs
- 逻辑 "0"：高电平 0.4μs + 低电平 0.85μs
- Reset：低电平 > 50μs

实现原理：
用 PWM 模拟这个时序：定时器配置周期 = 1.25μs（800kHz）
发送逻辑"1"：TIM_Compare = 64%（高电平占比 64%）
发送逻辑"0"：TIM_Compare = 32%（高电平占比 32%）

DMA 作用：
把每个 bit 对应的 Compare 值写入数组，DMA 持续把这些值送给 TIM_CCR
这样不需要 CPU 干预，完整输出整条灯带数据
```

```c
// WS2812 驱动代码（关键部分）
#define LED_COUNT       30    // 灯带灯珠数量
#define BITS_PER_LED    24    // 每个灯珠 3字节 RGB = 24bit
#define PWM_HI          64   // 高电平：占空比64/100（根据定时器ARR调整）
#define PWM_LO          32   // 低电平：占空比32/100

// DMA 传输缓冲区：每个 bit 对应一个 PWM 比较值
uint16_t ws2812_buf[LED_COUNT * BITS_PER_LED + 2];  // +2 for reset

void ws2812_set_pixel(uint8_t idx, uint8_t r, uint8_t g, uint8_t b) {
    // WS2812 颜色顺序是 G-R-B（注意不是 RGB！）
    uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
    uint16_t *p = &ws2812_buf[idx * BITS_PER_LED];
    for (int i = 23; i >= 0; i--) {
        *p++ = (grb & (1 << i)) ? PWM_HI : PWM_LO;
    }
}

void ws2812_show(void) {
    // 末尾添加 reset 信号（低电平 > 50μs）
    ws2812_buf[LED_COUNT * BITS_PER_LED] = 0;
    ws2812_buf[LED_COUNT * BITS_PER_LED + 1] = 0;
    // DMA 发送，发完后自动停止 PWM（通过回调）
    HAL_TIM_PWM_Start_DMA(&htim1, TIM_CHANNEL_1, 
                           (uint32_t *)ws2812_buf, 
                           LED_COUNT * BITS_PER_LED + 2);
}

// DMA 传输完成回调：停止 PWM（否则会输出额外脉冲）
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM1) {
        HAL_TIM_PWM_Stop_DMA(&htim1, TIM_CHANNEL_1);
    }
}
```

**面试话术：**
> "WS2812 需要精准的时序，用 CPU 位操作来模拟会占用大量 CPU 资源，而且容易被中断打断导致时序异常。我的方案是用定时器 PWM + DMA：把每个 bit 对应的 PWM 比较值预先计算到数组里，然后 DMA 自动把这些值循环写入定时器 CCR 寄存器，整个传输过程 CPU 完全不参与，传完回调里停掉 PWM 就行了。"

---

## 四、PWM 驱动电机和灯带

### 4.1 PWM 基础

PWM（脉冲宽度调制）：通过改变方波的**占空比**来控制等效电压。

```
占空比 50%：等效 VCC × 50% 的电压
占空比 20%：等效 VCC × 20% 的电压

┌─┐   ┌─┐   ┌─┐   高电平
│ │   │ │   │ │
┘ └───┘ └───┘ └─  低电平
 ├──┤      占空比 = 高电平时间 / 总周期
```

### 4.2 舵机 PWM 控制

```
标准舵机 PWM 协议：
- 频率：50Hz（周期 20ms）
- 脉宽范围：0.5ms ~ 2.5ms
  - 0.5ms → 最小角度（通常 -90°）
  - 1.5ms → 中间位置（0°）
  - 2.5ms → 最大角度（+90°）
```

```c
// 舵机角度控制（你的灵巧手项目）
// 定时器配置：72MHz / (71+1) = 1MHz, ARR = 19999 → 50Hz
void servo_set_angle(TIM_HandleTypeDef *htim, uint32_t channel, float angle) {
    // angle 范围：-90.0 ~ +90.0
    // 脉宽计算：0.5ms + (angle + 90) / 180 * 2ms
    // 对应比较值（1MHz计数）：500 ~ 2500
    uint32_t compare = (uint32_t)(500 + (angle + 90.0f) / 180.0f * 2000);
    __HAL_TIM_SET_COMPARE(htim, channel, compare);
}

// 线性插值实现平滑运动（你的简历里提到的插值运动）
void servo_smooth_move(uint8_t servo_id, float target_angle, uint32_t duration_ms) {
    float start_angle = current_angles[servo_id];
    float delta = target_angle - start_angle;
    uint32_t steps = duration_ms;  // 每毫秒一步
    
    for (uint32_t i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float angle = start_angle + delta * t;  // 线性插值
        servo_set_angle(&htim3, channels[servo_id], angle);
        HAL_Delay(1);
    }
    current_angles[servo_id] = target_angle;
}
```

---

## 五、WS2812 灯带驱动原理

见上文 [DMA 驱动 WS2812](#34-pwm--dma-驱动-ws2812你的-airs-项目) 章节，这里补充关键概念。

**双通道并发驱动的实现（你简历中的亮点）：**

```c
// 使用两个 DMA 通道分别驱动两路灯带
// 通道1：TIM1_CH1 → DMA1_Stream5 → 左侧灯带
// 通道2：TIM1_CH2 → DMA1_Stream6 → 右侧灯带

// 同时启动两路 DMA（并发传输）
HAL_TIM_PWM_Start_DMA(&htim1, TIM_CHANNEL_1, (uint32_t*)buf_left, len);
HAL_TIM_PWM_Start_DMA(&htim1, TIM_CHANNEL_2, (uint32_t*)buf_right, len);
// 两路 DMA 并行工作，互不影响，刷新速率翻倍
```

---

## 六、FreeRTOS 操作系统

### 6.1 为什么需要 RTOS？

```
没有 RTOS 的超级循环：
while(1) {
    task_A();  // 如果A卡了，B就被延迟执行
    task_B();
    task_C();
}
问题：
- 无法保证实时性（A慢了B就晚了）
- 复杂任务依赖难以管理
- 没有优先级概念

有 FreeRTOS：
- 每个任务独立运行，有自己的栈
- 调度器根据优先级决定谁运行
- 高优先级任务可以抢占低优先级任务
- 提供同步原语：信号量、互斥锁、队列、事件标志组
```

### 6.2 FreeRTOS 核心概念

```
任务（Task）：
- 每个任务是一个函数，无限循环
- 有自己独立的栈（栈溢出是常见 BUG！）
- 四种状态：运行、就绪、阻塞、挂起

调度器：
- 抢占式调度：高优先级任务就绪时立即抢占
- 时间片轮转：同优先级任务按时间片轮流运行
- 调度频率：通常 1kHz（每 1ms 切换一次）

同步原语：
- 二值信号量：任务间同步（ISR 通知任务）
- 互斥锁（Mutex）：保护共享资源
- 队列（Queue）：任务间传递数据
- 事件标志组：多事件组合等待
```

```c
// FreeRTOS 任务创建示例（你的 RoboMaster 项目结构）
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

// 任务句柄
TaskHandle_t shoot_task_handle;
TaskHandle_t gimbal_task_handle;
TaskHandle_t chassis_task_handle;

// 队列：CAN 数据传递
QueueHandle_t can_rx_queue;

// 任务函数
void shoot_task(void *pvParameters) {
    // 发射机构控制，最高优先级（5）
    TickType_t last_wake_time = xTaskGetTickCount();
    while(1) {
        // 精确周期：每 1ms 执行一次
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(1));
        friction_wheel_control();
        trigger_control();
    }
}

void gimbal_task(void *pvParameters) {
    // 云台控制，次高优先级（4）
    TickType_t last_wake_time = xTaskGetTickCount();
    while(1) {
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(1));
        gimbal_control();
    }
}

void chassis_task(void *pvParameters) {
    // 底盘控制，优先级（3）
    TickType_t last_wake_time = xTaskGetTickCount();
    while(1) {
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(2));  // 2ms周期
        chassis_control();
    }
}

int main(void) {
    // ... 硬件初始化 ...
    can_rx_queue = xQueueCreate(10, sizeof(CAN_Message_t));
    
    xTaskCreate(shoot_task,   "SHOOT",   512, NULL, 5, &shoot_task_handle);
    xTaskCreate(gimbal_task,  "GIMBAL",  512, NULL, 4, &gimbal_task_handle);
    xTaskCreate(chassis_task, "CHASSIS", 512, NULL, 3, &chassis_task_handle);
    
    vTaskStartScheduler();  // 启动调度器，不会返回
}
```

### 6.3 你在 RoboMaster 遇到的任务调度冲突（面试亮点）

```
问题描述：
比赛中出现电机偶发不响应，调试发现是云台任务和发射任务同时高频访问
CAN 发送接口，导致 CAN 发送互斥锁争抢，某一路任务被饿死。

根本原因：
- 两个任务优先级相同（都是5），时间片轮转
- CAN 发送使用互斥锁保护，但锁被持有时间过长
- 产生了优先级反转（低优先级任务持锁 → 高优先级任务等待）

解决方案：
1. 重新分配优先级：发射 > 云台 > 底盘（按对实时性要求的高低）
2. 缩短 CAN 发送临界区（只保护发送操作本身，不保护数据准备）
3. 改用 FreeRTOS 互斥锁（自带优先级继承机制，避免优先级反转）

结果：消除了 100ms 控制卡顿，比赛中未再出现不响应
```

**面试话术：**
> "我在 RoboMaster 项目中遇到过优先级反转的问题。发射任务和云台任务都是高优先级，共享一个 CAN 发送互斥锁。有时底盘任务（低优先级）持有锁在发送，导致发射任务一直等锁，100ms 都没有发出去控制帧。解决方案是两步：第一，把三个任务的优先级错开，不能相同；第二，使用 FreeRTOS 的互斥锁而不是二值信号量，因为互斥锁有优先级继承机制，能临时提升持锁低优先级任务的优先级。"

### 6.4 FreeRTOS 常用 API（必背）

```c
// 任务管理
xTaskCreate(func, name, stack_depth, param, priority, handle);
vTaskDelete(handle);          // 删除任务（NULL = 删除自己）
vTaskDelay(ticks);            // 相对延迟（不精确）
vTaskDelayUntil(&last, ticks);// 绝对延迟（精确周期，用这个！）
uxTaskGetStackHighWaterMark(handle);  // 检查栈使用情况（防栈溢出）

// 队列
xQueueCreate(len, item_size);
xQueueSend(queue, &data, timeout);       // 任务中发送
xQueueSendFromISR(queue, &data, &woken); // ISR 中发送
xQueueReceive(queue, &data, timeout);    // 接收（timeout=portMAX_DELAY 永久等）

// 信号量
xSemaphoreCreateBinary();       // 二值信号量
xSemaphoreCreateMutex();        // 互斥锁（有优先级继承）
xSemaphoreTake(sem, timeout);   // 获取
xSemaphoreGive(sem);            // 释放
xSemaphoreGiveFromISR(sem, &woken); // ISR 中释放（通知任务）
```

### 6.5 FreeRTOS 内存管理

```
FreeRTOS 提供 5 种内存分配方案（heap_1 ~ heap_5）：

heap_1：只分配，不释放（最简单，适合任务不动态创建/删除的系统）
heap_2：允许释放，但会产生内存碎片
heap_3：包装 malloc/free（线程不安全！需要暂停调度器）
heap_4：合并相邻空闲块，减少碎片（最常用！）
heap_5：允许多个不连续内存区域

实际建议：
- 大多数嵌入式项目用 heap_4
- configTOTAL_HEAP_SIZE 设置堆大小
- 运行时用 xPortGetFreeHeapSize() 检查剩余堆
```

---

## 七、EZ_RTOS——自研轻量调度器

这是你 VLAI 项目中接触的自研调度器，面试时要能解释清楚。

### 7.1 EZ_RTOS 设计思路

```c
// EZ_RTOS 核心结构（基于你的代码）
#define MAX_TASKS 8

typedef void (*task_func_t)(void);

typedef enum {
    TASK_READY,
    TASK_DELAY,
} task_state_t;

typedef struct {
    task_func_t func;
    task_state_t state;
    uint32_t delay_ticks;    // 剩余等待 tick 数
    uint32_t period_ticks;   // 任务周期（0表示不周期执行）
} task_t;

static task_t task_table[MAX_TASKS];
static uint8_t task_count = 0;
```

```c
// 任务注册
void rtos_add_task(task_func_t func, uint32_t period_ms) {
    if (task_count >= MAX_TASKS) return;
    task_table[task_count].func = func;
    task_table[task_count].state = TASK_READY;
    task_table[task_count].delay_ticks = 0;
    task_table[task_count].period_ticks = period_ms;  // 1tick = 1ms
    task_count++;
}

// 主循环调度（在 SysTick 中断中调用 tick_update，在 main 中调用 rtos_start）
void rtos_tick_update(void) {  // 1ms 调用一次
    for (int i = 0; i < task_count; i++) {
        if (task_table[i].state == TASK_DELAY) {
            if (--task_table[i].delay_ticks == 0) {
                task_table[i].state = TASK_READY;
            }
        }
    }
}

void rtos_start(void) {  // 在 main 的 while(1) 中调用
    for (int i = 0; i < task_count; i++) {
        if (task_table[i].state == TASK_READY) {
            task_table[i].func();  // 执行任务
            if (task_table[i].period_ticks > 0) {
                task_table[i].state = TASK_DELAY;
                task_table[i].delay_ticks = task_table[i].period_ticks;
            }
        }
    }
}
```

### 7.2 EZ_RTOS vs FreeRTOS 对比（面试必问）

```
EZ_RTOS（轮询式调度）：
优点：
  - 代码极简，几十行
  - 无栈切换开销，无上下文切换
  - 不需要配置，直接用
  - 确定性好，执行顺序固定

缺点：
  - 无抢占：一个任务卡住，后面全卡
  - 无优先级：紧急任务不能插队
  - 任务不能阻塞（没有 vTaskDelay 这类东西）
  - 定时精度受任务执行时间影响

FreeRTOS（抢占式调度）：
优点：
  - 抢占式，高优先级任务可立即响应
  - 任务可以阻塞等待（等信号量/队列/时间）
  - 定时精度高（vTaskDelayUntil 精确到 tick）

缺点：
  - 需要为每个任务分配栈空间
  - 上下文切换有开销（通常 ~1-2μs）
  - 调试更复杂（任务状态、死锁）

选择原则：
- 任务少（<5个）、执行时间短（<100μs）、无需阻塞 → EZ_RTOS
- 任务多、有 I/O 阻塞、需要精确实时性 → FreeRTOS
```

---

## 八、Bootloader 与 OTA 升级

### 8.1 什么是 Bootloader？

```
正常程序运行：
上电 → 从 0x0800_0000 取向量表 → 跳转执行 Application

有 Bootloader：
上电 → 从 0x0800_0000 取向量表 → 执行 Bootloader
                                  ├── 检测升级标志
                                  │   ├── 有升级请求 → 接收新固件 → 写入 Flash → 清除标志 → 复位
                                  │   └── 无升级请求 → 跳转到 App（0x0800_8000 等）
                                  └── ...
```

### 8.2 Flash 分区规划

```
STM32F103C8T6 Flash 64KB 分区示例：

地址范围              大小    用途
0x0800_0000 ~ 0x0800_3FFF  16KB   Bootloader
0x0800_4000 ~ 0x0800_4FFF  4KB    配置区（存升级标志、参数）
0x0800_5000 ~ 0x0800_FFFF  44KB   Application

注意：STM32F103 Flash 页大小 1KB，擦除单位是页，写入单位是 2 字节
```

### 8.3 YMODEM 协议（你的 OTA 方案）

```
YMODEM 是在 XMODEM 基础上改进的文件传输协议，特点：
- 支持文件名和文件大小传输
- 1024字节数据包（XMODEM 是 128字节）
- CRC16 校验
- 支持批量文件传输

帧格式：
| SOH/STX | 块序号 | 块序号取反 | 数据（128/1024字节） | CRC高 | CRC低 |

控制字符：
SOH = 0x01（128字节数据包头）
STX = 0x02（1024字节数据包头）
EOT = 0x04（传输结束）
ACK = 0x06（确认）
NAK = 0x15（否认/请求重传）
CAN = 0x18（取消传输）
```

```c
// Bootloader 跳转到 Application 的关键代码
typedef void (*App_Reset_Handler_t)(void);

void jump_to_app(uint32_t app_addr) {
    // 1. 检查栈指针是否有效（App 的第一个字是栈顶指针）
    if (((*(__IO uint32_t*)app_addr) & 0x2FFE0000) == 0x20000000) {
        // 2. 关中断，停止 SysTick
        __disable_irq();
        SysTick->CTRL = 0;
        
        // 3. 清除所有中断挂起标志
        for (int i = 0; i < 8; i++) {
            NVIC->ICER[i] = 0xFFFFFFFF;  // 禁用所有中断
            NVIC->ICPR[i] = 0xFFFFFFFF;  // 清除所有挂起
        }
        
        // 4. 设置主堆栈指针（App 向量表第一个字）
        __set_MSP(*(__IO uint32_t*)app_addr);
        
        // 5. 获取 App 复位向量（向量表第二个字）
        App_Reset_Handler_t app_reset = (App_Reset_Handler_t)(*(__IO uint32_t*)(app_addr + 4));
        
        // 6. 跳转！
        app_reset();
    }
}

// App 中需要重定位中断向量表
// 在 App 的 main 开头（SystemInit 之后）加：
SCB->VTOR = APP_FLASH_ADDR;  // 告诉内核中断向量表在哪
```

**面试话术（你的 YMODEM OTA 简历条目）：**
> "传统方式更新 STM32 固件需要把机器拆开，用 ST-Link 连电脑烧录。我设计了一个 OTA 升级方案：底层是基于 YMODEM 协议的 Bootloader，占用 Flash 低 16KB；应用固件在高地址区。上位机（ROS 节点）可以通过发布一个 ROS topic 消息触发升级流程，Bootloader 检测到升级标志后通过 UART 接收 YMODEM 数据包，边接收边写入 Flash，写完后做 CRC 校验，通过了才跳转到新固件。这样在机器人工作现场可以不拆机直接更新固件，极大提升了调试效率。"

---

## 九、看门狗与故障恢复

### 9.1 看门狗原理

```
看门狗（Watchdog）：一个独立运行的定时器
如果在超时时间内没有"喂狗"（复位计数器），就触发复位或中断

为什么需要它？
- 程序跑飞（PC指针异常）
- 死循环（任务卡死）
- 栈溢出导致异常
这些情况下看门狗会自动复位系统，比永远卡死好

STM32 有两种看门狗：
IWDG（独立看门狗）：
  - 由专用 40kHz RC 振荡器驱动，与系统时钟无关
  - 即使主晶振失效也能工作
  - 一旦启动无法关闭
  - 通常作为最后防线

WWDG（窗口看门狗）：
  - 由系统时钟驱动
  - 喂狗必须在一个时间"窗口"内（太早太晚都会复位）
  - 可以检测程序执行时间异常（太快也是问题）
  - 更精细的监控
```

```c
// IWDG 配置（超时 500ms）
IWDG_HandleTypeDef hiwdg;
hiwdg.Instance = IWDG;
hiwdg.Init.Prescaler = IWDG_PRESCALER_64;   // 40kHz/64 = 625Hz
hiwdg.Init.Reload = 312;                     // 312/625Hz ≈ 500ms
HAL_IWDG_Init(&hiwdg);

// 在主循环中喂狗（500ms 内必须调用一次）
HAL_IWDG_Refresh(&hiwdg);
```

### 9.2 三级故障恢复机制（你的 RoboMaster 简历亮点）

```
你在 RoboMaster 中设计的三级故障恢复：

Level 1 - 软复位（最轻）：
  触发条件：CAN 通信超时 > 100ms（电机没有反馈）
  操作：重新初始化 CAN 外设，重发使能命令
  影响：当前控制周期中断，约 10ms 恢复

Level 2 - 模块重初始化（中等）：
  触发条件：连续 3 次 Level 1 失败
  操作：停止相关 FreeRTOS 任务 → 完整重初始化该模块 → 重启任务
  影响：该模块停止约 100ms

Level 3 - 急停（最重）：
  触发条件：Level 2 也失败，或检测到严重异常（如 IMU 数据全零）
  操作：所有电机发送零速指令，整车停止运动，发出蜂鸣报警
  影响：机器人停止，等待人工介入
  
为什么这样设计？
- 比赛中不能因为一个模块故障就直接宕机
- 先尝试最小代价修复，失败再升级处理
- 急停总比失控好，失控会伤人
```

---

## 十、低功耗设计

### 10.1 STM32 低功耗模式

```
模式          主频        待机电流    唤醒时间    说明
Sleep         正常运行    ~5mA        立即        CPU停止，外设继续
Stop          停止        ~10μA       ~5μs        大部分外设停止，RAM保留
Standby       待机        ~2μA        ~50μs       几乎全停，RAM可选保留
Shutdown      关断        <1μA        冷启动      全停，RAM不保留
```

```c
// Stop 模式示例（等待 EXTI 外部中断唤醒）
void enter_stop_mode(void) {
    // 配置唤醒源（外部引脚中断）
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    HAL_NVIC_SetPriority(EXTI0_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
    
    // 进入 Stop 模式
    HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
    // 执行到这里说明被唤醒了
    
    // 唤醒后需要重新配置时钟（Stop 模式会切回 HSI）
    SystemClock_Config();
}
```

---

## 十一、STM32H7 特性

这是你 VLAI 底盘项目用的芯片，面试时可以展示对高端 MCU 的了解。

```
STM32H7 vs F4 主要区别：

特性              STM32F407    STM32H7xx
最高主频          168MHz       480MHz（H743）
内核              Cortex-M4    Cortex-M7
FPU               单精度       双精度
指令缓存/数据缓存  无           有（16KB/16KB）
Flash             1MB          2MB
SRAM              192KB        1MB
CAN               CAN 2.0      FDCAN（CAN FD）
特殊总线           AHB/APB      AXI/AHB5（带QoS）
```

```
FDCAN vs 经典 CAN：

经典 CAN（CAN 2.0）：
- 最高 1Mbps（实际常用 500kbps/1Mbps）
- 数据帧最多 8 字节
- 帧效率约 70%（大量位填充和帧头开销）

FDCAN（CAN with Flexible Data Rate）：
- 仲裁段：最高 1Mbps（与经典 CAN 兼容）
- 数据段：最高 8Mbps！（快速数据传输）
- 数据帧最多 64 字节
- 帧效率更高

你项目中的意义：
4台电机 + 1上位机 = 5个节点，1Mbps 下数据量刚好够用
如果用 CAN FD，还有带宽余量支持更多节点或更高频率控制
```

---

## 十二、层次化状态机（HSM）

这是你 AIRS 项目中用来管理灵巧手动作序列的技术，面试时是加分项。

### 12.1 为什么用 HSM？

```
普通状态机问题：
假设有 10 个状态，每个状态都需要处理"紧急停止"事件
→ 需要在 10 个状态里各写一遍"紧急停止"处理代码
→ 代码冗余，维护噩梦

HSM（层次化状态机）解决方案：
把"紧急停止"处理放在父状态里，所有子状态自动继承
子状态只写自己特有的行为

类比：
普通状态机 = 公司里每个员工都要自己处理所有事
HSM = 公司有层级，公共事务在部门层处理，员工只处理自己的活
```

### 12.2 HSM 简单实现

```c
// 灵巧手动作状态机（简化版）
typedef enum {
    // 父状态
    STATE_OPERATIONAL,      // 正常工作（父状态）
    
    // 子状态（属于 STATE_OPERATIONAL）
    STATE_IDLE,             // 空闲
    STATE_MOVING,           // 运动中
    STATE_HOLDING,          // 保持位置
    
    // 特殊状态
    STATE_EMERGENCY_STOP,   // 急停（所有状态都能转入）
    STATE_FAULT,            // 故障
} hand_state_t;

typedef enum {
    EVENT_MOVE_CMD,         // 收到移动指令
    EVENT_REACH_TARGET,     // 到达目标位置
    EVENT_HOLD_CMD,         // 收到保持指令
    EVENT_EMERGENCY,        // 急停信号
    EVENT_FAULT_CLEAR,      // 故障清除
} hand_event_t;

typedef struct {
    hand_state_t current_state;
    float target_angles[8];
    float current_angles[8];
} hand_hsm_t;

// 状态转换表
void hand_hsm_process(hand_hsm_t *hsm, hand_event_t event) {
    // 无论当前在哪个子状态，急停事件都处理
    if (event == EVENT_EMERGENCY) {
        hsm->current_state = STATE_EMERGENCY_STOP;
        stop_all_servos();  // 公共操作
        return;
    }
    
    // 子状态特有处理
    switch (hsm->current_state) {
        case STATE_IDLE:
            if (event == EVENT_MOVE_CMD) {
                hsm->current_state = STATE_MOVING;
                start_interpolation(hsm->target_angles);
            }
            break;
        case STATE_MOVING:
            if (event == EVENT_REACH_TARGET) {
                hsm->current_state = STATE_IDLE;
            } else if (event == EVENT_HOLD_CMD) {
                // 打断当前运动，切换到保持
                hsm->current_state = STATE_HOLDING;
                stop_interpolation();
                hold_current_position();
            }
            break;
        // ...
    }
}
```

---

## 十三、面试高频问答

---

**Q1：STM32 的中断优先级分组是什么？你项目中怎么配置的？**

A：STM32 使用 NVIC（嵌套向量中断控制器），优先级分为抢占优先级和子优先级，通过 `HAL_NVIC_SetPriorityGrouping()` 配置分组。我通常选 `NVIC_PRIORITYGROUP_4`，4位全给抢占优先级，数字越小优先级越高。在 RoboMaster 中，CAN 接收中断优先级设为 0（最高），这样电机反馈数据不会被其他中断打断；串口 DMA 空闲中断设为 2，蜂鸣器定时器设为 3。

---

**Q2：DMA 和普通 CPU 搬运数据有什么区别？什么时候用 DMA？**

A：普通搬运需要 CPU 执行每一次读写，大量数据时 CPU 被占满。DMA 是专用硬件，可以直接在内存和外设之间传数据，不占 CPU。一般超过几十字节的传输就值得用 DMA，比如 ADC 多通道采样、UART 收发大块数据、SPI 屏幕刷新等。我在 WS2812 灯带驱动里用了 PWM+DMA，把每个 bit 对应的 PWM 比较值存在数组里，DMA 自动按节拍送给定时器 CCR，整个灯带数据不需要 CPU 参与，帧率能稳定在 60fps 以上。

---

**Q3：FreeRTOS 中 vTaskDelay 和 vTaskDelayUntil 的区别？**

A：两者都是让任务等待一段时间，但语义不同：
- `vTaskDelay(100)` 是"从现在开始等 100ms"，如果任务执行本身花了 10ms，那实际周期是 110ms
- `vTaskDelayUntil(&last, 100)` 是"在 last 时刻之后 100ms 处继续"，会把任务执行时间算进去，周期精确等于 100ms

控制算法必须用 `vTaskDelayUntil`，否则控制周期会漂移，影响 PID 计算结果。

---

**Q4：如果 FreeRTOS 任务栈溢出了会发生什么？怎么检测？**

A：栈溢出会覆盖临近的内存（通常是其他任务的栈或全局变量），导致不可预测的奇怪行为，很难调试。FreeRTOS 提供两种检测方法：
1. `configCHECK_FOR_STACK_OVERFLOW = 1`：在任务切换时检查栈顶是否被覆盖（栈顶标记法），但不是100%可靠
2. `configCHECK_FOR_STACK_OVERFLOW = 2`：检查栈底是否有特定 Pattern 被覆盖（更可靠）

检测到溢出时会调用 `vApplicationStackOverflowHook()`，我在里面加了蜂鸣报警和记录出问题的任务名。

平时用 `uxTaskGetStackHighWaterMark()` 查任务栈使用高水位线，如果返回很小的数就要扩大栈。

---

**Q5：Bootloader 跳转到应用程序的关键步骤是什么？**

A：主要四步：
1. **关中断**：避免在切换过程中被打断
2. **设置主栈指针（MSP）**：读 App 向量表第一个字（栈顶地址），写入 MSP 寄存器
3. **重定位中断向量表**：设置 `SCB->VTOR` 指向 App 的 Flash 地址，否则中断还找 Bootloader 的处理函数
4. **跳转**：读 App 向量表第二个字（复位处理函数地址），转换成函数指针调用

一个容易踩的坑是忘记关 SysTick，SysTick 在 Bootloader 里跑着，跳到 App 后 SysTick 中断还会触发，但 VTOR 还没改就调用 App 的向量表，可能崩溃。所以跳转前要把 SysTick 的 CTRL 寄存器清零。

---

**Q6：FDCAN 和 CAN 2.0 的区别是什么？**

A：CAN 2.0 最大 1Mbps，数据段最多 8 字节；FDCAN（CAN with Flexible Data Rate）仲裁段仍然最大 1Mbps（保持向后兼容），但数据段可以提速到最高 8Mbps，且数据段最多 64 字节。在我的 VLAI 项目里，控制 4 台电机需要频繁发送位置/速度指令，FDCAN 让我可以在一帧里发完所有 4 台电机的指令（传统 CAN 需要 4 帧），减少了总线占用率，控制延迟也更低。

---

**Q7：WS2812 灯带为什么颜色是 GRB 顺序而不是 RGB？**

A：这是 WS2812 芯片内部的设计选择，物理上从第 23 bit 到第 0 bit 依次是 G7-G0-R7-R0-B7-B0。历史原因是最早的 WS2811 是独立芯片，设计时 G 在前。WS2812 集成了控制芯片后沿用了这个顺序。实际开发时只要记住发数据时按 GRB 顺序组包就行，不要想当然用 RGB 顺序，否则颜色全错，这是新手常见 Bug。

---

**Q8：EZ_RTOS 和 FreeRTOS 选哪个？你们为什么在 VLAI 项目里选 EZ_RTOS？**

A：VLAI 的二轮底盘控制系统任务非常简单——只有三个任务：遥控器解析、底盘控制、里程计更新，且都是周期性执行，执行时间都很短（<100μs），无需任务间阻塞等待。在这种场景下，EZ_RTOS 更合适：代码量极小（<100行），没有任何动态内存分配，Flash 和 RAM 占用几乎为零，系统行为完全可预期。如果用 FreeRTOS，要配置堆大小、给每个任务分配栈，反而增加了复杂性。当然如果以后要加网络、文件系统、复杂任务依赖，肯定得换 FreeRTOS。

---

**Q9：STM32 中如何实现线程安全？（裸机开发，没有 RTOS）**

A：裸机下共享资源的保护主要靠关中断：
```c
// 方法1：关全局中断（最简单，但影响实时性）
__disable_irq();
// 访问共享变量
shared_var = new_value;
__enable_irq();

// 方法2：关特定中断（推荐）
HAL_NVIC_DisableIRQ(CAN1_RX0_IRQn);
// 操作与 CAN 中断共享的变量
HAL_NVIC_EnableIRQ(CAN1_RX0_IRQn);

// 方法3：原子操作（对于单个变量）
// ARM Cortex-M 有 LDREX/STREX 指令，实现原子读改写
```
关中断时间要尽量短，只包裹真正需要保护的代码。

---

**Q10：你在项目中遇到过最难调试的 Bug 是什么？**

（这是行为面试题，要有具体例子）

A：我在 RoboMaster 项目里遇到过一个很诡异的 Bug：发射机构偶尔会出现连发两发的情况，概率大约 5%，重现困难。最开始以为是机械问题，排查了很久。后来通过 USB 串口调试协议把触发器电机的目标位置实时打出来，发现触发器有时候走了两个完整周期而不是一个。顺着追下去发现是 FreeRTOS 队列溢出：发射任务和遥控器任务共享一个命令队列，遥控器任务在很短时间内（玩家快速触发）送了两个发射命令进队列，发射任务一个个消费，就连发了两次。解决方案是把队列改为长度为 1 的二值语义（新命令覆盖旧命令），确保发射动作完成前不会积压。

---

## 推荐学习资源

| 资料 | 类型 | 重点章节 |
|---|---|---|
| 野火《STM32 库开发实战》 | 书籍/B站 | DMA、定时器、中断 |
| 正点原子《FreeRTOS 开发手册》 | PDF | 任务、信号量、队列 |
| FreeRTOS 官方 Mastering FreeRTOS | 英文PDF免费 | 全部，尤其内存管理 |
| 《ARM Cortex-M3与M4权威指南》 | 书籍 | 中断、MPU、低功耗 |
| B站"keysking的STM32教程" | 视频 | 全套，讲解清晰 |
| B站"STM32入门100步" | 视频 | 适合完全新手 |
