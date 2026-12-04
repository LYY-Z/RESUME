# 技术文档 — xarm_can SDK

> **版本**：SDK v1.1.0  |  **更新日期**：2026-04-30

---

## 1. 项目概述

`xarm_can` 是基于 SocketCAN（Linux）的机械臂控制库，通过 CAN 总线控制达妙（Damiao）系列无刷电机，支持 7 自由度关节控制和夹爪开合控制。

`xarm_can_sdk` 是在此基础上封装的 C ABI 动态库（`libxarm_can_sdk.so`），暴露纯 C 接口，供 C++、Python 等多语言二次开发使用，同时隐藏 C++ 内部实现细节。

---

## 2. 整体架构

### 2.1 层次结构

```
用户代码 (C++ Demo / Python / ROS2 节点)
        | C ABI
        v
libxarm_can_sdk.so        <- xarm_can_sdk.cpp 封装层（将 C++ 异常包装为 C 返回值）
        | C++ 调用
        v
xarm::can::socket::XArm           <- 顶层控制器
  +-- ArmComponent                <- 关节电机组（继承 DMDeviceCollection）
  |     +-- vector<Motor>         <- 7 个关节电机状态对象（内存连续，不可扩容）
  +-- GripperComponent            <- 夹爪电机组（继承 DMDeviceCollection）
  |     +-- unique_ptr<Motor>     <- 1 个夹爪电机状态对象
  +-- CANDeviceCollection         <- 主设备集合（分发 CAN 帧）
        +-- map<canid, CANDevice> <- 按 recv_can_id 索引的设备表
        |
        v
CANSocket                         <- SocketCAN 收发（Linux 内核接口）
```

### 2.2 数据流：发送 MIT 控制命令

```
xarm_sdk_arm_mit_control(h, params, 7)
  -> ctx->xarm->get_arm().mit_control_all(mit_params_vec)
  -> DMDeviceCollection::mit_control_all()
       -> 对每个 DMCANDevice 调用 mit_control_one(i, param)
       -> CanPacketEncoder::create_mit_control_command(motor, param)
            -> pack_mit_control_data() 将 q/dq/kp/kd/tau 编码为 8 字节
       -> DMCANDevice::create_can_frame(send_can_id, data)
       -> CANSocket::write_can_frame(frame)  <- 写入 Linux SocketCAN
```

### 2.3 数据流：接收电机状态回报

```
xarm_sdk_recv_all(h, 500)
  -> xarm->recv_all(500)
  -> while can_socket->is_data_available(500us):
         can_socket->read_can_frame(frame)
         master_can_device_collection->dispatch_frame_callback(frame)
           -> 按 frame.can_id 查表找到对应 DMCANDevice
           -> DMCANDevice::callback(frame)
                -> STATE 模式: parse_motor_state_data() 解码
                              motor_.update_state(q, dq, tau, ...)

xarm_sdk_get_arm_joint_states(h, states, 7)
  -> 遍历 arm->get_motors() 读取每个 Motor 的 state_q_/state_dq_/state_tau_
```

---

## 3. 目录结构说明

```
xarm_can/
+-- include/xarm/
|   +-- canbus/
|   |   +-- can_device.hpp           <- CANDevice 抽象基类（recv/send ID、callback）
|   |   +-- can_device_collection.hpp<- 设备集合，按 recv_id 路由帧到对应设备
|   |   +-- can_socket.hpp           <- SocketCAN 封装（open/read/write/select）
|   +-- damiao_motor/
|   |   +-- dm_motor.hpp             <- Motor 状态对象（pos/vel/torque）
|   |   +-- dm_motor_device.hpp      <- DMCANDevice：实现 callback，按模式解析帧
|   |   +-- dm_motor_device_collection.hpp <- DMDeviceCollection：批量操作接口
|   |   +-- dm_motor_control.hpp     <- 编解码器（CanPacketEncoder/Decoder）
|   |   +-- dm_motor_constants.hpp   <- 电机型号枚举、位置/速度/力矩限制表
|   +-- can/socket/
|       +-- xarm.hpp                 <- XArm 顶层控制器
|       +-- arm_component.hpp        <- ArmComponent（关节电机组）
|       +-- gripper_component.hpp    <- GripperComponent（夹爪，含 open/close 映射）
+-- src/xarm/                        <- 对应 .cpp 实现文件
+-- sdk/
|   +-- include/xarm_can_sdk.h       <- 对外 C ABI 头文件（用户唯一需要的接口）
|   +-- src/xarm_can_sdk.cpp         <- SDK 封装层实现
|   +-- package/
|   |   +-- lib/libxarm_can_sdk.so   <- 预编译动态库
|   |   +-- lib/libxarm_can_sdk.so.1 <- 软链接（SONAME 匹配，必须存在！）
|   |   +-- include/                 <- 对外头文件副本
|   |   +-- examples/                <- Demo 副本（与 sdk/examples/ 同步）
|   +-- examples/
|   |   +-- sdk_cpp_basic_test.cpp   <- C++ Demo
|   |   +-- sdk_python_basic_test.py <- Python Demo
|   +-- scripts/
|       +-- build_linux.sh           <- 编译 libxarm_can_sdk.so
|       +-- build_demo.sh            <- 编译 C++ Demo（携带正确 RPATH）
+-- examples/
    +-- demo.cpp                     <- 直接调用原始 C++ 接口的参考示例
```

