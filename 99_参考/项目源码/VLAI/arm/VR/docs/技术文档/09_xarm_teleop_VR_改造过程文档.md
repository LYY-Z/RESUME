# xarm_teleop VR 改造过程文档
# —— 从 xarm_can 源码直接依赖迁移到 xarm_can SDK C ABI

---

## 目录

1. [改造背景与动机](#1-改造背景与动机)
2. [改造前架构分析](#2-改造前架构分析)
3. [xarm_can SDK C API 分析](#3-xarm_can-sdk-c-api-分析)
4. [改造方案设计](#4-改造方案设计)
5. [改造实施细节](#5-改造实施细节)
6. [遇到的问题与解决方案](#6-遇到的问题与解决方案)
7. [API 完整映射表](#7-api-完整映射表)
8. [验证方法](#8-验证方法)
9. [改造后架构](#9-改造后架构)
10. [经验总结](#10-经验总结)

---

## 1. 改造背景与动机

### 1.1 问题起源

xarm_teleop 项目最初的硬件控制脚本（`scripts/hardware/xarm_control_mit.py`）直接依赖 xarm_can 的 **nanobind Python 绑定**：

```python
import xarm_can as xa

self.left_xarm = xa.XArm("can0", debug)
cmd = xa.MITParam(kp=280.0, kd=20.0, q=0.5, dq=0, tau=0)
xarm.get_arm().mit_control_all(commands)
```

这个绑定通过 nanobind（C++ → Python 的绑定框架）暴露了 xarm_can 的 C++ 类接口。

### 1.2 问题所在

| 维度 | 问题描述 |
|------|---------|
| **源码依赖** | 要求用户安装完整的 xarm_can C++ 源码，并用 meson 编译 nanobind 绑定 |
| **ABI 稳定性** | C++ ABI 不稳定，不同编译器版本/STL 版本产生的 .so 不能互换 |
| **SDK 发布阻碍** | xarm_teleop SDK 发布包不能打包 xarm_can 的 C++ 源码，导致 SDK 化工作被卡住 |
| **版本耦合** | xarm_can 源码改动会直接影响 xarm_teleop 的运行，无法独立发版 |
| **分发困难** | 用户需要手动编译 nanobind 绑定，安装步骤复杂 |

### 1.3 改造目标

- **彻底去除** `import xarm_can as xa` 依赖
- **改为调用** `libxarm_can_sdk.so`（xarm_can C ABI SDK）
- **通过 ctypes** 从 Python 调用 C API，无需编译任何绑定
- **保持接口兼容** — 对 `hw_controller.py` 等上层代码透明

---

## 2. 改造前架构分析

### 2.1 依赖链图

```
xarm_teleop/scripts/hardware/xarm_control_mit.py
    └── import xarm_can as xa                    ← nanobind C++ 绑定
            └── xarm_can/python/src/xarm_can.cpp  ← nanobind 源码
                    └── xarm_can C++ 核心库        ← 必须有源码且能编译
```

### 2.2 旧代码中的 7 处关键 API 调用

**（1）创建 XArm 实例**
```python
self.left_xarm = xa.XArm("can0", debug)   # C++ XArm 对象
```

**（2）电机型号常量**
```python
xa.MotorType.DM4310   # C++ enum class
```

**（3）初始化电机（调用 C++ 方法）**
```python
xarm.init_arm_motors(xarm_motor_types_7, LEFT_SEND_IDS[:7], LEFT_RECV_IDS[:7])
xarm.init_gripper_motor(gripper_type, LEFT_SEND_IDS[7], LEFT_RECV_IDS[7])
```

**（4）分别使能关节和夹爪**
```python
self.left_xarm.enable_all()              # 只使能关节
self.left_xarm.get_gripper().enable_all()  # 需要单独使能夹爪 ← 语义分割
```

**（5）回调模式设置**
```python
self.left_xarm.set_callback_mode_all(xa.CallbackMode.STATE)  # C++ enum
```

**（6）MIT 控制（per-joint 循环）**
```python
for i in range(n):
    cmd = xa.MITParam(kp=self.KP[i], kd=self.KD[i], q=target_positions[i], dq=0, tau=0)
    commands.append(cmd)
xarm.get_arm().mit_control_all(commands)
```

**（7）状态读取（遍历 motor 对象）**
```python
left_curr = [m.get_position() for m in self.left_xarm.get_arm().get_motors()]
left_vel  = [m.get_velocity() for m in self.left_xarm.get_arm().get_motors()]
```

---

## 3. xarm_can SDK C API 分析

### 3.1 SDK 结构

```
xarm_can/sdk/
├── include/
│   └── xarm_can_sdk.h      ← 唯一对外头文件（C API，稳定 ABI）
├── src/                     ← SDK 实现源码（不对外发布）
├── package/
│   └── lib/
│       └── libxarm_can_sdk.so   ← 预编译动态库
└── examples/
    └── sdk_python_basic_test.py  ← ctypes 使用示例
```

### 3.2 C API 核心函数

SDK 采用**句柄（opaque handle）模式**，每个 CAN 接口对应一个不透明的 `void*` 指针：

```c
// 创建/销毁
int xarm_sdk_create(const char* can_if, int enable_fd, void** handle_out);
int xarm_sdk_destroy(void* handle);

// 初始化电机映射
int xarm_sdk_init_arm_motors(void* h, int* types, uint32_t* sends, uint32_t* recvs, int count);
int xarm_sdk_init_gripper_motor(void* h, int type, uint32_t send_id, uint32_t recv_id);

// 使能/失能（一次调用同时操作关节+夹爪）
int xarm_sdk_enable_all(void* h);
int xarm_sdk_disable_all(void* h);

// CAN 通信
int xarm_sdk_refresh_all(void* h);           // 发送状态查询
int xarm_sdk_recv_all(void* h, int timeout_us);  // 接收反馈帧
int xarm_sdk_set_callback_mode_state_all(void* h);  // 设置状态上报模式

// 状态读取
int xarm_sdk_get_arm_joint_states(void* h, xarm_sdk_joint_state_t* states, int count);
int xarm_sdk_get_gripper_state(void* h, xarm_sdk_joint_state_t* state);

// MIT 控制
int xarm_sdk_arm_mit_control(void* h, xarm_sdk_mit_param_t* params, int count);
int xarm_sdk_gripper_mit_control(void* h, xarm_sdk_mit_param_t* param);
```

### 3.3 C 结构体定义

```c
// MIT 控制参数（注意字段名与旧 API 不同！）
typedef struct {
    float pos;     // 目标位置（旧 API 中叫 q）
    float vel;     // 目标速度（旧 API 中叫 dq）
    float kp;      // 位置增益
    float kd;      // 速度增益
    float torque;  // 前馈力矩（旧 API 中叫 tau）
} xarm_sdk_mit_param_t;

// 关节状态反馈
typedef struct {
    float pos;
    float vel;
    float torque;
} xarm_sdk_joint_state_t;
```

---

## 4. 改造方案设计

### 4.1 整体思路

采用**适配器层（Adapter Pattern）**：

```
hw_controller.py（高层 SDK 接口）
    └── xarm_control_mit.py（ROS2 节点 / 控制逻辑）
            └── XArmSDKArm（新增 Python 适配器类）        ← 本次改造核心
                    └── ctypes → libxarm_can_sdk.so       ← C ABI SDK
```

### 4.2 设计原则

1. **最小改动上层** — `hw_controller.py` 仅需传入 `sdk_lib_path` 参数
2. **单一职责** — `xarm_can_sdk_wrapper.py` 只负责 C API 的 Python 封装
3. **向后兼容** — 保留 `left_xarm` / `right_xarm` 属性名，避免大规模重命名
4. **自动定位库** — `find_sdk_lib()` 支持多种查找路径，降低部署复杂度
5. **共享 CDLL** — 同进程内多个 `XArmSDKArm` 实例共享同一个 `ctypes.CDLL` 实例

---

## 5. 改造实施细节

### 5.1 新增文件：`xarm_teleop_sdk/utils/xarm_can_sdk_wrapper.py`

**核心实现：**

```python
import ctypes
from ctypes import POINTER, c_float, c_int, c_uint32, c_void_p, c_char_p

class MitParam(ctypes.Structure):
    """对应 C 结构体 xarm_sdk_mit_param_t"""
    _fields_ = [
        ("pos",    c_float),   # 注意：旧 API 叫 q
        ("vel",    c_float),   # 注意：旧 API 叫 dq
        ("kp",     c_float),
        ("kd",     c_float),
        ("torque", c_float),   # 注意：旧 API 叫 tau
    ]

class XArmSDKArm:
    _shared_lib = None  # 同进程内共享同一 CDLL 实例

    def __init__(self, lib_path, can_if, enable_fd=False, joint_count=7):
        if XArmSDKArm._shared_lib is None:
            lib = ctypes.CDLL(lib_path)
            _bind_api(lib)          # 设置所有函数的 argtypes/restype
            XArmSDKArm._shared_lib = lib
        self._lib = XArmSDKArm._shared_lib
        self._handle = c_void_p()
        ret = self._lib.xarm_sdk_create(
            can_if.encode("utf-8"), 1 if enable_fd else 0,
            ctypes.byref(self._handle)
        )
        _check_ok(self._lib, ret, f"xarm_sdk_create({can_if})")
```

**关键设计决策：**

- `_bind_api()` 函数集中设置所有 C 函数的 `argtypes` 和 `restype`，防止 ctypes 默认把返回值当 `int` 处理导致截断
- `_check_ok()` 统一错误检查，失败时自动调用 `xarm_sdk_get_last_error()` 获取详细错误信息
- 预分配 `self._arm_states = (JointState * joint_count)()` 避免控制循环中反复 malloc

### 5.2 修改文件：`scripts/hardware/xarm_control_mit.py`

**改造的 6 个关键位置：**

| 位置 | 旧代码 | 新代码 |
|------|--------|--------|
| Import | `import xarm_can as xa` | `from xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import XArmSDKArm, find_sdk_lib, MOTOR_TYPE_DM4310` |
| 创建实例 | `xa.XArm("can0", debug)` | `XArmSDKArm(lib_path, "can0")` |
| 使能电机 | `xarm.enable_all()` + `xarm.get_gripper().enable_all()` | `xarm.enable_all()` （一次调用，SDK 内部自动处理关节+夹爪） |
| MIT 控制 | `for i: xa.MITParam(...); xarm.get_arm().mit_control_all(cmds)` | `xarm.arm_mit_control(positions, velocities, kp_list, kd_list)` |
| 状态读取 | `[m.get_position() for m in xarm.get_arm().get_motors()]` | `xarm.get_arm_positions()` |
| 失能电机 | `xarm.disable_all()` + `xarm.get_gripper().disable_all()` | `xarm.disable_all()` |

### 5.3 修改文件：`xarm_teleop_sdk/hw_controller.py`

- `spin()` 和 `_ensure_node()` 增加从配置读取 `sdk_lib_path` 并传入 `DualXArmController`
- `DualXArmController.__init__` 增加 `sdk_lib_path=None` 参数

### 5.4 更新文件：`xarm_teleop_sdk/utils/__init__.py`

新增导出 `XArmSDKArm`、`find_sdk_lib`、`MitParam`、`JointState` 及所有电机型号常量。

### 5.5 更新文件：`config/hw_config.yaml`

```yaml
can:
  left: "can0"
  right: "can1"
  sdk_lib_path: ""   # 新增：空字符串表示自动查找
```

---

## 6. 遇到的问题与解决方案

### 问题 1：ctypes 函数签名绑定顺序

**问题描述：**

如果不设置 `argtypes` / `restype`，ctypes 默认将函数返回值视为 `c_int`，但 `xarm_sdk_get_version()` 返回的是 `const char*`，直接调用会返回乱码或崩溃。

**解决方案：**

集中在 `_bind_api(lib)` 函数中为所有 API 设置签名：

```python
lib.xarm_sdk_get_version.restype = c_char_p   # ← 必须明确声明
lib.xarm_sdk_create.argtypes = [c_char_p, c_int, POINTER(c_void_p)]
lib.xarm_sdk_create.restype = c_int
```

### 问题 2：旧 API 语义分割 vs 新 API 统一使能

**问题描述：**

旧 API 中，`xarm.enable_all()` 只使能关节电机，必须再单独调用 `xarm.get_gripper().enable_all()` 才能使能夹爪。
新 SDK 中，`xarm_sdk_enable_all()` 一次性使能所有电机（关节+夹爪）。

**影响：**

旧代码里的两行使能逻辑需要变为一行，同时 `disable_all()` 也有同样的变化。

**解决方案：**

在改造注释中明确标注语义变化，统一改为单次调用：

```python
# 改造前（旧 API 需要两次调用）
self.left_xarm.enable_all()
self.left_xarm.get_gripper().enable_all()

# 改造后（新 SDK 一次调用）
self.left_xarm.enable_all()
```

### 问题 3：MIT 参数字段名不同

**问题描述：**

旧 API：`xa.MITParam(kp=..., kd=..., q=..., dq=..., tau=...)`
新 SDK C 结构体：`{pos, vel, kp, kd, torque}`

字段名完全不同：`q` → `pos`，`dq` → `vel`，`tau` → `torque`。

**解决方案：**

在 `MitParam(ctypes.Structure)` 的注释中明确写出映射关系，避免今后混淆：

```python
class MitParam(ctypes.Structure):
    _fields_ = [
        ("pos",    c_float),   # 目标位置（弧度）— 旧 API 中叫 q
        ("vel",    c_float),   # 目标速度（弧度/秒）— 旧 API 中叫 dq
        ("kp",     c_float),
        ("kd",     c_float),
        ("torque", c_float),   # 前馈力矩（Nm）— 旧 API 中叫 tau
    ]
```

### 问题 4：SDK 库路径查找策略

**问题描述：**

`libxarm_can_sdk.so` 在不同部署场景下位置不同：
- 发布包：`publish/xarm_can/package/lib/libxarm_can_sdk.so`
- 开发环境：`xarm_can/build/libxarm_can_sdk.so`
- 用户自定义安装：任意路径

**解决方案：**

实现 `find_sdk_lib(hint=None)` 按优先级依次查找：

```
1. hint 参数（显式路径，最高优先级）
2. 环境变量 XARM_CAN_SDK_LIB
3. publish/xarm_can/package/lib/libxarm_can_sdk.so（相对于项目根目录）
4. xarm_can/build/libxarm_can_sdk.so
5. xarm_can/sdk/package/lib/libxarm_can_sdk.so
```

找不到时抛出 `FileNotFoundError` 并打印所有已搜索路径，便于排查。

### 问题 5：向后兼容属性名

**问题描述：**

`hw_controller.py` 中有直接访问 `self._node.left_xarm.disable_all()` 的代码。如果把属性名改为 `left_arm`，会导致上层代码报错。

**解决方案：**

保留 `self.left_xarm` / `self.right_xarm` 属性名（尽管内部类型已从 `xa.XArm` 变成 `XArmSDKArm`），新的 `XArmSDKArm` 提供了同名的 `disable_all()` 方法，API 层面完全兼容。

### 问题 6：接收超时参数

**问题描述：**

旧 API：`xarm.recv_all()` 不需要参数（超时硬编码在 C++ 内部）  
新 SDK：`xarm_sdk_recv_all(handle, timeout_us)` 需要显式传入超时时间（微秒）

**解决方案：**

`XArmSDKArm.recv_all(timeout_us=2000)` 提供默认值 2000μs（2ms），与旧版本行为一致，无需修改调用方。

---

## 7. API 完整映射表

| 旧 API（nanobind / xa.XArm） | 新 API（XArmSDKArm / C SDK） | 语义变化 |
|------------------------------|-------------------------------|---------|
| `import xarm_can as xa` | `from xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import XArmSDKArm, find_sdk_lib, MOTOR_TYPE_DM4310` | — |
| `xa.XArm("can0", debug)` | `XArmSDKArm(lib_path, "can0")` | 需要显式传入库路径 |
| `xa.MotorType.DM4310` | `MOTOR_TYPE_DM4310` (= 0) | 整数常量替代枚举 |
| `xa.MITParam(kp, kd, q, dq, tau)` | `arm_mit_control(positions, velocities, kp_list, kd_list)` | 批量接口，不再 per-joint 构造 |
| `xa.CallbackMode.STATE` | 无（`set_callback_mode_state_all()` 内置） | — |
| `xarm.init_arm_motors(types, sends, recvs)` | `xarm.init_arm_motors(types, sends, recvs)` | 签名完全相同 |
| `xarm.init_gripper_motor(t, s, r)` | `xarm.init_gripper_motor(t, s, r)` | 签名完全相同 |
| `xarm.enable_all()` + `xarm.get_gripper().enable_all()` | `xarm.enable_all()` | **语义变化：一次调用使能全部** |
| `xarm.disable_all()` + `xarm.get_gripper().disable_all()` | `xarm.disable_all()` | **语义变化：一次调用失能全部** |
| `xarm.refresh_all()` | `xarm.refresh_all()` | 同 |
| `xarm.recv_all()` | `xarm.recv_all(timeout_us=2000)` | 需要传超时参数，有默认值 |
| `xarm.set_callback_mode_all(xa.CallbackMode.STATE)` | `xarm.set_callback_mode_state_all()` | 方法名变化 |
| `[m.get_position() for m in xarm.get_arm().get_motors()]` | `xarm.get_arm_positions()` | 返回 `list[float]` |
| `[m.get_velocity() for m in xarm.get_arm().get_motors()]` | `xarm.get_arm_velocities()` | 返回 `list[float]` |
| `xarm.get_arm().mit_control_all(commands)` | `xarm.arm_mit_control(positions, velocities, kp_list, kd_list)` | 批量接口 |
| `xarm.get_gripper().mit_control_all([cmd])` | `xarm.gripper_mit_control(pos, kp, kd)` | 简化接口 |
| `xa.MITParam.q` (字段名) | `MitParam.pos` (字段名) | **字段名变化** |
| `xa.MITParam.dq` (字段名) | `MitParam.vel` (字段名) | **字段名变化** |
| `xa.MITParam.tau` (字段名) | `MitParam.torque` (字段名) | **字段名变化** |

---

## 8. 验证方法

### 8.1 静态验证：确认无残留旧 API

在项目根目录运行：

```bash
grep -rn "import xarm_can\|from xarm_can\|xa\.XArm\|xa\.MotorType\|xa\.MITParam\|xa\.CallbackMode\|get_arm()\.get_motors\|get_gripper()\.mit_control\|get_gripper()\.enable_all\|get_gripper()\.disable_all" xarm_teleop/
```

预期输出：**只有注释行（以 `#` 开头），无实际代码引用。**

### 8.2 导入验证：不依赖 xarm_can 情况下能正常导入

```bash
# 在没有安装 xarm_can nanobind 的环境中
python3 -c "
from xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import (
    XArmSDKArm, find_sdk_lib, MitParam, JointState,
    MOTOR_TYPE_DM4310, MOTOR_TYPE_DM4340
)
print('导入成功')
print('MOTOR_TYPE_DM4310 =', MOTOR_TYPE_DM4310)
"
```

### 8.3 SDK 路径验证

```bash
# 测试自动路径查找
export XARM_CAN_SDK_LIB=/path/to/libxarm_can_sdk.so
python3 -c "
from xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import find_sdk_lib, XArmSDKArm
path = find_sdk_lib()
print(f'找到 SDK: {path}')
version = XArmSDKArm.get_sdk_version(path)
print(f'版本: {version}')
"
```

### 8.4 真机验证（需要 CAN 接口）

```bash
cd xarm_teleop
python3 examples/run_hw_controller.py
```

预期：节点启动后打印 `xarm_can SDK 版本: x.x.x`，然后执行初始化运动到初始位姿。

---

## 9. 改造后架构

```
xarm_teleop/
├── xarm_teleop_sdk/
│   ├── hw_controller.py           # SDK 层：读取配置，传入 sdk_lib_path
│   └── utils/
│       ├── geometry.py
│       └── xarm_can_sdk_wrapper.py  # ← 新增：C ABI ctypes 封装层
│
├── scripts/hardware/
│   └── xarm_control_mit.py        # ROS2 节点：改为使用 XArmSDKArm
│
└── config/
    └── hw_config.yaml              # ← 新增 can.sdk_lib_path 字段

（运行时依赖）
    ↓
libxarm_can_sdk.so                   # xarm_can C SDK 预编译动态库
    ↓
CAN 硬件 / socketcan                  # 物理 CAN 总线
    ↓
电机（DM4310 / 7 关节 + 1 夹爪）
```

### 依赖关系变化

| 维度 | 改造前 | 改造后 |
|------|--------|--------|
| Python 包依赖 | `xarm_can`（nanobind 包，需编译） | 无（仅需 Python 标准库 `ctypes`） |
| 动态库依赖 | `xarm_can.cpython-3x.so`（nanobind 绑定） | `libxarm_can_sdk.so`（C ABI） |
| ABI 稳定性 | C++ ABI（不稳定） | C ABI（稳定，编译器无关） |
| 安装复杂度 | 需要 meson build + nanobind 编译 | 仅需复制 .so 文件或设置环境变量 |

---

## 10. 经验总结

### 10.1 ctypes 使用最佳实践

1. **始终显式绑定 argtypes 和 restype** — 不绑定时 ctypes 假设返回 `c_int`，对于 `char*` / `void*` 返回值会出错
2. **使用 `_check_ok()` 统一错误处理** — 配合 `xarm_sdk_get_last_error()` 提供详细错误上下文
3. **预分配 C 数组** — 控制循环中反复分配 ctypes 数组有开销，应在初始化时预分配
4. **共享 CDLL 实例** — 同进程中同一 .so 文件只需加载一次（ctypes 内部有缓存，但显式管理更清晰）

### 10.2 C ABI vs C++ ABI

| 维度 | C ABI | C++ ABI |
|------|-------|---------|
| 稳定性 | **稳定**（语言级别保证） | 不稳定（编译器/平台依赖） |
| Python 调用 | `ctypes`（无需编译） | nanobind / pybind11（需要编译绑定） |
| 版本兼容 | 可以跨编译器版本使用同一 .so | 需要用相同编译器版本重新编译 |
| 接口设计 | 句柄（opaque pointer）+ 纯 C 函数 | 类、模板、重载 |

**结论：** 对于需要长期稳定分发的 SDK，C ABI 是更好的选择。

### 10.3 适配器层设计原则

- **保持原有属性名**（`left_xarm` / `right_xarm`）避免大范围重构
- **提供合理默认值**（`recv_all(timeout_us=2000)`、`arm_mit_control(velocities=None)`）降低调用方修改量
- **语义一致性优先于接口精确对应** — `enable_all()` 的语义已从"只使能关节"变为"使能所有"，但这是合理的改进而非破坏性变更
