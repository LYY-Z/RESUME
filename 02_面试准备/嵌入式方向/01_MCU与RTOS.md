# 嵌入式方向 · 01 · MCU 与 RTOS

> **覆盖简历条目**：AIRS 灵巧手/头部/灯光固件、VLAI STM32H7 底盘控制、RoboMaster 电控系统
> **难度**：⭐⭐⭐ 必须掌握，面试必考

---

## 目录

- [目录](#目录)
- [一、STM32 与 ARM Cortex-M 架构基础](#一stm32与armcortexm架构基础)
- [二、GPIO / 中断 / 定时器](#二gpio中断定时器)
- [三、DMA——最重要的外设之一](#三dma最重要的外设之一)
- [四、PWM 驱动电机和灯带](#四pwm驱动电机和灯带)
- [五、WS2812 灯带驱动原理](#五ws2812灯带驱动原理)
- [六、ADC 与传感器采集](#六adc与传感器采集)
- [七、SPI 总线深度](#七spi总线深度)
- [八、I2C 总线深度](#八i2c总线深度)
- [九、UART 深度：串口协议设计](#九uart深度串口协议设计)
- [十、FreeRTOS 操作系统](#十freertos操作系统)
- [十一、EZ_RTOS——自研轻量调度器](#十一ezrtos自研轻量调度器)
- [十二、层次化状态机（HSM）](#十二层次化状态机hsm)
- [十三、Bootloader 与 OTA 升级](#十三bootloader与ota升级)
- [十四、看门狗与故障恢复](#十四看门狗与故障恢复)
- [十五、低功耗设计](#十五低功耗设计)
- [十六、STM32H7 特性](#十六stm32h7特性)
- [十七、嵌入式调试工具与技术](#十七嵌入式调试工具与技术)
- [十八、面试高频问答（综合）](#十八面试高频问答综合)
- [附录、推荐学习资源](#附录推荐学习资源)

---

## 一、STM32 与 ARM Cortex-M 架构基础

### 为什么选 STM32？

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

### STM32 存储器结构（必须背）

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

### 时钟系统（重要）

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

### ARM Cortex-M 架构深度

#### Cortex-M4 特权与非特权模式

```
Cortex-M4 两种处理器模式：
1. 线程模式（Thread Mode）：正常程序执行（用户代码）
2. 处理器模式（Handler Mode）：中断/异常处理

两种访问级别：
1. 特权级（Privileged）：可访问所有寄存器和内存
2. 非特权级（Unprivileged）：不能访问系统控制寄存器

运行关系：
- 复位后：线程模式 + 特权级
- 发生中断：切换到处理器模式（自动特权级）
- FreeRTOS：任务运行在线程模式 + 非特权级（MPU保护）
           ISR 运行在处理器模式 + 特权级

切换方式：
- 写 CONTROL 寄存器 bit0（只能从特权级写）
  CONTROL[0] = 0 → 特权级
  CONTROL[0] = 1 → 非特权级（SVC 返回）
```

#### MPU（内存保护单元）

```c
// MPU：防止任务越界访问（嵌入式安全的重要机制）

// 配置一个 MPU 区域（保护 Flash 代码区不被写入）
MPU_Region_InitTypeDef MPU_Init;
MPU_Init.Enable        = MPU_REGION_ENABLE;
MPU_Init.Number        = MPU_REGION_NUMBER0;
MPU_Init.BaseAddress   = 0x08000000;   // Flash 起始地址
MPU_Init.Size          = MPU_REGION_SIZE_512KB;
MPU_Init.AccessPermission = MPU_REGION_PRIV_RO_URO;  // 特权/用户只读
MPU_Init.DisableExec   = MPU_INSTRUCTION_ACCESS_ENABLE;  // 允许取指
MPU_Init.IsBufferable  = MPU_ACCESS_NOT_BUFFERABLE;
MPU_Init.IsCacheable   = MPU_ACCESS_CACHEABLE;
HAL_MPU_ConfigRegion(&MPU_Init);
HAL_MPU_Enable(MPU_HFNMI_PRIVDEF_NONE);

// 越界访问 → MemManage Fault 异常 → 可以在中断里记录错误并复位
void MemManage_Handler(void) {
    // 读取 CFSR 寄存器确定故障类型
    uint32_t cfsr = SCB->CFSR;
    // 记录错误日志，安全复位
    system_log_fault(cfsr);
    NVIC_SystemReset();
}
```

#### 低功耗模式

```c
// STM32 低功耗模式（以 STM32F407 为例）
// 功耗对比：运行 ≈ 168mA > 睡眠 ≈ 50mA > 停止 ≈ 1mA > 待机 ≈ 1μA

// 睡眠模式（Sleep Mode）：CPU 停止，外设继续，任意中断唤醒
void enter_sleep(void) {
    __WFI();  // Wait For Interrupt：CPU 停止，中断触发后恢复
}

// 停止模式（Stop Mode）：大部分外设停止，只有 HSI RC 和 HSE
// 适合：传感器数据采集间隙（低功耗等待）
void enter_stop(void) {
    // 关闭不需要的外设
    __HAL_RCC_GPIOA_CLK_DISABLE();
    HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
    // 唤醒后重新初始化时钟
    SystemClock_Config();  // PLL 在停止模式下会停，需要重配
}

// 智能园艺项目（Hi3861）：
// 传感器采样 → 上传数据 → 进入轻度睡眠等待下次采样
// 功耗优化：从连续运行 100mW → 平均 15mW（传感器间隔 30 秒）
```

### ARM 体系架构补充（家族对比 / 寄存器 / 启动汇编 / 异常与 NVIC）

> 这一节帮助你建立硬件底层认知，无论使用哪款 STM32 或其他 ARM MCU，底层原理都一样。

#### ARM Cortex-M 系列完整对比

```
ARM Cortex-M 家族（按档次从低到高）：

Cortex-M0/M0+：
  指令集：ARMv6-M（约 56 条指令）
  特性：超低功耗，代码密度高，无 FPU，无 MPU
  典型芯片：STM32F0, LPC824, nRF51
  适用：简单传感器节点、超低功耗 IoT 设备

Cortex-M3：
  指令集：ARMv7-M（丰富，包含硬件除法、位操作）
  特性：无 FPU，有 MPU（可选），有硬件除法器（UDIV/SDIV）
  典型芯片：STM32F1（AIRS灵巧手相关模块用过），LPC1768
  适用：中等复杂度控制，不需要浮点运算

Cortex-M4：
  指令集：ARMv7E-M（扩展 DSP 指令）
  特性：单精度 FPU（选配），DSP SIMD 指令，有 MPU
  典型芯片：STM32F4, STM32F3, K64F
  适用：电机控制、音频处理、图形处理

Cortex-M7：
  指令集：ARMv7E-M（+双发射超标量）
  特性：双精度 FPU，I-Cache/D-Cache，TCM，最高主频 600MHz+
  典型芯片：STM32H723（AIRS 灵巧手主控），STM32H743, RT1060
  适用：高性能实时控制、机器人、工业自动化

Cortex-M33（ARMv8-M）：
  特性：TrustZone 安全扩展，比 M4 性能更好
  典型芯片：STM32U5, nRF9160
  适用：IoT 安全设备
```

#### ARM 处理器工作模式与寄存器

```
Cortex-M 工作模式（两种状态）：

线程模式（Thread Mode）：
  正常程序执行（main函数、RTOS任务）
  可以是特权模式（Privileged）或非特权模式（Unprivileged）

处理器模式（Handler Mode）：
  异常/中断处理时进入
  始终是特权模式
  使用 MSP（Main Stack Pointer）

两个栈指针：
  MSP（Main Stack Pointer）：主栈，Handler Mode 使用，复位后默认
  PSP（Process Stack Pointer）：进程栈，RTOS 任务使用
  
  FreeRTOS 使用方式：
  - 任务运行时用 PSP（每个任务有独立的进程栈）
  - 中断（SysTick, PendSV 等）用 MSP（共用主栈）

核心寄存器（Cortex-M 通用）：
  R0-R12：通用寄存器
  R13（SP）：栈指针（实际是 MSP 或 PSP 的别名）
  R14（LR）：链接寄存器（保存函数返回地址）
  R15（PC）：程序计数器（下一条要执行的指令地址）
  xPSR：程序状态寄存器（包含 APSR/IPSR/EPSR）
    APSR: 条件标志（N/Z/C/V/Q）
    IPSR: 当前中断号
    EPSR: 执行状态（Thumb 位始终为 1）

特殊寄存器：
  PRIMASK：中断总开关（=1 禁止所有可屏蔽中断）
  BASEPRI：基础优先级（只允许比此优先级更高的中断）
  FAULTMASK：故障屏蔽（=1 禁止所有中断包括HardFault）
  CONTROL：控制栈指针和特权模式切换
```

#### ARM 汇编基础（读懂启动代码）

```asm
; startup_stm32h723xx.s 关键代码解析（ARM汇编）

; 向量表（Vector Table）
; Flash 起始地址 0x08000000
; 第一个字（Word）= 初始栈顶地址（MSP初始值）
; 第二个字 = Reset_Handler 函数地址

.section .isr_vector,"a",%progbits
.word  _estack             ; 初始 SP = _estack（链接脚本定义的栈顶）
.word  Reset_Handler       ; 复位向量，上电后跳这里
.word  NMI_Handler         ; 不可屏蔽中断
.word  HardFault_Handler   ; 硬错误（访问非法地址、除零等）
.word  MemManage_Handler   ; 内存管理错误（MPU违规）
.word  BusFault_Handler    ; 总线错误
.word  UsageFault_Handler  ; 使用错误（未定义指令等）
; ... 后面是所有外设中断向量 ...

; Reset_Handler：上电/复位后第一个执行的 C 函数
Reset_Handler:
  ldr   r0, =_estack        ; 加载栈顶地址
  msr   msp, r0             ; 设置主栈指针（虽然硬件会自动设，这里再确认）
  
  ; 1. 复制 .data 段（已初始化全局变量从 Flash 到 SRAM）
  ldr   r0, =_sdata         ; SRAM 中 data 段起始
  ldr   r1, =_edata         ; SRAM 中 data 段结束
  ldr   r2, =_sidata        ; Flash 中 data 段初始值存放位置
  movs  r3, #0
LoopCopyDataInit:
  ldr   r4, [r2, r3]        ; 从 Flash 读取
  str   r4, [r0, r3]        ; 写入 SRAM
  adds  r3, r3, #4          ; 偏移+4（按字操作）
  adds  r4, r0, r3
  cmp   r4, r1
  bcc   LoopCopyDataInit    ; 直到复制完
  
  ; 2. 清零 .bss 段（未初始化全局变量）
  ldr   r2, =_sbss          ; bss 起始
  ldr   r4, =_ebss          ; bss 结束
  movs  r3, #0
LoopFillZerobss:
  str   r3, [r2]
  adds  r2, r2, #4
  cmp   r2, r4
  bcc   LoopFillZerobss
  
  ; 3. 调用 C 库初始化（全局构造函数等，C++ 需要）
  bl    __libc_init_array
  
  ; 4. 调用 main()
  bl    main
  
  ; main 不应该返回，若返回则死循环
  bx    lr                  ; 实际应改为 b .（死循环）
```

#### ARM 异常与中断处理机制

```
Cortex-M 异常处理完整流程（硬件自动完成）：

当中断发生时（硬件行为，无需软件处理）：
1. 完成当前指令（或放弃正在执行的 Load-Multiple 等）
2. 将以下 8 个寄存器压栈（自动）：
   xPSR, PC（返回地址）, LR（调用者的LR）, R12, R3, R2, R1, R0
3. 加载中断向量：PC = 向量表[中断号 × 4]
4. 更新 LR = EXC_RETURN（特殊返回值）

执行 ISR（软件行为）：
  ISR 函数可以用普通 C 函数编写（不需要 naked）
  进入时还有 R4-R11、FPU 寄存器需要软件额外保存（FreeRTOS 做这个）

退出 ISR（硬件行为）：
  执行 BX LR（其中 LR = EXC_RETURN）
  硬件自动弹出之前压栈的 8 个寄存器
  恢复之前的上下文，继续运行

EXC_RETURN 特殊值（最高28位全1，低4位有含义）：
  0xFFFFFFF9：返回线程模式，使用 MSP
  0xFFFFFFFD：返回线程模式，使用 PSP（FreeRTOS 任务返回时用这个）
  0xFFFFFFF1：返回 Handler 模式（中断嵌套）

NVIC 优先级配置（STM32 用4位，16级）：
  较小的数值 = 较高的优先级
  抢占优先级（Preempt Priority）：高抢占优先级的中断可以打断低的
  子优先级（Sub Priority）：同抢占优先级时，谁先处理

STM32 优先级分组（HAL_NVIC_SetPriorityGrouping）：
  NVIC_PRIORITYGROUP_4：4位全用于抢占（16级抢占，无子优先级）← 推荐
  NVIC_PRIORITYGROUP_3：3位抢占+1位子优先级
  ... 等等

FreeRTOS 对优先级的要求：
  configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5
  ≥5 的优先级才能调用 FreeRTOS API（如 xSemaphoreGiveFromISR）
  <5 的优先级（0-4）中断不能调用 FreeRTOS API，但响应最快
```

---

## 二、GPIO / 中断 / 定时器

### GPIO 八种模式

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

### 中断系统（NVIC）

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

### 定时器（Timer）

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

### 什么是 DMA？为什么用它？

DMA（Direct Memory Access，直接存储器访问）允许外设**不经过 CPU** 直接与内存交换数据。

```
没有 DMA 时（CPU 搬数据）：
CPU → 从外设寄存器读数据 → 写到内存 → 循环 N 次
问题：CPU 忙于搬砖，无法做其他事；大数据量时 CPU 占用率很高

有 DMA 时：
CPU 配置好 DMA 参数 → DMA 自动搬数据 → 完成后触发中断通知 CPU
好处：CPU 解放出来做控制运算；传输速度更快
```

### DMA 传输模式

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

### UART + DMA 空闲中断（SBUS 解析的核心）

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

### PWM + DMA 驱动 WS2812（你的 AIRS 项目）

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

### PWM 基础

PWM（脉冲宽度调制）：通过改变方波的**占空比**来控制等效电压。

```
占空比 50%：等效 VCC × 50% 的电压
占空比 20%：等效 VCC × 20% 的电压

┌─┐   ┌─┐   ┌─┐   高电平
│ │   │ │   │ │
┘ └───┘ └───┘ └─  低电平
 ├──┤      占空比 = 高电平时间 / 总周期
```

### 舵机 PWM 控制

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

见上文 [PWM + DMA 驱动 WS2812](#pwm-dma-驱动-ws2812你的-airs-项目) 章节，这里补充关键概念。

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

## 六、ADC 与传感器采集

### ADC 工作原理

```
ADC（Analog-to-Digital Converter）：将模拟电压转换为数字值

STM32H723 ADC 规格：
  ADC1/2：16位精度（分辨率 2^16 = 65536 级）
  ADC3：12位精度（兼容旧代码）
  采样率：最高 3.6MSPS（每秒 360 万次采样）
  参考电压：VREF+ = 3.3V

量化公式：
  数字值 = (Vin / VREF+) × (2^N - 1)
  例：Vin=1.65V，VREF+=3.3V，N=12位
  数字值 = (1.65 / 3.3) × 4095 = 2047

反向换算（数字值→电压）：
  Vin = (数字值 / 4095) × VREF+
```

### ADC 连续采样 + DMA（AIRS 项目用于手指压力传感）

```c
/* ADC + DMA 连续采样（圆形缓冲模式）*/

#define ADC_CHANNEL_NUM   6    // 6个压力传感器通道
#define ADC_SAMPLES_PER_CH 16  // 每通道采 16 次取平均，减少噪声

// DMA 缓冲区（ADC_CHANNEL_NUM × ADC_SAMPLES_PER_CH = 96 个采样）
static uint16_t adc_dma_buf[ADC_CHANNEL_NUM * ADC_SAMPLES_PER_CH];

void adc_dma_init(void) {
    // ADC 配置
    hadc1.Init.Resolution           = ADC_RESOLUTION_16B;
    hadc1.Init.ContinuousConvMode   = ENABLE;   // 连续转换
    hadc1.Init.ScanConvMode         = ENABLE;   // 扫描模式（多通道）
    hadc1.Init.EOCSelection         = ADC_EOC_SEQ_CONV;  // 序列结束标志
    hadc1.Init.DMAContinuousRequests = ENABLE;  // DMA 循环请求
    
    // 启动 ADC DMA（循环模式，持续填充缓冲区）
    HAL_ADC_Start_DMA(&hadc1, (uint32_t*)adc_dma_buf, 
                       ADC_CHANNEL_NUM * ADC_SAMPLES_PER_CH);
}

// 获取某通道的平均值（对 16 次采样求平均）
uint16_t adc_get_average(uint8_t channel) {
    if (channel >= ADC_CHANNEL_NUM) return 0;
    
    uint32_t sum = 0;
    for (int i = 0; i < ADC_SAMPLES_PER_CH; i++) {
        sum += adc_dma_buf[channel + i * ADC_CHANNEL_NUM];
        // 注意：多通道扫描时，DMA 缓冲布局是交叉的
        // [CH0_S0, CH1_S0, ..., CH5_S0, CH0_S1, CH1_S1, ...]
    }
    return (uint16_t)(sum / ADC_SAMPLES_PER_CH);
}

// 转换为压力值（mN，毫牛）
float adc_to_pressure(uint16_t adc_val) {
    // 传感器特性：0~3.3V 对应 0~500g（压力传感器数据手册）
    float voltage = (float)adc_val / 65535.0f * 3.3f;
    return voltage * (500.0f / 3.3f) * 9.8f;  // 克 → 毫牛（×9.8）
}
```

---

## 七、SPI 总线深度

### SPI 工作原理

```
SPI（Serial Peripheral Interface）四线同步串行总线：

引脚：
  SCK（Clock）：主机提供时钟，决定通信速率
  MOSI（Master Out Slave In）：主机发→从机收
  MISO（Master In Slave Out）：从机发→主机收
  CS/NSS（Chip Select）：片选，低电平有效（选中某个从机）

时序模式（CPOL + CPHA，共4种）：
  CPOL（Clock Polarity）：时钟空闲电平（0=低，1=高）
  CPHA（Clock Phase）：采样边沿（0=第一个边沿，1=第二个边沿）

  模式0（CPOL=0, CPHA=0）：最常用，空闲低电平，上升沿采样
  模式1（CPOL=0, CPHA=1）：空闲低电平，下降沿采样
  模式2（CPOL=1, CPHA=0）：空闲高电平，下降沿采样
  模式3（CPOL=1, CPHA=1）：空闲高电平，上升沿采样

SPI 特点：
  全双工（MOSI 和 MISO 同时传输）
  速率高（STM32 最高 80MHz）
  不需要地址（CS 选中目标设备）
  适合：Flash 存储器、ADC 芯片、以太网控制器、大量数据传输

STM32H723 SPI 示例（读取 Flash W25Q64）：
  uint8_t tx = 0x9F;  // Read ID 命令
  uint8_t rx[3];
  HAL_GPIO_WritePin(CS_PORT, CS_PIN, GPIO_PIN_RESET);  // 拉低 CS
  HAL_SPI_Transmit(&hspi1, &tx, 1, 100);  // 发送命令
  HAL_SPI_Receive(&hspi1, rx, 3, 100);    // 接收3字节 ID
  HAL_GPIO_WritePin(CS_PORT, CS_PIN, GPIO_PIN_SET);    // 拉高 CS
  // rx[0]=0xEF（制造商ID，Winbond）, rx[1]=0x40, rx[2]=0x17
```

### SPI DMA 高速传输

```c
/* SPI + DMA 全双工同时发送+接收 */

uint8_t tx_buf[256];  // 发送缓冲
uint8_t rx_buf[256];  // 接收缓冲

// 全双工 DMA（同时发送 tx_buf，接收到 rx_buf）
HAL_GPIO_WritePin(CS_PORT, CS_PIN, GPIO_PIN_RESET);
HAL_SPI_TransmitReceive_DMA(&hspi1, tx_buf, rx_buf, 256);
// DMA 完成后回调：HAL_SPI_TxRxCpltCallback
// 在回调中拉高 CS

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi) {
    if (hspi == &hspi1) {
        HAL_GPIO_WritePin(CS_PORT, CS_PIN, GPIO_PIN_SET);
        // 处理接收到的数据
        process_spi_data(rx_buf, 256);
    }
}
```

---

## 八、I2C 总线深度

### I2C 协议详解

```
I2C（Inter-Integrated Circuit）两线串行总线：

引脚（仅两根线！）：
  SDA（Serial Data）：数据线（双向，漏极开路）
  SCL（Serial Clock）：时钟线（主机驱动）

上拉电阻：SDA 和 SCL 都需要接上拉电阻（通常 4.7kΩ）
  漏极开路：设备可以拉低，但释放时靠上拉电阻拉高
  多个设备可以同时连接（共享总线），地址区分

I2C 地址：7位（128个地址）或 10 位
  7位地址：0x00~0x7F（0x00和0x7F保留）
  MPU6050 地址：0x68（AD0=低）或 0x69（AD0=高）

I2C 帧格式：
  START → 7位地址 → R/W位 → ACK → 数据字节 → ACK → ... → STOP

  START：SDA 在 SCL 高时下降（这是特殊时序）
  STOP：SDA 在 SCL 高时上升
  ACK：接收方拉低 SDA 一个时钟（表示收到）
  NACK：接收方不拉低（通信出错或结束读取时）

I2C 速率：
  标准模式（Sm）：100 kbps
  快速模式（Fm）：400 kbps（AIRS项目MPU6050用这个）
  快速模式+（Fm+）：1 Mbps
  高速模式（Hs）：3.4 Mbps

STM32 I2C 常见问题：
  总线挂起（Bus Stuck）：通信中途断电，SDA 被拉低
  解决：手动切换 SCL 为 GPIO 模式，发送 9 个时钟脉冲
  HAL 解决：HAL_I2C_Init 失败后调用 HAL_I2C_DeInit 再 Init
```

### MPU6050 完整驱动实现

```c
/* MPU6050 六轴 IMU 驱动（I2C）*/

#define MPU6050_ADDR  0x68 << 1  // STM32 HAL I2C 地址需要左移1位

// MPU6050 寄存器定义
#define REG_PWR_MGMT_1   0x6B  // 电源管理
#define REG_SMPLRT_DIV   0x19  // 采样率分频
#define REG_CONFIG       0x1A  // 配置（低通滤波器）
#define REG_GYRO_CONFIG  0x1B  // 陀螺仪配置
#define REG_ACCEL_CONFIG 0x1C  // 加速度计配置
#define REG_ACCEL_XOUT_H 0x3B  // 加速度 X 高字节

// 初始化函数
HAL_StatusTypeDef MPU6050_Init(void) {
    uint8_t reg;
    
    // 唤醒（清除 SLEEP 位）
    reg = 0x00;
    HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, REG_PWR_MGMT_1, 1, &reg, 1, 100);
    
    // 采样率 = 陀螺仪输出率 / (1 + SMPLRT_DIV)
    // 陀螺仪输出 1kHz（低通滤波开启时），设 SMPLRT_DIV=0 → 1kHz 采样
    reg = 0;
    HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, REG_SMPLRT_DIV, 1, &reg, 1, 100);
    
    // 低通滤波器：DLPF_CFG=3 → 陀螺仪 42Hz 带宽，延迟 4.8ms
    reg = 0x03;
    HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, REG_CONFIG, 1, &reg, 1, 100);
    
    // 陀螺仪量程：FS_SEL=1 → ±500°/s（值 ÷ 65.5 = °/s）
    reg = 0x08;
    HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, REG_GYRO_CONFIG, 1, &reg, 1, 100);
    
    // 加速度计量程：AFS_SEL=1 → ±4g（值 ÷ 8192 = g）
    reg = 0x08;
    HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, REG_ACCEL_CONFIG, 1, &reg, 1, 100);
    
    return HAL_OK;
}

// 读取所有传感器数据（连续读14字节）
typedef struct {
    float ax, ay, az;  // 加速度（g）
    float gx, gy, gz;  // 角速度（°/s）
    float temp;        // 温度（°C）
} MPU6050_Data_t;

void MPU6050_ReadAll(MPU6050_Data_t *data) {
    uint8_t raw[14];
    // 从 REG_ACCEL_XOUT_H 开始连续读 14 字节（6 acc + 2 temp + 6 gyro）
    HAL_I2C_Mem_Read(&hi2c1, MPU6050_ADDR, REG_ACCEL_XOUT_H, 1, raw, 14, 100);
    
    // 合并高低字节（大端格式，高字节在前）
    int16_t raw_ax = (int16_t)(raw[0]  << 8 | raw[1]);
    int16_t raw_ay = (int16_t)(raw[2]  << 8 | raw[3]);
    int16_t raw_az = (int16_t)(raw[4]  << 8 | raw[5]);
    int16_t raw_temp = (int16_t)(raw[6] << 8 | raw[7]);
    int16_t raw_gx = (int16_t)(raw[8]  << 8 | raw[9]);
    int16_t raw_gy = (int16_t)(raw[10] << 8 | raw[11]);
    int16_t raw_gz = (int16_t)(raw[12] << 8 | raw[13]);
    
    // 转换为物理量
    data->ax = raw_ax / 8192.0f;    // ±4g：LSB/g = 8192
    data->ay = raw_ay / 8192.0f;
    data->az = raw_az / 8192.0f;
    data->gx = raw_gx / 65.5f;     // ±500°/s：LSB/(°/s) = 65.5
    data->gy = raw_gy / 65.5f;
    data->gz = raw_gz / 65.5f;
    data->temp = raw_temp / 340.0f + 36.53f;  // 数据手册公式
}
```

---

## 九、UART 深度：串口协议设计

### UART 参数配置

```
UART 配置参数（"8N1"含义）：

波特率（Baud Rate）：每秒传输的位数
  115200 bps = 每秒 115200 位
  一帧（8N1）= 1起始位 + 8数据位 + 1停止位 = 10位
  115200 bps 下：每秒 11520 字节

数据位（Data Bits）：7 或 8（通常用 8）
奇偶校验（Parity）：None/Even/Odd（通常 None）
停止位（Stop Bits）：1 或 2（通常 1）

配置字符串示例："115200-8-N-1"（波特率-数据位-校验-停止位）

RS-232 vs UART vs RS-485：
  UART：纯串行协议（逻辑），不规定电平
  RS-232：±12V，单端，点对点，最长 15m（调试常用，DB9接口）
  RS-485：差分±7V，多点（32个设备），最长 1200m，半双工
  TTL UART：0V/3.3V，MCU 内部就是 TTL UART

SC09 使用的是 TTL UART（1 Mbps，半双工）
STM32 与 PC 通信（调试）通常：TTL UART → USB-TTL转接器 → PC USB
```

### UART DMA 接收不定长数据

```c
/* 实际项目中的难题：不知道要收多少字节！

方案1：设置超时（简单但低效）
  等固定时间（如 5ms），时间到就认为一帧收完
  问题：波特率越低，等待时间越长

方案2：空闲中断（IDLE Interrupt）+ DMA（最常用！）
  UART 空闲中断（IDLE）：当总线空闲（上一帧结束）时触发中断
  配合 DMA 循环接收：DMA 先接收到最大缓冲区
  空闲中断触发时：计算 DMA 已接收的字节数
*/

#define RX_BUF_SIZE 256
uint8_t rx_dma_buf[RX_BUF_SIZE];
uint8_t rx_process_buf[RX_BUF_SIZE];
uint16_t rx_len = 0;

void uart_dma_init(void) {
    // 启动 DMA 接收（循环模式，永续接收）
    HAL_UART_Receive_DMA(&huart1, rx_dma_buf, RX_BUF_SIZE);
    // 使能 IDLE 中断
    __HAL_UART_ENABLE_IT(&huart1, UART_IT_IDLE);
}

// 在 USART1_IRQHandler 中调用
void UART_IDLE_Callback(UART_HandleTypeDef *huart) {
    if (__HAL_UART_GET_FLAG(huart, UART_FLAG_IDLE)) {
        __HAL_UART_CLEAR_IDLEFLAG(huart);  // 清除标志
        
        // 计算已接收字节数
        // DMA 计数器从 RX_BUF_SIZE 倒数，当前剩余 = __HAL_DMA_GET_COUNTER
        rx_len = RX_BUF_SIZE - __HAL_DMA_GET_COUNTER(huart->hdmarx);
        
        if (rx_len > 0) {
            // 将 DMA 缓冲区数据拷贝到处理缓冲区
            memcpy(rx_process_buf, rx_dma_buf, rx_len);
            // 通知任务处理
            BaseType_t xHigherPriorityTaskWoken = pdFALSE;
            xSemaphoreGiveFromISR(uart_rx_sem, &xHigherPriorityTaskWoken);
            portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
            
            // 重置 DMA（重新接收）
            HAL_UART_DMAStop(huart);
            HAL_UART_Receive_DMA(huart, rx_dma_buf, RX_BUF_SIZE);
        }
    }
}
```

---

## 十、FreeRTOS 操作系统

### 为什么需要 RTOS？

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

### FreeRTOS 核心概念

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

### 你在 RoboMaster 遇到的任务调度冲突（面试亮点）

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

### FreeRTOS 常用 API（必背）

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

### FreeRTOS 内存管理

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

### FreeRTOS 高级特性

#### 任务通知（Task Notification）

```c
// 任务通知：比信号量快 45%，因为直接操作任务 TCB，不需要额外对象
// 限制：一个任务只有一个通知值（binary 模式）

// 发送通知（可以从 ISR 调用）
// 方式1：直接设置（类 binary semaphore）
xTaskNotifyGive(target_task_handle);  // 计数 +1

// 方式2：带值通知（类 mailbox）
xTaskNotify(target_task_handle, sensor_value, eSetValueWithOverwrite);

// 接收通知（任务里等待）
uint32_t notified_value;
xTaskNotifyWait(0, ULONG_MAX, &notified_value, pdMS_TO_TICKS(100));

// 实际应用：ISR 通知传感器数据任务
void SPI_RxCpltCallback(SPI_HandleTypeDef *hspi) {
    BaseType_t higher_prio_woken;
    vTaskNotifyGiveFromISR(sensor_task_handle, &higher_prio_woken);
    portYIELD_FROM_ISR(higher_prio_woken);  // 可能唤醒更高优先级任务
}
```

#### 流缓冲区（Stream Buffer）

```c
// FreeRTOS Stream Buffer：单生产者单消费者，专为字节流设计
// 优势：比队列快（无复制开销），直接在缓冲区操作

StreamBufferHandle_t xStreamBuffer;
xStreamBuffer = xStreamBufferCreate(1024, 1);  // 1024B 缓冲，触发阈值 1B

// ISR 中写入（DMA 接收完成）
size_t sent = xStreamBufferSendFromISR(xStreamBuffer, dma_buf, rx_len, 
                                        &higher_prio_woken);
portYIELD_FROM_ISR(higher_prio_woken);

// 任务中读取（阻塞等待数据）
uint8_t parse_buf[256];
size_t recv = xStreamBufferReceive(xStreamBuffer, parse_buf, 256,
                                    pdMS_TO_TICKS(10));  // 等待 10ms
```

---

## 十一、EZ_RTOS——自研轻量调度器

这是你 VLAI 项目中接触的自研调度器，面试时要能解释清楚。

### EZ_RTOS 设计思路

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

### EZ_RTOS vs FreeRTOS 对比（面试必问）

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

## 十二、层次化状态机（HSM）

这是你 AIRS 项目中用来管理灵巧手动作序列的技术，面试时是加分项。

### 为什么用 HSM？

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

### HSM 简单实现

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

## 十三、Bootloader 与 OTA 升级

### 什么是 Bootloader？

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

### Flash 分区规划

```
STM32F103C8T6 Flash 64KB 分区示例：

地址范围              大小    用途
0x0800_0000 ~ 0x0800_3FFF  16KB   Bootloader
0x0800_4000 ~ 0x0800_4FFF  4KB    配置区（存升级标志、参数）
0x0800_5000 ~ 0x0800_FFFF  44KB   Application

注意：STM32F103 Flash 页大小 1KB，擦除单位是页，写入单位是 2 字节
```

### YMODEM 协议（你的 OTA 方案）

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

## 十四、看门狗与故障恢复

### 看门狗原理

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

### 三级故障恢复机制（你的 RoboMaster 简历亮点）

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

## 十五、低功耗设计

### STM32 低功耗模式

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

## 十六、STM32H7 特性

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

## 十七、嵌入式调试工具与技术

### JTAG/SWD 调试接口

```
JTAG（Joint Test Action Group）：
  4~5 根线：TCK, TMS, TDI, TDO, TRST（可选）
  标准调试接口，支持边界扫描（测试板级连接）
  20Pin 或 14Pin JTAG 连接器

SWD（Serial Wire Debug）：
  2 根线：SWDIO（数据）, SWDCLK（时钟）
  ARM 专有，比 JTAG 少线，功能相当
  STM32 默认使用 SWD，节省引脚
  ST-Link 使用 SWD 协议

调试器（Debugger）：
  ST-Link V2：STM32 官方调试器，约50元
  J-Link：Segger 出品，速度快，支持多目标，约500元+
  DAP-Link：开源，兼容性好
  OpenOCD：开源调试软件（连接硬件调试器和GDB）

调试流程：
  PC: GDB → OpenOCD/ST-Link → SWD → STM32 Flash/RAM
  
  在线单步调试：
  arm-none-eabi-gdb build/output.elf
  (gdb) target remote :3333  # 连接 OpenOCD
  (gdb) monitor reset halt   # 复位停在起点
  (gdb) break main           # 在 main 设断点
  (gdb) continue             # 运行到断点
  (gdb) next                 # 单步（不进入函数）
  (gdb) step                 # 单步（进入函数）
  (gdb) print variable_name  # 查看变量
  (gdb) info registers       # 查看寄存器
```

### 逻辑分析仪使用

```
逻辑分析仪（Logic Analyzer）：
  捕获多路数字信号的时序，可以解码 UART/SPI/I2C/CAN

常用型号：
  Saleae Logic 2（专业，昂贵）
  Kingst LA1010（国产，便宜，支持 Saleae 软件）

使用场景：
  1. 验证 SPI 时序是否正确（CS低电平有效，SCK相位等）
  2. 捕获 CAN 帧内容（can_decoder 插件）
  3. 测量中断响应时间（GPIO 触发测量）

测量中断响应时间（DWT 方法）：
  // DWT（Data Watchpoint and Trace）是 Cortex-M 内置的周期计数器
  DWT->CYCCNT = 0;  // 清零
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;  // 启用
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;  // 启动计数
  
  // 在中断前：
  uint32_t t_start = DWT->CYCCNT;
  // 触发中断（如设置标志让GPIO拉高）
  // 在中断服务程序入口：
  uint32_t t_isr = DWT->CYCCNT;
  uint32_t latency_cycles = t_isr - t_start;
  float latency_us = (float)latency_cycles / SystemCoreClock * 1e6f;
```

### RTT（Real-Time Transfer）日志输出

```
RTT（Segger Real-Time Transfer）：
  通过调试器（J-Link）在不影响实时性的情况下输出日志
  比 UART 快得多，不需要额外硬件引脚
  STM32 + J-Link 项目推荐使用

UART 日志 vs RTT 日志：
  UART 115200 bps：输出 100 字节需要 ~8.7ms，影响实时性！
  RTT：通过 JLink 读取 RAM 中的环形缓冲区，不阻塞 CPU

添加 RTT：
  1. 下载 Segger RTT 源码（SEGGER_RTT.c/h）
  2. 添加到工程
  3. 替换 printf：
     #include "SEGGER_RTT.h"
     SEGGER_RTT_printf(0, "ADC value: %d\n", adc_val);
  4. 在 J-Link RTT Viewer 软件中查看输出

printf 重定向到 RTT（修改 syscalls.c）：
  int _write(int fd, char *ptr, int len) {
      SEGGER_RTT_Write(0, ptr, len);
      return len;
  }
  之后就可以用 printf 了，输出到 RTT
```

---

## 十八、面试高频问答（综合）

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

### 面试高频追问

---

**Q：FreeRTOS 任务栈大小怎么确定？**

A：
方法1：运行时检测（推荐开发阶段）
```c
// FreeRTOS 用栈染色检测使用量
// configCHECK_FOR_STACK_OVERFLOW = 2（在 FreeRTOSConfig.h 中）
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    // 发生栈溢出时进入这里（用于日志和复位）
    HAL_UART_Transmit(&huart1, (uint8_t*)pcTaskName, strlen(pcTaskName), 100);
    NVIC_SystemReset();
}

// 查看任务栈使用高水位
UBaseType_t high_water = uxTaskGetStackHighWaterMark(my_task);
// 返回值：剩余最小栈（word 为单位），越小越危险，< 50 word 考虑增大
```

方法2：经验值（不推荐）
- 简单任务（不调用库函数）：128 word（512B）
- 调用 printf/sprintf：256 word+（printf 本身栈消耗大）
- 调用 FatFS 或 lwIP：512-1024 word

---

**Q：中断里能调用 HAL_Delay() 吗？**

A：
不能。原因：
1. `HAL_Delay()` 依赖 SysTick 中断递增 `uwTick`
2. 如果在中断（优先级 ≥ SysTick 中断优先级）里调用，会死锁：等待 uwTick 增加，但 SysTick 中断被屏蔽

正确做法：
- 硬件延时：`DWT` 计数器（独立于中断的 CPU 周期计数）
```c
void DWT_Delay_us(uint32_t us) {
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000);
    while (DWT->CYCCNT - start < ticks);
}
```
- 更好：在中断里只置标志，在任务/主循环里做延时操作

### 补充问答

**Q：FreeRTOS 中，任务可以直接调用 delay() 吗？**

```
不推荐！应该用 vTaskDelay 或 vTaskDelayUntil

普通 delay（HAL_Delay）：
  使用 SysTick 实现的忙等待（死循环等待计数）
  阻塞期间 CPU 100% 利用率在等待
  其他任务无法运行（阻塞了调度器）！

vTaskDelay(pdMS_TO_TICKS(100))：
  任务主动让出CPU，进入 Blocked 状态
  调度器切换到其他就绪任务
  100ms 后，任务重新加入就绪队列，等待 CPU

vTaskDelayUntil（精确周期）：
  // 精确周期任务（即使任务执行时间有波动也能保持周期）
  TickType_t xLastWakeTime = xTaskGetTickCount();
  while (1) {
      // 任务执行（时间不定）
      do_work();
      // 等待到下一个 10ms 时刻（自动补偿执行时间）
      vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(10));
  }
```

**Q：如何检测和防止栈溢出？**

```
方法1：FreeRTOS 内置栈检测
  在 FreeRTOSConfig.h 中：
  #define configCHECK_FOR_STACK_OVERFLOW  2  // 模式2：完整检测
  
  实现回调：
  void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
      // 发生栈溢出时调用，可以在这里打断点
      for(;;);  // 死循环，等待调试
  }

方法2：uxTaskGetStackHighWaterMark（运行时监控）
  // 定期检查剩余栈空间
  UBaseType_t remaining = uxTaskGetStackHighWaterMark(NULL);
  // 如果 remaining < 50（words），说明快溢出了

方法3：栈染色（Stack Painting）
  FreeRTOS 创建任务时用 0xA5 填充栈内存
  溢出时，被覆盖的 0xA5 会消失（在调试器中查看栈末尾）

防止栈溢出：
  增大任务栈大小（浮点运算任务需要更大栈，因为FPU需要保存16个额外寄存器）
  避免在任务中定义大数组（改用全局或堆分配）
  递归深度限制
```

**Q：什么是临界区？如何在FreeRTOS中使用？**

```
临界区（Critical Section）：
  不能被打断的代码段（要么全部执行，要么不执行）
  在多任务/中断环境中保护共享数据

方法1：关闭全部中断（最暴力，延迟最小，最短临界区用）
  taskENTER_CRITICAL();     // 关中断（但不能太久）
  shared_data = value;      // 操作共享数据（几个时钟周期）
  taskEXIT_CRITICAL();      // 开中断

方法2：Mutex（允许中断，但任务间互斥）
  xSemaphoreTake(mutex, portMAX_DELAY);
  shared_data = value;
  xSemaphoreGive(mutex);

选择原则：
  操作极短（读写一个变量）：taskENTER_CRITICAL
  操作可能阻塞（等IO）：用Mutex，不能关中断
  中断和任务共享：用 taskENTER_CRITICAL（因为Mutex不能在中断中用）

在中断中保护共享变量（正确做法）：
  // 中断中：关中断已经隐含了（进入中断时 CPU 不切换任务）
  // 但是可能有更高优先级中断打断！
  // 使用 taskENTER_CRITICAL_FROM_ISR / taskEXIT_CRITICAL_FROM_ISR
  UBaseType_t uxSavedInterruptStatus = taskENTER_CRITICAL_FROM_ISR();
  g_shared_flag = 1;
  taskEXIT_CRITICAL_FROM_ISR(uxSavedInterruptStatus);
```

---

## 附录、推荐学习资源

| 资料 | 类型 | 重点章节 |
|---|---|---|
| 野火《STM32 库开发实战》 | 书籍/B站 | DMA、定时器、中断 |
| 正点原子《FreeRTOS 开发手册》 | PDF | 任务、信号量、队列 |
| FreeRTOS 官方 Mastering FreeRTOS | 英文PDF免费 | 全部，尤其内存管理 |
| 《ARM Cortex-M3与M4权威指南》 | 书籍 | 中断、MPU、低功耗 |
| B站"keysking的STM32教程" | 视频 | 全套，讲解清晰 |
| B站"STM32入门100步" | 视频 | 适合完全新手 |

---

## 二十二、CMSIS-RTOSv2 与协作式调度（新版简历新增）

> 📌 **新版简历**：VLAI 底盘使用 SysTick 协作式调度器（8 任务/3ms），智能园艺使用 CMSIS-RTOSv2（采集/通信/控制三任务架构）。

### CMSIS-RTOSv2 是什么

CMSIS-RTOSv2 是 ARM 制定的**RTOS API 标准**，不绑定具体 RTOS。FreeRTOS、RTX、LiteOS-M 只要实现了 CMSIS-RTOSv2 接口，应用代码就可以无缝迁移。

```c
#include "cmsis_os2.h"

// CMSIS-RTOSv2 通用 API（底层 RTOS 可以是 FreeRTOS/LiteOS-M/RTX）
osThreadNew(TaskFunc, NULL, NULL);        // 创建任务（等价于 xTaskCreate）
osMutexAcquire(mutex_id, osWaitForever);  // 获取互斥锁
osEventFlagsSet(evt_id, FLAG_READY);      // 设置事件标志
osDelay(1000);                             // 延时（等价于 vTaskDelay）
```

**和直接调用 FreeRTOS API 的区别**：
- 直接调 `xTaskCreate` → 绑死 FreeRTOS，换 RTOS 要改代码
- 调 `osThreadNew` → 任何支持 CMSIS-RTOSv2 的 RTOS 都能跑

本项目智能园艺中，Hi3861 运行 OpenHarmony LiteOS-M，但应用代码使用的是 CMSIS-RTOSv2 API——这意味着同样的采集/通信/控制三任务代码可以直接在 FreeRTOS 上编译运行。

### 协作式调度 vs 抢占式调度

| | 协作式（本项目 VLAI） | 抢占式（FreeRTOS） |
|------|----------|---------|
| 切换时机 | 任务主动 yield/返回 | 高优先级就绪立即抢占 |
| 实时性 | 差（一个任务卡住全卡） | 好 |
| 实现复杂度 | 极低（~200 行 C） | 高（完整 RTOS 内核） |
| RAM 占用 | < 1KB | 5~20KB |
| 适用场景 | 任务固定周期、可靠 | 事件驱动、异步 |

### 协作式调度器最小实现

```c
// 基于 SysTick 的协作式调度器（~100 行）
#define MAX_TASKS 8

typedef struct {
    void (*func)(void);   // 任务函数
    uint32_t period_ms;   // 周期
    uint32_t last_run;    // 上次运行时间
} Task_t;

Task_t tasks[MAX_TASKS];
uint8_t task_count = 0;

void Scheduler_Init(void) {
    SysTick_Config(SystemCoreClock / 1000);  // 1ms tick
}

void Scheduler_Run(void) {
    uint32_t now = HAL_GetTick();
    for (int i = 0; i < task_count; i++) {
        if (now - tasks[i].last_run >= tasks[i].period_ms) {
            tasks[i].func();                    // 任务自己返回/yield
            tasks[i].last_run = now;
        }
    }
    __WFI();  // 无任务时休眠
}
```

---

## 二十三、四模式状态机设计（新版简历新增）

> 📌 **新版简历 VLAI 底盘使用四模式状态机**（保护/遥控/键盘/自主），比旧版三模式多了键盘调试模式。

### 四模式状态转移图

```
      上电
       ↓
   [保护模式] ←────────────────────┐
       │ RC信号正常                │ 通信中断
       ↓                          │
   [遥控模式] ──→ 拨到自主档 ──→ [自主模式]
       │          ← 人工接管 ←──     │
       │                          │
       └──→ [键盘模式] ←── 上位机指令 ──┘
              (调试用)
```

### 键盘模式的工程价值

面试官常问"为什么要加键盘模式？"——真机调试时遥控器不一定在手边（被借走、电池没电），但上位机键盘永远可用。键盘模式接收 ASCII 指令（w/a/s/d/空格），映射为速度指令后与自主模式共用同一套速度闭环。通信中断后自动切保护模式，安全性等价于遥控模式。

### 状态机伪代码

```c
void StateMachine_Update(void) {
    bool rc_ok = (now - last_rc_tick < 200);
    bool cmd_ok = (now - last_cmd_tick < 500);
    
    if (!rc_ok && !cmd_ok) { mode = MODE_SAFE; return; }  // 通信全断→停车
    
    switch (mode) {
    case MODE_SAFE:   if (rc_ok) mode = MODE_RC; break;
    case MODE_RC:     if (!rc_ok) mode = MODE_SAFE; break;
    case MODE_AUTO:   if (!cmd_ok) mode = MODE_SAFE; break;
    case MODE_KEYBOARD: if (!cmd_ok) mode = MODE_SAFE; break;
    }
}
```

---

## 二十四、BMI088 IMU + CMSIS-DSP 卡尔曼滤波（新版简历新增）

> 📌 **新版简历 VLAI 底盘使用 SPI DMA 驱动 BMI088，基于 CMSIS-DSP 实现 2 阶卡尔曼滤波融合车身姿态**。

### BMI088 特性

BMI088 是 Bosch 高性能六轴 IMU，加速度计和陀螺仪是芯片内两个独立 Die：

| 参数 | 加速度计 | 陀螺仪 |
|------|---------|--------|
| 量程 | ±24g | ±2000°/s |
| 接口 | SPI Mode 3 | SPI Mode 3 |
| 抗振性 | **极强**（远优于 MPU6050） | — |

**为什么选 BMI088 而非 MPU6050**：电机运行产生的高频振动下，MPU6050 的加速度计读数完全被噪声淹没，而 BMI088 的抗振设计能在振动中保持可用数据。

### CMSIS-DSP 加速

CMSIS-DSP 是 ARM 对 Cortex-M 系列深度优化的 DSP 库，使用 M4/M7 的 SIMD 和 FPU 硬件加速。2 阶卡尔曼滤波中的矩阵运算（2×2 矩阵乘法）在 M7 的 FPU 上仅需约 5μs。

### 2 阶卡尔曼滤波

2 阶的状态向量 = [角度, 陀螺偏置]。只估计一个轴的角度（如 pitch），三个轴分别跑三个独立的 2 阶卡尔曼——比一个 6 阶卡尔曼高效得多。定位误差从纯编码器里程计的 5~8% 降低到 < 2% 累计里程。

### 面试追问：2 阶卡尔曼 vs 6 阶 / 9 阶

高阶卡尔曼的协方差矩阵计算是 O(n³)——6 阶是 2 阶的 27 倍计算量。底盘姿态只需角度+偏置两个状态，"够用就好"是嵌入式选型的第一原则。

---