---

## 4. 核心模块详解

### 4.1 CANSocket — CAN 总线底层收发

**文件**：`include/xarm/canbus/can_socket.hpp`

**职责**：封装 Linux SocketCAN，提供：
- `open_socket(interface, enable_fd)` — 打开 CAN 接口（支持标准 CAN 2.0 / CAN-FD）
- `write_can_frame` / `write_canfd_frame` — 发送帧到内核发送缓冲区
- `read_can_frame` / `read_canfd_frame` — 从内核接收缓冲区读取帧
- `is_data_available(timeout_us)` — 使用 `select()` 检查是否有数据，微秒级超时

`recv_all` 在此基础上循环读取直到超时无数据，一次性"排干"当前积累的所有待读帧。

---

### 4.2 Motor — 电机状态对象

**文件**：`include/xarm/damiao_motor/dm_motor.hpp`

**职责**：保存单个电机的运行状态（只读给用户，只写给回调）：

| 字段 | 含义 | 单位 |
|------|------|------|
| `state_q_` | 位置 | rad |
| `state_dq_` | 速度 | rad/s |
| `state_tau_` | 力矩 | Nm |
| `state_tmos_` | MOS 管温度 | °C |
| `state_trotor_` | 转子温度 | °C |

`update_state()` 是 `protected` 方法，只有 `DMCANDevice`（通过 `friend class`）才能调用，
确保状态只由 CAN 帧回调更新，外部代码无法随意修改。

---

### 4.3 DMCANDevice — CAN 设备（发送命令 + 解析回报）

**文件**：`include/xarm/damiao_motor/dm_motor_device.hpp`

**职责**：
- 继承 `CANDevice`，持有 `Motor&`（引用，指向 ArmComponent::motors_ 中的实际对象）
- 实现 `callback(can_frame)` / `callback(canfd_frame)`：

```
callback_mode_ = STATE  ->  parse_motor_state_data() 解析 8 字节帧 -> motor_.update_state()
callback_mode_ = PARAM  ->  parse_motor_param_data()  解析参数读取响应 -> motor_.set_temp_param()
callback_mode_ = IGNORE ->  直接丢弃帧，不做任何处理
```

默认回调模式：`CallbackMode::STATE`（构造函数中设定）。

**关键**：`DMCANDevice` 持有的是 `Motor&` 引用而非拷贝，
因此 `get_motors()` 返回的拷贝列表中的值，就是最新状态。

---

### 4.4 DMDeviceCollection — 批量设备操作集合

**文件**：`include/xarm/damiao_motor/dm_motor_device_collection.hpp`

**职责**：管理多个 `DMCANDevice`，提供批量操作：

| 函数 | 说明 |
|------|------|
| `enable_all()` | 向所有设备发送使能帧（8字节 0xFF×7 + 0xFC） |
| `disable_all()` | 发送失能帧（0xFF×7 + 0xFD） |
| `refresh_all()` | 发送状态刷新请求（ID=0x7FF，内含电机 send_can_id），触发电机主动回报 |
| `mit_control_all(params)` | 逐个发送 MIT 控制帧 |
| `set_callback_mode_all(mode)` | 批量切换所有设备的回调解析模式 |
| `get_motors()` | 返回所有 Motor 状态的**拷贝列表** |

---

### 4.5 ArmComponent — 关节电机组

**文件**：`include/xarm/can/socket/arm_component.hpp`

**职责**：继承 `DMDeviceCollection`，初始化 7 个关节电机。

**关键代码**：
```cpp
void ArmComponent::init_motor_devices(...) {
    motors_.reserve(motor_types.size());  // 必须！防止 vector 扩容使 Motor& 失效
    for (size_t i = 0; i < motor_types.size(); i++) {
        motors_.emplace_back(motor_types[i], send_ids[i], recv_ids[i]);
        auto device = make_shared<DMCANDevice>(motors_.back(), CAN_SFF_MASK, use_fd);
        get_device_collection().add_device(device);
    }
}
```

