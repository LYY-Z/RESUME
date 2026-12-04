# SDK化改造总体方案

## 1. 文档目标

本文档是当前阶段 SDK 化改造工作的总体方案，涵盖以下三个模块：

1. **lerobot_collector**：将 `xarm_deploy_direct.py` 从直接依赖 Python 扩展改造为通过 SDK 适配层调用
2. **xarm_ui**：修正 setup 脚本路径查找逻辑，适配 SDK 安装路径
3. **xarm_teleop**：完成 SDK 化改造，并提供封装库以隐藏核心源代码

---

## 2. xarm_can SDK 架构回顾

### 2.1 SDK 分层结构

```
应用层（C++/Python/Shell）
        ↓
C ABI：xarm_can_sdk.h（稳定接口契约）
        ↓
桥接层：libxarm_can_sdk.so（xarm_can_sdk.cpp 实现）
        ↓
底层 C++ 库：libxarm_can.so（xarm::can::socket::XArm 等）
        ↓
CAN 通信 + 电机控制
```

### 2.2 SDK 产物目录（已确认）

```
src/xarm_can/sdk/package/         ← 开发侧主产物（构建后生成）
  include/
    xarm_can_sdk.h
    xarm_sdk_export.h
  lib/
    libxarm_can_sdk.so
  libexec/                         ← setup 脚本安装位置
    setup_can_interfaces.sh
    set_zero.sh
    configure_socketcan.sh
    configure_socketcan_4_arms.sh
    change_baudrate.py
    zero_position_calibration.py
  examples/
    sdk_cpp_basic_test.cpp
    sdk_python_basic_test.py

publish/xarm_sdk/package/          ← 客户发布目录（结构一致）
```

> 关键结论：SDK setup 脚本安装到 `sdk/package/libexec/`，不在 `setup/` 源码目录下。

### 2.3 C ABI 核心接口清单

| 接口函数 | 作用 |
|---|---|
| `xarm_sdk_create(can_if, enable_fd, &out)` | 创建 SDK 句柄 |
| `xarm_sdk_destroy(h)` | 销毁句柄 |
| `xarm_sdk_init_arm_motors(h, types, send_ids, recv_ids, count)` | 初始化关节电机映射 |
| `xarm_sdk_init_gripper_motor(h, type, send_id, recv_id)` | 初始化夹爪电机映射 |
| `xarm_sdk_set_callback_mode_state_all(h)` | 设置全轴回调为状态上报 |
| `xarm_sdk_enable_all(h)` | 全轴使能 |
| `xarm_sdk_disable_all(h)` | 全轴失能 |
| `xarm_sdk_refresh_all(h)` | 刷新状态请求 |
| `xarm_sdk_recv_all(h, timeout_us)` | 接收反馈帧 |
| `xarm_sdk_get_arm_joint_states(h, states, count)` | 读取关节状态（pos/vel/torque） |
| `xarm_sdk_get_gripper_state(h, &state)` | 读取夹爪状态 |
| `xarm_sdk_arm_mit_control(h, params, count)` | 机械臂 MIT 控制 |
| `xarm_sdk_gripper_mit_control(h, &param)` | 夹爪 MIT 控制 |
| `xarm_sdk_get_last_error(buf, len)` | 读取最近错误文本 |

---

## 3. lerobot_collector 改造方案

### 3.1 问题分析

`xarm_deploy_direct.py` 在顶部直接导入 Python 扩展：

```python
import xarm_can as oa
```

后续代码中对 `oa` 的使用涉及：

| 用法 | 类型 |
|---|---|
| `oa.XArm(can_if, True)` | 构造 XArm 对象 |
| `oa.MotorType.DM8009` 等 | 电机类型枚举 |
| `oa.MITParam(kp, kd, pos, vel, torque)` | MIT 参数结构体 |
| `self.arm.get_arm().get_motors()[i].get_position()` | 读关节位置 |
| `self.arm.get_gripper().get_motors()[0].get_position()` | 读夹爪位置 |
| `self.arm.get_arm().mit_control_all(params)` | 发送关节 MIT 命令 |
| `self.arm.get_gripper().mit_control_all([param])` | 发送夹爪 MIT 命令 |
| `self.arm.refresh_all()` | 刷新状态 |
| `self.arm.recv_all()` | 接收反馈 |
| `self.arm.enable_all()` | 全轴使能 |
| `self.arm.disable_all()` | 全轴失能 |
| `self.arm.set_callback_mode_all(oa.CallbackMode.STATE)` | 设置回调模式 |

### 3.2 改造目标

1. `xarm_deploy_direct.py` 中的业务逻辑**基本不变**。
2. 移除 `import xarm_can as oa`，改为 `import xarm_can_sdk_adapter as oa`。
3. 新增 `xarm_can_sdk_adapter.py` 作为中间适配层，底层通过 `ctypes` 调用 `libxarm_can_sdk.so`。

