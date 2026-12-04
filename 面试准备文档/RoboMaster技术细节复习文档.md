# RoboMaster 英雄机器人电控系统 — 技术细节复习文档

> 目标：从代码层级吃透整个项目，帮助从头回忆所有技术细节。

---

## 目录

- [RoboMaster 英雄机器人电控系统 — 技术细节复习文档](#robomaster-英雄机器人电控系统--技术细节复习文档)
  - [目录](#目录)
  - [一、系统架构全貌](#一系统架构全貌)
    - [1.1 硬件组成](#11-硬件组成)
    - [1.2 双板架构设计思路](#12-双板架构设计思路)
    - [1.3 完整任务表](#13-完整任务表)
  - [二、FreeRTOS 多任务机制](#二freertos-多任务机制)
    - [2.1 任务创建方式](#21-任务创建方式)
    - [2.2 任务间数据共享](#22-任务间数据共享)
    - [2.3 任务延时](#23-任务延时)
  - [三、CAN 通信详解](#三can-通信详解)
    - [3.1 CAN2 电机通信（DJI 标准协议）](#31-can2-电机通信dji-标准协议)
    - [3.2 CAN1 板间通信（自定义协议）](#32-can1-板间通信自定义协议)
  - [四、底盘系统](#四底盘系统)
    - [4.1 麦克纳姆轮运动学（数学推导）](#41-麦克纳姆轮运动学数学推导)
    - [4.2 速度环 PID](#42-速度环-pid)
    - [4.3 底盘跟随云台](#43-底盘跟随云台)
    - [4.4 小陀螺](#44-小陀螺)
  - [五、功率控制算法](#五功率控制算法)
    - [5.1 背景](#51-背景)
    - [5.2 物理模型](#52-物理模型)
    - [5.3 求解过程](#53-求解过程)
    - [5.4 超级电容联动](#54-超级电容联动)
  - [六、云台控制系统](#六云台控制系统)
    - [6.1 双环 PID 架构](#61-双环-pid-架构)
    - [6.2 PID 参数详细](#62-pid-参数详细)
    - [6.3 跨圈处理](#63-跨圈处理)
    - [6.4 自瞄接口](#64-自瞄接口)
  - [七、IMU 姿态解算](#七imu-姿态解算)
    - [7.1 传感器配置](#71-传感器配置)
    - [7.2 坐标系旋转](#72-坐标系旋转)
    - [7.3 AHRS 姿态解算](#73-ahrs-姿态解算)
  - [八、发射机构](#八发射机构)
    - [8.1 摩擦轮控制](#81-摩擦轮控制)
    - [8.2 拨盘控制](#82-拨盘控制)
    - [8.3 发射状态机](#83-发射状态机)
  - [九、裁判系统与 UI](#九裁判系统与-ui)
    - [9.1 裁判系统串口解析](#91-裁判系统串口解析)
    - [9.2 自定义 UI 绘制](#92-自定义-ui-绘制)
  - [十、键位与外设分配（快速参考）](#十键位与外设分配快速参考)
    - [10.1 键盘键位](#101-键盘键位)
    - [10.2 外设分配](#102-外设分配)
  - [十一、常见面试扩展点](#十一常见面试扩展点)
    - [Q：双环PID里内外环带宽为什么要分离？](#q双环pid里内外环带宽为什么要分离)
    - [Q：为什么 M3508 用速度环而不用力矩环？](#q为什么-m3508-用速度环而不用力矩环)
    - [Q：小陀螺时底盘不停转不影响云台稳定吗？](#q小陀螺时底盘不停转不影响云台稳定吗)
    - [Q：裁判系统断联时如何处理功率？](#q裁判系统断联时如何处理功率)
    - [Q：AHRS 里四元数为什么比欧拉角好？](#qahrs-里四元数为什么比欧拉角好)
    - [Q：堵转反转后还会继续尝试发射吗？](#q堵转反转后还会继续尝试发射吗)

---

## 一、系统架构全貌

### 1.1 硬件组成

| 硬件 | 型号 | 用途 |
|------|------|------|
| 主控 MCU | STM32F407IGH (ARM Cortex-M4, 168MHz) | 两块，分云台板和底盘板 |
| 底盘电机 | 大疆 M3508 × 4 | 麦克纳姆轮驱动，CAN 速度环 |
| 云台电机 | 大疆 GM6020 × 2 | Pitch + Yaw，CAN 电流控制 |
| 摩擦轮电机 | M3508 × 3（左/右/上） | 三轮夹弹，CAN 速度环 |
| 拨盘电机 | 大疆 M2006 × 1 | CAN 角度 + 速度双环 |
| IMU | BMI088（陀螺+加速度）+ IST8310（磁） | SPI+DMA 读取，AHRS 姿态解算 |
| 超级电容 | 自制+商用方案，28V | CAN 通信管理，补充功率 |
| 裁判系统 | 官方提供 | UART6 接收实时竞赛数据 |
| 图传 | 官方视觉图传 | UART1 发送 UI 显示指令 |
| CAN 收发器 | 两路 CAN | CAN1 板间通信 / CAN2 电机 |

### 1.2 双板架构设计思路

```
              ┌──────────────────┐     ┌──────────────────┐
              │     云台板        │     │     底盘板        │
              │   STM32F407      │◄───►│   STM32F407      │
              │ (GIMBAL 宏定义)   │ CAN1│ (CHASSIS 宏定义)  │
              └──────┬───────────┘     └────────────┬─────┘
                     │ CAN2                          │ CAN2
                     ▼                               ▼
         GM6020×2 摩擦轮×3 拨盘×1          M3508×4 跑轮
```

**为什么要分两块板？**

- 电机数量：左右前后底盘4个 + Pitch/Yaw 2个 + 摩擦轮3个 + 拨盘1个 = 共10条电机总线，一块板的 CAN 带宽和 IO 不够分配。
- 物理分离：云台和底盘之间有旋转滑环，线缆只能走几根，用 CAN1 做差分信号传输更可靠。
- 隔离噪声：底盘大电流 PWM 噪声会干扰云台 IMU，物理分离降低干扰。

**同一套代码支持两块板**：`Hero.h` 里定义宏，编译时选择：

```c
// 云台板编译选项
#define GIMBAL

// 底盘板编译选项
// #define CHASSIS
```
`StartDefault.c` 的 `defaultTask` 在启动时检查宏，删掉不属于本板的任务：
```c
#ifdef CHASSIS
    osThreadTerminate(GimbalTaskHandle);
    osThreadTerminate(CalibrateTaskHandle);
    ...
#elif defined GIMBAL
    osThreadTerminate(ChassisTaskHandle);
    osThreadTerminate(CapTaskHandle);
    ...
#endif
```

### 1.3 完整任务表

| 任务 | 优先级 | 周期 | 所在板 | 职责 |
|------|--------|------|--------|------|
| Gimbal_task | 高 | 1ms | 云台板 | 云台 + 发射控制 |
| Atti_task | 高 | 1ms | 云台板 | IMU 读取+姿态解算 |
| Chassis_task | 高 | 2ms | 底盘板 | 底盘运动控制 |
| Cap_task | 中 | 100ms | 底盘板 | 超级电容管理 |
| decode_task | 中 | - | 云台板 | USB 上位机数据解析 |
| uipaint_task | 低 | - | 底盘板 | 裁判系统 UI 绘制 |
| calibrate_task | 低 | - | 云台板 | 电机校准 |
| led_task | 低 | - | 云台板 | LED 状态灯 |

---

## 二、FreeRTOS 多任务机制

### 2.1 任务创建方式

项目用的是 CubeMX 自动生成的 `cmsis_os` 封装（FreeRTOS v1），任务用 `osThreadDef + osThreadCreate` 创建，内部实际调用 `xTaskCreate`。

### 2.2 任务间数据共享

**方式一：全局结构体**（主要方式）

每个子系统有自己的全局结构体：
- `typedef struct { float vx, vy, vw; ... } Chassis_t;` → `extern Chassis_t chassis;`
- `typedef struct { float yaw_angle, pitch_angle; ... } Gimbal_t;` → `extern Gimbal_t gimbal;`

多个任务直接读写这些结构体字段。因为是单核处理器，任务只在主动延时/等待时切换，控制周期够长，不存在中间状态被竞争读写的问题。

**方式二：CAN 中断搬运**（硬件数据）

`HAL_CAN_RxFifo0MsgPendingCallback` 和 `HAL_CAN_RxFifo1MsgPendingCallback` 两个中断回调里，直接把 CAN 数据写入对应的电机测量结构体（`Motor_Measure_t`），任务在每个控制周期轮询读取。中断只做数据搬运，绝不做计算，保证 ISR 快进快出。

### 2.3 任务延时

控制任务用 `osDelay(TASK_PERIOD)` 做精确周期延时。但 FreeRTOS 的 `osDelay` 是相对延时（从当前时刻开始算），如果一次迭代计算耗时可变，累积就会产生漂移。更精确的做法应该用 `vTaskDelayUntil`（绝对延时），这是可以优化的点。

---

## 三、CAN 通信详解

### 3.1 CAN2 电机通信（DJI 标准协议）

大疆电机用标准 1Mbps CAN，报文格式：

**发送（主控 → 电机）**

| 帧 ID | 控制的电机 | 数据格式 |
|-------|-----------|----------|
| 0x1FF | ID=5,6,7,8（GM6020 / M2006） | byte[0-1]: 电机1电流, byte[2-3]: 电机2电流... |
| 0x200 | ID=1,2,3,4（M3508） | byte[0-1]: 电机1电流, byte[2-3]: 电机2电流... |

底盘 M3508 是 ID 201-204，发 0x200 帧：
```c
// can_send.c
txData[0] = (int16_t)motor_201 >> 8;
txData[1] = (int16_t)motor_201 & 0xFF;
// ... 依次 motor_202, 203, 204
HAL_CAN_AddTxMessage(&hcan2, &TxHeader, txData, &TxMailbox);
```

**接收（电机 → 主控）**

电机每帧回复 8字节：
- byte[0-1]: 转子机械角度（0-8191，14bit，对应0-360°）
- byte[2-3]: 转速 RPM
- byte[4-5]: 实际力矩（电流）
- byte[6]: 温度

```c
// can_receive.c 解析
motor->last_ecd = motor->ecd;
motor->ecd = (uint16_t)(rxData[0] << 8 | rxData[1]);
motor->speed_rpm = (int16_t)(rxData[2] << 8 | rxData[3]);
motor->given_current = (int16_t)(rxData[4] << 8 | rxData[5]);
motor->temperature = rxData[6];
// 计算相对 ecd
motor->relative_ecd = motor->ecd - motor->offset_ecd;
if (motor->relative_ecd > 4096) motor->relative_ecd -= 8191;
if (motor->relative_ecd < -4096) motor->relative_ecd += 8191;
// 累计 ecd（用于多圈角度）
motor->total_ecd += motor->ecd - motor->last_ecd;
if (motor->ecd - motor->last_ecd > 4096) motor->total_ecd -= 8191;
if (motor->ecd - motor->last_ecd < -4096) motor->total_ecd += 8191;
motor->total_angle = motor->total_ecd / ENCODER_ZERO_FULL * 360;
```

### 3.2 CAN1 板间通信（自定义协议）

上板（云台板）将遥控器、视觉等输入和控制指令打包发给下板；下板把底盘状态、电容状态等反馈回上板。

**上板 → 下板（云台板发出，底盘板接收）**

| 帧 ID | 长度 | 数据内容 |
|-------|------|---------|
| 0x110 | 8字节 | `ch1[H,L], ch0[H,L], ch2[H,L], mode[H,L]` 摇杆值 + 底盘模式 |
| 0x111 | 8字节 | `W, A, S, D, angle[4字节float]` WASD键+云台相对偏角 |
| 0x112 | 1字节 | CTRL 键标志位 |
| 0x113 | 4字节 | Pitch 绝对角度（float，用于坡道修正） |
| 0x115 | 8字节 | 裁判系统功率限制、机器人ID等 |
| 0x117 | 4字节 | 云台模式、发射模式、拨盘模式、相对向上角度 |

**下板 → 上板（底盘板发出）**

底盘板返回：实际底盘速度、功率、电容电量、错误标志等，供云台板的 UI 绘制使用。

**为什么自定义协议？** 因为系统功能高度定制，标准协议（如 UART 帧）延迟不确定，CAN 硬件确认机制强，且只需维护简单状态机即可。

---

## 四、底盘系统

### 4.1 麦克纳姆轮运动学（数学推导）

**麦轮原理**：每个轮子的滚轮成45°安装，产生一个斜向力。轮子的速度分解后，可以产生任意方向的合力，实现全向移动。

**坐标系定义**（以车体中心为原点）：
- vx：前进/后退方向线速度（m/s）
- vy：左/右方向线速度（m/s）
- vw：旋转角速度（rad/s）

**逆运动学（控制用到的）**：

```
RF wheels = ( vy - vx + vw × R_f) × ratio   // 右前轮
LF wheels = ( vy + vx + vw × R_f) × ratio   // 左前轮
LB wheels = (-vy + vx + vw × R_b) × ratio   // 左后轮
RB wheels = (-vy - vx + vw × R_b) × ratio   // 右后轮
```

其中 R_f（前轮旋转半径）和 R_b（后轮旋转半径）略有不同（英雄体型前后轮距可能不相等），ratio 是线速度→转速的换算系数（和轮径有关）。

**超速保护（等比例缩放）**：

```c
// Wheat_Wheel_Solving.c
float max_speed = 0;
for (int i = 0; i < 4; i++) {
    if (abs(wheel_rpm[i]) > max_speed)
        max_speed = abs(wheel_rpm[i]);
}
if (max_speed > M3508_MAX_RPM) {
    float rate = M3508_MAX_RPM / max_speed;
    for (int i = 0; i < 4; i++)
        wheel_rpm[i] *= rate;
}
```

等比例缩放的原因：四个轮子速度之间的比例决定了运动方向，如果只截断最大的，方向就变了，等比例才能保持方向不变（只是速度慢了）。

### 4.2 速度环 PID

M3508 的 PID 控制量是电流（A），反馈是编码器转速（RPM）：

```
error = target_rpm - actual_rpm
current_output = Kp × error + Ki × ∫error + Kd × Δerror
电流限幅 → CAN 发出
```

还有一阶低通滤波平滑控制量，参数 alpha 越小滤波越强：
```c
// filtered = alpha × raw + (1 - alpha) × last_filtered
vx_filtered = low_pass_filter(vx_filtered, chassis.vx, 8);
vy_filtered = low_pass_filter(vy_filtered, chassis.vy, 15);
vw_filtered = low_pass_filter(vw_filtered, chassis.vw, 40);
```
（num=8 表示滤波权重分母为 8，越大越平滑）

### 4.3 底盘跟随云台

```
误差 = 云台相对底盘的 yaw 偏角（由云台板通过 CAN 发来）
vw_output = PID(误差)
底盘 vw = vw_joystick + vw_output   // 遥控器旋转 + 跟随补偿
```

这样底盘始终试图把自己旋转到让云台正前方与底盘正前方一致，操手推 W 永远是云台看的方向前进。

### 4.4 小陀螺

小陀螺时 vw 设为固定常数（`CHASSIS_SPIN_VW = xxx`），顺时针 or 逆时针持续旋转，遥控器 WASD 叠加平移（平移时把云台-底盘相对角度做坐标变换，确保 W 仍是前进方向）：

```c
// 将云台坐标系下的 vx/vy 转到底盘坐标系
float rad = chassis.relative_angle * DEG_TO_RAD;
float vx_chassis = chassis.vx * cosf(rad) - chassis.vy * sinf(rad);
float vy_chassis = chassis.vx * sinf(rad) + chassis.vy * cosf(rad);
chassis.vw_set = SPIN_VW;   // 固定旋转
```

---

## 五、功率控制算法

### 5.1 背景

RoboMaster 裁判系统实时监测底盘功率，超过上限（英雄80W）即扣血量（超功率惩罚）。功率上限由裁判系统通过串口发送，每场比赛可能不同，需要动态适配。

### 5.2 物理模型

直流电机稳态功率：
$$P = I^2 R + K_e \cdot \omega \cdot I$$

其中：
- $I$：电机电流（PID 输出）
- $R$：电机电阻（~0.3Ω）
- $K_e$：反电动势系数
- $\omega$：当前转速（rad/s）

PID 输出的电流与目标转速的关系：
$$I = K_{\text{pid}} \cdot (\omega_{set} - \omega) = K \cdot \omega_{set} + M$$

其中 K、M 是对当前 PID 状态的线性近似（K = Kp，M 包含积分项和当前速度项）。

代入功率公式：
$$P = a \cdot k_c^2 + b \cdot k_c + c$$

这是关于缩放系数 $k_c$ 的二次方程（$\omega_{set\_new} = k_c \cdot \omega_{set}$）。

### 5.3 求解过程

```c
// power_limit.c
// 1. 计算当前每个电机的 K、M
for (int i = 0; i < 4; i++) {
    K[i] = pid[i].Kp;
    M[i] = pid[i].integral_out + ... ;
    // f(iset) = K*Ωset + M
}

// 2. 组合全车二次方程系数 a, b, c
float a = 0, b = 0, c = 0;
for (int i = 0; i < 4; i++) {
    float Ii_at_kc1 = K[i] * rpm_set[i] + M[i]; // kc=1时的电流
    a += K[i]^2 * R_m * rpm_set[i]^2 + ...;
    b += ...;
    c += M[i]^2 * R_m + ...;
}

// 3. 判断 kc=1 时预测功率是否超限
float predict_power = a + b + c;
if (predict_power < chassis_power_limit + margin)
    return 1.0f;   // 不需要限制

// 4. 解方程 a*kc² + b*kc + (c - P_limit) = 0
float kc = (-b + sqrtf(b*b - 4*a*(c - P_limit))) / (2*a);
return clamp(kc, 0.0f, 1.0f);
```

### 5.4 超级电容联动

电容提供额外功率缓冲，和功率限制联动：

```c
// Cap.c
if (esr_v > 2400) {
    // 电容电量充足，放宽缓冲边界
    buffer_limit = 50 - (esr_v / 2400.0f - 1.0f) * 4.0f;
    k = 0.2f;  // 允许输出超过裁判系统限制，超出部分由电容补
} else if (esr_v > 1500) {
    k = 0.2f;
    buffer_limit = 40;
} else {
    k = 1.0f;  // 保守，严格不超限
    buffer_limit = 60;
}
// 发给电容板的目标功率 = chassis_power_limit - 8 (安全余量)
```

---

## 六、云台控制系统

### 6.1 双环 PID 架构

```
目标角度
    ↓
[ 角度环 PID ]  ← 当前角度（IMU/ECD）
    ↓ 目标角速度
[ 速度环 PID ]  ← 当前角速度（陀螺仪）
    ↓ 目标电流
[ GM6020 电机 ]
    ↓
实际角速度 → 积分 → 实际角度
```

**为什么两个环？** 单一角度环：角度误差→电流，响应跟不上扰动，容易振荡。加上速度内环后，内环响应快（1kHz），外环负责整体轨迹，内外环带宽分离，系统更稳。

**为什么速度环用陀螺仪而不用电机编码器？**
- 编码器测的是电机轴转速，云台通过减速齿轮连接，编码器÷减速比才是云台角速度，还有齿隙误差
- 陀螺仪直接测云台安装处的角速度，消除了机械传动误差
- 陀螺仪采样频率高（1kHz），检测扰动更灵敏（被撞时响应更快）

### 6.2 PID 参数详细

**Gimbal.h 实际参数**：

```c
// Pitch
#define PITCH_ANGLE_KP    75
#define PITCH_ANGLE_KD   500
#define PITCH_SPEED_KP    20
#define PITCH_SPEED_KD   500

// Yaw
#define YAW_ANGLE_KP     100
#define YAW_ANGLE_KD     750
#define YAW_SPEED_KP     200
#define YAW_SPEED_KD     100

// 物理范围
#define PITCH_MIN_ANGLE   -10.0f  // 向下
#define PITCH_MAX_ANGLE    30.0f  // 向上
#define YAW_OFFSET_ECD   1580     // 云台正前方对应的编码器值
```

**调参经验**：
1. KI 设为 0，因为积分可能让云台在极限位置持续积分饱和，在电机受力矩限制的情况下会造成 windup 问题。对于云台，KP+KD 通常足够保证准度。
2. 速度环 KD 大（500）：陀螺仪噪声需要用 KD 抑制速度波动
3. Yaw 速度环 KD 小（100）：Yaw 轴惯量小，过大 KD 会引起高频振荡

### 6.3 跨圈处理

编码器值 0-8191 循环，处理跨0点的角度差需特殊处理：

```c
// 计算相对角度差（带跨圈处理）
int16_t delta_ecd = target_ecd - current_ecd;
if (delta_ecd > 4096)  delta_ecd -= 8192;  // 右侧跨圈
if (delta_ecd < -4096) delta_ecd += 8192;  // 左侧跨圈
float angle_error = delta_ecd / 8191.0f * 360.0f;  // 转换为度
```

Yaw 轴还使用 `total_ecd`（累积编码器值）记录多圈角度，用于绝对角度控制（自瞄时视觉给目标角度，不是相对量）。

### 6.4 自瞄接口

```c
// Gimbal.c
if (gimbal.mode == GIMBAL_AUTO) {
    // 视觉上位机通过 USB/UART 发来目标 yaw/pitch 增量
    gimbal.yaw_target += vision_yaw_delta;
    gimbal.pitch_target += vision_pitch_delta;
}
```

视觉部分和电控解耦：视觉只负责发增量角度，电控负责具体控制，互不干扰。

---

## 七、IMU 姿态解算

### 7.1 传感器配置

- **BMI088 陀螺仪**：±2000°/s 量程，SPI 通信，配合 DMA 传输
- **BMI088 加速度计**：±3g 量程，SPI 通信
- **IST8310 磁力计**：I2C 通信，辅助 Yaw 漂移校正
- **温控**：TIM10 输出 PWM 驱动加热片，PID 保温到 45°C，消除因温度变化引起的陀螺仪零漂

### 7.2 坐标系旋转

BMI088 芯片在 PCB 上的安装方向和机器人本体坐标系不一致，需要做坐标变换：

```c
// Atti.c — BMI088 安装旋转矩阵（顺时针旋转90°）
// [ 0  1  0 ]
// [-1  0  0 ]
// [ 0  0  1 ]
float gyro_x_body = gyro_y_chip;
float gyro_y_body = -gyro_x_chip;
float gyro_z_body = gyro_z_chip;
```

### 7.3 AHRS 姿态解算

AHRS（Attitude and Heading Reference System）算法：

**核心：Mahony 算法（或类似）**

1. 用加速度计提供重力向量（低频准确，高频噪声）
2. 用陀螺仪积分角速度（高频准确，有漂移）
3. 互补融合：陀螺仪主导短时角度，加速度计修正漂移

**四元数表示姿态**：避免万向锁（旋转矩阵 gimbal lock 问题），用 $q = [q_0, q_1, q_2, q_3]$ 表示旋转：

$$\dot{q} = \frac{1}{2} q \otimes \begin{bmatrix} 0 \\ \omega_x \\ \omega_y \\ \omega_z \end{bmatrix}$$

**快速平方根（逆平方根）**：

原代码保留了 Quake III 快速逆平方根的注释，实际用 `sqrtf`（因为 Cortex-M4 有 FPU，硬件浮点足够快）：
```c
// 实际使用：
float norm = sqrtf(q0*q0 + q1*q1 + q2*q2 + q3*q3);
q0 /= norm; q1 /= norm; q2 /= norm; q3 /= norm;
```

**四元数→欧拉角**：

```c
float yaw   = atan2f(2*(q0*q3 + q1*q2), 1 - 2*(q2*q2 + q3*q3));
float pitch = asinf(2*(q0*q2 - q1*q3));
float roll  = atan2f(2*(q0*q1 + q2*q3), 1 - 2*(q1*q1 + q2*q2));
// 转换为角度
gimbal.pitch_angle = pitch * RAD_TO_DEG;
gimbal.yaw_angle   = yaw   * RAD_TO_DEG;
```

---

## 八、发射机构

### 8.1 摩擦轮控制

**三摩擦轮构型**：左轮（207）、右轮（208）、上轮（204），三轮夹紧弹丸并加速弹出。

**变速前馈 PID（VSP_PID）**

普通 PID 在摩擦轮加速阶段响应慢（电流受限，追不上目标速度的快速变化）。加前馈：
```
output = Kp * error + Kd * delta_error
        + K0 * target           // 零阶前馈（速度量级补偿）
        + K1 * delta_target      // 一阶前馈（加速度补偿）
        + K2 * delta2_target     // 二阶前馈（加加速度补偿）
```
参数：K0=1, K1=8, K2=5（减小启动到目标转速的时间，使弹速更稳定）

**滑模控制（Sliding Mode Control，SMC）**

摩擦轮速度环里还有 SMC 分量，用于对抗弹丸经过时的突然扰动（弹丸会瞬间抢走摩擦轮动能）：

```
滑模面：s = e = ω_target - ω_actual
控制律：u = c * e + ρ * sign(s)
```
参数：c=5, rho=2.0, epsilon=1, max_i=10000

为什么用 SMC？
- 摩擦轮受弹丸冲击是典型的有界扰动
- SMC 对有界扰动有鲁棒性：只要 $\rho \geq$ 扰动上界，就能保证滑模面趋近
- 缺点是 sign 函数会引发抖振（chattering），用 Sigmoid 或饱和函数代替可以减弱

### 8.2 拨盘控制

**双环 PID**：
```
目标角度 → 角度环(KP=0.65, KD=1) → 目标角速度
目标角速度 → 速度环(KP=5.5, KD=8) → 电机电流
```

**单发指令**：每次发一颗弹，就把目标总角度增加 `TRIGGER_ONE_STEP_ECD`（一格拨轮对应的编码器量），等角度到达后回到 SHOOT_OVER 状态。

### 8.3 发射状态机

```
 SHOOT_CLOSE（摩擦轮关）
      ↓ 开关摩擦轮
 SHOOT_READLY（摩擦轮转速到位）
      ↓ 发射指令，给拨盘目标角度
 SHOOT_SINGLE（等待弹丸过尽）
      ↓ 1s内 total_ecd 增量 > 5000？
     YES → SHOOT_OVER（完成，可下一发）
     NO  → SHOOT_BLOCK（堵转）
               ↓ 反转目标角度
          SHOOT_BLOCK_BACK（反转解卡）
               ↓ 反转完成？
              YES → 回 SHOOT_READLY
              NO  → SHOOT_FAIL（多次失败报警）
```

**堵转检测逻辑（代码级别）**：
```c
// launcher.c
trigger_block_time += LAUNCHER_PERIOD;  // 累加计时
if (trigger_block_time >= BLOCK_TIME_LIMIT) {  // 1000ms
    int32_t delta_ecd = abs(trigger->total_ecd - trigger->total_ecd_last);
    if (delta_ecd < BLOCK_ECD_THRESHOLD) {  // < 5000
        // 判定堵转
        trigger_state = SHOOT_BLOCK;
        trigger->ecd_set = trigger->total_ecd - TRIGGER_BACK_STEP;
    }
    trigger_block_time = 0;
    trigger->total_ecd_last = trigger->total_ecd;
}
```

---

## 九、裁判系统与 UI

### 9.1 裁判系统串口解析

通过 USART6（9600/115200 baud）接收裁判系统数据，数据包格式：
```
SOF(0xA5) | 帧长度[2] | 时间戳[2] | CRC8 | 数据段ID[2] | 数据 | CRC16
```
用状态机解析：等帧头→等长度→等数据→校验→分发。

提取的关键字段：
- `robot_id`：本机 ID（判断己方/敌方）
- `chassis_power`：当前底盘功率实测
- `chassis_power_limit`：被裁判系统允许的上限
- `buffer_energy`：剩余缓冲能量（J，最多60J）
- `shoot_heat_17mm`：枪口热量
- `remaining_HP`：剩余血量

### 9.2 自定义 UI 绘制

通过 USART1 向裁判系统客户端发送图形绘制指令，在遥控画面叠加显示。

**支持的控件**：线段、圆弧、矩形、字符串

**实现流程**：
1. 每1秒发一次完整 UI 刷新（creat/modify 指令）
2. 绘制内容：
   - 底盘模式文字（FOLLOW/SPIN/ONLY）
   - 云台模式文字（ACTIVE/AUTO/RELAX）
   - 电容电量进度条（矩形，宽度按百分比变化）
   - 枪口热量进度条
   - 堵转警告（BLOCK 状态时亮红色字）

---

## 十、键位与外设分配（快速参考）

### 10.1 键盘键位

| 键 | 功能 |
|----|------|
| W/A/S/D | 前/左/后/右平移 |
| Q | 摩擦轮 on/off |
| E | 小陀螺切换（E按下=右旋，Shift+E=左旋） |
| R | 一键掉头（180°快速旋转底盘） |
| F | 侧打模式（底盘侧向+发射） |
| C | 刹车（速度清零） |
| G | 底盘独立模式（云台和底盘解耦） |
| Ctrl | 切换云台控制模式 |
| 鼠标左键 | 发射 |
| 鼠标右键 | 开/关自瞄 |

### 10.2 外设分配

| 外设 | 分配 | 用途 |
|------|------|------|
| CAN1 | 板间通信 | 云台↔底盘数据同步 |
| CAN2 | 所有电机 | 电机控制指令发送/接收 |
| SPI1+DMA | BMI088 | 陀螺仪+加速度计读取 |
| I2C2 | IST8310 | 磁力计读取 |
| UART6 | 裁判系统 | 功率/热量/血量数据 |
| UART1 | 图传 | 自定义 UI 发送 |
| UART3 | 遥控器 | 控制输入 |
| TIM1 | PWM | 摩擦轮/舵机备用 |
| TIM4 | PWM | 蜂鸣器 |
| TIM5 | PWM | C型开发板 LED |
| TIM10 | PWM | IMU 加热控制 |

---

## 十一、常见面试扩展点

### Q：双环PID里内外环带宽为什么要分离？

外环（位置）带宽要远低于内环（速度）带宽。如果两个环带宽接近，外环给的速度指令变化频率和内环响应频率接近，会导致两个环互相激励，整体发散振荡。通常内环带宽是外环的5-10倍以上。

### Q：为什么 M3508 用速度环而不用力矩环？

M3508 是电调+电机一体，大疆的电调（C620）已经在内部做了力矩（电流）环，外部只需要给转速目标。上层再套一个速度环实际上是"速度环+电调内部电流环"双环。如果不用速度环直接算力矩，需要自己处理电流限制和反电动势，复杂度高。

### Q：小陀螺时底盘不停转不影响云台稳定吗？

不影响。云台和底盘通过旋转机构连接（云台有自己的 Yaw 旋转自由度），底盘转动时云台的 Yaw 轴电机反向补偿，保持云台在空间中朝向不变（这就是云台稳定的核心：独立于底盘）。

### Q：裁判系统断联时如何处理功率？

裁判系统断联（数据超时），`chassis_power_limit` 会设为默认安全值（如60W），不会用上次缓存的无效数据，也不会关掉功率限制（比赛规则要求始终不能超功率）。

### Q：AHRS 里四元数为什么比欧拉角好？

欧拉角在 Pitch = ±90° 时会出现万向节锁（Gimbal Lock）——丢失一个自由度，两个轴变得线性相关，无法表示某些旋转。四元数没有奇点，可以表示任意旋转，数值上也更稳定（只需要归一化）。虽然四元数不直觉，但最后转换为欧拉角输出给用户看就好。

### Q：堵转反转后还会继续尝试发射吗？

会。反转完成（BLOCK_BACK → 判断反转到位）后，`trigger_state` 回到 `SHOOT_READLY`，等待下一发指令。如果连续多次堵转失败，就进入 `SHOOT_FAIL`，需要操手手动复位或重启，防止电机持续过热。