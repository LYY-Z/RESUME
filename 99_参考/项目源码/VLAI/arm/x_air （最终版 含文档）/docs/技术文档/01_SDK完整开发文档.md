# x_air SDK 完整开发文档

---

## 目录

1. [项目背景与目标](#1-项目背景与目标)
2. [总体架构](#2-总体架构)
3. [SDK 分层设计理念](#3-sdk-分层设计理念)
4. [xarm_can SDK 详细设计](#4-xarm_can-sdk-详细设计)
   - 4.1 [分层结构](#41-分层结构)
   - 4.2 [C ABI 接口契约设计](#42-c-abi-接口契约设计)
   - 4.3 [完整 API 说明](#43-完整-api-说明)
   - 4.4 [产物目录结构](#44-产物目录结构)
5. [xarm_teleop SDK 详细设计](#5-xarm_teleop-sdk-详细设计)
   - 5.1 [改造背景与动机](#51-改造背景与动机)
   - 5.2 [改造架构](#52-改造架构)
   - 5.3 [完整 API 说明](#53-完整-api-说明)
   - 5.4 [三线程模型](#54-三线程模型)
   - 5.5 [失控问题根因与解决方案](#55-失控问题根因与解决方案)
   - 5.6 [产物目录结构](#56-产物目录结构)
6. [xarm_ros2 模块设计](#6-xarm_ros2-模块设计)
7. [lerobot_collector 模块](#7-lerobot_collector-模块)
   - 7.1 [模块功能概述](#71-模块功能概述)
   - 7.2 [模块架构](#72-模块架构)
   - 7.3 [与 xarm_teleop 的关系](#73-与-xarm_teleop-的关系)
   - 7.4 [前置依赖](#74-前置依赖)
   - 7.5 [如何运行](#75-如何运行)
   - 7.6 [发布目录结构](#76-发布目录结构)
8. [multi_realsense 模块](#8-multi_realsense-模块)
   - 8.1 [模块功能概述](#81-模块功能概述)
   - 8.2 [模块架构](#82-模块架构)
   - 8.3 [如何运行](#83-如何运行)
   - 8.4 [发布目录结构](#84-发布目录结构)
9. [xarm_ui 路径适配设计](#9-xarm_ui-路径适配设计)
10. [模块改造总览](#10-模块改造总览)
11. [构建与发布系统](#11-构建与发布系统)
    - 11.1 [build_publish_all.sh 流程](#111-build_publish_allsh-流程)
    - 11.2 [发布目录结构](#112-发布目录结构)
    - 11.3 [colcon 构建规范](#113-colcon-构建规范)
12. [接口稳定性约定](#12-接口稳定性约定)
13. [二次开发指南](#13-二次开发指南)

---

## 1. 项目背景与目标

### 1.1 项目概述

x_air 是一套基于 XArm 7-DOF 机械臂的遥操作与机器人学习系统，涵盖底层 CAN 总线通信、ROS2 运动控制、逆运动学求解、双臂遥操作、数据采集与策略部署等功能。

### 1.2 SDK 化改造动机

原始系统中，各模块直接依赖底层 C++ 内部类型（如 `xarm::can::socket::XArm`），存在以下问题：

| 问题 | 影响 |
|------|------|
| 核心源码完全暴露 | 无法保护知识产权 |
| 上下层紧耦合 | 底层变更会传播到所有上层模块 |
| 发布边界不清晰 | 客户无法独立运行，依赖开发环境 |
| 接口不稳定 | 无法提供可靠的二次开发 API |

SDK 化改造的目标：
1. **稳定接口**：以 C ABI 作为对外契约，隔离内部实现
2. **源码保护**：核心实现编译为 `.so`，只暴露头文件
3. **可交付性**：publish 目录可作为完整独立产物交付
4. **可扩展性**：三方开发者可基于 SDK 做二次开发

### 1.3 SDK 化改造范围

| 模块 | 是否 SDK 化 | 改造方式 |
|------|-------------|----------|
| xarm_can | ✅ 已完成 | C ABI 封装 → `libxarm_can_sdk.so` |
| xarm_teleop | ✅ 已完成 | C ABI 封装 → `libxarm_teleop_lib.so` |
| xarm_ros2 | ✅ 适配 | 切换为调用 `libxarm_can_sdk.so` |
| lerobot_collector | ✅ 已完成 | Python ctypes 适配层 |
| xarm_ui | ✅ 已适配 | 多路径查找脚本 |
| xarm_ik | ⬜ 可选 | 当前未纳入发布主线 |
| multi_realsense | ⬜ 不需要 | 独立 ROS2 模块 |

---

## 2. 总体架构

### 2.1 系统分层图

```
┌─────────────────────────────────────────────────────────────────┐
│                     应用层                                        │
│  lerobot_collector    xarm_ui    xarm_teleop 脚本入口             │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│                     SDK 接口层                                    │
│  xarm_can_sdk.h (C ABI)    xarm_teleop_sdk.h (C ABI)            │
│  xarm_can_sdk_adapter.py                                        │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│                     桥接实现层                                    │
│  libxarm_can_sdk.so       libxarm_teleop_lib.so                 │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│                     底层通信层                                    │
│           libxarm_can.so（内部 C++ 实现）                        │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│                     硬件层                                        │
│         SocketCAN → CAN-FD 总线 → Damiao 电机                    │
└─────────────────────────────────────────────────────────────────┘
```

### 2.2 模块关系图

```
                    ┌───────────────────┐
                    │   lerobot_        │
                    │   collector       │
                    └────────┬──────────┘
                             │ import
                    ┌────────▼──────────┐
                    │  xarm_can_sdk_    │
                    │  adapter.py       │
                    └────────┬──────────┘
                             │ ctypes
          ┌──────────────────▼───────────────────────┐
          │           libxarm_can_sdk.so              │
          │           (xarm_can_sdk.h)                │
          └──────────────────┬───────────────────────┘
                             │
          ┌──────────────────▼───────────────────────┐
          │           libxarm_can.so                  │
          │           (内部 C++ 实现)                  │
          └───────────────────────────────────────────┘

    ┌──────────────────┐          ┌──────────────────┐
    │  xarm_teleop     │          │   xarm_ros2      │
    │  SDK 入口脚本    │          │   (ROS2 控制)    │
    └────────┬─────────┘          └────────┬─────────┘
             │ dlopen                       │ dlopen
    ┌────────▼─────────┐                   │
    │libxarm_teleop_   │                   │
    │lib.so            ├───────────────────┘
    │(xarm_teleop_     │ 均依赖
    │sdk.h)            │
    └────────┬─────────┘
             │
    ┌────────▼─────────┐
    │libxarm_can_sdk.so│
    └──────────────────┘
```

---

## 3. SDK 分层设计理念

### 3.1 为什么选择 C ABI

C ABI（Application Binary Interface）是最稳定的跨语言接口形式，主要优势：

| 特性 | 说明 |
|------|------|
| 跨编译器兼容 | C ABI 不依赖 C++ 名字修饰（name mangling），不同 GCC 版本之间可互操作 |
| 跨语言调用 | Python（ctypes）、Rust、Java（JNI）等均可直接调用 C ABI 函数 |
| ABI 稳定性 | C ABI 可承诺"只要头文件不变，库升级不需要重新编译调用方" |
| 接口隔离 | 内部 C++ 实现细节完全隐藏在 `.so` 内 |

### 3.2 句柄模式（Handle Pattern）

所有 SDK 接口均采用不透明句柄模式：

```c
// 句柄类型定义（对调用方不透明）
typedef void* xarm_sdk_handle_t;
typedef void* xarm_teleop_handle_t;

// 典型使用模式
xarm_sdk_handle_t h = NULL;
int ret = xarm_sdk_create("can0", 1, &h);  // 创建句柄
// ... 使用句柄进行操作 ...
xarm_sdk_destroy(h);                        // 销毁句柄
```

不透明句柄的好处：
1. 调用方无需了解内部结构体布局
2. 内部结构变更不影响已编译的调用方
3. 天然防止调用方直接操作内部状态

### 3.3 错误处理约定

所有接口返回 `int` 型错误码：

| 值 | 含义 |
|----|------|
| `0` | 操作成功 |
| `< 0` | 操作失败 |

失败时可调用 `xarm_sdk_get_last_error()` 或 `xarm_teleop_get_last_error()` 获取具体错误描述。

### 3.4 线程安全约定

- 同一句柄对象**不是**线程安全的，请勿在多个线程中并发操作同一句柄
- 不同句柄对象（对应不同 CAN 接口）可以在不同线程中独立使用
- SDK 内部管理的线程（如 xarm_teleop 的控制循环线程）由 SDK 自行保证线程安全

---

## 4. xarm_can SDK 详细设计

### 4.1 分层结构

```
应用层（C++/Python/Shell）
        │
        │  #include "xarm_can_sdk.h"
        ▼
C ABI 接口层：xarm_can_sdk.h
        │
        │  动态链接
        ▼
桥接层：libxarm_can_sdk.so
（xarm_can_sdk.cpp 实现，将 C ABI 调用转发到 C++ 对象）
        │
        │  动态链接
        ▼
底层 C++ 库：libxarm_can.so
（xarm::can::socket::XArm 等，内部实现不对外暴露）
        │
        ▼
SocketCAN → CAN-FD 总线 → Damiao 电机
```

### 4.2 C ABI 接口契约设计

#### 4.2.1 句柄与数据类型

```c
// 句柄类型（对调用方不透明）
typedef void* xarm_sdk_handle_t;

// 电机类型枚举
typedef enum {
    XARM_SDK_MOTOR_DM4310 = 0,
    XARM_SDK_MOTOR_DM4340 = 1,
    XARM_SDK_MOTOR_DM8009 = 4,
    // ... 更多型号
} xarm_sdk_motor_type_t;

// MIT 控制参数结构体
typedef struct {
    float pos;     // 目标位置（rad）
    float vel;     // 目标速度（rad/s）
    float kp;      // 位置刚度增益
    float kd;      // 速度阻尼增益
    float torque;  // 前馈力矩（Nm）
} xarm_sdk_mit_param_t;

// 关节状态结构体
typedef struct {
    float position;  // 当前位置（rad）
    float velocity;  // 当前速度（rad/s）
    float torque;    // 当前力矩（Nm）
} xarm_sdk_joint_state_t;

// 夹爪状态结构体
typedef struct {
    float position;  // 当前位置（rad）
    float velocity;  // 当前速度（rad/s）
    float torque;    // 当前力矩（Nm）
} xarm_sdk_gripper_state_t;
```

#### 4.2.2 错误码

| 值 | 常量名 | 含义 |
|----|--------|------|
| `0` | `XARM_SDK_OK` | 成功 |
| `-1` | `XARM_SDK_ERR_GENERAL` | 通用错误 |
| `-2` | `XARM_SDK_ERR_INVALID_ARGUMENT` | 参数无效 |
| `-3` | `XARM_SDK_ERR_INVALID_STATE` | 状态不合法（如未初始化就使用） |
| `-4` | `XARM_SDK_ERR_EXCEPTION` | 内部 C++ 异常 |

### 4.3 完整 API 说明

#### 4.3.1 `xarm_sdk_create` — 创建 SDK 句柄

```c
int xarm_sdk_create(
    const char*         can_if,    // CAN 接口名，如 "can0"、"can1"
    int                 enable_fd, // 是否启用 CAN-FD：1=启用，0=禁用
    xarm_sdk_handle_t*  out        // 输出句柄指针
);
```

**参数**：
- `can_if`：SocketCAN 接口名称，对应 `ip link` 命令中显示的网络接口
- `enable_fd`：Damiao 电机使用 CAN-FD 帧，生产环境应传 `1`
- `out`：成功时写入句柄，失败时保持 `NULL`

**返回值**：`0` 成功，`< 0` 失败

**示例**：
```c
xarm_sdk_handle_t h = NULL;
int ret = xarm_sdk_create("can0", 1, &h);
if (ret != 0) {
    char buf[256];
    xarm_sdk_get_last_error(buf, sizeof(buf));
    fprintf(stderr, "创建失败: %s\n", buf);
}
```

---

#### 4.3.2 `xarm_sdk_init_arm_motors` — 初始化关节电机

```c
int xarm_sdk_init_arm_motors(
    xarm_sdk_handle_t         h,          // SDK 句柄
    const int*                types,      // 电机类型数组（xarm_sdk_motor_type_t）
    const uint8_t*            send_ids,   // 发送 ID 数组（0x01-0x07）
    const uint8_t*            recv_ids,   // 接收 ID 数组（send_id + 0x10）
    int                       count       // 关节数量（通常为 7）
);
```

**参数**：
- `types`：每个关节的电机型号，按关节 1-7 排列
- `send_ids`：发送帧 ID（通常 `0x01` 到 `0x07`）
- `recv_ids`：接收帧 ID（通常 `send_id + 0x10`，即 `0x11` 到 `0x17`）
- `count`：关节数量，XArm 7 固定为 `7`

**ID 映射约定**：

| 关节 | send_id | recv_id |
|------|---------|---------|
| J1 | `0x01` | `0x11` |
| J2 | `0x02` | `0x12` |
| J3 | `0x03` | `0x13` |
| J4 | `0x04` | `0x14` |
| J5 | `0x05` | `0x15` |
| J6 | `0x06` | `0x16` |
| J7 | `0x07` | `0x17` |

---

#### 4.3.3 `xarm_sdk_init_gripper_motor` — 初始化夹爪电机

```c
int xarm_sdk_init_gripper_motor(
    xarm_sdk_handle_t         h,        // SDK 句柄
    int                       type,     // 电机类型
    uint8_t                   send_id,  // 发送 ID（通常 0x08）
    uint8_t                   recv_id   // 接收 ID（通常 0x18）
);
```

---

#### 4.3.4 `xarm_sdk_enable_all` — 全轴使能

```c
int xarm_sdk_enable_all(xarm_sdk_handle_t h);
```

**说明**：发送使能指令给所有已初始化的电机（包括关节电机和夹爪电机）。使能后电机进入激活状态，可接收控制指令。

> **安全提示**：使能前请确认机械臂处于安全位置，使能瞬间可能出现轻微震动。

---

#### 4.3.5 `xarm_sdk_disable_all` — 全轴失能

```c
int xarm_sdk_disable_all(xarm_sdk_handle_t h);
```

**说明**：发送失能指令。失能后电机变为无扭矩状态，机械臂会因重力自由下垂（除非有制动机构）。

> **安全提示**：确保在失能前将机械臂放置到安全位置或有支撑。

---

#### 4.3.6 `xarm_sdk_refresh_all` — 刷新状态请求

```c
int xarm_sdk_refresh_all(xarm_sdk_handle_t h);
```

**说明**：向所有电机广播状态请求帧。调用后需通过 `xarm_sdk_recv_all` 等待并接收反馈。

**典型使用模式**：
```c
xarm_sdk_refresh_all(h);                    // 发送状态请求
xarm_sdk_recv_all(h, 500);                  // 等待接收（超时 500μs）
xarm_sdk_get_arm_joint_states(h, states, 7); // 读取关节状态
```

---

#### 4.3.7 `xarm_sdk_recv_all` — 接收反馈帧

```c
int xarm_sdk_recv_all(
    xarm_sdk_handle_t h,
    int               timeout_us  // 超时时间（微秒）
);
```

**参数**：
- `timeout_us`：等待反馈帧的超时时间，单位微秒。建议值：`500`（500μs = 0.5ms）

**说明**：接收来自所有电机的反馈帧，更新内部状态缓存。超时不是错误，仅表示等待时间到。

> **注意**：`recv_all` 超时值不要设置过小（<200μs），否则反馈帧可能未全部到达，导致状态更新不完整。

---

#### 4.3.8 `xarm_sdk_arm_mit_control` — 关节 MIT 控制

```c
int xarm_sdk_arm_mit_control(
    xarm_sdk_handle_t           h,       // SDK 句柄
    const xarm_sdk_mit_param_t* params,  // MIT 参数数组，长度为 count
    int                         count    // 关节数量（通常 7）
);
```

**MIT 控制方程**：
$$\tau = K_p \cdot (q_{target} - q_{current}) + K_d \cdot (\dot{q}_{target} - \dot{q}_{current}) + \tau_{ff}$$

| 参数 | 描述 | 典型范围 |
|------|------|---------|
| `pos` | 目标位置 $q_{target}$（rad） | `[-π, π]` |
| `vel` | 目标速度 $\dot{q}_{target}$（rad/s） | `[-10, 10]` |
| `kp` | 位置刚度增益 $K_p$ | `0 ~ 500` |
| `kd` | 速度阻尼增益 $K_d$ | `0 ~ 20` |
| `torque` | 前馈力矩 $\tau_{ff}$（Nm） | `[-20, 20]` |

**重力补偿模式示例**（纯力矩控制，kp=kd=0）：
```c
xarm_sdk_mit_param_t params[7];
for (int i = 0; i < 7; i++) {
    params[i].pos = 0.0f;
    params[i].vel = 0.0f;
    params[i].kp  = 0.0f;
    params[i].kd  = 1.0f;   // 阻尼防止飘动
    params[i].torque = gravity_torque[i];  // 外部计算的重力补偿力矩
}
xarm_sdk_arm_mit_control(h, params, 7);
```

---

#### 4.3.9 `xarm_sdk_gripper_mit_control` — 夹爪 MIT 控制

```c
int xarm_sdk_gripper_mit_control(
    xarm_sdk_handle_t           h,      // SDK 句柄
    const xarm_sdk_mit_param_t* param   // 夹爪 MIT 参数（单个）
);
```

---

#### 4.3.10 `xarm_sdk_gripper_open` / `xarm_sdk_gripper_close`

```c
int xarm_sdk_gripper_open(xarm_sdk_handle_t h);
int xarm_sdk_gripper_close(xarm_sdk_handle_t h);
```

**说明**：以预设参数控制夹爪完全张开/完全闭合。内部实际调用 `xarm_sdk_gripper_mit_control`，预设合适的 `pos/kp/kd`。

---

#### 4.3.11 `xarm_sdk_get_arm_joint_states` — 读取关节状态

```c
int xarm_sdk_get_arm_joint_states(
    xarm_sdk_handle_t       h,       // SDK 句柄
    xarm_sdk_joint_state_t* states,  // 输出状态数组
    int                     count    // 数组长度（通常 7）
);
```

**说明**：从内部缓存读取最近一次 `recv_all` 收到的关节状态。不会触发新的 CAN 通信。

---

#### 4.3.12 `xarm_sdk_get_gripper_state` — 读取夹爪状态

```c
int xarm_sdk_get_gripper_state(
    xarm_sdk_handle_t         h,      // SDK 句柄
    xarm_sdk_gripper_state_t* state   // 输出夹爪状态
);
```

---

#### 4.3.13 `xarm_sdk_get_last_error` — 获取最近错误信息

```c
int xarm_sdk_get_last_error(
    char* buffer,     // 输出字符串缓冲区
    int   buffer_len  // 缓冲区长度
);
```

**说明**：线程局部存储，每个线程独立维护最近错误信息。

---

#### 4.3.14 `xarm_sdk_destroy` — 销毁句柄

```c
int xarm_sdk_destroy(xarm_sdk_handle_t h);
```

**说明**：释放句柄关联的所有资源，包括 CAN socket 和内部分配的内存。销毁后句柄不可再使用。


### 4.4 产物目录结构

```
publish/xarm_can/package/
├── include/
│   ├── xarm_can_sdk.h        ← 对外 C ABI 头文件
│   └── xarm_sdk_export.h     ← 符号导出宏
├── lib/
│   ├── libxarm_can_sdk.so    ← SDK 桥接层动态库
│   └── libxarm_can_sdk.so.1  ← SONAME 软链接（必须存在）
├── libexec/
│   ├── setup_can_interfaces.sh    ← CAN 接口初始化脚本
│   ├── set_zero.sh                ← 零点校准脚本
│   ├── configure_socketcan.sh     ← SocketCAN 配置
│   └── configure_socketcan_4_arms.sh
└── examples/
    ├── sdk_cpp_basic_test.cpp
    └── sdk_python_basic_test.py
```

> **SONAME 注意事项**：`libxarm_can_sdk.so.1` 软链接必须存在，否则 `dlopen` 会因找不到 SONAME 而失败。`build_publish_all.sh` 会自动创建此软链接。

---

## 5. xarm_teleop SDK 详细设计

### 5.1 改造背景与动机

原始 `xarm_teleop` 直接依赖 `xarm::can::socket::XArm` C++ 内部类型：

```cpp
// 改造前（直接使用内部 C++ 类）
#include <xarm/can/socket/xarm.hpp>
xarm::can::socket::XArm* xarm_ = new xarm::can::socket::XArm("can0", true);
```

存在问题：
1. 依赖 C++ 内部头文件，无法做 ABI 稳定封装
2. 核心控制代码完全暴露，无法保护知识产权
3. 上下层耦合，底层改动会影响 teleop 编译

改造目标：
1. 将底层调用切换到 `xarm_can_sdk.h` C ABI
2. 将核心实现封装进 `libxarm_teleop_lib.so`
3. 对外只暴露 `xarm_teleop_sdk.h` 头文件

### 5.2 改造架构

```
调用方（launch 脚本 / xarm_ui）
        │
        │ 调用
        ▼
可执行文件：unilateral_control / unilateral_ros2
        │
        │ 链接
        ▼
libxarm_teleop_lib.so（对外接口：xarm_teleop_sdk.h）
        │  ← 此处是隐藏边界：.cpp 源码不对外暴露
        │ 链接
        ▼
libxarm_can_sdk.so（xarm_can_sdk.h）
        │
        ▼
libxarm_can.so（内部）→ SocketCAN → 电机
```

### 5.3 完整 API 说明

#### 5.3.1 句柄与错误码

```c
typedef void* xarm_teleop_handle_t;

// 错误码
#define XARM_TELEOP_OK                    0
#define XARM_TELEOP_ERR_INVALID_ARGUMENT  (-2)
#define XARM_TELEOP_ERR_INVALID_STATE     (-3)
#define XARM_TELEOP_ERR_EXCEPTION         (-4)
```

---

#### 5.3.2 `xarm_teleop_create_unilateral` — 创建单边遥操作控制器

```c
int xarm_teleop_create_unilateral(
    const char*             can_leader,          // leader 臂 CAN 接口，如 "can0"
    const char*             can_follower,         // follower 臂 CAN 接口，如 "can1"
    const char*             leader_urdf_path,     // leader 臂 URDF 文件绝对路径
    const char*             follower_urdf_path,   // follower 臂 URDF 文件绝对路径
    const char*             arm_side,             // "left_arm" 或 "right_arm"
    xarm_teleop_handle_t*   out                   // 输出句柄
);
```

**参数说明**：
- `can_leader`：operator（操作者）手持的主臂 CAN 接口
- `can_follower`：跟随执行的从臂 CAN 接口  
- `leader_urdf_path`：用于计算主臂重力补偿的 URDF 模型路径
- `follower_urdf_path`：用于计算从臂重力补偿的 URDF 模型路径
- `arm_side`：当前使用的臂侧，影响重力补偿方向（`"left_arm"` 或 `"right_arm"`）

**单边遥操作语义**：
- Leader 臂：施加重力补偿，使操作者能自由移动
- Follower 臂：跟随 Leader 的关节位置
- **单向同步**：follower.reference = leader.response（Leader 不受 Follower 影响）

---

#### 5.3.3 `xarm_teleop_create_bilateral` — 创建双边遥操作控制器

```c
int xarm_teleop_create_bilateral(
    const char*             can_leader,
    const char*             can_follower,
    const char*             leader_urdf_path,
    const char*             follower_urdf_path,
    const char*             arm_side,
    xarm_teleop_handle_t*   out
);
```

**双边遥操作语义**：
- Leader 臂：施加重力补偿 + 感受从臂阻力反馈
- Follower 臂：跟随 Leader，并将受力反馈给 Leader
- 适合需要"力反馈"的精细操作场景

---

#### 5.3.4 `xarm_teleop_create_gravity_comp` — 创建重力补偿控制器

```c
int xarm_teleop_create_gravity_comp(
    const char*             can_if,         // CAN 接口
    const char*             urdf_path,      // URDF 模型路径
    const char*             arm_side,       // "left_arm" 或 "right_arm"
    xarm_teleop_handle_t*   out
);
```

**重力补偿语义**：
- 仅对单臂施加重力补偿
- 使操作者可以自由拖动机械臂（零力感）
- 常用于示教模式数据采集

---

#### 5.3.5 `xarm_teleop_start` — 启动控制循环

```c
int xarm_teleop_start(xarm_teleop_handle_t h);
```

**说明**：
- 启动内部控制线程（leader、follower、admin 三线程）
- 非阻塞，返回后控制循环在后台运行
- 调用前必须已创建句柄

---

#### 5.3.6 `xarm_teleop_stop` — 请求停止

```c
int xarm_teleop_stop(xarm_teleop_handle_t h);
```

**说明**：
- 设置停止标志，控制循环在下一个周期检测到后安全退出
- 可在信号处理器（`SIGINT` 等）中调用
- 非阻塞，停止完成前返回

---

#### 5.3.7 `xarm_teleop_wait` — 等待停止完成

```c
int xarm_teleop_wait(xarm_teleop_handle_t h);
```

**说明**：阻塞等待所有内部线程退出。通常在 `xarm_teleop_stop` 后调用。

---

#### 5.3.8 `xarm_teleop_is_running` — 查询运行状态

```c
int xarm_teleop_is_running(xarm_teleop_handle_t h);
```

**返回值**：`1` = 运行中，`0` = 已停止，`< 0` = 错误

---

#### 5.3.9 `xarm_teleop_destroy` — 销毁控制器

```c
int xarm_teleop_destroy(xarm_teleop_handle_t h);
```

**说明**：释放所有资源，包括 CAN 句柄和线程资源。销毁前应先调用 `stop` 和 `wait`。

---

#### 5.3.10 `xarm_teleop_set_joint_state_callback` — 设置关节状态回调

```c
typedef void (*xarm_teleop_joint_state_cb)(
    const float* positions,   // 7 个关节位置（rad）
    const float* velocities,  // 7 个关节速度（rad/s）
    const float* torques,     // 7 个关节力矩（Nm）
    void*        userdata     // 用户数据指针
);

int xarm_teleop_set_joint_state_callback(
    xarm_teleop_handle_t        h,
    xarm_teleop_joint_state_cb  cb,
    void*                       userdata
);
```

**说明**：注册回调函数，每个控制周期（约 2ms）被调用一次，传入最新关节状态。用于 ROS2 集成发布 `/joint_states` 话题。

---

#### 5.3.11 `xarm_teleop_go_home` — 回零

```c
int xarm_teleop_go_home(xarm_teleop_handle_t h);
```

**说明**：控制机械臂执行 `AdjustPosition`（回零插值），使关节回到初始零点位置。回零期间阻塞。

---

#### 5.3.12 `xarm_teleop_get_last_error` / `xarm_teleop_version`

```c
int xarm_teleop_get_last_error(char* buffer, int buffer_len);
const char* xarm_teleop_version(void);
```

**说明**：`version()` 返回版本字符串如 `"1.0.0"`。

### 5.4 三线程模型

xarm_teleop 内部使用三线程架构（500Hz 控制频率）：

```
┌─────────────────────────────────────────────────────────────────┐
│                        遥操作控制系统                              │
│                                                                  │
│  ┌──────────────┐                                               │
│  │ Leader 线程  │ ← 每 2ms 执行一次（500Hz）                   │
│  │ run_leader   │   读取 Leader 真实位置 → 更新 response        │
│  │ _loop()      │   发送重力补偿/控制力矩给 Leader 臂           │
│  └──────────────┘                                               │
│         │ 写 leader.response                                    │
│         ▼                                                       │
│  ┌──────────────────────────────────────┐                      │
│  │ Admin 线程（每 2ms）                  │                      │
│  │ 单向同步：                            │                      │
│  │   follower.reference = leader.response│                      │
│  │ （Leader 不受 Follower 影响）         │                      │
│  └──────────────────────────────────────┘                      │
│         │ 写 follower.reference                                 │
│         ▼                                                       │
│  ┌──────────────┐                                               │
│  │ Follower 线程│ ← 每 2ms 执行一次（500Hz）                   │
│  │ run_follower │   读取 follower.reference → 计算跟随力矩      │
│  │ _loop()      │   发送控制力矩给 Follower 臂                  │
│  └──────────────┘                                               │
└─────────────────────────────────────────────────────────────────┘
```

**关键实现细节**：
- 使用 `CLOCK_MONOTONIC + TIMER_ABSTIME` 绝对定时，保证 500Hz 精确频率
- 启动时先创建 Leader 和 Follower 线程，延迟 20ms 后再创建 Admin 线程（等待首次状态更新完成）
- AdjustPosition 结束后同时设置 `reference` 和 `response`（防止初值不一致）

### 5.5 失控问题根因与解决方案

#### 5.5.1 问题现象

单边遥操作 AdjustPosition（回零）完成后，机械臂不停止，反而向更大角度加速运动，失控。

#### 5.5.2 三个根本原因

**原因一：`response` 未初始化**

```cpp
// 错误代码（修改前）
bool Control::AdjustPosition(void) {
    // ... 220步插值运动 ...
    robot_state_->arm_state().set_all_references(joint_arm_final);  // ✅ 设置了 reference
    // ❌ 缺少 set_all_responses！
}
// 结果：AdjustPosition 结束时 reference = 36度，response = 0（默认值）
// Admin 线程读到 response=0，设置对方 reference=0，产生大角度偏差
```

**原因二：Admin 线程启动过早**

三个线程几乎同时创建，Admin 可能在 Leader/Follower 首次更新 response 之前就读取了 response=0 的旧值。

**原因三：双向同步的正反馈**

```cpp
// 错误的双向同步（修改前）
leader.reference  = follower.response;  // Leader 被 Follower 拖拽
follower.reference = leader.response;  // Follower 跟随 Leader
// 任何一侧漂移都会被放大，形成正反馈振荡
```

#### 5.5.3 解决方案（三处修改）

**修改一：AdjustPosition 同时初始化 reference 和 response**

```cpp
bool Control::AdjustPosition(void) {
    // ...
    robot_state_->arm_state().set_all_references(joint_arm_final);
    robot_state_->arm_state().set_all_responses(joint_arm_final);   // ✅ 新增
    robot_state_->hand_state().set_all_references(joint_hand_final);
    robot_state_->hand_state().set_all_responses(joint_hand_final); // ✅ 新增
}
```

**修改二：改为单向同步**

```cpp
// 正确的单向同步（修改后）
inline void sync_references(TeleopSession &sess) {
    auto leader_arm_resp = sess.leader_state->arm_state().get_all_responses();
    // 只设置 Follower 的目标，Leader 不受 Follower 影响
    sess.follower_state->arm_state().set_all_references(leader_arm_resp);
}
```

**修改三：延迟 Admin 线程启动**

```cpp
inline void start_dual_arm_threads(TeleopSession *sess) {
    sess->running.store(true);
    sess->leader_worker   = std::thread([sess]() { run_leader_loop(sess); });
    sess->follower_worker = std::thread([sess]() { run_follower_loop(sess); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));  // ✅ 等待首次更新
    sess->admin_worker = std::thread([sess]() { run_admin_loop(sess); });
}
```

### 5.6 产物目录结构

```
publish/modules/src/xarm_teleop/
├── include/
│   └── xarm_teleop_sdk.h         ← 对外 C ABI 头文件
├── config/
│   ├── leader.yaml               ← Leader 臂控制参数（kp/kd/重力补偿）
│   └── follower.yaml             ← Follower 臂控制参数
├── control/
│   ├── xarm_unilateral_control.cpp    ← 单边遥操作主程序入口
│   └── xarm_unilateral_control_ros2.cpp  ← ROS2 版主程序入口
├── src/
│   └── xarm_teleop_sdk_impl.cpp  ← SDK 实现（可选，允许用户重编译）
├── script/
│   ├── launch_unilateral.sh      ← 单边遥操作启动脚本
│   └── launch_unilateral_ros2.sh ← ROS2 版启动脚本
└── prebuilt/
    └── xarm_teleop/
        └── lib/
            └── libxarm_teleop_lib.so  ← 预编译核心库
```

---

## 6. xarm_ros2 模块设计

### 6.1 模块构成

xarm_ros2 由以下 ROS2 包组成：

| 包名 | 功能 |
|------|------|
| `xarm_hardware` | 实现 `ros2_control` 的 Hardware Interface，底层调用 `xarm_can_sdk.h` |
| `xarm_bringup` | 提供 launch 文件和 ROS2 节点启动逻辑 |
| `xarm_description` | URDF/Xacro 模型文件，提供运动学模型 |
| `xarm_bimanual_moveit_config` | MoveIt2 双臂配置 |

### 6.2 控制架构

```
ROS2 应用（MoveIt2 / 用户节点）
        │ /joint_trajectory_action
        ▼
joint_trajectory_controller（ros2_control）
        │ write()
        ▼
xarm_hardware（Hardware Interface）
        │ xarm_sdk_arm_mit_control()
        ▼
libxarm_can_sdk.so → CAN 总线 → 电机
```

### 6.3 发布结构

```
publish/modules/src/
├── xarm_ros2/       ← xarm_hardware + xarm_bringup + xarm_bimanual_moveit_config
└── xarm_description/
```

---

## 7. lerobot_collector 模块

### 7.1 模块功能概述

`lerobot_collector` 是 x_air 项目中用于**机器人学习数据采集**和**策略部署推理**的模块，包含三个独立的 Python 脚本：

| 脚本文件 | 功能 | 典型使用场景 |
|----------|------|-------------|
| `xarm_ros2_record.py` | 通过 ROS2 话题采集机器人演示数据，存储为 LeRobot 格式数据集 | 人类示教阶段，遥操作时采集数据 |
| `xarm_deploy_direct.py` | 加载训练好的策略网络，直接通过 CAN 总线控制机械臂执行推理 | 模型训练完成后，部署验证阶段 |
| `visualize_episode.py` | 可视化已采集的 LeRobot 数据集中的某一 episode | 数据审查、调试 |

### 7.2 模块架构

```
lerobot_collector/
├── xarm_ros2_record.py      # 数据采集脚本（依赖 ROS2）
├── xarm_deploy_direct.py    # 策略推理部署脚本（依赖 CAN 硬件）
└── visualize_episode.py     # 数据可视化脚本
```

**xarm_ros2_record.py 数据架构：**

```
XArmROSCollector (ROS2 Node)
  ├── 订阅 /cam_chest/.../color/image_raw            （胸部相机）
  ├── 订阅 /cam_wrist_{side}/.../color/image_rect_raw （手腕相机，可选）
  ├── 订阅 /xarm_{side}_leader/arm/position          （主臂关节角度 → action）
  ├── 订阅 /xarm_{side}_leader/hand/position         （主臂夹爪 → action）
  ├── 订阅 /xarm_{side}_follower/arm/position        （从臂关节角度 → state）
  ├── 订阅 /xarm_{side}_follower/hand/position       （从臂夹爪 → state）
  └── 定时器 (fps Hz) → 将当前帧写入 LeRobotDataset
```

数据格式（8 维）：
- `observation.state`：从臂 7 关节位置 + 1 夹爪位置（rad）
- `action`：主臂 7 关节位置 + 1 夹爪位置（rad）
- `observation.images.cam_chest`：胸部相机 RGB，(3, 480, 640)，video 格式

**xarm_deploy_direct.py 推理架构：**

```
XArmDirectDeployer (ROS2 Node)
  ├── 初始化 CAN 硬件（import xarm_can → Python .so 扩展）
  ├── 加载策略网络（lerobot.policies.factory）
  ├── 订阅 ROS2 相机话题
  └── 控制循环：策略推理（fps Hz）→ 关节角度插值 → CAN MIT 控制（500Hz）
```

### 7.3 与 xarm_teleop 的关系

```
xarm_teleop（遥操作控制）          lerobot_collector（数据采集）
─────────────────────────         ─────────────────────────────
启动 ROS2 版本后发布话题：          xarm_ros2_record.py 同时订阅：
  /xarm_{side}_leader/arm/position    ← leader 关节位置（作为 action）
  /xarm_{side}_follower/arm/position  ← follower 关节位置（作为 state）
```

**标准工作流程：**

| 阶段 | 需要启动的组件 |
|------|--------------|
| 数据采集 | xarm_teleop（ROS2 版） + multi_realsense + xarm_ros2_record.py |
| 策略训练 | LeRobot 框架（离线，不在本模块） |
| 策略部署 | xarm_deploy_direct.py（仅需 CAN 硬件，不需要 xarm_teleop） |

### 7.4 前置依赖

**Python 依赖：**

| 依赖包 | 作用 | 安装方式 |
|--------|------|---------|
| `rclpy` | ROS2 Python 接口 | 随 ROS2 安装 |
| `lerobot` (v0.4.4+) | 数据集和策略框架 | `pip install lerobot` |
| `xarm_can` | CAN 硬件控制（Python C 扩展 .so） | 随 publish 打包或源码编译 |
| `torch` | PyTorch，策略推理 | `pip install torch` |

**xarm_can Python 扩展说明：**

`xarm_deploy_direct.py` 内部 `import xarm_can as oa`，这是 xarm_can 的 Python C 扩展（编译产物 `.so`），**不是** `libxarm_can_sdk.so`。两者是独立的发布形态：

| 发布形态 | 用途 | 位置 |
|---------|------|------|
| `libxarm_can_sdk.so` | C/C++ 调用，供 xarm_teleop、xarm_ros2 使用 | `publish/xarm_can/package/lib/` |
| `xarm_can.cpython-310-*.so` | Python 直接导入，供 lerobot_collector 使用 | `publish/lerobot_collector/lib/` |

**lerobot API 路径变更（v0.4.4）：**

```python
# 旧 API（v0.3.x，已废弃）
from lerobot.constants import ACTION     # ❌ 模块不存在

# 新 API（v0.4.4）
from lerobot.utils.constants import ACTION  # ✅ 正确路径
```

### 7.5 如何运行

**环境准备：**

```bash
source /opt/ros/humble/setup.bash
# 如果系统未安装 xarm_can，需加入 PYTHONPATH
export PYTHONPATH=/path/to/publish/lerobot_collector/lib:$PYTHONPATH
```

**数据采集（xarm_ros2_record.py）：**

前置条件：xarm_teleop（ROS2 版）和 multi_realsense 节点已启动。

```bash
python3 xarm_ros2_record.py \
    --repo-id myuser/xarm_dataset \
    --root ~/lerobot_datasets \
    --single-task "pick and place" \
    --arm-side right_arm \
    --fps 30
```

| 按键 | 动作 |
|------|------|
| `r` | 开始/停止录制当前 episode |
| `h` | 发送机器人回零点指令 |
| `n` | 保存当前 episode 并回零点 |
| `q` | 保存并退出 |

**策略推理部署（xarm_deploy_direct.py）：**

```bash
python3 xarm_deploy_direct.py \
    --policy-path ~/models/my_policy_checkpoint \
    --fps 30 \
    --can-interface can1
```

**数据可视化（visualize_episode.py）：**

```bash
python3 visualize_episode.py \
    --repo-id myuser/xarm_dataset \
    --episode-index 0 \
    --root ~/lerobot_datasets
```

### 7.6 发布目录结构

```
publish/lerobot_collector/
├── xarm_ros2_record.py      # 数据采集脚本
├── xarm_deploy_direct.py    # 策略推理部署脚本
├── visualize_episode.py     # 数据可视化脚本
└── lib/
    └── xarm_can.cpython-310-aarch64-linux-gnu.so  # xarm_can 编译产物（不暴露源码）
```

在 publish 目录下运行：

```bash
cd /path/to/publish/lerobot_collector

# 系统已安装 xarm_can，直接运行
python3 xarm_ros2_record.py --repo-id myuser/dataset --root ~/data

# 系统未安装 xarm_can，使用打包版本
PYTHONPATH=$(pwd)/lib python3 xarm_deploy_direct.py --policy-path ~/model
```

`build_publish_all.sh` 会自动将 `xarm_can.so` 复制到 `publish/lerobot_collector/lib/`，确保接收方无需知道源码实现即可直接运行。

---

## 8. multi_realsense 模块

### 8.1 模块功能概述

`multi_realsense` 是负责**多路 Intel RealSense 相机**管理的 ROS2 功能包，能够同时启动最多 3 个相机节点，将图像发布为标准 ROS2 话题供 `lerobot_collector` 订阅使用。

**支持的相机配置：**

| 角色 | 相机名称 | 分辨率 | 型号 | 典型话题 |
|------|----------|--------|------|---------|
| 胸部全局相机 | `cam_chest` | 640×480 @ 30fps | D435 | `/cam_chest/cam_chest/color/image_raw` |
| 左手腕相机 | `cam_wrist_left` | 848×480 @ 30fps | D405 | `/cam_wrist_left/cam_wrist_left/color/image_rect_raw` |
| 右手腕相机 | `cam_wrist_right` | 848×480 @ 30fps | D405 | `/cam_wrist_right/cam_wrist_right/color/image_rect_raw` |

### 8.2 模块架构

```
multi_realsense/
├── CMakeLists.txt
├── package.xml                   # 依赖 realsense2_camera
├── config/
│   └── cam_chest.yaml
├── launch/
│   ├── multi_cameras.launch.py   # 多相机启动（最多3个，支持手动/自动序列号）
│   └── single_camera.launch.py   # 单相机启动（测试用）
└── scripts/
    └── check_cameras.py          # 检测已连接的 RealSense 相机
```

**multi_cameras.launch.py 设计要点：**
- 支持手动指定序列号或自动检测两种模式
- 仅开启彩色（RGB）图像流，关闭深度/红外/IMU（降低带宽）
- `respawn=True`：相机断连时自动重启
- 每个相机在独立 namespace 下发布，如 `/cam_chest/cam_chest/color/image_raw`

### 8.3 如何运行

**安装依赖：**

```bash
sudo apt install ros-humble-realsense2-camera ros-humble-librealsense2
```

**编译：**

```bash
cd /path/to/publish/modules
source /opt/ros/humble/setup.bash
colcon build --packages-select multi_realsense
source install/setup.bash
```

**查看相机序列号：**

```bash
rs-enumerate-devices -s
# 或
ros2 run multi_realsense check_cameras.py
```

**启动多相机（指定序列号）：**

```bash
ros2 launch multi_realsense multi_cameras.launch.py \
    serial_chest:=123456789 \
    serial_left:=987654321 \
    serial_right:=111222333
```

只有胸部相机时（仅启动1个）：

```bash
ros2 launch multi_realsense multi_cameras.launch.py \
    serial_chest:=123456789
```

**验证话题：**

```bash
ros2 topic hz /cam_chest/cam_chest/color/image_raw
ros2 topic list | grep cam
```

**Launch 参数：**

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `serial_chest` | `''` | 胸部相机序列号（空则不启动该相机） |
| `serial_left` | `''` | 左手腕相机序列号 |
| `serial_right` | `''` | 右手腕相机序列号 |
| `auto_detect` | `false` | 自动检测并分配序列号（顺序不确定，推荐手动指定） |

### 8.4 发布目录结构

```
publish/modules/src/multi_realsense/
├── CMakeLists.txt
├── package.xml
├── config/
│   └── cam_chest.yaml
├── launch/
│   ├── multi_cameras.launch.py
│   └── single_camera.launch.py
└── scripts/
    └── check_cameras.py
```

`multi_realsense` 随 `publish/modules/` 一起发布，编译方式与 `xarm_teleop`、`xarm_ros2` 完全相同（colcon build）。

---

## 9. xarm_ui 路径适配设计

`xarm_ui/app.py` 需要调用 CAN 配置脚本，SDK 化后脚本位置发生变化，引入双重查找策略：

```python
def find_can_setup_script(name: str) -> Optional[Path]:
    """按优先级查找 CAN 配置脚本"""
    candidates = [
        # 1. SDK 环境变量
        Path(os.environ.get("XARM_SDK_ROOT", "")) / "libexec" / name,
        # 2. SDK 开发侧产物
        PROJECT_ROOT / "src" / "xarm_can" / "sdk" / "package" / "libexec" / name,
        # 3. 源码 setup 目录（开发回退）
        PROJECT_ROOT / "src" / "xarm_can" / "setup" / name,
    ]
    for path in candidates:
        if path.exists():
            return path
    return None
```

**涉及修改的 API 路由**：

| 路由 | 脚本 | 修改方式 |
|------|------|----------|
| `POST /api/can/setup` | `setup_can_interfaces.sh` | 用 `find_can_setup_script()` 替换硬编码路径 |
| `POST /api/can/setzero` | `set_zero.sh` | 同上 |

---

## 10. 模块改造总览

| 模块 | 历史依赖 | 改造方式 | 是否隐藏源码 | 进入发布主线 |
|------|----------|----------|-------------|-------------|
| xarm_can | 自身是 CAN 能力提供者 | C ABI 封装 → `libxarm_can_sdk.so` | ✅ 是 | ✅ `publish/xarm_can/package` |
| xarm_ros2 | 依赖原始 C++ CAN 库 | 切换到 `xarm_can_sdk.h` | ⬜ 不要求 | ✅ `publish/modules/src` |
| xarm_description | 无 CAN 依赖 | 仅作为模型依赖 | ❌ 否 | ✅ `publish/modules/src` |
| xarm_teleop | 依赖原始 C++ CAN 库 | C ABI 封装 → `libxarm_teleop_lib.so` | ✅ 是 | ✅ `publish/modules/src` |
| lerobot_collector | `import xarm_can`（C 扩展） | Python xarm_can.so 随包发布 | ⬜ 可选 | ✅ `publish/lerobot_collector/` |
| xarm_ui | 间接依赖（调用脚本） | 多路径查找适配 | ❌ 否 | ❌ 非主线 |
| xarm_ik | 无 CAN 依赖 | 独立 Python 模块 | ⬜ 可选 | ❌ 未纳入当前主线 |
| multi_realsense | 无 CAN 依赖 | 独立 ROS2 传感器模块 | ❌ 否 | ✅ `publish/modules/src/multi_realsense/` |

---

## 11. 构建与发布系统

### 11.1 build_publish_all.sh 流程

`src/build_publish_all.sh` 是统一构建发布入口：

```
1. （可选）构建 xarm_can SDK
   cd src/xarm_can && ./build_sdk.sh

2. 构建 ROS2 包（colcon）
   colcon build --base-paths src \
     --packages-select xarm_ros2 xarm_description xarm_teleop xarm_bringup ...

3. 复制 xarm_can SDK 到 publish/
   cp -r src/xarm_can/sdk/package/ publish/xarm_can/package/
   # 创建 SONAME 软链接（关键！）
   cd publish/xarm_can/package/lib && ln -sf libxarm_can_sdk.so libxarm_can_sdk.so.1

4. 复制 ROS2 三模块到 publish/modules/
   从 install/ 复制 xarm_ros2、xarm_description 运行时资产
   从 install/xarm_teleop 复制 prebuilt 运行时资产（lib/bin/share）

5. 裁剪 xarm_teleop（最小交付面）
   删除：bilateral/gravity 脚本、多余 control cpp、build/install/log/.vscode
   保留：unilateral_control、launch 脚本、prebuilt so、SDK 头文件

6. 用 src/xarm_teleop/script 覆盖 publish 中的脚本（保证最新）

7. 确保脚本执行权限
   chmod +x publish/modules/src/xarm_teleop/script/*.sh
   chmod +x publish/modules/src/xarm_teleop/start_xarm_teleop.sh
```

**命令行选项**：
- `--skip-sdk-build`：跳过 xarm_can SDK 编译（已有产物时使用）
- `--skip-ros2-build`：跳过 colcon 构建（仅刷新脚本/发布结构时使用）

### 11.2 发布目录结构

```
publish/
├── xarm_can/
│   └── package/                  ← xarm_can SDK（独立交付）
│       ├── include/
│       ├── lib/
│       │   ├── libxarm_can_sdk.so
│       │   └── libxarm_can_sdk.so.1  ← SONAME 软链接
│       └── libexec/
├── modules/
│   └── src/                      ← 四模块源码（colcon 构建入口）
│       ├── xarm_ros2/
│       ├── xarm_description/
│       ├── xarm_teleop/
│       │   ├── include/xarm_teleop_sdk.h
│       │   ├── config/
│       │   ├── control/          ← 最小 control 集（仅 unilateral）
│       │   ├── src/              ← xarm_teleop_sdk_impl.cpp
│       │   ├── script/
│       │   └── prebuilt/         ← 预编译 libxarm_teleop_lib.so
│       └── multi_realsense/      ← 多路 RealSense 相机管理
└── lerobot_collector/            ← lerobot 数据采集与部署
```

### 11.3 colcon 构建规范

**避免重复包名**：始终使用 `--base-paths src` 限定搜索路径：

```bash
colcon build --base-paths src \
  --packages-select xarm_hardware xarm_bringup xarm_description xarm_teleop \
  --symlink-install
```

不要直接在项目根目录执行 `colcon build`，否则 `src/xarm_teleop` 和 `publish/modules/src/xarm_teleop` 会产生重复包名冲突。

---

## 12. 接口稳定性约定

### 12.1 稳定接口（Stable API）

以下接口已冻结，不会出现不向后兼容的变更：

- `xarm_can_sdk.h` 中所有函数签名
- `xarm_teleop_sdk.h` 中所有函数签名
- `xarm_can_sdk_adapter.py` 对外暴露的类/方法

### 12.2 不稳定接口（内部实现）

以下属于内部实现，可能随版本变化：

- `libxarm_can.so` 内部 C++ 类（`xarm::can::socket::XArm` 等）
- `xarm_teleop_sdk_impl.cpp` 内部实现细节
- `TeleopSession` 结构体

### 12.3 版本约定

- SDK 版本号格式：`MAJOR.MINOR.PATCH`
- 相同 MAJOR 版本内保证向后兼容
- MAJOR 版本变更可能引入不向后兼容的 API 变更

---

## 13. 二次开发指南

### 13.1 使用 xarm_can SDK（C/C++）

```bash
# 编译时链接
gcc -I/path/to/publish/xarm_can/package/include \
    -L/path/to/publish/xarm_can/package/lib \
    -lxarm_can_sdk \
    my_app.c -o my_app

# 运行时设置库路径
export LD_LIBRARY_PATH=/path/to/publish/xarm_can/package/lib:$LD_LIBRARY_PATH
```

### 13.2 使用 xarm_can SDK（Python）

```python
# 设置 SDK 路径
import os
os.environ["XARM_SDK_ROOT"] = "/path/to/publish/xarm_can/package"

# 使用适配层
import sys
sys.path.insert(0, "/path/to/lerobot_collector")
import xarm_can_sdk_adapter as oa

arm = oa.XArm("can0", True)
```

### 13.3 使用 xarm_teleop SDK（C）

```c
#include "xarm_teleop_sdk.h"

xarm_teleop_handle_t h = NULL;

// 创建单边遥操作控制器
xarm_teleop_create_unilateral(
    "can0", "can1",
    "/path/to/leader.urdf", "/path/to/follower.urdf",
    "right_arm", &h
);

// 设置关节状态回调（可选）
xarm_teleop_set_joint_state_callback(h, my_callback, NULL);

// 启动（非阻塞）
xarm_teleop_start(h);

// 等待 Ctrl+C
// ...

// 停止
xarm_teleop_stop(h);
xarm_teleop_wait(h);
xarm_teleop_destroy(h);
```

### 13.4 完整调用时序

```
创建句柄 (create_unilateral/bilateral/gravity_comp)
    │
    ├── [可选] 设置关节状态回调 (set_joint_state_callback)
    │
    ▼
启动控制循环 (start)
    │
    │ 控制循环运行中（500Hz）：
    │   - Leader 线程：读取 → 更新 response → 发送力矩
    │   - Admin 线程：follower.reference = leader.response
    │   - Follower 线程：读取 reference → 计算力矩 → 发送
    │
    │ 按 Ctrl+C 或外部信号
    │
    ▼
请求停止 (stop)
    │
    ▼
等待完成 (wait)
    │
    ▼
销毁资源 (destroy)
```

### 13.5 开发注意事项

1. **CAN 接口必须先初始化**：在运行任何 SDK 程序前，需先执行 `setup_can_interfaces.sh`
2. **URDF 路径必须是绝对路径**：相对路径在 launch 脚本中会自动转换
3. **libxarm_can_sdk.so.1 必须存在**：缺少此软链接会导致 `dlopen` 失败
4. **不要在回调函数中做耗时操作**：关节状态回调在控制线程中调用，耗时操作会破坏 500Hz 频率
5. **实时优先级**：如需 `SCHED_FIFO`，需在系统级配置权限，不要使用 `setcap`（会禁用 `LD_LIBRARY_PATH`）