### 3.3 适配层设计

#### 3.3.1 文件位置

```
src/lerobot_collector/
  xarm_can_sdk_adapter.py   ← 新增
  xarm_deploy_direct.py     ← 修改（只改导入行）
```

#### 3.3.2 对外提供的兼容接口

适配层对外暴露以下对象，与旧 `xarm_can` 扩展保持兼容：

**枚举类**：

```
MotorType            → 与 XARM_SDK_MOTOR_* 常量对应
  .DM4310 = 0
  .DM4340 = 1
  .DM8009 = 4
  ...（其余型号同头文件顺序）

CallbackMode         → 兼容旧代码中的 oa.CallbackMode.STATE（适配层内部忽略，自动设置）
  .STATE = 0
```

**数据类**：

```
MITParam(kp, kd, pos, vel, torque)  → 对应 xarm_sdk_mit_param_t
```

**主类 XArm**：

```
XArm(can_if: str, enable_fd: bool)
  .init_arm_motors(motor_types, send_ids, recv_ids)
  .init_gripper_motor(motor_type, send_id, recv_id)
  .set_callback_mode_all(mode)       → 内部调用 xarm_sdk_set_callback_mode_state_all
  .enable_all()
  .disable_all()
  .refresh_all()
  .recv_all()
  .get_arm()  → 返回 _ArmGroup 对象
  .get_gripper()  → 返回 _GripperGroup 对象
```

**辅助对象**（供 `get_motors()` 链式调用）：

```
_ArmGroup
  .get_motors()  → List[_MotorView]（从 SDK 状态缓存构建）
  .mit_control_all(params: List[MITParam])  → 调用 xarm_sdk_arm_mit_control

_GripperGroup
  .get_motors()  → List[_MotorView]
  .mit_control_all(params: List[MITParam])  → 调用 xarm_sdk_gripper_mit_control

_MotorView
  .get_position()  → float（rad）
  .get_velocity()  → float（rad/s）
  .get_torque()    → float（Nm）
```

#### 3.3.3 SDK so 路径解析策略（`_resolve_sdk_so`）

按优先级查找，找到即停止：

1. 环境变量 `XARM_SDK_SO`（绝对路径）
2. `$XARM_SDK_ROOT/lib/libxarm_can_sdk.so`
3. 从当前文件向上遍历，尝试：
   - `xarm_can/sdk/package/lib/libxarm_can_sdk.so`
   - `xarm_can/package/lib/libxarm_can_sdk.so`

均未找到时，报错并提示设置 `XARM_SDK_SO` 或 `XARM_SDK_ROOT`。

#### 3.3.4 状态缓存机制

`xarm_sdk_get_arm_joint_states` 和 `xarm_sdk_get_gripper_state` 在 `recv_all()` 被调用后读取，结果缓存在 `XArm` 对象内部。`get_motors()` 每次调用时从缓存构建 `_MotorView` 列表，不触发新的 CAN 通信。

### 3.4 xarm_deploy_direct.py 修改点

仅需修改一处导入：

```python
# 旧
import xarm_can as oa

# 新
import xarm_can_sdk_adapter as oa
```

其余代码不变。

### 3.5 start_deploy_direct.sh 修改点

1. 移除 `import xarm_can` 的检查
2. 新增 SDK so 存在性检查：
   - 若未设置 `XARM_SDK_ROOT`，默认指向 `src/xarm_can/sdk/package`
   - 检查 `$XARM_SDK_ROOT/lib/libxarm_can_sdk.so` 是否存在
3. 若 so 文件不存在则报错退出

---

## 4. xarm_ui 改造方案

### 4.1 问题分析

`app.py` 中两处硬编码脚本路径：

```python
# CAN 接口配置
script_path = PROJECT_ROOT / 'src' / 'xarm_can' / 'setup' / 'setup_can_interfaces.sh'

# 零点校准
script_path = PROJECT_ROOT / 'src' / 'xarm_can' / 'setup' / 'set_zero.sh'
```

SDK 化构建后，这些脚本被安装到：

```
src/xarm_can/sdk/package/libexec/setup_can_interfaces.sh
src/xarm_can/sdk/package/libexec/set_zero.sh
```

源码目录 `src/xarm_can/setup/` 在 publish 环境下不再存在，导致路径失效。

### 4.2 改造目标

引入双重查找策略：**优先使用 SDK 安装路径，回退到源码开发路径**。

### 4.3 路径解析策略

在 `app.py` 顶部增加 `find_can_setup_script(name)` 工具函数，查找逻辑如下：

**候选路径（按优先级）**：

