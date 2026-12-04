# xarm_can SDK 使用指南

## 1. 文档目标

本指南用于帮助你快速完成以下事情：

1. 理解 SDK 提供的接口与参数含义
2. 以最短路径完成上机联调
3. 正确运行并理解两个基础 demo
4. 快速定位常见问题

---

## 2. SDK 目录结构

```text
sdk/
  include/
    xarm_can_sdk.h
    xarm_sdk_export.h
  src/
    xarm_can_sdk.cpp
  scripts/
    build_linux.sh
  examples/
    sdk_cpp_basic_test.cpp
    sdk_python_basic_test.py
```

说明：

1. include：对外头文件（稳定 C ABI）
2. src：SDK 桥接实现
3. examples：最小可运行示例（C++ / Python）
4. src/xarm_can/sdk/package：开发侧主产物目录
5. x_air/publish/xarm_sdk/package：客户交付目录
   - 最小交付集合，用户可直接使用：
     - `include/xarm_can_sdk.h`
     - `include/xarm_sdk_export.h`
     - `lib/libxarm_can_sdk.so`
    - 示例文件直接放在 `examples/` 目录
    - setup 脚本放在 `libexec/` 目录
    - `lib` 仅保留一个 `libxarm_can_sdk.so`

---

## 3. 接口总览

头文件：[sdk/include/xarm_can_sdk.h](../include/xarm_can_sdk.h)

### 3.1 句柄与错误码

1. `xarm_sdk_handle_t`：SDK 会话句柄（不透明指针）
2. `XARM_SDK_OK`：成功
3. `XARM_SDK_ERR_INVALID_ARGUMENT`：参数错误
4. `XARM_SDK_ERR_INVALID_STATE`：状态错误
5. `XARM_SDK_ERR_EXCEPTION`：内部异常

### 3.2 生命周期接口

1. `xarm_sdk_get_version()`：获取版本字符串
2. `xarm_sdk_create(can_if, enable_fd, &out)`：创建句柄
3. `xarm_sdk_destroy(handle)`：销毁句柄

### 3.3 初始化接口

1. `xarm_sdk_init_arm_motors(...)`：初始化关节电机映射
2. `xarm_sdk_init_gripper_motor(...)`：初始化夹爪电机映射

### 3.4 控制与通信接口

1. `xarm_sdk_enable_all(handle)`：全轴使能
2. `xarm_sdk_disable_all(handle)`：全轴失能
3. `xarm_sdk_set_zero_all(handle)`：全轴置零
4. `xarm_sdk_refresh_all(handle)`：刷新状态请求
5. `xarm_sdk_recv_all(handle, timeout_us)`：接收反馈帧
6. `xarm_sdk_set_callback_mode_state_all(handle)`：设置全轴回调模式为状态上报
7. `xarm_sdk_get_arm_joint_states(handle, states, count)`：读取机械臂关节状态
8. `xarm_sdk_get_gripper_state(handle, &state)`：读取夹爪电机状态
9. `xarm_sdk_gripper_mit_control(handle, &param)`：夹爪 MIT 控制
10. `xarm_sdk_arm_mit_control(handle, params, count)`：机械臂 MIT 控制
11. `xarm_sdk_gripper_open/close(handle, kp, kd)`：夹爪开合快捷接口

### 3.5 错误诊断接口

1. `xarm_sdk_get_last_error(buf, len)`：读取最近错误文本

---

## 4. 参数说明

### 4.1 `can_if`

1. 示例：`"can0"`
2. 必须是系统中已配置并 `UP` 的 CAN 网口

### 4.2 `enable_fd`

1. `0`：经典 CAN
2. `1`：CAN FD

必须与设备与网口配置一致。

### 4.3 `motor_types`

电机类型数组，建议使用头文件中的命名常量：

1. `XARM_SDK_MOTOR_DM4310`
2. `XARM_SDK_MOTOR_DM4340`
3. `XARM_SDK_MOTOR_DM8009`

等，避免直接使用裸数字。

### 4.4 `send_ids` 与 `recv_ids`

1. `send_ids`：主机发送目标 ID
2. `recv_ids`：电机返回 ID

