# xarm_teleop SDK 使用指南

---

## 目录

1. [SDK 目录结构](#1-sdk-目录结构)
2. [接口总览](#2-接口总览)
3. [API 详细说明](#3-api-详细说明)
4. [快速上手](#4-快速上手)
5. [示例详细讲解](#5-示例详细讲解)
6. [典型调用时序](#6-典型调用时序)
7. [常见问题排查指南](#7-常见问题排查指南)

---

## 1. SDK 目录结构

```text
publish/xarm_teleop/
├── xarm_teleop_sdk/              # Python SDK 包（pip install . 可安装）
│   ├── __init__.py               # 对外接口统一导出
│   ├── controller.py             # TeleopController — 遥操作主控制器
│   ├── ik_base.py                # IKSolverBase + IKResult
│   ├── xr_base.py                # XRPoseProvider — VR 数据源抽象接口
│   ├── hw_controller.py          # HardwareController — 真机硬件控制器
│   ├── config.py                 # YAML 配置加载工具
│   ├── utils/
│   │   ├── __init__.py
│   │   ├── geometry.py           # 坐标变换工具函数（开放源码）
│   │   └── xarm_can_sdk_wrapper.py  # xarm_can C SDK ctypes 封装层（开放源码）
│   └── _core/
│       ├── __init__.py              # Cython 核心模块说明 + 编译状态检查
│       ├── xarm_teleop_core.pyx     # 主控制循环核心（源码，需编译）
│       ├── xarm_ik_core.pyx         # IK 求解核心（源码，需编译）
│       ├── xarm_hw_core.pyx         # 硬件控制核心（源码，需编译）
│       ├── xarm_teleop_core.so      # 编译后产物（发布时提供）
│       ├── xarm_ik_core.so          # 编译后产物（发布时提供）
│       └── xarm_hw_core.so          # 编译后产物（发布时提供）
├── config/
│   ├── teleop_config.yaml        # 仿真遥操作参数配置
│   └── hw_config.yaml            # 硬件控制参数配置
├── examples/
│   ├── run_teleop_default.py         # 示例 1：开箱即用最小示例
│   ├── run_teleop_with_data_collection.py  # 示例 2：带数据采集
│   ├── run_teleop_custom_ik.py       # 示例 3：自定义 IK 求解器
│   ├── run_teleop_replay.py          # 示例 4：历史数据回放
│   └── run_hw_controller.py          # 示例 5：独立运行硬件节点
├── ros2/
│   ├── xarm_teleop_sim_node.py       # 仿真进程 ROS2 节点
│   ├── xarm_teleop_hw_node.py        # 硬件进程 ROS2 节点
│   └── launch/
│       └── teleop.launch.py          # ROS2 Launch 文件
├── openarm/                          # 机器人 URDF / MuJoCo 模型文件
├── scripts/
│   ├── launch_teleop.sh              # 完整遥操作（仿真+硬件）
│   ├── launch_sim_only.sh            # 仅仿真调试
│   └── launch_hw_only.sh             # 仅硬件节点
├── pyproject.toml
├── VERSION
└── README.md
```

**说明：**

- `xarm_teleop_sdk/`：SDK Python 包，`pip install .` 后可在任意 Python 环境中导入
- `_core/*.so`：Cython 编译的核心实现，受保护，不对外暴露源码
- `utils/geometry.py`：坐标变换工具，完整开放源码，可直接查阅和复用
- `config/`：参考配置文件，根据实际硬件和场景修改后使用
- `examples/`：五个由简到繁的完整示例脚本，推荐按顺序阅读

---

## 2. 接口总览

> 导入路径：`from xarm_teleop_sdk import ...`

### 2.1 对外导出对象

| 对象 | 类型 | 说明 |
|------|------|------|
| `TeleopController` | 类 | 遥操作主控制器，开箱即用 |
| `IKSolverBase` | 抽象基类 | IK 求解器接口，可继承后替换默认实现 |
| `IKResult` | 数据类 | IK 求解结果，包含关节角、误差、状态信息 |
| `XRPoseProvider` | 抽象基类 | VR 数据源接口，可继承后接入任意设备 |
| `HardwareController` | 类 | 真机双臂控制器，订阅 ROS2 话题驱动电机 |
| `load_config` | 函数 | 加载 YAML 配置文件为字典 |
| `get_default_teleop_config` | 函数 | 返回默认仿真配置文件路径 |
| `get_default_hw_config` | 函数 | 返回默认硬件配置文件路径 |

### 2.2 TeleopController 公开方法

| 方法 | 说明 |
|------|------|
| `__init__(config_path, ik_solver, xr_provider)` | 创建控制器，三个参数均可选 |
| `start()` | 启动控制循环（非阻塞，后台守护线程） |
| `stop()` | 请求停止（非阻塞，设置停止标志） |
| `wait(timeout)` | 阻塞等待控制循环结束 |
| `is_running()` | 查询运行状态 |
| `set_step_callback(cb)` | 注册每步状态回调（用于数据采集） |
| `set_joint_publish_callback(cb)` | 注册关节发布回调（用于自定义通信） |

### 2.3 HardwareController 公开方法

| 方法 | 说明 |
|------|------|
| `__init__(left_can, right_can, config_path, debug)` | 创建硬件控制器 |
| `go_to_init_pose()` | 阻塞插值运动到初始位置 |
| `set_joint_target(left_joints, right_joints)` | 更新目标关节角（18 维） |
| `set_gripper_trigger(left_trigger, right_trigger)` | 设置夹爪开度（0~1） |
| `disable_all()` | 立即失能所有电机（紧急停止） |
| `spin()` | 启动 ROS2 节点事件循环（阻塞） |

### 2.4 IKSolverBase 抽象方法

| 方法 | 说明 |
|------|------|
| `solve_step(targets, update_state)` | 单步迭代，放在高频控制循环中 |
| `solve_until_converged(targets, ...)` | 迭代至收敛，返回 IKResult |
| `get_ee_pose(side)` | 正运动学：读取当前末端位姿 |
| `reset(qpos)` | 重置内部关节角状态 |

### 2.5 XRPoseProvider 抽象方法

| 方法 | 说明 |
|------|------|
| `get_pose(device_name)` | 返回 7D 位姿 `[x,y,z, qx,qy,qz,qw]`（米 + 归一化四元数） |
| `get_analog_value(key_name)` | 返回扳机/握力值，范围 `[0.0, 1.0]` |
| `get_button_state(button_name)` | 返回按钮状态（True=按下） |
| `get_timestamp_ns()` | 返回纳秒时间戳（有默认实现，可选覆盖） |
| `get_joystick(controller)` | 返回摇杆轴值 `[x, y]`（有默认实现，可选覆盖） |

---

## 3. API 详细说明

### 3.1 `TeleopController` — 遥操作控制器

```python
TeleopController(
    config_path: str | None = None,
    ik_solver:   IKSolverBase | None = None,
    xr_provider: XRPoseProvider | None = None,
)
```

**参数：**

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `config_path` | `str \| None` | `None` | YAML 配置文件路径。`None` 时自动使用 `config/teleop_config.yaml` |
| `ik_solver` | `IKSolverBase \| None` | `None` | IK 求解器实现。`None` 时使用内置 MuJoCo + mink 实现 |
| `xr_provider` | `XRPoseProvider \| None` | `None` | VR 数据源实现。`None` 时使用内置 xrobotoolkit_sdk 实现 |

**异常：**

| 异常类型 | 触发条件 |
|---------|---------|
| `FileNotFoundError` | 配置文件路径不存在 |
| `ValueError` | 配置文件格式错误或缺少必要字段 |
| `RuntimeError` | 核心模块（.so）加载失败 |

**内部回退机制：**

控制器启动时优先尝试加载 Cython 编译的 `._core.xarm_teleop_core`；
若未找到（如开发环境未编译），自动回退到纯 Python 实现（`OpenarmMujocoTeleopController`）。
两种模式对外接口完全一致。

---

#### 3.1.1 `start()` — 启动控制循环

```python
controller.start() -> None
```

非阻塞，启动后台守护线程运行控制循环（约 200Hz）。
调用后立即返回，控制循环在后台运行。

---

#### 3.1.2 `stop()` — 请求停止

```python
controller.stop() -> None
```

设置停止标志，控制循环在下一个周期检测到后安全退出。
非阻塞，停止完成前即返回。
通常在 `KeyboardInterrupt` 处理中调用，之后再调用 `wait()` 等待实际结束。

---

#### 3.1.3 `wait(timeout)` — 阻塞等待

```python
controller.wait(timeout: float | None = None) -> bool
```

阻塞等待控制循环结束。

| 参数 | 说明 |
|------|------|
| `timeout` | 最长等待秒数，`None` 表示无限等待 |

**返回值：** `True` = 正常结束，`False` = 超时仍未结束

---

#### 3.1.4 `set_step_callback(cb)` — 注册每步回调

```python
controller.set_step_callback(
    cb: Callable[[dict], None]
) -> None
```

注册每控制步结束后的回调函数，用于数据采集。
回调在控制线程中同步调用，需保证执行速度（建议 < 0.5ms）。

**回调参数字典 `state` 的字段：**

| 字段 | 类型 | 说明 |
|------|------|------|
| `timestamp_ns` | `int` | 当前步时间戳（纳秒） |
| `joint_q` | `list[float]` | 当前 18 维关节角（左 7 + 右 7 + 左夹爪 + 右夹爪 + 2 余量） |
| `left_target_pos` | `list[float]` | 左臂目标末端位置 `[x, y, z]`（米） |
| `left_target_quat` | `list[float]` | 左臂目标末端姿态四元数 `[qx, qy, qz, qw]` |
| `right_target_pos` | `list[float]` | 右臂目标末端位置 |
| `right_target_quat` | `list[float]` | 右臂目标末端姿态四元数 |
| `left_grip_trigger` | `float` | 左手扳机值 `[0.0, 1.0]` |
| `right_grip_trigger` | `float` | 右手扳机值 `[0.0, 1.0]` |

---

#### 3.1.5 `set_joint_publish_callback(cb)` — 注册关节发布回调

```python
controller.set_joint_publish_callback(
    cb: Callable[[list[float]], None]
) -> None
```

注册关节角发布回调。默认通过 ROS2 发布到 `/dual_xarm/joints`；
注入此回调后，每步关节角还会额外传给此函数（可用于自定义通信协议）。

---

### 3.2 `HardwareController` — 硬件控制器

```python
HardwareController(
    left_can:    str = "can0",
    right_can:   str = "can1",
    config_path: str | None = None,
    debug:       bool = False,
)
```

**参数：**

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `left_can` | `str` | `"can0"` | 左臂 CAN 接口名（SocketCAN） |
| `right_can` | `str` | `"can1"` | 右臂 CAN 接口名 |
| `config_path` | `str \| None` | `None` | 硬件配置 YAML 路径，`None` 使用默认 `config/hw_config.yaml` |
| `debug` | `bool` | `False` | 是否开启详细调试日志 |

**内部状态机：**

```
INIT → MOVING → HOLD
  ↑               |
  └───────────────┘（收到停止信号后回到 INIT）
```

- `INIT`：节点刚启动，等待首次关节目标
- `MOVING`：平滑插值运动（`step_towards` 限幅）
- `HOLD`：关节已到达目标，维持当前位置

**MIT 控制参数（来自 `hw_config.yaml`）：**

| 关节 | KP | KD |
|------|----|----|
| J1 | 280 | 20 |
| J2 | 280 | 20 |
| J3 | 240 | 10 |
| J4 | 240 | 20 |
| J5 | 35 | 1.2 |
| J6 | 35 | 1.2 |
| J7 | 35 | 1.2 |
| 夹爪 | 10 | 0.2 |

---

#### 3.2.1 `set_joint_target(left_joints, right_joints)` — 设置目标关节角

```python
controller.set_joint_target(
    left_joints:  list[float],   # 左臂 7 个关节角（弧度）
    right_joints: list[float],   # 右臂 7 个关节角（弧度）
) -> None
```

更新目标关节角，控制节点在下一个 500Hz 周期应用。
通常由 `TeleopController` 的 `set_joint_publish_callback` 自动调用，
不需要手动调用。

---

#### 3.2.2 `set_gripper_trigger(left_trigger, right_trigger)` — 设置夹爪

```python
controller.set_gripper_trigger(
    left_trigger:  float,   # [0.0, 1.0]，0=完全张开，1=完全闭合
    right_trigger: float,
) -> None
```

---

#### 3.2.3 `disable_all()` — 紧急失能

```python
controller.disable_all() -> None
```

立即发送失能指令给所有电机，机械臂进入无力矩状态。
**用于紧急停止，失能后机械臂会因重力下垂，请确保已做好安全保护。**

---

### 3.3 `IKSolverBase` — IK 求解器抽象接口

继承此类来替换内置 IK 实现（MuJoCo + mink）：

```python
from xarm_teleop_sdk import IKSolverBase, IKResult
import numpy as np

class MyIKSolver(IKSolverBase):
    def solve_step(self, targets, update_state=True):
        # 自定义 IK 逻辑（解析解或其他数值方法）
        q = np.zeros(16)  # 返回关节角向量
        return q

    def solve_until_converged(self, targets, max_steps=500,
                               tol=1e-3, pos_tol_mm=5.0,
                               rot_tol_deg=2.0, verbose=False):
        q = self.solve_step(targets)
        return IKResult(success=True, q=q, converged=True, message="OK")

    def get_ee_pose(self, side):
        # 返回 (pos_3d, rot_3x3)
        return np.zeros(3), np.eye(3)

    def reset(self, qpos=None):
        pass
```

**`targets` 字典格式：**

```python
targets = {
    "left": (
        np.array([x, y, z]),          # 位置（米）
        np.array([[r00,r01,r02],      # 旋转矩阵（3×3）
                  [r10,r11,r12],
                  [r20,r21,r22]]),
    ),
    "right": (pos_right, rot_right),
}
```

两侧均可选填：只控制左臂时仅填 `"left"` 键即可。

---

### 3.4 `IKResult` — IK 求解结果

```python
@dataclass
class IKResult:
    success:    bool              # 是否满足误差阈值
    q:          np.ndarray        # 关节角向量（弧度），shape=(N,)
    pos_errors: dict[str, float]  # 位置误差（毫米），如 {"left": 1.2, "right": 2.8}
    rot_errors: dict[str, float]  # 姿态误差（度）
    iterations: int               # 实际迭代次数
    converged:  bool              # 是否在 max_steps 内数值收敛
    message:    str               # 结果描述
```

**使用建议：**

```python
result = solver.solve_until_converged(targets)
if not result.success:
    print(f"IK 求解失败: {result.message}")
    # 处理失败情况（保持上一步关节角、报警等）
else:
    apply_joints(result.q)
```

---

### 3.5 `XRPoseProvider` — VR 数据源抽象接口

#### 3.5.1 `get_pose(device_name)` — 获取设备位姿

```python
provider.get_pose(device_name: str) -> np.ndarray
```

| `device_name` 有效值 | 说明 |
|---------------------|------|
| `"left_controller"` | 左手控制器 |
| `"right_controller"` | 右手控制器 |
| `"headset"` | 头显（可选，用于相对定位） |

**返回值：** `shape=(7,)` 数组 `[x, y, z, qx, qy, qz, qw]`，位置单位为米，四元数为归一化格式。

#### 3.5.2 `get_analog_value(key_name)` — 获取模拟输入

| `key_name` 有效值 | 说明 |
|------------------|------|
| `"left_trigger"` | 左手食指扳机 |
| `"right_trigger"` | 右手食指扳机 |
| `"left_grip"` | 左手握力键 |
| `"right_grip"` | 右手握力键 |

**返回值：** `float`，范围 `[0.0, 1.0]`。

#### 3.5.3 `get_button_state(button_name)` — 获取按钮状态

| `button_name` 有效值 | 说明 |
|---------------------|------|
| `"A"` | 右手 A 键（重置触发器） |
| `"B"` | 右手 B 键 |
| `"X"` | 左手 X 键 |
| `"Y"` | 左手 Y 键 |
| `"left_menu_button"` | 左手菜单键 |
| `"right_menu_button"` | 右手菜单键 |

---

### 3.6 配置工具

```python
from xarm_teleop_sdk import load_config, get_default_teleop_config, get_default_hw_config

# 加载配置文件为 dict
config = load_config("config/teleop_config.yaml")

# 获取默认配置文件路径
teleop_path = get_default_teleop_config()   # → ".../config/teleop_config.yaml"
hw_path     = get_default_hw_config()       # → ".../config/hw_config.yaml"
```

#### 3.6.1 `teleop_config.yaml` 配置说明

```yaml
robot:
  xml_path: "../openarm/scene.xml"   # MuJoCo 场景 XML
  qpos_init: [0, 0, 0, ...]          # 初始关节角（16 维）

ik:
  solver: "mink"                     # QP 求解器（固定为 mink）
  frequency_hz: 200                  # IK 求解频率
  costs:
    position: 1.0                    # 位置任务权重
    orientation: 0.1                 # 姿态任务权重
    posture: 0.01                    # 姿势保持权重
  lm_damping: 1e-6                   # Levenberg-Marquardt 阻尼

xr:
  provider: "xrobotoolkit"           # 默认 VR 数据源
  coordinate_transform: true         # 是否进行坐标系变换
  filter_alpha: 0.3                  # EMA 滤波系数（0~1，越小越平滑）

control:
  left:
    ee_name: "xarm_left_hand_tcp"    # 左臂末端 body 名称
    gripper_open: -1.0472            # 夹爪全开角度（rad）
    gripper_close: 0.0               # 夹爪全闭角度（rad）
  right:
    ee_name: "xarm_right_hand_tcp"
    gripper_open: -1.0472
    gripper_close: 0.0

reset:
  button: "A"                        # 触发重置的按钮名
  cooldown: 0.5                      # 重置冷却时间（秒）
```

#### 3.6.2 `hw_config.yaml` 配置说明

```yaml
can:
  left:  "can0"
  right: "can1"

motors:
  kp: [280, 280, 240, 240, 35, 35, 35, 10]   # 8 个电机位置增益
  kd: [20,  20,  10,  20,  1.2,1.2,1.2, 0.2] # 8 个电机速度阻尼

init_pose:
  left:  [0, 0, 0, 0, 0, 0, 0]  # 左臂 7 关节初始角（弧度）
  right: [0, 0, 0, 0, 0, 0, 0]

gripper:
  open_pos:  -1.0472
  close_pos: 0.0

filter:
  alpha:    0.1     # EMA 滤波系数
  eps:      0.01    # 静止阈值（弧度）
  max_step: 0.08    # 单步最大移动量（弧度，安全限幅）
  servo_dt: 0.002   # 伺服周期（秒，对应 500Hz）
```

---

## 4. 快速上手

### 4.1 环境准备

**系统依赖：**

```bash
# Ubuntu 22.04 + ROS2 Humble 环境
source /opt/ros/humble/setup.bash

# Python 依赖
pip install numpy scipy pyyaml mujoco mink loop-rate-limiters
```

**硬件控制依赖（真机模式）：**

xarm_teleop SDK 通过 **ctypes** 调用 `libxarm_can_sdk.so`（xarm_can C ABI SDK），无需安装 xarm_can Python 绑定包。

```bash
# 方式 1：运行发布脚本自动生成（推荐）
bash build_publish_all.sh
# 生成路径：publish/xarm_can/package/lib/libxarm_can_sdk.so

# 方式 2：手动指定路径（通过环境变量）
export XARM_CAN_SDK_LIB=/path/to/libxarm_can_sdk.so

# 方式 3：在 hw_config.yaml 中指定
# can:
#   sdk_lib_path: "/path/to/libxarm_can_sdk.so"
```

验证 SDK 可用：

```bash
python3 -c "
from xarm_teleop_sdk.utils import find_sdk_lib, XArmSDKArm
lib = find_sdk_lib()
print(f'SDK 路径: {lib}')
print(f'SDK 版本: {XArmSDKArm.get_sdk_version(lib)}')
"
```

**编译 Cython 核心（可选，提供代码保护）：**

> 未编译时 SDK 自动回退到纯 Python 实现，功能完全相同。

```bash
cd /path/to/xarm_teleop
pip install cython numpy
python setup_cython.py build_ext --inplace

# 验证编译成功
python3 -c "
from xarm_teleop_sdk._core import CYTHON_COMPILED
print('Cython 核心已编译:', CYTHON_COMPILED)
"
```

**安装 SDK：**

```bash
cd /path/to/publish/xarm_teleop
pip install .
```

验证安装：

```bash
python3 -c "from xarm_teleop_sdk import TeleopController; print('OK')"
# 预期输出：OK
```

---

### 4.2 Step 1：检查配置文件

打开 `config/teleop_config.yaml`，确认以下参数与实际硬件一致：

```yaml
robot:
  xml_path: "/absolute/path/to/openarm/scene.xml"  # 必须是绝对路径或正确的相对路径

xr:
  filter_alpha: 0.3    # 根据抖动情况调整：抖动大→减小，延迟大→增大
```

---

### 4.3 Step 2：配置 CAN 接口（真机模式）

```bash
# 配置 CAN 接口（需要 sudo）
cd /path/to/publish/xarm_can/package/libexec
bash setup_can_interfaces.sh

# 验证接口状态
ip link show | grep can
# 预期输出：can0: <NOARP,UP,LOWER_UP,ECHO> ...
#           can1: <NOARP,UP,LOWER_UP,ECHO> ...
```

---

### 4.4 Step 3：运行最小示例（纯仿真）

```bash
cd /path/to/publish/xarm_teleop
python3 examples/run_teleop_default.py
```

MuJoCo 可视化窗口弹出后，戴上 VR 头显即可开始遥操作。
按 `Ctrl+C` 退出。

---

### 4.5 Step 4：完整双进程真机模式

**终端 1（仿真节点 + ROS2 发布）：**

```bash
source /opt/ros/humble/setup.bash
python3 examples/run_teleop_default.py
```

**终端 2（硬件节点 + 真机控制）：**

```bash
source /opt/ros/humble/setup.bash
python3 examples/run_hw_controller.py --left-can can0 --right-can can1
```

或者使用一键启动脚本：

```bash
bash scripts/launch_teleop.sh
```

---

### 4.6 Step 5：数据采集

```bash
python3 examples/run_teleop_with_data_collection.py \
    --output my_session.pkl
```

采集完成后文件保存在当前目录，文件名格式为 `teleop_data_YYYYMMDD_HHMMSS.pkl`。

---

## 5. 示例详细讲解

### 5.1 示例 1：`run_teleop_default.py` — 最小示例

```python
from xarm_teleop_sdk import TeleopController

ctrl = TeleopController(config_path="config/teleop_config.yaml")
ctrl.start()
try:
    ctrl.wait()
except KeyboardInterrupt:
    ctrl.stop()
    ctrl.wait(timeout=5.0)
```

**执行流程：**

| 阶段 | 操作 | 说明 |
|------|------|------|
| 1 | `TeleopController(...)` | 加载配置、验证格式、初始化核心模块 |
| 2 | `ctrl.start()` | 启动后台控制线程，立即返回 |
| 3 | `ctrl.wait()` | 主线程阻塞，等待 MuJoCo 窗口关闭 |
| 4 | `KeyboardInterrupt` | Ctrl+C 触发，调用 `stop()` 通知停止 |
| 5 | `ctrl.wait(timeout=5.0)` | 等待后台线程优雅退出 |

---

### 5.2 示例 2：`run_teleop_with_data_collection.py` — 数据采集

```python
import pickle, time
from xarm_teleop_sdk import TeleopController

frames = []

def on_step(state: dict):
    frames.append(state)  # 每步约 5ms，200Hz

ctrl = TeleopController(config_path="config/teleop_config.yaml")
ctrl.set_step_callback(on_step)
ctrl.start()

try:
    ctrl.wait()
except KeyboardInterrupt:
    ctrl.stop()
    ctrl.wait(timeout=5.0)

# 保存数据
filename = f"teleop_data_{time.strftime('%Y%m%d_%H%M%S')}.pkl"
with open(filename, "wb") as f:
    pickle.dump(frames, f)
print(f"保存 {len(frames)} 帧数据到 {filename}")
```

**采集到的数据格式（每帧 `state` 字典）：**

| 字段 | 形状 | 说明 |
|------|------|------|
| `timestamp_ns` | scalar | 纳秒时间戳 |
| `joint_q` | `(18,)` | 18 维关节角 |
| `left_target_pos` | `(3,)` | 左臂目标位置 |
| `left_target_quat` | `(4,)` | 左臂目标姿态四元数 |
| `right_target_pos` | `(3,)` | 右臂目标位置 |
| `right_target_quat` | `(4,)` | 右臂目标姿态四元数 |
| `left_grip_trigger` | scalar | 左手扳机 |
| `right_grip_trigger` | scalar | 右手扳机 |

---

### 5.3 示例 3：`run_teleop_custom_ik.py` — 自定义 IK 求解器

展示如何替换内置 IK 实现，使用自定义算法（如解析解 IK）：

```python
from xarm_teleop_sdk import TeleopController, IKSolverBase, IKResult
import numpy as np

class PassthroughIKSolver(IKSolverBase):
    """最简 IK 实现：直接返回当前关节角（用于调试/框架验证）。"""

    def __init__(self):
        self._q = np.zeros(16)

    def solve_step(self, targets, update_state=True):
        # 在此处替换为真实 IK 算法
        return self._q.copy()

    def solve_until_converged(self, targets, **kwargs):
        q = self.solve_step(targets)
        return IKResult(success=True, q=q, converged=True, message="OK")

    def get_ee_pose(self, side):
        return np.zeros(3), np.eye(3)

    def reset(self, qpos=None):
        if qpos is not None:
            self._q = np.array(qpos)

my_ik = PassthroughIKSolver()
ctrl = TeleopController(
    config_path="config/teleop_config.yaml",
    ik_solver=my_ik,   # 注入自定义 IK
)
ctrl.start()
ctrl.wait()
```

**实现要点：**

1. `solve_step` 必须在 5ms 内返回（控制循环频率 200Hz）
2. `targets` 字典键为 `"left"` / `"right"`，值为 `(pos_3d, rot_3x3)`
3. 返回的关节角向量长度需与模型关节数一致（双臂共 16 关节）
4. `update_state=False` 时不应修改内部状态（用于试算）

---

### 5.4 示例 4：`run_teleop_replay.py` — 历史数据回放

```python
from xarm_teleop_sdk import TeleopController, XRPoseProvider
import pickle, numpy as np

class FileReplayProvider(XRPoseProvider):
    def __init__(self, pkl_path, loop=False):
        with open(pkl_path, "rb") as f:
            self.frames = pickle.load(f)
        self.loop = loop
        self._idx = 0

    def get_pose(self, device_name):
        frame = self.frames[min(self._idx, len(self.frames)-1)]
        self._idx += 1
        if self.loop and self._idx >= len(self.frames):
            self._idx = 0
        key = device_name + "_pose"
        return np.array(frame.get(key, [0,0,0.5, 0,0,0,1]))

    def get_analog_value(self, key_name):
        return 1.0   # 回放时扳机始终激活

    def get_button_state(self, button_name):
        return False  # 回放时不触发按钮

replay = FileReplayProvider("my_session.pkl", loop=True)
ctrl = TeleopController(
    config_path="config/teleop_config.yaml",
    xr_provider=replay,   # 注入回放数据源
)
ctrl.start()
ctrl.wait()
```

**典型用途：**

- 离线验证 IK 求解效果（对比回放轨迹与原始轨迹）
- 在无 VR 设备的环境中测试 SDK 功能
- 调试硬件节点（发送已知轨迹检查电机响应）

---

### 5.5 示例 5：`run_hw_controller.py` — 独立硬件节点

```python
from xarm_teleop_sdk import HardwareController

ctrl = HardwareController(
    left_can="can0",
    right_can="can1",
    config_path="config/hw_config.yaml",
)
ctrl.spin()   # 阻塞，订阅 ROS2 话题并驱动电机
```

**硬件节点接收的 ROS2 话题：**

| 话题 | 消息类型 | 说明 |
|------|---------|------|
| `/dual_xarm/joints` | `Float32MultiArray` | 18 维目标关节角（弧度） |
| `/dual_xarm/gripperpos` | `Float32MultiArray` | 2 维夹爪目标位置（弧度） |

**硬件节点 500Hz 控制循环内部逻辑：**

```
每 2ms（500Hz）：
  1. 读取最新关节角目标
  2. EMA 滤波：q_filtered = α × q_new + (1-α) × q_filtered_prev
  3. 安全限幅：q_safe = step_towards(q_current, q_target, max_step=0.08)
  4. MIT 控制：τ = Kp×(q_target - q_actual) + Kd×(0 - q_vel_actual)
  5. 发送 CAN 指令
```

---

## 6. 典型调用时序

### 6.1 单进程仿真模式（无真机）

```
TeleopController.__init__()
  └─→ load_config()                  ← 加载并验证 YAML
  └─→ _init_core()                   ← 加载 Cython .so 或 Python 回退

TeleopController.start()
  └─→ daemon thread ──────────────────────────────────────┐
                                                          │ 200Hz
         XRPoseProvider.get_pose("left_controller")       │
         XRPoseProvider.get_pose("right_controller")      │
         XRPoseProvider.get_analog_value("left_trigger")  │
         XRPoseProvider.get_button_state("A")             │
                │                                         │
                ▼                                         │
         IKSolverBase.solve_step(targets)                 │
                │                                         │
                ▼                                         │
         step_callback(state)  ← 用户注册的每步回调        │
                │                                         │
                ▼                                         │
         ROS2 publish /dual_xarm/joints ──────────────────┘

TeleopController.wait()    ← 主线程阻塞

[ KeyboardInterrupt ]
  └─→ TeleopController.stop()
  └─→ TeleopController.wait(timeout=5.0)
```

### 6.2 双进程真机模式

```
进程 A（仿真 + IK + VR）          进程 B（硬件节点）
─────────────────────────         ─────────────────────────

TeleopController.start()          HardwareController.spin()
        │                                  │
        │  发布 ROS2 Topic                 │  订阅 ROS2 Topic
        │  /dual_xarm/joints ────────────→ │  500Hz 伺服控制
        │  /dual_xarm/gripperpos ────────→ │  MIT 控制 → CAN → 电机
        │                                  │
200Hz                                    500Hz
```

**两个进程通过 ROS2 DDS 通信，物理上可运行在同一台机器或不同机器（需同一 ROS_DOMAIN_ID）。**

### 6.3 自定义 IK + 自定义 VR 数据源

```
TeleopController(ik_solver=my_ik, xr_provider=my_vr)
        │
        ├─→ 控制循环调用 my_vr.get_pose("left_controller")
        ├─→ 控制循环调用 my_vr.get_analog_value("left_trigger")
        └─→ 控制循环调用 my_ik.solve_step(targets)
```

---

## 7. 常见问题排查指南

### 7.1 导入失败：`ModuleNotFoundError: No module named 'xarm_teleop_sdk'`

| 原因 | 解决方法 |
|------|---------|
| 未安装 SDK | `cd /path/to/publish/xarm_teleop && pip install .` |
| 虚拟环境切换后未安装 | 在目标虚拟环境下重新运行 `pip install .` |
| PYTHONPATH 设置问题 | `export PYTHONPATH=/path/to/publish/xarm_teleop:$PYTHONPATH` |

### 7.2 MuJoCo 窗口未出现

| 原因 | 解决方法 |
|------|---------|
| `xml_path` 路径错误 | 检查 `teleop_config.yaml` 中 `robot.xml_path` 是否为有效路径 |
| 缺少 MuJoCo 或 mink | `pip install mujoco mink loop-rate-limiters` |
| 无显示器（SSH 环境） | 设置虚拟显示：`export DISPLAY=:0` 或使用 VNC |

验证 XML 路径：

```bash
python3 -c "
import mujoco
m = mujoco.MjModel.from_xml_path('openarm/scene.xml')
print('模型加载成功，关节数:', m.njnt)
"
```

### 7.3 VR 设备数据读取失败

```
RuntimeError: xrobotoolkit_sdk not available
```

| 原因 | 解决方法 |
|------|---------|
| `xrobotoolkit_sdk` 未安装 | 确认已安装 xrobotoolkit SDK 并加入 PYTHONPATH |
| VR 设备未连接/未启动 | 检查 VR 设备电源和蓝牙/USB 连接 |
| SDK 版本不匹配 | 检查 xrobotoolkit 版本，或联系 VLAI 技术支持 |

**临时验证（不使用真实 VR 设备）：** 使用回放模式替代：

```python
from xarm_teleop_sdk import TeleopController, XRPoseProvider
import numpy as np

class DummyVR(XRPoseProvider):
    def get_pose(self, device_name):
        return np.array([0.3, -0.2 if "left" in device_name else 0.2, 0.5,
                         0.0, 0.0, 0.0, 1.0])
    def get_analog_value(self, key_name):
        return 0.8
    def get_button_state(self, button_name):
        return False

ctrl = TeleopController(xr_provider=DummyVR())
ctrl.start()
ctrl.wait()
```

### 7.4 IK 求解失败或关节抖动

| 现象 | 可能原因 | 解决方法 |
|------|---------|---------|
| 关节角跳动 | EMA 滤波系数过大 | 减小 `teleop_config.yaml` 中 `xr.filter_alpha`（如 0.1） |
| 末端无法到达目标 | 目标位置超出工作空间 | 缩小 VR 手柄运动范围（调整 `scale_factor`） |
| IKResult.success=False | 误差超阈值 | 降低 `pos_tol_mm` 或 `rot_tol_deg` 的要求，或检查初始位姿 |
| mink 求解器报错 | QP 不可行 | 检查 IK 代价权重，增大 `lm_damping` |

### 7.5 硬件节点启动后电机不动

| 检查项 | 解决方法 |
|--------|---------|
| CAN 接口是否 UP | `ip link show \| grep can` |
| ROS2 话题是否发布 | `ros2 topic echo /dual_xarm/joints` |
| ROS_DOMAIN_ID 是否一致 | 确保两个终端 `export ROS_DOMAIN_ID=0`（相同值）|
| 仿真节点是否运行 | 先启动仿真节点再启动硬件节点 |

```bash
# 验证话题是否正常发布
ros2 topic hz /dual_xarm/joints
# 预期输出：average rate: 199.xxx Hz
```

### 7.6 程序退出后电机仍处于使能状态

原因：硬件节点未正常退出。解决方法：

```bash
# 方法 1：发送信号让节点正常退出
kill -SIGINT <hardware_node_pid>

# 方法 2：直接调用失能接口
python3 -c "
from xarm_teleop_sdk import HardwareController
ctrl = HardwareController()
ctrl.disable_all()
print('所有电机已失能')
"
```

### 7.7 `core` 模块加载失败（Cython .so 缺失）

```
[WARNING] Cython core not found, falling back to Python mode
```

这是正常现象（开发环境或纯 Python 发布包）。如需编译核心模块：

```bash
# 安装 Cython
pip install cython

# 编译（需要 .pyx 源文件）
cd /path/to/xarm_teleop
python3 setup_cython.py build_ext --inplace
```

若无 `.pyx` 源文件（发布包不含源码），SDK 将持续以 Python 回退模式运行，功能完全一致，不影响使用。

### 7.8 数据采集文件过大

200Hz × 1 小时约产生 720,000 帧。每帧约 500 字节，总计约 360 MB。

**优化建议：**

```python
# 降低采集频率（每 5 帧采集一次，约 40Hz）
frame_count = 0
def on_step(state):
    global frame_count
    frame_count += 1
    if frame_count % 5 == 0:
        frames.append(state)

ctrl.set_step_callback(on_step)
```

---

*文档版本：v1.0.0 | 更新日期：2026-05-08*