1. 环境变量 `XARM_SDK_ROOT` 指向目录下：`$XARM_SDK_ROOT/libexec/<name>`
2. SDK 开发侧产物（相对项目根目录）：`src/xarm_can/sdk/package/libexec/<name>`
3. SDK 源码 setup 目录（开发回退）：`src/xarm_can/setup/<name>`

返回第一个存在的路径；若均不存在，返回 `None` 并在接口中给出明确错误提示。

### 4.4 涉及修改的 API 路由

| 路由 | 脚本 | 修改方式 |
|---|---|---|
| `POST /api/can/setup` | `setup_can_interfaces.sh` | 用 `find_can_setup_script()` 替换硬编码路径 |
| `POST /api/can/setzero` | `set_zero.sh` | 用 `find_can_setup_script()` 替换硬编码路径 |

### 4.5 TELEOP_SCRIPT_DIR 说明

`xarm_teleop` SDK 化后（见第 5 节），launch 脚本路径同样需要更新。`TELEOP_SCRIPT_DIR` 目前指向：

```python
TELEOP_SCRIPT_DIR = PROJECT_ROOT / "src" / "xarm_teleop" / "script"
```

SDK 化后，xarm_teleop 的 launch 脚本将被打包进 `publish/xarm_teleop/package/` 目录。UI 侧同样需要引入双重查找：

1. `$XARM_TELEOP_PACKAGE/script/<name>`
2. `src/xarm_teleop/script/<name>`（开发回退）

---

## 5. xarm_teleop 改造方案

### 5.1 现状分析

**依赖关系（已确认）**：

- `CMakeLists.txt`：`find_package(XArmCAN REQUIRED)` + `target_link_libraries(... XArmCAN::xarm_can ...)`
- `src/xarm_port/xarm_init.hpp/cpp`：`#include <xarm/can/socket/xarm.hpp>`，直接使用 `xarm::can::socket::XArm`
- `src/controller/control.hpp/cpp`：持有 `xarm::can::socket::XArm*`，直接调用 C++ 接口
- `control/xarm_unilateral_control.cpp`：主程序，直接包含所有内部头文件
- `control/xarm_bilateral_control.cpp`：同上

**问题**：
1. 当前 `find_package(XArmCAN)` 引用的是 C++ 原生库（`libxarm_can.so`），依赖 `xarm/can/socket/xarm.hpp` 等 C++ 头文件，这些头文件不属于 SDK 对外稳定接口范围。
2. 核心源码（`controller/`、`xarm_port/`）全部暴露，无法隐藏实现。

### 5.2 改造目标

1. **SDK 化**：将 xarm_teleop 内部的 `xarm::can::socket::XArm` 调用全部切换为 `xarm_can_sdk.h` C ABI 接口，不再依赖 C++ 头文件。
2. **源码隐藏**：将核心源码编译为 `.so` 封装库（`libxarm_teleop.so`），对外只提供 C 风格头文件，不暴露 `.cpp` 实现。
3. **产物结构清晰**：产出类似 xarm_can SDK 的 package 目录，可独立发布。

### 5.3 改造架构

```
调用方（launch 脚本 / UI）
        ↓
可执行文件：unilateral_control / bilateral_control
        ↓
封装库：libxarm_teleop.so（对外接口：xarm_teleop_api.h）
        ↓  ← 此处是隐藏边界，.cpp 源码不对外暴露
C ABI SDK：libxarm_can_sdk.so（xarm_can_sdk.h）
        ↓
底层通信：libxarm_can.so
```

### 5.4 对外接口设计（xarm_teleop_api.h）

封装库对外暴露的 C 风格接口（参考 xarm_can SDK 句柄模式）：

#### 5.4.1 句柄与错误码

```c
typedef void* xarm_teleop_handle_t;

enum {
    XARM_TELEOP_OK = 0,
    XARM_TELEOP_ERR_INVALID_ARGUMENT = -2,
    XARM_TELEOP_ERR_INVALID_STATE = -3,
    XARM_TELEOP_ERR_EXCEPTION = -4
};
```

#### 5.4.2 生命周期接口

```c
// 创建遥操作控制器
// can_leader：leader 臂 CAN 接口（如 "can0"）
// can_follower：follower 臂 CAN 接口（如 "can1"）
// leader_urdf_path：leader URDF 文件路径
// follower_urdf_path：follower URDF 文件路径
// arm_side："left_arm" 或 "right_arm"
int xarm_teleop_create(
    const char* can_leader,
    const char* can_follower,
    const char* leader_urdf_path,
    const char* follower_urdf_path,
    const char* arm_side,
    xarm_teleop_handle_t* out
);

int xarm_teleop_destroy(xarm_teleop_handle_t h);
```

#### 5.4.3 控制接口

```c
// 启动遥操作控制循环（阻塞，直到收到停止信号）
int xarm_teleop_run(xarm_teleop_handle_t h);

// 请求停止（可在信号处理器中调用）
int xarm_teleop_stop(xarm_teleop_handle_t h);
```