`motors_.reserve()` 是必须的：若 vector 扩容，`DMCANDevice` 内部的 `Motor&` 引用会变为悬空引用，导致状态更新写到野指针。

---

### 4.6 GripperComponent — 夹爪电机组

**文件**：`include/xarm/can/socket/gripper_component.hpp`

**职责**：管理单个夹爪电机，提供 `open(kp, kd)` / `close(kp, kd)` 高层接口。

**位置映射关系**：

```
gripper_open_position_   = 1.0   (夹爪物理打开，对应 motor_pos = -1.0472 rad, 约-60°)
gripper_closed_position_ = 0.0   (夹爪物理闭合，对应 motor_pos = 0.0 rad)

gripper_to_motor_position(gripper_pos):
    = (gripper_pos - 1.0) / (0.0 - 1.0) * (0.0 - (-1.0472)) + (-1.0472)
    = (1.0 - gripper_pos) * 1.0472 - 1.0472
```

`open(kp,kd)` → `set_position(1.0, kp, kd)` → MIT 控制到 motor_pos = -1.0472 rad
`close(kp,kd)` → `set_position(0.0, kp, kd)` → MIT 控制到 motor_pos = 0.0 rad

---

### 4.7 XArm — 顶层控制器

**文件**：`include/xarm/can/socket/xarm.hpp`

**职责**：组合所有子模块，提供统一操作入口。

`register_dm_device_collection(dc)` 是关键函数，调用后：
1. 将 `dc` 的所有设备加入 `master_can_device_collection_`（用于 recv_all 路由）
2. 将 `dc` 加入 `sub_dm_device_collections_`（用于批量命令发送）

**recv_all 实现**：
```cpp
void XArm::recv_all(int timeout_us) {
    can_frame frame;
    while (can_socket_->is_data_available(timeout_us) &&
           can_socket_->read_can_frame(frame)) {
        // 按 frame.can_id 从 map 找到对应 DMCANDevice 并调用其 callback
        master_can_device_collection_->dispatch_frame_callback(frame);
    }
}
```

---

### 4.8 xarm_can_sdk.cpp — SDK 封装层

**文件**：`sdk/src/xarm_can_sdk.cpp`

**职责**：将 C++ 异常接口包装为 C ABI，通过 `XArmSdkContext` 持有 `unique_ptr<XArm>`。

每个 API 函数的固定模式：
```cpp
int xarm_sdk_xxx(xarm_sdk_handle_t h, ...) {
    XArmSdkContext* ctx = to_context(h);   // null 检查 + 类型转换
    if (!ctx) return XARM_SDK_ERR_INVALID_STATE;
    try {
        ctx->xarm->xxx(...);               // 调用 C++ 实现
        g_last_error.clear();
        return XARM_SDK_OK;
    } catch (const std::exception& e) {
        return set_error(e.what());        // 错误信息存入 thread_local g_last_error
    }
}
```

`g_last_error` 是 `thread_local`，每个线程独立维护，线程安全。

---

## 5. SDK C API 完整参考

### 5.1 生命周期

```c
// 创建 SDK 句柄（建立 SocketCAN 连接）
// can_if: "can0"/"can1"  enable_fd: 1=CAN-FD, 0=标准CAN
int xarm_sdk_create(const char* can_if, int enable_fd, xarm_sdk_handle_t* out);
// 销毁句柄（关闭 socket，释放所有资源）
int xarm_sdk_destroy(xarm_sdk_handle_t h);
```

### 5.2 初始化

```c
// motor_types 枚举: 0=DM4310  1=DM4340  2=DM6006  3=DM8006  4=DM8009
int xarm_sdk_init_arm_motors(xarm_sdk_handle_t h,
    const int* motor_types, const uint32_t* send_ids,
    const uint32_t* recv_ids, int count);   // count=7

int xarm_sdk_init_gripper_motor(xarm_sdk_handle_t h,
    int motor_type, uint32_t send_id, uint32_t recv_id);
```

### 5.3 使能与接收

```c
int xarm_sdk_enable_all(xarm_sdk_handle_t h);
int xarm_sdk_disable_all(xarm_sdk_handle_t h);
int xarm_sdk_refresh_all(xarm_sdk_handle_t h);   // 触发电机主动回报状态
int xarm_sdk_recv_all(xarm_sdk_handle_t h, int timeout_us);  // 接收并处理所有待读帧
```

### 5.4 MIT 控制与夹爪接口

