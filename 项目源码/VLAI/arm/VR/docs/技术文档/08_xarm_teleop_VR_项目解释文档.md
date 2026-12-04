# xarm_teleop VR SDK 项目解释文档

> **适用对象**：第一次接触本项目的开发者或维护者
> **目的**：逐一解释工作区目录结构、每个文件的职责和内部逻辑

---

## 目录

1. [工作区目录总览](#1-工作区目录总览)
2. [xarm_can 模块说明](#2-xarm_can-模块说明)
3. [xarm_teleop 模块说明](#3-xarm_teleop-模块说明)
4. [SDK 包文件逐一解释](#4-sdk-包文件逐一解释)
   - 4.1 [`__init__.py`](#41-__init__py)
   - 4.2 [`controller.py`](#42-controllerpy)
   - 4.3 [`ik_base.py`](#43-ik_basepy)
   - 4.4 [`xr_base.py`](#44-xr_basepy)
   - 4.5 [`hw_controller.py`](#45-hw_controllerpy)
   - 4.6 [`config.py`](#46-configpy)
   - 4.7 [`utils/geometry.py`](#47-utilsgeometrypy)
   - 4.8 [`utils/xarm_can_sdk_wrapper.py`](#48-utilsxarm_can_sdk_wrapperpy)
   - 4.9 [`_core/__init__.py`](#49-_core__init__py)
   - 4.10 [`_core/xarm_teleop_core.pyx`](#410-_corexarm_teleop_corepyx)
   - 4.11 [`_core/xarm_ik_core.pyx`](#411-_corexarm_ik_corepyx)
   - 4.12 [`_core/xarm_hw_core.pyx`](#412-_corexarm_hw_corepyx)
5. [配置文件解释](#5-配置文件解释)
   - 5.1 [`teleop_config.yaml`](#51-teleop_configyaml)
   - 5.2 [`hw_config.yaml`](#52-hw_configyaml)
6. [示例脚本解释](#6-示例脚本解释)
7. [原始脚本（scripts 目录）说明](#7-原始脚本scripts-目录说明)
8. [构建脚本解释](#8-构建脚本解释)
9. [发布包结构与源码映射](#9-发布包结构与源码映射)
10. [机器人模型文件说明](#10-机器人模型文件说明)

---

## 1. 工作区目录总览

```
VR/                                   ← 工作区根目录
├── xarm_can/                         ← CAN 总线驱动 C++ SDK
│   ├── include/                      ← C ABI 头文件
│   ├── src/                          ← C++ 实现代码
│   ├── python/                       ← Python 绑定（用于 HardwareController）
│   ├── setup/                        ← CAN 接口配置脚本
│   └── examples/                     ← C++ 使用示例
│
├── xarm_teleop/                      ← Python 遥操作 SDK 模块（本文重点）
│   ├── xarm_teleop_sdk/              ← SDK 包（可安装，可发布）
│   ├── xrobotoolkit_teleop/          ← VR 设备适配层（内部）
│   ├── config/                       ← YAML 配置文件
│   ├── examples/                     ← 示例脚本
│   ├── openarm/                      ← 机器人 URDF + MuJoCo 模型
│   ├── scripts/                      ← 原始运行脚本（改造前）
│   ├── assets/                       ← 资源文件（URDF 网格等）
│   ├── setup_cython.py               ← Cython 编译配置
│   ├── pyproject.toml                ← 原始安装配置
│   └── pyproject_sdk.toml            ← SDK 安装配置（改造后）
│
├── build_publish_all.sh              ← 一键构建发布脚本
├── docs/                             ← 项目文档
│   ├── 技术文档/                     ← 本文所在目录
│   └── *.md                          ← SDK 使用文档
└── README.md                         ← 项目总体说明
```

---

## 2. xarm_can 模块说明

`xarm_can/` 是 XArm 系列电机的 CAN 总线驱动库，独立的 C++ SDK，与遥操作模块通过 Python 绑定连接。

关键目录：

| 目录/文件 | 说明 |
|---------|------|
| `include/xarm/can/` | C ABI 头文件（`XArmCAN.h` 等），用户只包含此处的头文件 |
| `src/xarm/` | C++ 实现代码（CAN 帧解析、电机通信协议） |
| `python/` | Cython/CFFI Python 绑定，供 `HardwareController` 使用 |
| `setup/configure_socketcan.sh` | 配置 Linux SocketCAN 接口的初始化脚本 |
| `setup/set_zero.sh` | 将所有电机当前位置设为零点的工具脚本 |

`HardwareController` 通过 `xarm_can` 的 Python 绑定驱动电机：

```python
from xarm.can import XArmCAN

can = XArmCAN("/dev/can0")   # 打开 CAN 接口
can.set_mit_params(motor_id=1, kp=260, kd=15)
can.send_mit_command(motor_id=1, q_target=0.5)
```

---

## 3. xarm_teleop 模块说明

`xarm_teleop/` 是本项目的核心工作目录，包含两个层次：

### 3.1 原始脚本层（`scripts/`）

```
scripts/
├── simulation/
│   └── xarm_mujoco_teleop_mit.py   ← 仿真 + IK + VR 主程序（改造前）
└── hardware/
    └── xarm_control_mit.py          ← 硬件控制节点（改造前）
```

这两个文件是项目的"起点"，包含了所有功能的原始实现。
SDK 改造后，用户不再直接运行这两个脚本，而是使用 `xarm_teleop_sdk` 包。

### 3.2 SDK 层（`xarm_teleop_sdk/`）

```
xarm_teleop_sdk/
├── __init__.py         ← 导出公共 API
├── controller.py       ← TeleopController（主控制器）
├── ik_base.py          ← IKSolverBase ABC + IKResult
├── xr_base.py          ← XRPoseProvider ABC
├── hw_controller.py    ← HardwareController
├── config.py           ← 配置加载工具
├── utils/
│   ├── __init__.py
│   ├── geometry.py                ← 坐标变换工具函数
│   └── xarm_can_sdk_wrapper.py   ← xarm_can C SDK ctypes 封装层
└── _core/
    └── __init__.py     ← Cython .so 占位文件
```

### 3.3 VR 适配层（`xrobotoolkit_teleop/`）

```
xrobotoolkit_teleop/
├── __init__.py
├── common/
│   └── xr_client.py    ← xrobotoolkit_sdk 的 Python 封装
└── utils/
    └── ...             ← 辅助工具
```

这层代码不对外暴露，仅在 SDK 内部使用。用户通过 `XRPoseProvider` ABC 接入任意 VR 设备，不需要了解 xrobotoolkit_sdk 的内部。

---

## 4. SDK 包文件逐一解释

### 4.1 `__init__.py`

**位置：** `xarm_teleop_sdk/__init__.py`

**职责：** 控制 SDK 的公开 API，定义用户可以 `from xarm_teleop_sdk import ...` 的内容。

```python
"""
xarm_teleop_sdk — XArm VR 遥操作 Python SDK
版本：1.0.0
"""

__version__ = "1.0.0"

from .controller import TeleopController
from .ik_base import IKSolverBase, IKResult
from .xr_base import XRPoseProvider
from .hw_controller import HardwareController
from .config import load_config, get_default_teleop_config, get_default_hw_config

__all__ = [
    "TeleopController",
    "IKSolverBase",
    "IKResult",
    "XRPoseProvider",
    "HardwareController",
    "load_config",
    "get_default_teleop_config",
    "get_default_hw_config",
]
```

**为什么要显式 `__all__`：**

`__all__` 决定了 `from xarm_teleop_sdk import *` 时会导出哪些名称。
不在 `__all__` 中的内部工具（如 `utils.geometry`）不会被 `*` 导入，减少命名空间污染。

---

### 4.2 `controller.py`

**位置：** `xarm_teleop_sdk/controller.py`

**职责：** `TeleopController` 是 SDK 的核心入口类，封装完整的遥操作控制循环。

**类结构：**

```
TeleopController
├── __init__(config_path, ik_solver, xr_provider)
│     └─ 加载配置、验证、保存依赖引用
├── start()
│     └─ 启动后台控制线程（延迟初始化 _core）
├── stop()
│     └─ 发送停止信号（threading.Event.set()）
├── wait(timeout)
│     └─ 等待控制线程结束（threading.Thread.join()）
├── is_running() → bool
│     └─ 线程 is_alive() 检查
├── set_step_callback(callback)
│     └─ 注册每步状态回调（用于数据采集）
├── set_joint_publish_callback(callback)
│     └─ 注册关节角发布回调（用于自定义发布逻辑）
├── _init_core()  [私有]
│     ├─ 尝试 import ._core.xarm_teleop_core (Cython)
│     └─ 失败则 _init_python_fallback()
└── _run_loop()   [私有, 在后台线程中运行]
      └─ 主控制循环
```

**关键设计点：**

1. **`start()` 立即返回**：`_init_core()` 在后台线程中运行，用户不需要等待 MuJoCo 模型加载完成
2. **Cython 回退**：生产环境用 `.so`，开发环境用 Python 回退，一套代码两种模式
3. **回调安全**：回调函数在控制线程中调用，执行时间过长会打印警告

---

### 4.3 `ik_base.py`

**位置：** `xarm_teleop_sdk/ik_base.py`

**职责：** 定义 IK 求解器的标准接口（ABC）和结果数据结构（dataclass）。

**`IKResult` 字段说明：**

| 字段 | 类型 | 含义 |
|------|------|------|
| `success` | `bool` | 综合判定（收敛 + 精度均满足） |
| `q` | `np.ndarray` | 关节角向量（弧度），长度 = 关节数 |
| `pos_errors` | `dict[str, float]` | 各末端位置误差（单位：mm），键为端名称 |
| `rot_errors` | `dict[str, float]` | 各末端姿态误差（单位：度） |
| `iterations` | `int` | 实际执行了多少次 `solve_step` |
| `converged` | `bool` | 纯数值收敛（Δq < tol），不管精度 |
| `message` | `str` | 人类可读的结果描述 |

**`IKSolverBase` 抽象方法：**

| 方法 | 参数 | 返回 | 含义 |
|------|------|------|------|
| `solve_step` | `targets: dict` | `np.ndarray` | 执行一步 IK，返回关节角 |
| `solve_until_converged` | `targets: dict, ...` | `IKResult` | 迭代直到收敛，返回完整结果 |
| `get_ee_pose` | `side: str` | `(pos, rot_matrix)` | 获取当前末端位姿（正运动学） |
| `reset` | `qpos=None` | `None` | 重置关节角到初始值 |

**`targets` 参数格式：**

```python
targets = {
    "left": (np.array([x, y, z]), np.eye(3)),   # (目标位置, 目标旋转矩阵)
    "right": (np.array([x, y, z]), np.eye(3)),
}
```

---

### 4.4 `xr_base.py`

**位置：** `xarm_teleop_sdk/xr_base.py`

**职责：** 定义 VR 数据源的标准接口，支持替换任意 VR 设备或使用回放数据。

**`XRPoseProvider` 方法说明：**

| 方法 | 是否必须实现 | 说明 |
|------|------------|------|
| `get_pose(device_name)` | ✅ 必须 | 返回 7D 位姿 `[x,y,z,qx,qy,qz,qw]` |
| `get_analog_value(key_name)` | ✅ 必须 | 返回模拟量（如扳机按压程度，0~1） |
| `get_button_state(button_name)` | ✅ 必须 | 返回按钮是否按下（`bool`） |
| `get_timestamp_ns()` | ❌ 可选 | 返回时间戳（纳秒），默认 `time.time_ns()` |
| `get_joystick(hand)` | ❌ 可选 | 返回摇杆值 `[x, y]`，默认 `[0, 0]` |

**`device_name` 约定：**

| `device_name` 参数 | 含义 |
|-------------------|------|
| `"left_controller"` | 左手柄 |
| `"right_controller"` | 右手柄 |
| `"left_trigger"` | 左手扳机（模拟量） |
| `"right_trigger"` | 右手扳机（模拟量） |
| `"A"` | A 按钮（数字量） |
| `"B"` | B 按钮（数字量） |

---

### 4.5 `hw_controller.py`

**位置：** `xarm_teleop_sdk/hw_controller.py`

**职责：** `HardwareController` 封装 XArm 双臂硬件控制节点，通过 ROS2 订阅关节目标。

**类结构：**

```
HardwareController
├── __init__(left_can, right_can, config_path, debug)
│     └─ 保存 CAN 接口名称，不立即初始化 ROS2
├── go_to_init_pose()
│     └─ 插值运动到初始化位置（从 hw_config.yaml 读取）
├── set_joint_target(q_left, q_right)
│     └─ 直接设置关节角目标（不经过 ROS2，用于本地测试）
├── set_gripper_trigger(left_val, right_val)
│     └─ 设置夹爪按压程度（0~1）
├── disable_all()
│     └─ 失能所有电机（发送零力矩命令）
└── spin()
      └─ 初始化 ROS2 节点，开始 500Hz 服务循环（阻塞）
```

**状态机：**

```
INIT ─── go_to_init_pose() 完成 ──→ HOLD
 HOLD ──── 收到新目标 ──────────────→ MOVING
 MOVING ── 到达目标（误差 < eps）──→ HOLD
 任意状态 ── disable_all() ─────────→ DISABLED
```

---

### 4.6 `config.py`

**位置：** `xarm_teleop_sdk/config.py`

**职责：** 提供 YAML 配置加载和验证工具。

**函数一览：**

| 函数 | 参数 | 返回 | 说明 |
|------|------|------|------|
| `load_config(config_path)` | `str` | `dict` | 加载 YAML，返回字典 |
| `get_default_teleop_config()` | — | `str` | 返回 `config/teleop_config.yaml` 绝对路径 |
| `get_default_hw_config()` | — | `str` | 返回 `config/hw_config.yaml` 绝对路径 |
| `validate_teleop_config(config)` | `dict` | `None` | 检查必填字段，不合法时抛出 `ValueError` |
| `validate_hw_config(config)` | `dict` | `None` | 同上，针对 hw_config |

**默认路径计算方式：**

```python
def get_default_teleop_config() -> str:
    # __file__ → .../xarm_teleop_sdk/config.py
    # 上级目录 → .../xarm_teleop_sdk/
    # 再上级目录 → .../xarm_teleop/
    # 拼接 config/teleop_config.yaml
    sdk_dir = os.path.dirname(os.path.abspath(__file__))
    return os.path.join(os.path.dirname(sdk_dir), "config", "teleop_config.yaml")
```

这种方式保证 `pip install` 之后也能找到配置文件。

---

### 4.7 `utils/geometry.py`

**位置：** `xarm_teleop_sdk/utils/geometry.py`

**职责：** 提供坐标变换辅助函数，完全开放源码（无保护）。

**函数一览：**

| 函数 | 输入 | 输出 | 说明 |
|------|------|------|------|
| `R_HEADSET_TO_WORLD` | — | `np.ndarray (3×3)` | 常量：头显 → 世界坐标系旋转矩阵 |
| `quaternion_to_angle_axis(quat)` | `[qx,qy,qz,qw]` | `(axis, angle)` | 四元数 → 轴角表示 |
| `quat_diff_as_angle_axis(q1, q2)` | 两个四元数 | `(axis, angle)` | 姿态差值（用于误差计算） |
| `apply_delta_pose(src_pos, src_rot, dp, dr)` | 基准位姿 + 增量 | `(new_pos, new_rot)` | 在基准上叠加增量位姿 |
| `rotation_matrix_to_quaternion(rot)` | `3×3 矩阵` | `[qx,qy,qz,qw]` | 旋转矩阵 → 四元数 |
| `is_valid_quaternion(quat, tol)` | 四元数 | `bool` | 验证归一化（`|q|-1 < tol`） |

**为什么几何工具不保护：**

坐标变换是通用数学，没有算法专有性。开放源码便于用户调试坐标系问题（坐标系 bug 是遥操作项目中最常见的问题）。

---

### 4.8 `utils/xarm_can_sdk_wrapper.py`

**位置：** `xarm_teleop_sdk/utils/xarm_can_sdk_wrapper.py`

**职责：** 通过 Python `ctypes` 封装 `libxarm_can_sdk.so`（xarm_can C ABI SDK），为 xarm_teleop 提供稳定的硬件控制接口。

**为什么需要这个封装层：**

xarm_teleop 原始代码通过 `import xarm_can as xa`（nanobind C++ 绑定）驱动电机，存在以下问题：
- 依赖 xarm_can C++ 源码 + nanobind 编译环境，用户安装复杂
- C++ ABI 不稳定，不同编译器版本不兼容
- SDK 发布包无法打包 xarm_can 源码

改造后通过 `ctypes` 调用 `libxarm_can_sdk.so`（C ABI），无需任何编译步骤。

**核心类：`XArmSDKArm`**

| 方法 | 说明 |
|------|------|
| `__init__(lib_path, can_if)` | 加载 .so，创建 CAN 接口句柄 |
| `init_arm_motors(types, sends, recvs)` | 初始化关节电机映射 |
| `init_gripper_motor(type, send, recv)` | 初始化夹爪电机映射 |
| `enable_all()` / `disable_all()` | 使能/失能所有电机（关节+夹爪） |
| `refresh_all()` / `recv_all()` | 发送状态查询 / 接收 CAN 帧 |
| `get_arm_positions()` → `list[float]` | 读取所有关节位置（弧度） |
| `get_arm_velocities()` → `list[float]` | 读取所有关节速度（弧度/秒） |
| `arm_mit_control(positions, velocities, kp_list, kd_list)` | MIT 模式控制所有关节 |
| `gripper_mit_control(pos, kp, kd)` | MIT 模式控制夹爪 |
| `destroy()` | 销毁句柄，释放资源 |

**辅助函数 `find_sdk_lib(hint=None)`：**

按优先级自动定位 `libxarm_can_sdk.so`：
1. 参数 `hint`（显式路径）
2. 环境变量 `XARM_CAN_SDK_LIB`
3. `publish/xarm_can/package/lib/`（项目发布目录）
4. `xarm_can/build/`（CMake 构建目录）

**C 结构体映射：**

```python
class MitParam(ctypes.Structure):   # ← 对应 C: xarm_sdk_mit_param_t
    _fields_ = [
        ("pos",    c_float),   # 旧 xa.MITParam 中叫 q
        ("vel",    c_float),   # 旧 xa.MITParam 中叫 dq
        ("kp",     c_float),
        ("kd",     c_float),
        ("torque", c_float),   # 旧 xa.MITParam 中叫 tau
    ]
```

---

### 4.9 `_core/__init__.py`

**位置：** `xarm_teleop_sdk/_core/__init__.py`

**职责：** 将 `_core` 目录标记为 Python 包，提供编译状态检查辅助函数，并描述 Cython `.so` 加载策略。

```python
CYTHON_COMPILED: bool = _is_compiled()
# True = 三个 .so 文件都存在，Cython 受保护模式
# False = 回退到 Python 实现，功能相同，但源码可见
```

---

### 4.10 `_core/xarm_teleop_core.pyx`

**位置：** `xarm_teleop_sdk/_core/xarm_teleop_core.pyx`

**职责：** 仿真遥操作核心实现（Cython 保护）。编译为 `.so` 后，`controller.py` 优先加载此模块。

**关键类：** `TeleopCoreImpl`

| 方法 | 说明 |
|------|------|
| `__init__(config, ik_solver, xr_provider)` | 从 YAML 配置初始化，支持注入自定义 IK 和 XR 接口 |
| `run(stop_event, step_callback, joint_publish_callback)` | 主控制循环（阻塞），包含 MuJoCo 窗口 + 控制逻辑 |
| `_compute_ik_targets()` | 读取 XR 数据、计算双臂目标位姿 `{side: (pos, rot)}` |
| `_solve_and_apply_ik(targets)` | 调用 mink 求解 IK，更新 `mj_data.ctrl` |
| `_reset_robot()` | smoothstep 平滑复位（由 A 键触发） |

**与 Python 回退的差异：** 行为完全相同，Cython 版本将核心算法编译为机器码，用户无法直接读取源码。

---

### 4.11 `_core/xarm_ik_core.pyx`

**位置：** `xarm_teleop_sdk/_core/xarm_ik_core.pyx`

**职责：** 基于 MuJoCo + Mink 的双臂 IK 求解核心（Cython 保护）。实现 `IKSolverBase` 接口。

**关键类：** `XarmIKSolverImpl`

| 方法 | 说明 |
|------|------|
| `solve(targets)` | IKSolverBase 接口：单步求解，返回 IKResult |
| `solve_step(targets, update_state)` | 高频实时接口（cpdef，支持 C/Python 双侧调用） |
| `solve_until_converged(...)` | 离线规划接口，含误差统计和收敛判断 |
| `get_ee_pose(side)` | 读取当前末端位姿 (pos, rot_matrix) |
| `reset(qpos)` | 重置内部关节角状态 |

---

### 4.12 `_core/xarm_hw_core.pyx`

**位置：** `xarm_teleop_sdk/_core/xarm_hw_core.pyx`

**职责：** 真机硬件控制核心（Cython 保护）。与 `scripts/hardware/xarm_control_mit.py` 功能等价，作为 ROS2 节点运行。

**关键类：** `DualXArmControllerImpl`（继承 `rclpy.node.Node`）

| 成员/方法 | 说明 |
|-----------|------|
| `left_xarm` / `right_xarm` | `XArmSDKArm` 实例（C SDK 封装） |
| `servo_loop()` | 500Hz 伺服控制回调（状态机驱动 MIT 控制） |
| `openarm_joints_callback()` | 接收 `/dual_xarm/joints`，应用 EMA 滤波 + 状态判断 |
| `gripper_position_callback()` | 接收 `/dual_xarm/gripperpos` |
| `go_to_init_pose()` | 平滑插值运动到初始位姿 |
| `disable_all_motors()` | 安全失能（关节 + 夹爪，单次调用） |
| `destroy_node()` | 失能电机 + 销毁 SDK 句柄 + 节点清理 |

---

## 5. 配置文件解释

### 5.1 `teleop_config.yaml`

**位置：** `xarm_teleop/config/teleop_config.yaml`

```yaml
# ─── 机器人模型 ───────────────────────────────────────────────
robot:
  xml_path: "openarm/scene.xml"
  # MuJoCo 场景 XML 路径（相对于 teleop_config.yaml 文件所在目录）

# ─── IK 求解配置 ──────────────────────────────────────────────
ik:
  frequency_hz: 200
  # IK 主循环频率（每秒求解多少次），越高越流畅，但 CPU 负担越重
  max_steps: 100
  # solve_until_converged 的最大迭代步数
  position_tol_mm: 5.0
  # 位置误差容限（mm），超过此值判定 IKResult.success=False
  rotation_tol_deg: 2.0
  # 姿态误差容限（度）

# ─── VR 输入配置 ──────────────────────────────────────────────
xr:
  filter_alpha: 0.3
  # VR 手柄位置 EMA 滤波系数（0 到 1，越小越平滑）
  scale_factor: 1.0
  # 手柄运动到机器人末端运动的缩放比例（1.0 = 1:1）
  trigger_threshold: 0.5
  # 扳机按下判定阈值（0~1）

# ─── 末端控制配置 ─────────────────────────────────────────────
control:
  left:
    ee_name: "xarm_left_hand_tcp"
    # MuJoCo XML 中左臂末端 site 的名称
  right:
    ee_name: "xarm_right_hand_tcp"
    # 右臂末端 site 名称

# ─── 重置动画配置 ─────────────────────────────────────────────
reset:
  cooldown_sec: 2.0
  # 两次重置之间的最短间隔（秒），防止误触
  smoothstep_duration_sec: 1.5
  # smoothstep 插值动画时长（秒）
```

### 5.2 `hw_config.yaml`

**位置：** `xarm_teleop/config/hw_config.yaml`

```yaml
# ─── CAN 接口 ─────────────────────────────────────────────────
can:
  left_interface: "can0"
  # 左臂 CAN 总线接口名称（Linux SocketCAN）
  right_interface: "can1"
  # 右臂 CAN 接口名称
  bitrate: 1000000
  # CAN 波特率（bits/s），Damiao 电机默认 1Mbps

# ─── MIT 控制参数 ─────────────────────────────────────────────
motors:
  kp_list:
    [260, 260, 240, 240, 35, 35, 35,    # 左臂 J1~J7
     260, 260, 240, 240, 35, 35, 35,    # 右臂 J1~J7
     10, 10]                             # 左右夹爪
  # 位置增益（刚度）。J1-J4 大关节用 240-260，J5-J7 小关节用 35
  kd_list:
    [15, 15, 15, 10, 1.2, 1.2, 1.0,
     15, 15, 15, 10, 1.2, 1.2, 1.0,
     0.5, 0.5]
  # 速度增益（阻尼）。典型值：Kp/20

# ─── 初始化位置 ───────────────────────────────────────────────
init_pose:
  left_qpos:  [0, 0, 0, 1.57, 0, 1.57, 0]
  # 左臂初始关节角（弧度）。J4=90°, J6=90° 为标准就绪姿势
  right_qpos: [0, 0, 0, 1.57, 0, 1.57, 0]

# ─── 夹爪配置 ─────────────────────────────────────────────────
gripper:
  open_angle_rad: 0.0
  close_angle_rad: 0.5
  # 夹爪完全张开/关闭的关节角（弧度）

# ─── 滤波配置 ─────────────────────────────────────────────────
filter:
  alpha: 0.1
  # 硬件关节目标 EMA 滤波系数（比 VR 端更保守）

# ─── 安全限幅配置 ─────────────────────────────────────────────
init_motion:
  max_step_rad: 0.08
  # 每步最大关节角变化（弧度），约 4.6°
  interp_duration_sec: 3.0
  # 初始化插值运动时长（秒）
```

---

## 6. 示例脚本解释

### 6.1 `run_teleop_default.py` — 最小使用示例

**展示内容：** 3 行代码启动完整遥操作

```python
from xarm_teleop_sdk import TeleopController

ctrl = TeleopController()   # 使用默认配置文件
ctrl.start()
ctrl.wait()
```

**适合用于：** 验证环境配置是否正常，快速上手体验

---

### 6.2 `run_teleop_with_data_collection.py` — 数据采集示例

**展示内容：** 通过 `set_step_callback` 采集遥操作过程数据

```python
frames = []

def on_step(state):
    """每步调用一次（200Hz）。"""
    frames.append({
        "timestamp_ns": state["timestamp_ns"],
        "joint_q": state["joint_q"].tolist(),
        "left_target_pos": state["left_target_pos"].tolist(),
        "left_grip_trigger": state["left_grip_trigger"],
    })

ctrl = TeleopController()
ctrl.set_step_callback(on_step)
ctrl.start()
try:
    ctrl.wait()
except KeyboardInterrupt:
    ctrl.stop()
    ctrl.wait()

# 保存数据
with open("episode.pkl", "wb") as f:
    pickle.dump(frames, f)
```

**`state` 字典字段说明：**

| 键 | 类型 | 说明 |
|----|------|------|
| `timestamp_ns` | `int` | 帧时间戳（纳秒） |
| `joint_q` | `np.ndarray` | 18 维当前关节角 |
| `left_target_pos` | `np.ndarray` | 左臂末端目标位置 `[x,y,z]` |
| `left_target_quat` | `np.ndarray` | 左臂末端目标姿态 `[qx,qy,qz,qw]` |
| `right_target_pos` | `np.ndarray` | 右臂末端目标位置 |
| `right_target_quat` | `np.ndarray` | 右臂末端目标姿态 |
| `left_grip_trigger` | `float` | 左手扳机值（0~1） |
| `right_grip_trigger` | `float` | 右手扳机值（0~1） |

---

### 6.3 `run_teleop_custom_ik.py` — 自定义 IK 示例

**展示内容：** 实现 `IKSolverBase` 并注入

```python
class PassthroughIKSolver(IKSolverBase):
    """直通 IK：始终返回全零关节角（测试用）。"""
    def solve_step(self, targets, update_state=True):
        return np.zeros(16)
    def solve_until_converged(self, targets, **kwargs):
        return IKResult(success=True, q=np.zeros(16), ...)
    def get_ee_pose(self, side):
        return np.zeros(3), np.eye(3)
    def reset(self, qpos=None):
        pass

ctrl = TeleopController(ik_solver=PassthroughIKSolver())
```

**适合用于：** 调试 VR 数据流，不需要 MuJoCo 环境

---

### 6.4 `run_teleop_replay.py` — 数据回放示例

**展示内容：** 实现 `XRPoseProvider` 从文件回放 VR 数据

```python
class FileReplayProvider(XRPoseProvider):
    """从 .pkl 文件回放历史 VR 数据。"""
    def __init__(self, file_path, loop=False):
        with open(file_path, "rb") as f:
            self._frames = pickle.load(f)
        self._idx = 0
        self._loop = loop

    def get_pose(self, device_name):
        frame = self._frames[self._idx]
        # 从 frame 中提取对应设备的位姿
        return frame["poses"].get(device_name, np.array([0,0,0,0,0,0,1.0]))
    ...
```

**适合用于：** 重现遥操作轨迹、离线调试 IK 参数

---

### 6.5 `run_hw_controller.py` — 独立硬件控制示例

**展示内容：** 独立启动硬件控制节点，不依赖仿真进程

```python
ctrl = HardwareController(
    left_can="can0",
    right_can="can1",
    config_path="config/hw_config.yaml",
)
ctrl.go_to_init_pose()
ctrl.spin()              # 阻塞，等待 ROS2 消息
```

**适合用于：** 硬件测试，或需要分开启动仿真和硬件进程的场景

---

## 7. 原始脚本（scripts 目录）说明

`scripts/` 目录保留原始运行脚本，作为 Cython 回退的依据和调试参考：

| 文件 | 作用 |
|------|------|
| `simulation/xarm_mujoco_teleop_mit.py` | 原始仿真 + IK 主程序。TeleopController 在 Cython 不可用时回退到此文件中的 `OpenarmMujocoTeleopController` |
| `hardware/xarm_control_mit.py` | 原始硬件控制节点。HardwareController 在 Cython 不可用时回退到此文件中的 `DualXArmController` |
| `misc/xarm_ik_solver.py` | 独立 IK 测试工具 |

**注意：** SDK 发布包中**不包含** `scripts/` 目录，用户不应直接运行这些脚本。

---

## 8. 构建脚本解释

**位置：** `build_publish_all.sh`（工作区根目录）

**用途：** 一键构建 xarm_can 和 xarm_teleop 的发布包，输出到 `publish/` 目录。

**命令行参数：**

| 命令 | 说明 |
|------|------|
| `bash build_publish_all.sh` | 构建全部模块 |
| `bash build_publish_all.sh all` | 同上 |
| `bash build_publish_all.sh xarm_can` | 只构建 xarm_can |
| `bash build_publish_all.sh xarm_teleop` | 只构建 xarm_teleop |
| `bash build_publish_all.sh verify` | 只验证已有构建产物 |

**脚本内部函数：**

| 函数 | 说明 |
|------|------|
| `log_info / log_success / log_error / log_warn` | 带颜色的日志输出 |
| `build_xarm_can()` | cmake 构建 → 复制头文件/库/脚本/示例 → SONAME 软链接 |
| `build_xarm_teleop()` | Cython 编译 → 复制 SDK 文件 → 生成 ROS2 节点 → 生成启动脚本 |
| `verify_publish()` | 检查 `publish/` 目录中所有必要文件是否存在 |
| `main()` | 解析参数，调用对应函数 |

---

## 9. 发布包结构与源码映射

| 发布包路径 | 源码路径 | 说明 |
|-----------|---------|------|
| `publish/xarm_can/package/include/` | `xarm_can/include/` | C 头文件 |
| `publish/xarm_can/package/lib/libxarm_can_sdk.so` | cmake 构建产物 | 共享库 |
| `publish/xarm_can/package/libexec/*.sh` | `xarm_can/setup/` | CAN 配置脚本 |
| `publish/xarm_teleop/xarm_teleop_sdk/*.py` | `xarm_teleop/xarm_teleop_sdk/*.py` | SDK 开放层 |
| `publish/xarm_teleop/xarm_teleop_sdk/_core/*.so` | Cython 编译产物 | 核心保护层 |
| `publish/xarm_teleop/config/` | `xarm_teleop/config/` | 参考配置文件 |
| `publish/xarm_teleop/examples/` | `xarm_teleop/examples/` | 示例脚本 |
| `publish/xarm_teleop/openarm/` | `xarm_teleop/openarm/` | 机器人模型 |
| `publish/xarm_teleop/ros2/` | 构建脚本生成 | ROS2 节点和 launch 文件 |
| `publish/xarm_teleop/scripts/` | 构建脚本生成 | 快速启动 shell 脚本 |

**注意：不包含的内容：**

| 排除内容 | 原因 |
|---------|------|
| `xarm_teleop/scripts/` 原始脚本 | 仅供内部参考，SDK 用户不需要 |
| `xarm_teleop_sdk/_core/*.pyx` | Cython 源文件，受保护 |
| `xarm_teleop/xrobotoolkit_teleop/` | 内部 VR 适配层，不对外暴露 |
| cmake 构建中间文件 | 非必要 |

---

## 10. 机器人模型文件说明

**位置：** `xarm_teleop/openarm/`

```
openarm/
├── openarm_bimanual.urdf    ← 双臂机器人 URDF 描述文件
├── openarm_bimanual.xml     ← MuJoCo 版本（由 urdf 转换）
├── openarm_single.urdf      ← 单臂版本 URDF
├── scene.xml                ← MuJoCo 场景文件（包含地面、光源、双臂）
├── meshes/                  ← 各连杆的 STL/OBJ 网格文件
│   ├── link1.stl
│   ├── link2.stl
│   └── ...
└── openarm_description/     ← ROS2 功能包格式的模型描述
    └── ...
```

**`scene.xml` 的作用：**

`scene.xml` 是 MuJoCo 仿真的入口文件，它通过 `<include>` 引用 `openarm_bimanual.xml`（机器人模型），并添加地面、天空盒、光源等环境元素。

`teleop_config.yaml` 中的 `robot.xml_path` 指向此文件。

**模型文件来源：**

`openarm_bimanual.xml` 由 `openarm_bimanual.urdf` 通过 MuJoCo 的 `compile` 工具自动生成，通常不需要手动修改。
如需更新机器人型号，只需替换 URDF 文件并重新生成 XML。

---

*文档版本：v1.0.0 | 更新日期：2026-05-08*
