# xarm_teleop VR SDK 完整开发文档

---

## 目录

1. [项目背景与目标](#1-项目背景与目标)
2. [总体架构](#2-总体架构)
3. [SDK 分层设计理念](#3-sdk-分层设计理念)
4. [核心模块详细设计](#4-核心模块详细设计)
   - 4.1 [TeleopController](#41-teleopcontroller)
   - 4.2 [IKSolverBase 与 IKResult](#42-iksolverbase-与-ikresult)
   - 4.3 [XRPoseProvider](#43-xrposeprovider)
   - 4.4 [HardwareController](#44-hardwarecontroller)
   - 4.5 [配置系统](#45-配置系统)
   - 4.6 [几何工具层](#46-几何工具层)
5. [Cython 编译保护设计](#5-cython-编译保护设计)
6. [控制系统设计](#6-控制系统设计)
   - 6.1 [双进程架构](#61-双进程架构)
   - 6.2 [坐标变换设计](#62-坐标变换设计)
   - 6.3 [MIT 控制原理](#63-mit-控制原理)
   - 6.4 [EMA 滤波](#64-ema-滤波)
7. [IK 求解系统](#7-ik-求解系统)
   - 7.1 [MuJoCo + mink 集成](#71-mujoco--mink-集成)
   - 7.2 [代价函数设计](#72-代价函数设计)
   - 7.3 [收敛判定策略](#73-收敛判定策略)
8. [VR 数据接入设计](#8-vr-数据接入设计)
9. [构建与发布系统](#9-构建与发布系统)
   - 9.1 [build_publish_all.sh 流程](#91-build_publish_allsh-流程)
   - 9.2 [发布目录结构](#92-发布目录结构)
   - 9.3 [Cython 编译流程](#93-cython-编译流程)
10. [接口稳定性约定](#10-接口稳定性约定)
11. [二次开发指南](#11-二次开发指南)

---

## 1. 项目背景与目标

### 1.1 项目概述

xarm_teleop VR SDK 是一套基于 XArm 7-DOF 机械臂的 **VR 双臂遥操作 Python SDK**，核心技术包括：

- **MuJoCo 物理仿真**：实时渲染双臂姿态，作为 IK 求解的载体
- **mink QP IK 求解**：基于微分运动学，200Hz 实时逆运动学
- **VR 设备接入**：通过 xrobotoolkit_sdk 读取 VR 头显手柄位姿
- **ROS2 双进程通信**：仿真进程与硬件进程解耦，通过 Topic 传递控制指令
- **MIT 控制**：500Hz 位置刚度+速度阻尼控制双臂 Damiao 电机

### 1.2 SDK 化改造动机

原始 `xarm_teleop` 代码（`xarm_mujoco_teleop_mit.py` + `xarm_control_mit.py`）存在以下问题：

| 问题 | 影响 |
|------|------|
| 核心控制逻辑完全暴露 | 无法保护算法知识产权 |
| VR 设备硬编码 | 无法接入其他 VR 品牌或回放数据 |
| IK 求解器硬编码 | 无法替换为用户自定义 IK 算法 |
| 无标准化扩展接口 | 数据采集、二次开发困难 |
| 无配置文件 | 参数散落代码中，修改需改源码 |

SDK 化目标：

1. **源码保护**：核心控制逻辑编译为 Cython `.so`
2. **可替换接口**：IK 和 VR 数据源均可替换（ABC 接口）
3. **数据采集钩子**：通过回调函数提供每步状态
4. **配置驱动**：所有参数集中在 YAML 配置文件
5. **开箱即用**：三行代码即可运行完整遥操作

### 1.3 改造范围

| 组件 | 改造方式 | 保护级别 |
|------|---------|---------|
| 坐标变换 + 滤波 | Cython → `xarm_teleop_core.so` | 保护 |
| IK 求解核心 | Cython → `xarm_ik_core.so` | 保护 |
| 硬件控制核心 | Cython → `xarm_hw_core.so` | 保护 |
| ABC 接口层 | 纯 Python（开放） | 公开 |
| 几何工具函数 | 纯 Python（开放） | 公开 |
| 配置加载工具 | 纯 Python（开放） | 公开 |

---

## 2. 总体架构

### 2.1 系统分层

```
┌────────────────────────────────────────────────────────────┐
│                      应用层（用户代码）                      │
│   ctrl = TeleopController(config_path, ik_solver, xr_p)    │
│   ctrl.start()  /  ctrl.wait()  /  ctrl.set_step_callback  │
└─────────────────────────┬──────────────────────────────────┘
                          │ Python API
┌─────────────────────────▼──────────────────────────────────┐
│                  SDK 接口层（开放源码）                      │
│  controller.py  ik_base.py  xr_base.py  hw_controller.py   │
│  config.py      utils/geometry.py                          │
└───────────────┬──────────────────────────────┬─────────────┘
                │ 调用                          │ 调用
┌───────────────▼──────────┐   ┌───────────────▼─────────────┐
│     Cython 核心层（保护）  │   │     外部依赖层               │
│  xarm_teleop_core.so     │   │  mujoco / mink              │
│  xarm_ik_core.so         │   │  xrobotoolkit_sdk           │
│  xarm_hw_core.so         │   │  rclpy (ROS2)               │
└──────────────────────────┘   └─────────────────────────────┘
```

### 2.2 运行时进程架构

```
进程 A：仿真 + IK + VR                进程 B：硬件控制
────────────────────────              ────────────────────────

VR 设备                               CAN 总线
  │ get_pose()                          │
  ▼                                     │
XRPoseProvider                        HardwareController
  │ 7D 位姿                              │
  ▼                                     │
TeleopController._core                  │
  │ 坐标变换 + EMA 滤波                  │
  ▼                                     │
IKSolverBase.solve_step()               │
  │ 18 维关节角                          │
  ▼                                     │
ROS2 Publisher ──── /dual_xarm/joints → ROS2 Subscriber
                                         │ 500Hz MIT 控制
                                         ▼
                                       Damiao 电机 × 16
```

---

## 3. SDK 分层设计理念

### 3.1 方案选择

在改造过程中评估了三种方案：

| 方案 | 描述 | 优点 | 缺点 |
|------|------|------|------|
| 方案 A：全二进制 | 打包为单个 .so，无任何 Python 源码 | 保护最彻底 | 扩展性差，无法自定义 IK/VR |
| **方案 B：分层 SDK** | ABC 接口层开放 + 核心层 Cython | 兼顾保护与扩展性 | 需维护两层代码 |
| 方案 C：纯 Python | 完全开放源码 | 最易调试 | 无保护 |

**决策：采用方案 B（分层 SDK）**

理由：xarm_teleop 的核心价值在于坐标变换算法和 IK 参数调优，同时需要为二次开发者提供自定义 IK 求解器的能力（用于接入其他机械臂型号或专有算法）。方案 B 能兼顾两个目标。

### 3.2 ABC 接口设计原则

所有抽象基类遵循以下约定：

1. **最小接口原则**：抽象方法只包含必须实现的功能，可选功能提供默认实现
2. **无状态约定**：抽象方法不应依赖外部全局状态
3. **失败语义**：方法失败时抛出异常，而非返回错误码
4. **类型注解**：所有参数和返回值均有类型注解，减少文档阅读负担

### 3.3 Cython 保护边界

```
可见（Python 源码）               不可见（.so 内部）
────────────────────             ────────────────────
TeleopController.__init__()      坐标系变换矩阵
TeleopController.start()         VR 数据预处理算法
TeleopController.stop()          参考系管理（参考位姿 + delta）
set_step_callback()              重置检测与 smoothstep 插值
set_joint_publish_callback()     IK 任务构造与权重计算
                                 硬件 EMA 滤波系数
                                 安全限幅逻辑
```

---

## 4. 核心模块详细设计

### 4.1 TeleopController

**职责：**
- 加载并验证 YAML 配置
- 注入 IK 求解器和 VR 数据源
- 启动/停止后台控制线程
- 提供数据采集钩子（step_callback）
- 提供关节发布钩子（joint_publish_callback）

**内部初始化流程：**

```
TeleopController.__init__()
  │
  ├─ 1. load_config(config_path)          ← 加载 YAML
  ├─ 2. validate_teleop_config(config)    ← 检查必要字段
  ├─ 3. 保存 ik_solver, xr_provider 引用
  └─ 4. 初始化内部状态（停止标志、回调、线程引用）

TeleopController.start()
  │
  ├─ 1. _init_core()
  │    ├─ 尝试 import ._core.xarm_teleop_core（Cython）
  │    └─ 失败则 _init_python_fallback()（纯 Python）
  └─ 2. daemon thread._run_loop()
```

**线程安全设计：**

`stop()` 与控制线程之间通过 `threading.Event` 通信，而非直接终止线程。
回调函数在控制线程中同步执行，设计上不加锁（回调必须足够快）。

---

### 4.2 IKSolverBase 与 IKResult

**IKResult 数据结构：**

```python
@dataclass
class IKResult:
    success:    bool              # 最终判定（误差 + 收敛）
    q:          np.ndarray        # 关节角向量（弧度）
    pos_errors: dict[str, float]  # 各侧位置误差（毫米）
    rot_errors: dict[str, float]  # 各侧姿态误差（度）
    iterations: int               # 实际迭代次数
    converged:  bool              # 是否在 max_steps 内数值收敛
    message:    str               # 结果描述
```

**收敛判定三级策略：**

```
Level 1：数值收敛    Δq < tol（默认 1e-3 rad）
           ↓
Level 2：位置精度    pos_error < pos_tol_mm（默认 5mm）
           ↓
Level 3：姿态精度    rot_error < rot_tol_deg（默认 2°）
           ↓
         success = True
```

任一级别未满足则 `success=False`，`message` 中说明原因。

---

### 4.3 XRPoseProvider

**坐标系约定：**

VR 设备通常使用右手坐标系，但 xrobotoolkit_sdk 输出的坐标系（头显空间）与机器人坐标系（世界坐标系）存在旋转差异。

内置实现使用以下转换矩阵：

```python
R_HEADSET_TO_WORLD = np.array([
    [ 0,  0, -1],
    [-1,  0,  0],
    [ 0,  1,  0],
])
```

**四元数格式约定：**

所有四元数均使用 `[qx, qy, qz, qw]` 格式（标准 Hamilton 约定），而非 `[qw, qx, qy, qz]`。
在实现 `get_pose()` 时需注意所使用 VR SDK 的四元数格式，必要时进行转换。

---

### 4.4 HardwareController

**订阅的 ROS2 话题：**

| 话题名 | 消息类型 | 说明 |
|--------|---------|------|
| `/dual_xarm/joints` | `Float32MultiArray` | 18 维关节角（左 7 + 右 7 + 左夹爪 + 右夹爪 + 2 余量） |
| `/dual_xarm/gripperpos` | `Float32MultiArray` | 2 维夹爪目标位置（弧度） |

**500Hz 控制周期内部流程：**

```
servo_loop()（每 2ms）
  │
  ├─ 1. EMA 滤波
  │    q_filt = α × q_target + (1-α) × q_filt_prev
  │
  ├─ 2. 安全限幅
  │    q_safe = step_towards(q_current, q_filt, max_step=0.08 rad)
  │
  ├─ 3. 状态机切换
  │    INIT → MOVING（收到目标后）
  │    MOVING → HOLD（关节差 < eps）
  │
  └─ 4. MIT 控制指令下发
       τ = Kp(q_target - q_actual) + Kd(0 - q_vel_actual)
```

---

### 4.5 配置系统

配置系统采用 YAML 格式，通过 `yaml.safe_load()` 加载（安全，不执行任意 Python 代码）。

**`teleop_config.yaml` 必填字段验证规则：**

| 字段路径 | 类型 | 必填 | 说明 |
|---------|------|------|------|
| `robot.xml_path` | str | ✅ | MuJoCo 场景 XML |
| `ik.frequency_hz` | int | ✅ | IK 求解频率 |
| `xr.filter_alpha` | float | ✅ | EMA 系数 |
| `control.left.ee_name` | str | ✅ | 左臂末端名称 |
| `control.right.ee_name` | str | ✅ | 右臂末端名称 |

---

### 4.6 几何工具层

`utils/geometry.py` 提供完整开放的坐标变换工具，是 SDK 中唯一完全公开的计算代码。

| 函数 | 用途 |
|------|------|
| `quaternion_to_angle_axis(quat)` | 四元数 → 轴角表示 |
| `quat_diff_as_angle_axis(q1, q2)` | 两四元数之差 → 轴角 |
| `apply_delta_pose(src_pos, src_rot, delta_pos, delta_rot)` | 在参考系中应用增量位姿 |
| `rotation_matrix_to_quaternion(rot)` | 旋转矩阵 → 四元数 |
| `is_valid_quaternion(quat, tol)` | 验证四元数归一化 |

---

## 5. Cython 编译保护设计

> **状态（2026-05-09）**：三个 `.pyx` 源文件已全部完成编写，可在 Linux 目标机上直接编译。

### 5.1 编译目标

```
xarm_teleop_sdk/_core/
├── xarm_teleop_core.pyx   ✅ 已完成  → xarm_teleop_core.cpython-310-*.so
├── xarm_ik_core.pyx       ✅ 已完成  → xarm_ik_core.cpython-310-*.so
└── xarm_hw_core.pyx       ✅ 已完成  → xarm_hw_core.cpython-310-*.so
```

### 5.2 各模块封装内容

**`xarm_teleop_core.pyx`（主控循环，`TeleopCoreImpl`）：**
- XR 数据读取与预处理（支持 XRPoseProvider 接口和内置 XrClient）
- 坐标系变换（头显 → 世界坐标系）
- EMA 姿态滤波（`_filter_alpha` 参数可配置）
- 参考位姿管理（首次按下触发器时记录基准位姿）
- 增量位姿计算（`_process_xr_pose`）
- Mink IK 求解（`_solve_and_apply_ik`）
- 复位检测（A 按钮 + 冷却时间 + smoothstep 平滑插值）
- MuJoCo 模拟器可视化（`mujoco.viewer`）
- `run(stop_event, step_callback, joint_publish_callback)` 接口

**`xarm_ik_core.pyx`（IK 核心，`XarmIKSolverImpl`）：**
- MuJoCo 数据管理（mjModel / mjData 生命周期）
- mink 配置（FrameTask / PostureTask）
- `solve_step()` 单步 QP 求解（`cpdef`）
- `solve_until_converged()` 迭代求解（含误差计算）
- `get_ee_pose()` 末端位姿查询
- 实现 `IKSolverBase` 接口（`solve()` / `reset()`）

**`xarm_hw_core.pyx`（硬件核心，`DualXArmControllerImpl`）：**
- 完整 ROS2 节点（继承 `Node`）
- EMA 滤波算法（`_ema_filter`）
- `step_towards` 安全限幅（每步最大位移 `max_step`）
- INIT / MOVING / HOLD 状态机
- 500Hz MIT 控制循环（`servo_loop` ROS2 Timer 回调）
- MIT 控制接口封装（`_move_arm_mit` / `_move_gripper_mit`）

**Cython 化技术特性：**
- `cdef` 私有方法（热路径不暴露给 Python 层，减少 PyObject 引用计数开销）
- `cpdef` 公开方法（可从 Python 和 C 两侧调用）
- `cnp.ndarray[cnp.float64_t, ndim=1]` 类型化 NumPy 数组
- `bint`（C bool）、`double`（C double）用于标量变量

### 5.3 回退机制

当 `.so` 文件不存在时（开发环境），`controller.py` 和 `hw_controller.py` 自动回退：

```python
def _init_core(self):
    try:
        from ._core import xarm_teleop_core as _core_mod
        self._core = _core_mod.TeleopCoreImpl(config=..., ik_solver=..., xr_provider=...)
        print("[TeleopController] 已加载 Cython 核心模块（受保护版本）")
    except ImportError:
        self._init_python_fallback()  # → OpenarmMujocoTeleopController

def _create_hw_node(self, sdk_lib_path):
    try:
        from ._core import xarm_hw_core as _hw_mod
        return _hw_mod.DualXArmControllerImpl(...)
    except ImportError:
        from xarm_control_mit import DualXArmController  # Python 回退
        return DualXArmController(...)
```

### 5.4 编译命令

```bash
# 开发环境就地编译（.so 输出到 _core/ 目录）
cd xarm_teleop/
pip install cython numpy
python setup_cython.py build_ext --inplace

# 验证编译成功
python3 -c "
from xarm_teleop_sdk._core import CYTHON_COMPILED
from xarm_teleop_sdk._core import xarm_teleop_core, xarm_ik_core, xarm_hw_core
print('Cython 核心已编译:', CYTHON_COMPILED)
print('TeleopCoreImpl:', xarm_teleop_core.TeleopCoreImpl)
print('XarmIKSolverImpl:', xarm_ik_core.XarmIKSolverImpl)
print('DualXArmControllerImpl:', xarm_hw_core.DualXArmControllerImpl)
"

# 发布时由 build_publish_all.sh 自动调用
```

编译选项：

```python
extra_compile_args=["-O2", "-fPIC"],
compiler_directives={
    "language_level": "3",
    "boundscheck": False,   # 禁用边界检查（性能）
    "wraparound": False,    # 禁用负索引（性能）
    "cdivision": True,      # C 风格整数除法（性能）
}
```

---

## 6. 控制系统设计


### 6.1 双进程架构

**进程解耦的必要性：**

仿真进程（MuJoCo + IK）运行在 GPU/CPU 密集模式，需要约 5~10ms 的帧时间；
硬件进程（电机伺服）需要严格的 2ms 周期（500Hz）。
两者放在同一进程会导致伺服抖动。解耦后硬件进程可独立维护时间精度。

**通信延迟：**

ROS2 本地 DDS（CycloneDDS）的消息延迟约 0.1~0.5ms，可忽略。
硬件进程内部通过 EMA 滤波抹平由延迟引起的轻微抖动。

### 6.2 坐标变换设计

遥操作坐标变换分三步：

```
VR 原始位姿（头显坐标系）
  │
  │ R_HEADSET_TO_WORLD 矩阵变换
  ▼
世界坐标系位姿
  │
  │ 减去参考位姿（首次按下扳机时记录）
  │ → 得到增量位姿 (delta_pos, delta_rot)
  ▼
增量位姿
  │
  │ apply_delta_pose(base_ee_pos, base_ee_rot, delta_pos, delta_rot)
  │ scale_factor 缩放（默认 1.0）
  ▼
IK 目标位姿 (targets["left"], targets["right"])
```

**参考位姿管理：**

当用户握下扳机（`right_trigger > 0.5`）时，记录当前 VR 手柄位置和机器人末端位置为参考基准。
此后机器人末端跟随手柄相对于基准的运动，而非绝对位置。
这样避免了 VR 设备初始放置位置对机器人运动范围的影响。

### 6.3 MIT 控制原理

MIT 控制（由 MIT 腿式机器人团队提出）是一种结合了位置控制和阻抗控制的混合控制模式：

$$\tau = K_p \cdot (q_{target} - q_{actual}) + K_d \cdot (\dot{q}_{target} - \dot{q}_{actual}) + \tau_{ff}$$

| 参数 | 典型值 | 说明 |
|------|--------|------|
| $K_p$（J1-J4） | 240-280 | 大关节刚度大，末端精度高 |
| $K_p$（J5-J7） | 35 | 小关节柔顺，避免震颤 |
| $K_d$（J1-J4） | 10-20 | 阻尼防止超调 |
| $K_d$（J5-J7） | 1.2 | 轻阻尼 |
| $\tau_{ff}$ | 0 | 遥操作模式通常不用前馈 |
| $\dot{q}_{target}$ | 0 | 设为 0，纯位置控制 |

### 6.4 EMA 滤波

指数移动平均（Exponential Moving Average）用于平滑 VR 手柄数据和关节角目标：

$$q_{filtered}^{(t)} = \alpha \cdot q_{new} + (1-\alpha) \cdot q_{filtered}^{(t-1)}$$

| 参数 | 适用场景 | 效果 |
|------|---------|------|
| `alpha=0.3`（VR端） | 手柄位置较平稳时 | 轻度平滑，响应较快 |
| `alpha=0.1`（硬件端） | 末端需要高精度时 | 重度平滑，响应偏慢 |

**滤波系数选择指南：**

- `alpha` 越小 → 更平滑，但延迟更大
- `alpha` 越大 → 响应更快，但噪声更多
- 建议先从 `0.1` 开始，根据机械臂实际抖动情况调整

---

## 7. IK 求解系统

### 7.1 MuJoCo + mink 集成

系统使用 MuJoCo 物理引擎作为运动学模型载体，mink 库作为 IK 求解框架。

**mink 工作原理：**

mink 将 IK 问题转化为凸二次规划（QP）问题：

$$\min_{v} \quad \sum_i w_i \| J_i v - e_i \|^2 + w_{pos} \| v \|^2$$

其中 $v$ 是关节速度向量，$J_i$ 是任务雅可比矩阵，$e_i$ 是任务误差，$w_{pos}$ 是正则化权重。

每次 `solve_step()` 调用将 QP 解对应的关节速度积分一步：$q_{t+1} = q_t + v \cdot dt$

**任务定义：**

```python
# 左臂末端位置 + 姿态任务
left_task = mink.FrameTask(
    frame_name="xarm_left_hand_tcp",
    frame_type="site",
    position_cost=1.0,      # 位置权重
    orientation_cost=0.1,   # 姿态权重
    lm_damping=1e-6,        # L-M 阻尼
)

# 姿势保持任务（避免关节角过大偏离初始值）
posture_task = mink.PostureTask(cost=0.01)
```

### 7.2 代价函数设计

代价函数权重的设计原则：

| 任务 | 权重 | 设计理由 |
|------|------|---------|
| 末端位置 | 1.0 | 最高优先级，保证末端到达目标 |
| 末端姿态 | 0.1 | 次要，允许少量姿态误差换取更好的位置精度 |
| 姿态保持 | 0.01 | 最低，仅作为正则化使用，防止奇异 |

**关节限位处理：**

mink 通过软约束处理关节限位，不会在限位处产生硬跳变。
当关节接近限位时，对应的代价自动增大，使解远离限位。

### 7.3 收敛判定策略

单步求解（`solve_step`）：
- 不判定收敛，直接返回当前步的关节角
- 适合实时控制循环（每步均有输出）

收敛求解（`solve_until_converged`）：

```
for step in range(max_steps):
    q_prev = q_current
    q_current = solve_step(targets)

    Δq = ||q_current - q_prev||

    if Δq < tol:   # 数值收敛
        计算末端位置误差和姿态误差
        if all errors < threshold:
            return IKResult(success=True, ...)
        else:
            return IKResult(success=False, ...)  # 收敛但不满足精度

return IKResult(success=False, message="未在 max_steps 内收敛")
```

---

## 8. VR 数据接入设计

### 8.1 数据流

```
VR 硬件（XR 设备）
  │
  │ 蓝牙/USB
  ▼
xrobotoolkit_sdk（底层 SDK）
  │
  │ Python C 扩展
  ▼
XrClient（xrobotoolkit_teleop/common/xr_client.py）
  │ get_pose_by_name()
  │ get_key_value_by_name()
  │ get_button_state_by_name()
  ▼
_XRProviderAdapter（controller.py 内部类）
  │ 适配为 XRPoseProvider 接口
  ▼
TeleopController 控制循环
```

### 8.2 设备名称映射

内置实现（xrobotoolkit_sdk）的设备名称：

| XRPoseProvider 参数 | xrobotoolkit_sdk 内部名称 |
|---------------------|--------------------------|
| `"left_controller"` | `"LeftHand"` |
| `"right_controller"` | `"RightHand"` |
| `"left_trigger"` | `"LeftHandTrigger"` |
| `"right_trigger"` | `"RightHandTrigger"` |
| `"A"` | `"ButtonA"` |

自定义 `XRPoseProvider` 实现者不需要关心这些内部名称，只需按 SDK 约定的名称实现即可。

### 8.3 时间戳设计

VR 设备提供硬件时间戳（纳秒精度），用于：
1. 数据采集时标记每帧的精确时间
2. 检测 VR 数据延迟（`get_timestamp_ns()` 与系统时间差）
3. 回放时恢复原始时间序列

默认 `get_timestamp_ns()` 使用 `time.time_ns()`。
如需硬件时间戳，在子类中覆盖此方法调用 VR SDK 的时间接口。

---

## 9. 构建与发布系统

### 9.1 build_publish_all.sh 流程

```bash
bash build_publish_all.sh           # 构建全部
bash build_publish_all.sh xarm_can  # 仅 xarm_can
bash build_publish_all.sh xarm_teleop  # 仅 xarm_teleop
```

**xarm_can 构建流程：**

```
cmake -S xarm_can/ -B xarm_can/build -DBUILD_SDK=ON
cmake --build xarm_can/build --target xarm_can_sdk
  │
  ├─ 复制 include/ → publish/xarm_can/package/include/
  ├─ 复制 libxarm_can_sdk.so → publish/xarm_can/package/lib/
  ├─ 创建 libxarm_can_sdk.so.1 软链接（SONAME）
  ├─ 复制 setup/*.sh → publish/xarm_can/package/libexec/
  └─ 复制 examples/ → publish/xarm_can/package/examples/
```

**xarm_teleop 构建流程：**

```
python3 setup_cython.py build_ext --inplace（如果有 .pyx 文件）
  │
  ├─ 复制 xarm_teleop_sdk/*.py → publish/xarm_teleop/xarm_teleop_sdk/
  ├─ 复制 xarm_teleop_sdk/_core/*.so → publish/xarm_teleop/xarm_teleop_sdk/_core/
  ├─ 复制 config/ → publish/xarm_teleop/config/
  ├─ 复制 examples/ → publish/xarm_teleop/examples/
  ├─ 生成 ros2/ 节点文件和 launch 文件
  ├─ 生成 scripts/ 启动脚本
  └─ 生成 pyproject.toml 和 README.md
```

### 9.2 发布目录结构

```
publish/
├── xarm_can/
│   ├── package/
│   │   ├── include/         ← C ABI 头文件
│   │   ├── lib/             ← libxarm_can_sdk.so + SONAME 链接
│   │   ├── libexec/         ← CAN 配置脚本
│   │   └── examples/        ← C++ / Python 示例
│   ├── VERSION
│   └── README.md
└── xarm_teleop/
    ├── xarm_teleop_sdk/     ← Python SDK 包
    │   ├── __init__.py
    │   ├── controller.py
    │   ├── ik_base.py
    │   ├── xr_base.py
    │   ├── hw_controller.py
    │   ├── config.py
    │   ├── utils/
    │   └── _core/           ← Cython .so（不含源码）
    ├── config/              ← 参考配置文件
    ├── examples/            ← 5 个示例脚本
    ├── ros2/                ← ROS2 节点 + launch 文件
    ├── openarm/             ← 机器人模型文件
    ├── scripts/             ← 快速启动脚本
    ├── pyproject.toml
    ├── VERSION
    └── README.md
```

### 9.3 Cython 编译流程

```
setup_cython.py
  │
  ├─ 检查 Cython 是否已安装
  ├─ 扫描 _core/*.pyx 文件
  ├─ 为每个 .pyx 创建 Extension 对象
  │    include_dirs=[np.get_include()]
  │    extra_compile_args=["-O2", "-fPIC"]
  │    language="c++"
  └─ cythonize(extensions, compiler_directives={"language_level":"3",...})
     → 生成 .c 文件 → gcc 编译 → .so 文件
```

---

## 10. 接口稳定性约定

### 10.1 稳定接口（不会在小版本升级中变化）

- `TeleopController.__init__` 的三个参数签名
- `TeleopController.start/stop/wait/is_running`
- `TeleopController.set_step_callback` 的回调字典字段
- `IKSolverBase` 的四个抽象方法签名
- `XRPoseProvider` 的五个方法签名
- `IKResult` 的所有字段名
- `HardwareController.__init__` 的四个参数
- `load_config/get_default_teleop_config/get_default_hw_config`

### 10.2 内部实现（可能在版本间变化）

- Cython `.so` 的内部 API（不对外暴露）
- YAML 配置文件的内部键名（通过 SDK API 读取，不直接访问）
- `utils/geometry.py` 的函数签名（如有新增）

### 10.3 版本号约定

遵循语义化版本（SemVer）：
- **主版本**（1.x.x → 2.0.0）：稳定接口发生破坏性变更
- **次版本**（1.0.x → 1.1.0）：新增功能，向后兼容
- **补丁版本**（1.0.0 → 1.0.1）：Bug 修复，接口不变

---

## 11. 二次开发指南

### 11.1 接入自定义 IK 求解器

适用场景：
- 使用其他机械臂型号（需要专属 IK 模型）
- 使用解析解 IK（速度更快，适合高频控制）
- 接入 TRAC-IK、KDL 等其他 IK 库

```python
from xarm_teleop_sdk import IKSolverBase, IKResult, TeleopController
import numpy as np

class AnalyticIKSolver(IKSolverBase):
    """解析解 IK 示例。"""

    def solve_step(self, targets, update_state=True):
        left_target = targets.get("left")
        right_target = targets.get("right")

        q = np.zeros(16)
        if left_target is not None:
            pos, rot = left_target
            q[:7] = self._solve_single_arm(pos, rot, side="left")
        if right_target is not None:
            pos, rot = right_target
            q[7:14] = self._solve_single_arm(pos, rot, side="right")
        return q

    def _solve_single_arm(self, pos, rot, side):
        # 实现解析 IK 公式
        # ...
        return np.zeros(7)

    def solve_until_converged(self, targets, **kwargs):
        q = self.solve_step(targets)
        return IKResult(success=True, q=q, converged=True, message="解析解")

    def get_ee_pose(self, side):
        return np.zeros(3), np.eye(3)

    def reset(self, qpos=None):
        pass

# 使用
ctrl = TeleopController(ik_solver=AnalyticIKSolver())
ctrl.start()
```

### 11.2 接入其他 VR 设备

适用场景：
- HTC Vive / Valve Index / 其他 SteamVR 兼容设备
- 基于 OpenCV 的手部追踪
- 数控笔形设备（SpaceMouse 等）

```python
from xarm_teleop_sdk import XRPoseProvider, TeleopController
import numpy as np
import openvr  # Steam VR Python bindings

class SteamVRProvider(XRPoseProvider):
    def __init__(self):
        openvr.init(openvr.VRApplication_Background)
        self._vrsystem = openvr.VRSystem()

    def get_pose(self, device_name):
        # 从 SteamVR API 获取位姿
        poses = self._vrsystem.getDeviceToAbsoluteTrackingPose(
            openvr.TrackingUniverseStanding, 0, openvr.k_unMaxTrackedDeviceCount
        )
        # 转换为 [x,y,z,qx,qy,qz,qw] 格式
        # ...
        return np.array([0, 0, 0, 0, 0, 0, 1.0])

    def get_analog_value(self, key_name):
        # 读取扳机值
        return 0.0

    def get_button_state(self, button_name):
        return False

ctrl = TeleopController(xr_provider=SteamVRProvider())
ctrl.start()
```

### 11.3 集成到 LeRobot 数据采集

```python
from xarm_teleop_sdk import TeleopController
import pickle

frames = []

def on_step(state):
    # 采集每步状态，存入 LeRobot 格式
    frames.append({
        "observation.state": state["joint_q"][:8],   # 前 8 维
        "action": state["joint_q"][:8],              # leader 关节角
        "timestamp": state["timestamp_ns"] / 1e9,
    })

ctrl = TeleopController()
ctrl.set_step_callback(on_step)
ctrl.start()
try:
    ctrl.wait()
except KeyboardInterrupt:
    ctrl.stop()
    ctrl.wait()

with open("episode_0.pkl", "wb") as f:
    pickle.dump(frames, f)
```

---

*文档版本：v1.0.0 | 更新日期：2026-05-08*