```c
typedef struct { float pos; float vel; float kp; float kd; float torque; } xarm_sdk_mit_param_t;

int xarm_sdk_arm_mit_control(xarm_sdk_handle_t h,
    const xarm_sdk_mit_param_t* params, int count);  // 7 个关节同时下发

int xarm_sdk_gripper_mit_control(xarm_sdk_handle_t h, const xarm_sdk_mit_param_t* param);
int xarm_sdk_gripper_open(xarm_sdk_handle_t h, float kp, float kd);   // 张开
int xarm_sdk_gripper_close(xarm_sdk_handle_t h, float kp, float kd);  // 闭合
```

### 5.5 状态读取

```c
typedef struct { float pos; float vel; float torque; } xarm_sdk_joint_state_t;

int xarm_sdk_set_callback_mode_state_all(xarm_sdk_handle_t h);  // 切换为 STATE 模式
int xarm_sdk_get_arm_joint_states(xarm_sdk_handle_t h,
    xarm_sdk_joint_state_t* states, int count);
int xarm_sdk_get_gripper_state(xarm_sdk_handle_t h, xarm_sdk_joint_state_t* state);
int xarm_sdk_get_last_error(char* buffer, int buffer_len);
```

---

## 6. 正确使用流程模板

```c
xarm_sdk_handle_t h = NULL;
xarm_sdk_create("can1", 0, &h);

int arm_types[7] = {1,1,1,1,1,1,1};
uint32_t send[7] = {0x01,0x02,0x03,0x04,0x05,0x06,0x07};
uint32_t recv[7] = {0x11,0x12,0x13,0x14,0x15,0x16,0x17};
xarm_sdk_init_arm_motors(h, arm_types, send, recv, 7);
xarm_sdk_init_gripper_motor(h, 1, 0x08, 0x18);

xarm_sdk_enable_all(h);
xarm_sdk_recv_all(h, 2000);
xarm_sdk_set_callback_mode_state_all(h);  // 可选，默认已是 STATE

// 控制循环
xarm_sdk_mit_param_t cmd[7] = {{0.1,0,8,0.8,0}, ...};
xarm_sdk_arm_mit_control(h, cmd, 7);
xarm_sdk_recv_all(h, 500);  // 必须！否则状态不更新

xarm_sdk_joint_state_t states[7] = {};
xarm_sdk_get_arm_joint_states(h, states, 7);  // 读取最新状态

// 安全退出
xarm_sdk_disable_all(h);
xarm_sdk_recv_all(h, 1000);  // 必须！确保失能帧传输完毕
xarm_sdk_destroy(h);
```

---

## 7. 编译与运行

### 7.1 编译 C++ Demo

```bash
bash sdk/scripts/build_demo.sh /tmp
/tmp/sdk_cpp_basic_test can1 0 12 0.20
# 参数: [CAN接口] [是否FD:0|1] [演示秒数] [正弦幅值(rad)]
```

### 7.2 运行 Python Demo

```bash
python3 sdk/examples/sdk_python_basic_test.py \
    --sdk sdk/package/lib/libxarm_can_sdk.so \
    --can can1 --seconds 12 --amp 0.20
```

### 7.3 .so.1 软链接（必读）

`libxarm_can_sdk.so` 的内部 SONAME 为 `libxarm_can_sdk.so.1`，
`package/lib/` 目录下必须同时存在：
```bash
sdk/package/lib/libxarm_can_sdk.so       # 实际文件
sdk/package/lib/libxarm_can_sdk.so.1     # 软链接
# 若缺失，手动创建：
cd sdk/package/lib && ln -sf libxarm_can_sdk.so libxarm_can_sdk.so.1
```

---

## 8. 常见问题 FAQ

### Q1：状态读取全为 0，但电机正在运动

排查步骤（按优先级）：
1. 确认控制循环中有 `recv_all` 调用（没有就不会更新）
2. 用 `candump can1` 抓包，确认电机回报帧 ID 与 `recv_ids` 配置一致
3. 确认 `enable_fd` 参数与电机 CAN 模式一致

### Q2：失能后机械臂仍处于使能状态

`disable_all` 之后必须调用 `recv_all(h, 1000)` 再 `destroy`，
否则 socket 关闭时发送缓冲区中的失能帧会被丢弃。

### Q3：运行时报 "libxarm_can_sdk.so.1 => not found"

```bash
cd sdk/package/lib && ln -sf libxarm_can_sdk.so libxarm_can_sdk.so.1
```

### Q4：夹爪 open 后位置反了

`open` 对应 motor_pos = -1.0472 rad（约 -60°），
取决于夹爪减速器安装方向。如方向相反，修改 `gripper_component.hpp` 中的
`motor_open_position_` 和 `motor_closed_position_` 值即可。