#### 5.4.4 错误诊断

```c
int xarm_teleop_get_last_error(char* buffer, int buffer_len);
```

### 5.5 内部实现切换

将 `xarm_port/xarm_init.cpp` 的 C++ 原生初始化路径替换为 SDK C ABI 调用：

| 当前（C++ 原生接口） | 改造后（C ABI SDK） |
|---|---|
| `new xarm::can::socket::XArm(can_device, debug)` | `xarm_sdk_create(can_if, 1, &handle)` |
| `xarm->init_arm_motors(...)` | `xarm_sdk_init_arm_motors(...)` |
| `xarm->init_gripper_motor(...)` | `xarm_sdk_init_gripper_motor(...)` |
| `xarm->get_arm().get_motors()` | `xarm_sdk_get_arm_joint_states(...)` |
| `xarm->get_gripper().get_motors()` | `xarm_sdk_get_gripper_state(...)` |
| `xarm->enable_all()` | `xarm_sdk_enable_all(...)` |
| `xarm->disable_all()` | `xarm_sdk_disable_all(...)` |
| `xarm->refresh_all()` | `xarm_sdk_refresh_all(...)` |
| `xarm->recv_all()` | `xarm_sdk_recv_all(...)` |

`Control` 类内部的 `xarm_->get_arm().mit_control_all(...)` 等操作同样改为通过 SDK 适配层调用。

由于 `Control` 类当前使用 `xarm::can::socket::XArm*` 指针，改造后改为持有 `xarm_sdk_handle_t`（或包装成内部 C++ 类），具体由实现决定，对外接口不变。

### 5.6 CMakeLists 改造要点

改造后的 `CMakeLists.txt` 主要变化：

1. 不再 `find_package(XArmCAN REQUIRED)` 引用 C++ 原生库
2. 改为查找 SDK 包：通过 `pkg-config xarm-can-sdk` 或查找 `libxarm_can_sdk.so`
3. 编译 `libxarm_teleop.so` 时只链接 `libxarm_can_sdk.so`，不链接 C++ 原生库
4. 对外安装产物只包含：
   - `include/xarm_teleop_api.h`
   - `lib/libxarm_teleop.so`
   - `bin/unilateral_control`、`bin/bilateral_control`（可选，也可由 launch 脚本调用 so）
   - `script/`（launch 脚本）

### 5.7 产物结构（目标）

```
xarm_teleop/package/
  include/
    xarm_teleop_api.h
  lib/
    libxarm_teleop.so
  bin/
    unilateral_control
    bilateral_control
  script/
    launch_unilateral.sh
    launch_bilateral.sh
    launch_unilateral_ros2.sh
```

---

## 6. 改造工作清单

| 序号 | 模块 | 文件 / 组件 | 改造内容 | 优先级` |
|---|---|---|---|---|
| 1 | lerobot_collector | 新增 `xarm_can_sdk_adapter.py` | ctypes 适配层，兼容旧接口 | 高 |
| 2 | lerobot_collector | `xarm_deploy_direct.py` | 仅修改一行导入 | 高 |
| 3 | lerobot_collector | `start_deploy_direct.sh` | 修改依赖检查，加 SDK so 检查 | 高 |
| 4 | xarm_ui | `app.py` | 引入 `find_can_setup_script()` 双重路径查找 | 中 |
| 5 | xarm_ui | `app.py` | `TELEOP_SCRIPT_DIR` 引入双重路径查找 | 低（待 teleop SDK 化后） |
| 6 | xarm_teleop | 新增 `xarm_teleop_api.h` | 对外 C 风格接口定义 | 高 |
| 7 | xarm_teleop | 重构 `xarm_port/xarm_init.* | 改用 SDK C ABI | 高 |
| 8 | xarm_teleop | 重构 `controller/control.*` | 替换 `XArm*` 为 SDK 句柄 | 高 |
| 9 | xarm_teleop | `CMakeLists.txt` | 改依赖为 SDK，配置 so 安装 | 高 |
| 10 | 文档 | `src/README.md` 表格 | 更新 xarm_teleop 状态描述 | 低 |

---

## 7. 发布路径规划

SDK 化完成后，`publish/` 目录的目标结构：

```
publish/
  xarm_sdk/package/          ← xarm_can SDK（已有）
    include/
    lib/
    libexec/
    examples/
  xarm_teleop/package/       ← xarm_teleop SDK（新增）
    include/
    lib/
    bin/
    script/
```

`lerobot_collector` 作为 Python 应用，运行时通过 `XARM_SDK_ROOT` 或路径自动查找 `libxarm_can_sdk.so`，无需单独打包进 publish 目录，但需在部署文档中说明依赖。