这两组 ID 必须与现场配置一致，否则会出现“使能成功但无动作/很快掉状态”等现象。

### 4.5 MIT 参数 `xarm_sdk_mit_param_t`

1. `pos`：目标位置（rad）
2. `vel`：目标速度（rad/s）
3. `kp`：位置环增益
4. `kd`：速度环增益
5. `torque`：前馈力矩

联调建议从小参数开始，逐步增加。

---

## 5. 快速上手

### 5.1 构建 SDK

在 xarm_can 根目录执行：

```bash
./sdk/scripts/build_linux.sh
```

### 5.2 编译 C++ 示例

```bash
g++ sdk/examples/sdk_cpp_basic_test.cpp \
  -I publish/xarm_sdk/package/include \
  -L publish/xarm_sdk/package/lib -lxarm_can_sdk \
  -Wl,-rpath,$(pwd)/publish/xarm_sdk/package/lib \
  -o publish/xarm_sdk/package/examples/sdk_cpp_basic_test
```

### 5.3 运行 C++ 示例

```bash
./publish/xarm_sdk/package/examples/sdk_cpp_basic_test can0 0 12 0.20
```

参数含义：

1. `can0`：网口名
2. `0`：经典 CAN
3. `12`：演示时长（秒）
4. `0.20`：正弦幅值（rad）（运动幅度）

### 5.4 运行 Python 示例

```bash
python3 publish/xarm_sdk/package/examples/sdk_python_basic_test.py \
  --sdk ./publish/xarm_sdk/package/lib/libxarm_can_sdk.so \
  --can can0 \
  --seconds 12 \
  --amp 0.20
```

---

## 6. 两个 demo 详细讲解

### 6.1 C++ demo：`sdk_cpp_basic_test.cpp`

文件：[sdk/examples/sdk_cpp_basic_test.cpp](../examples/sdk_cpp_basic_test.cpp)

客户侧运行路径：[publish/xarm_sdk/package/examples/sdk_cpp_basic_test.cpp](../../../../publish/xarm_sdk/package/examples/sdk_cpp_basic_test.cpp)

执行流程：

1. 创建句柄（连接 CAN 会话）
2. 初始化 8 个电机映射
3. 使能电机并保持 2 秒观察
4. 刷新 + 接收 10 次验证通信链路
5. 持续下发慢速正弦 MIT 指令（可观察运动）
6. 回零保持 2 秒
7. 失能并销毁

### 6.2 Python demo：`sdk_python_basic_test.py`

文件：[sdk/examples/sdk_python_basic_test.py](../examples/sdk_python_basic_test.py)

客户侧运行路径：[publish/xarm_sdk/package/examples/sdk_python_basic_test.py](../../../../publish/xarm_sdk/package/examples/sdk_python_basic_test.py)

执行流程与 C++ 对齐：

1. ctypes 绑定 SDK API
2. create/init/enable
3. 刷新接收
4. 慢速持续 MIT 演示
5. 回零与安全退出

为什么需要 `argtypes/restype`：

1. 确保参数按 C ABI 正确传递
2. 避免 Python 到 C 的隐式类型错误

---

## 7. 典型调用时序

```mermaid
flowchart TD
A[create] --> B[init_arm_motors]
B --> C[enable_all]
C --> D[refresh + recv]
D --> E[control loop]
E --> F[return zero]
F --> G[disable_all]
G --> H[destroy]
```

---

## 8. 常见问题排查指南

### 8.1 `xarm_sdk_create` 失败

检查：

1. `can_if` 是否存在
2. 网口是否 `UP`
3. FD 模式是否匹配
4. 权限是否足够

### 8.2 编译通过但运行找不到 `so`

1. 设置 `LD_LIBRARY_PATH`
2. 或使用链接时 `rpath`

### 8.3 程序运行但电机不动

检查：

1. `motor_types` 是否正确
2. `send_ids/recv_ids` 是否和现场一致
3. 设备是否处于可控模式

---

## 9. 交付建议（给最终用户）

最小交付集合：

1. `include/xarm_can_sdk.h`
2. `include/xarm_sdk_export.h`
3. `lib/libxarm_can_sdk.so`（单文件）
4. 示例程序源码（本指南中的两个 demo）

