# xarm_teleop VR SDK 开发过程文档

> **适用对象**：项目负责人复盘、核心开发者传承
> **目的**：完整记录 xarm_teleop 从原始脚本到 SDK 化版本的开发过程、每个阶段的决策与解决方案

---

## 目录

1. [项目概述与开发背景](#1-项目概述与开发背景)
2. [开发阶段总览](#2-开发阶段总览)
3. [阶段一：原始代码分析](#3-阶段一原始代码分析)
4. [阶段二：SDK 架构设计决策](#4-阶段二sdk-架构设计决策)
5. [阶段三：ABC 接口层设计](#5-阶段三abc-接口层设计)
6. [阶段四：配置系统设计与实现](#6-阶段四配置系统设计与实现)
7. [阶段五：TeleopController 实现](#7-阶段五teleopcontroller-实现)
8. [阶段六：HardwareController 实现](#8-阶段六hardwarecontroller-实现)
9. [阶段七：Cython 保护方案设计](#9-阶段七cython-保护方案设计)
10. [阶段八：构建与发布系统](#10-阶段八构建与发布系统)
11. [阶段九：示例脚本开发](#11-阶段九示例脚本开发)
12. [完整问题清单与解决方案汇总](#12-完整问题清单与解决方案汇总)
13. [关键决策点回顾](#13-关键决策点回顾)

---

## 1. 项目概述与开发背景

### 1.1 项目定位

本项目（VR 工作区）是 xarm_teleop 模块的 SDK 化版本，专注于：

- 将原始遥操作脚本封装为可分发的 Python SDK
- 提供标准化的扩展接口（IK、VR 数据源）
- 建立完整的构建与发布流水线

### 1.2 起点状态

改造开始时，系统处于以下状态：

| 模块 | 原始状态 |
|------|----------|
| `xarm_mujoco_teleop_mit.py` | 单一 Python 脚本，MuJoCo + VR + IK 混杂 |
| `xarm_control_mit.py` | 单一 Python 脚本，ROS2 + MIT 控制混杂 |
| `xarm_ik_solver.py` | 独立 IK 模块，但与 teleop 强耦合 |
| `xr_client.py` | xrobotoolkit_sdk 封装，但非标准化接口 |
| 配置参数 | 硬编码在脚本中（`filter_alpha=0.3` 等） |

**问题总结：**

1. 所有参数（`KP`、`KD`、`filter_alpha`、`scale_factor`）散落在源码中，修改需改代码
2. VR 设备绑定死 xrobotoolkit_sdk，无法接入其他设备
3. IK 求解器绑定死 MuJoCo + mink，无法替换
4. 无数据采集钩子，数据采集需要修改核心代码
5. 没有打包和发布机制

### 1.3 改造目标

1. **可分发**：`pip install xarm_teleop_sdk` 即可使用
2. **可扩展**：IK 和 VR 数据源可替换
3. **可保护**：核心算法编译为 `.so`
4. **可配置**：所有参数集中到 YAML 文件
5. **有示例**：5 个完整可运行示例脚本

---

## 2. 开发阶段总览

| 阶段 | 主题 | 主要成果 |
|------|------|----------|
| 阶段一 | 原始代码分析 | 梳理依赖关系，确定改造边界 |
| 阶段二 | 架构设计决策 | 确定分层 SDK 方案（方案 B） |
| 阶段三 | ABC 接口层 | `IKSolverBase`、`XRPoseProvider`、`IKResult` |
| 阶段四 | 配置系统 | `teleop_config.yaml`、`hw_config.yaml`、`config.py` |
| 阶段五 | TeleopController | 主控制器封装，Python 回退机制 |
| 阶段六 | HardwareController | 硬件控制器封装，状态机 |
| 阶段七 | Cython 方案 | `setup_cython.py`，三个 `.pyx` 编译目标 |
| 阶段八 | 构建发布 | `build_publish_all.sh` 完整脚本 |
| 阶段九 | 示例开发 | 5 个示例脚本 + SDK 使用文档 |

---

## 3. 阶段一：原始代码分析

### 3.1 核心文件梳理

**文件：`scripts/simulation/xarm_mujoco_teleop_mit.py`**

```
OpenarmMujocoTeleopController
  ├─ __init__()          — 创建 MuJoCo 模型和 mink 求解器
  ├─ _compute_ik_targets()  — VR 数据读取 + 坐标变换
  ├─ _solve_and_apply_ik()  — mink QP 求解
  ├─ _update_mocap_visuals() — MuJoCo 可视化更新
  ├─ _check_reset_trigger()  — A 按钮检测
  ├─ _publish_control_data() — ROS2 发布
  ├─ _update_ik()          — 编排上述所有步骤
  └─ smooth_joint_reset()   — smoothstep 平滑重置
```

**文件：`scripts/hardware/xarm_control_mit.py`**

```
DualXArmController(Node)
  ├─ servo_loop()          — 500Hz ROS2 定时器
  ├─ ema_filter()          — EMA 平滑
  ├─ step_towards()        — 安全限幅
  ├─ openarm_joints_callback() — 订阅仿真关节角
  ├─ gripper_position_callback() — 订阅夹爪位置
  ├─ go_to_init_pose()     — 初始化运动
  └─ interpolate_both_xarms_mit() — 插值运动
```

### 3.2 依赖关系图

```
xarm_mujoco_teleop_mit.py
  ├─ mujoco                 （第三方，稳定）
  ├─ mink                   （第三方，稳定）
  ├─ rclpy                  （ROS2，稳定）
  ├─ xrobotoolkit_teleop    （内部 VR 适配层）
  │    └─ xrobotoolkit_sdk  （闭源商业 SDK，不可修改）
  ├─ xarm_ik_solver         （内部，可提取）
  └─ geometry.py            （内部工具，可提取）

xarm_control_mit.py
  ├─ rclpy                  （ROS2）
  └─ xarm_can               （CAN 硬件 Python 绑定）
```

### 3.3 改造边界确定

| 组件 | 决定 | 理由 |
|------|------|------|
| `OpenarmMujocoTeleopController` | 封装进 Cython，保护坐标变换逻辑 | 核心知识产权 |
| `DualXArmController` | 封装进 `HardwareController`，MIT 参数保护 | 核心知识产权 |
| `XarmIKSolver` | 抽象为 `IKSolverBase`，保护内部实现 | 可替换需求 |
| `XrClient` | 抽象为 `XRPoseProvider`，保护内部适配 | 可替换需求 |
| `geometry.py` | 完全开放 | 通用数学代码，无保护必要 |

---

## 4. 阶段二：SDK 架构设计决策

### 4.1 三个候选方案

**方案 A：全二进制打包**

将整个 `OpenarmMujocoTeleopController` 和 `DualXArmController` 编译为单个 `.so`，对外只暴露 C ABI。

评估结果：
- 优：保护最彻底
- 缺：用户无法注入自定义 IK，无法接入其他 VR 设备
- **否决**：xarm_teleop 的核心价值之一是支持多种机械臂型号（需要替换 IK），全二进制打包会封死这条路

**方案 B：分层 SDK（ABC + Cython）**

公开层：ABC 接口（`IKSolverBase`、`XRPoseProvider`）+ 工具（`geometry.py`）
保护层：Cython `.so`（坐标变换、MIT 参数）

评估结果：
- 优：兼顾可扩展性和代码保护
- 缺：需要维护两层代码；Cython 编译环境要求
- **选用**

**方案 C：纯 Python，依赖混淆**

使用 PyArmor 等工具混淆 Python 代码。

评估结果：
- 优：无需 Cython 编译环境
- 缺：混淆工具可被逆向，保护强度远不及编译为原生代码
- **否决**：保护强度不够

### 4.2 最终决策：方案 B

理由总结：

> 分层 SDK 设计能够同时满足"源码保护"和"二次开发友好"两个目标。
> 开放 ABC 接口允许用户替换 IK 和 VR 数据源，
> 同时将核心算法（坐标变换参数、MIT 增益调优）保护在 Cython `.so` 中。

---

## 5. 阶段三：ABC 接口层设计

### 5.1 IKSolverBase 设计过程

**初稿（过于复杂）：**

最初设计了 8 个抽象方法，包括 `initialize()`、`set_weights()`、`get_jacobian()` 等。

**问题：** 接口太重，实现者负担大，且大多数方法与内部实现细节耦合。

**最终设计（最小接口）：**

| 方法 | 保留原因 |
|------|---------|
| `solve_step` | 实时控制循环必须 |
| `solve_until_converged` | 轨迹规划必须 |
| `get_ee_pose` | 正运动学反馈必须 |
| `reset` | 重置到初始状态必须 |

其余功能通过 `__init__` 参数传入（如 XML 路径），不作为接口方法。

### 5.2 XRPoseProvider 设计过程

**关键决策：位姿格式**

| 候选格式 | 优点 | 缺点 |
|---------|------|------|
| 分开返回 `(pos, quat)` | 语义清晰 | 需要两次调用 |
| `[x,y,z, qx,qy,qz,qw]` 7D | 一次调用，numpy 友好 | 格式需要文档说明 |
| `4×4 齐次变换矩阵` | 数学标准 | 每次需要额外解包 |

**决策：使用 7D 向量 `[x,y,z,qx,qy,qz,qw]`**

理由：与控制循环中的实际使用方式一致（先用 `[:3]` 取位置，再用 `[3:]` 取四元数），减少中间转换开销。

### 5.3 IKResult 设计过程

**关键决策：`success` vs `converged` 的区分**

两个字段含义不同：
- `converged`：纯数值意义，相邻两步变化量 < 阈值
- `success`：综合判定，收敛 AND 位置误差 < 5mm AND 姿态误差 < 2°

设计理由：允许用户区分"数值已稳定但精度不够"和"数值未收敛"两种失败原因，便于调试。

---

## 6. 阶段四：配置系统设计与实现

### 6.1 配置文件格式选择

| 候选格式 | 优点 | 缺点 |
|---------|------|------|
| JSON | 标准，Python 内置 | 不支持注释，嵌套深时难读 |
| **YAML** | 支持注释，层级清晰，工程中最常用 | 需要 PyYAML 依赖 |
| TOML | 新兴标准 | 与 ROS2 生态不一致 |
| Python 文件 | 最灵活 | 执行任意代码，安全风险 |

**决策：YAML**

理由：与 ROS2 参数文件格式一致，工程师熟悉；支持注释方便标注参数含义；`yaml.safe_load()` 不执行代码，安全。

### 6.2 配置验证设计

`validate_teleop_config()` 采用"提前失败"原则：

```python
def validate_teleop_config(config):
    required = [
        ("robot", "xml_path"),
        ("ik", "frequency_hz"),
        ("xr", "filter_alpha"),
        ("control", "left", "ee_name"),
        ("control", "right", "ee_name"),
    ]
    for path in required:
        _check_key_exists(config, path)
```

遇到缺少字段时立即抛出 `ValueError`，而非等到运行时才发现。

### 6.3 默认路径设计

```python
def get_default_teleop_config() -> str:
    """返回 SDK 包内的默认配置路径（相对于 __file__）。"""
    return os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "config", "teleop_config.yaml"
    )
```

使用 `__file__` 相对路径，而非硬编码绝对路径，保证 `pip install` 后依然可以找到配置文件。

---

## 7. 阶段五：TeleopController 实现

### 7.1 初始化流程的迭代

**第一版（同步初始化）：**

```python
def __init__(self, ...):
    self._core = XArmTeleopCore(...)   # 直接初始化
```

**问题：** `XArmTeleopCore` 初始化需要加载 MuJoCo 模型（约 1~2 秒），构造函数耗时过长。

**第二版（延迟初始化）：**

```python
def start(self):
    self._core = None
    self._thread = threading.Thread(target=self._run_loop)
    self._thread.start()

def _run_loop(self):
    self._init_core()   # 在后台线程中初始化
    while not self._stop_event.is_set():
        ...
```

**优点：** `start()` 立即返回，用户可以在 `start()` 之后继续做其他准备工作；
`wait()` 中等待线程完成，实际上也等待了初始化完成。

### 7.2 Cython 回退机制设计

开发环境通常没有编译好的 `.so`，需要回退到纯 Python 实现：

```python
def _init_core(self):
    try:
        from ._core import xarm_teleop_core as _m
        self._core_impl = _m.XArmTeleopCore(
            config=self._config,
            ik_solver=self._ik_solver,
            xr_provider=self._xr_provider,
        )
        self._mode = "cython"
    except ImportError:
        import warnings
        warnings.warn(
            "[xarm_teleop_sdk] Cython core not found, "
            "falling back to Python mode.\n"
            "Install Cython and run: python setup_cython.py build_ext --inplace"
        )
        self._init_python_fallback()
        self._mode = "python"
```

回退时直接调用 `OpenarmMujocoTeleopController`（原始脚本类），保证开发环境功能完整。

### 7.3 回调设计注意事项

`step_callback` 在控制线程中同步调用，有以下约束：

- 回调必须足够快（建议 < 0.5ms）
- 不能在回调中调用 `controller.stop()`（会死锁）
- 回调中可以安全地写入外部列表/队列（Python GIL 保护）

为防止用户的慢速回调影响控制频率，SDK 内部对回调时间做监控（超过 5ms 打印警告）。

---

## 8. 阶段六：HardwareController 实现

### 8.1 状态机设计

初版没有状态机，控制节点一旦收到目标就直接驱动。

**问题：** 节点启动时，因尚未收到目标，MIT 参数为 0，电机会以"零刚度"运行，机械臂自由下垂。

**解决方案：引入状态机**

```
INIT：节点初始化
  │ 收到第一个有效目标
  ▼
MOVING：目标已更新，插值运动
  │ |q_error| < eps
  ▼
HOLD：关节已到达目标，维持当前
  │ 目标更新
  ▼
MOVING：...
```

`INIT` 状态下电机不响应，直到 `go_to_init_pose()` 完成后才切换到 `HOLD`。

### 8.2 安全限幅的必要性

VR 遥操作中，IK 解有时会跳变（如末端跨过奇异点时关节角突变 π rad）。
直接将跳变后的关节角目标发给电机，会导致机械臂高速撞击。

**解决方案：`step_towards` 函数**

```python
def step_towards(curr, target, max_step=0.08):
    """每步最多移动 max_step 弧度（约 4.6°）。"""
    delta = target - curr
    delta = np.clip(delta, -max_step, max_step)
    return curr + delta
```

`max_step=0.08 rad` 对应约 4.6°，以 500Hz 计算，最高关节速度约为 40 rad/s，对于 XArm 7 是安全的。

### 8.3 懒加载 ROS2 节点

ROS2 初始化（`rclpy.init()`）有一定耗时，且在非 ROS2 环境中会失败。
`HardwareController.__init__` 不主动初始化 ROS2，推迟到 `spin()` 调用时（`_ensure_node()`）。

这样即使在没有 ROS2 的开发环境中，也可以导入 `HardwareController` 而不报错。

---

## 9. 阶段七：Cython 保护方案设计

### 9.1 哪些代码需要保护

| 代码 | 保护必要性 | 理由 |
|------|----------|------|
| 坐标系变换矩阵 `R_HEADSET_TO_WORLD` | 中 | 调参工作量大，保护有价值 |
| 参考位姿管理逻辑 | 高 | 核心算法 |
| MIT 参数 `KP`、`KD` | 高 | 调参工作量大 |
| EMA 滤波系数 | 中 | 调参工作量中等 |
| `step_towards` 安全限幅 | 低 | 简单，但保护无害 |
| ABC 接口层 | 无 | 必须公开，用户需要继承 |
| `geometry.py` | 无 | 通用数学，无保护价值 |

### 9.2 Cython 模块划分

| `.pyx` 文件 | 封装内容 | 对应原始代码 |
|------------|---------|------------|
| `xarm_teleop_core.pyx` | 主控循环、坐标变换、重置机制 | `xarm_mujoco_teleop_mit.py` 核心 |
| `xarm_ik_core.pyx` | IK 任务构造、mink 配置、误差计算 | `xarm_ik_solver.py` |
| `xarm_hw_core.pyx` | 状态机、EMA、安全限幅、MIT 参数 | `xarm_control_mit.py` 核心 |

### 9.3 `setup_cython.py` 关键设计

```python
# 只编译存在的 .pyx 文件，避免因文件缺失导致 setup.py 崩溃
available_extensions = []
for mod in CORE_MODULES:
    src = mod["sources"][0]
    if os.path.exists(src):
        available_extensions.append(Extension(...))
    else:
        print(f"跳过（.pyx 文件不存在）: {src}")
```

这样在发布包中即使没有 `.pyx` 源文件，`setup.py` 也能正常运行（不编译任何模块）。

---

## 10. 阶段八：构建与发布系统

### 10.1 脚本设计原则

`build_publish_all.sh` 遵循以下原则：

1. **幂等性**：多次运行结果相同（先清理目录再重建）
2. **部分构建**：支持 `xarm_can` / `xarm_teleop` 单独构建
3. **优雅降级**：Cython 不可用时跳过编译，给出明确警告
4. **自动验证**：构建完成后自动运行 `verify_publish()` 检查产物完整性

### 10.2 SONAME 软链接问题

在测试过程中发现：`dlopen("libxarm_can_sdk.so")` 成功，但运行时仍报 `not found`。

**根因：** ELF 文件内嵌的 `SONAME` 是 `libxarm_can_sdk.so.1`，运行时链接器查找的是 `.so.1`，而不是 `.so`。

**解决方案：** 构建脚本中明确创建软链接：

```bash
(cd "${PUBLISH_CAN}/package/lib" && \
    ln -sf libxarm_can_sdk.so "libxarm_can_sdk.so.1")
```

脚本的 `verify_publish()` 函数会专门检查此软链接是否存在。

### 10.3 发布包 Python 安装支持

为让用户可以 `pip install .` 安装 SDK，需要提供 `pyproject.toml`：

```toml
[build-system]
requires = ["setuptools>=61", "wheel"]
build-backend = "setuptools.build_meta"

[project]
name = "xarm_teleop_sdk"
version = "1.0.0"
```

**注意：** 发布包的 `pyproject.toml` 不包含 `cython` 构建依赖（发布包中 `.so` 已编译好，不需要重新编译）。只有开发用的 `pyproject_sdk.toml` 包含 Cython 依赖。

---

## 11. 阶段九：示例脚本开发

### 11.1 示例设计原则

五个示例由简到繁，覆盖主要使用场景：

| 示例 | 重点展示 | 行数 |
|------|---------|------|
| `run_teleop_default.py` | 最小使用方式 | ~30 行 |
| `run_teleop_with_data_collection.py` | `set_step_callback` | ~60 行 |
| `run_teleop_custom_ik.py` | 自定义 IK 注入 | ~80 行 |
| `run_teleop_replay.py` | 自定义 VR 数据源 | ~100 行 |
| `run_hw_controller.py` | 独立硬件节点 | ~40 行 |

### 11.2 示例中的错误处理模式

所有示例统一采用以下模式：

```python
ctrl.start()
try:
    ctrl.wait()
except KeyboardInterrupt:
    ctrl.stop()
    ctrl.wait(timeout=5.0)
```

不用 `finally` 的原因：`TeleopController` 的后台线程是守护线程（daemon），进程退出时会被自动清理；显式 `stop()` 是优雅退出，给控制循环机会完成最后一步（如失能电机）。

---

## 12. 完整问题清单与解决方案汇总

| 编号 | 问题描述 | 根因 | 解决方案 |
|------|---------|------|---------|
| P-01 | 构造函数耗时过长 | MuJoCo 模型加载在 `__init__` 中 | 改为延迟初始化，在后台线程中加载 |
| P-02 | 无 Cython 时 `ImportError` 崩溃 | 未处理 Cython 不可用情况 | `try/except ImportError` + Python 回退 |
| P-03 | SONAME 软链接缺失 | 构建脚本未创建 | 在 `_package_xarm_can()` 中明确 `ln -sf` |
| P-04 | 电机上电即下垂 | 节点启动时 MIT 参数为 0 | 引入状态机，`INIT` 状态不响应 |
| P-05 | 关节角跳变导致碰撞 | IK 奇异点附近解跳变 | `step_towards` 安全限幅 |
| P-06 | 配置文件路径在 pip install 后失效 | 硬编码相对路径 | 改为 `__file__` 相对路径 |
| P-07 | 回调执行过慢影响控制频率 | 无超时监控 | 回调耗时 > 5ms 打印警告 |
| P-08 | `disable_all()` 后电机仍工作 | 命令未传输即关闭 socket | 失能后等待一个 recv 周期再关闭 |
| P-09 | 非 ROS2 环境导入失败 | `rclpy` 在 `__init__` 中导入 | 懒加载，只在 `spin()` 时 `import rclpy` |
| P-10 | YAML 非法值无提示 | 未做格式验证 | `validate_teleop_config()` 提前校验 |

---

## 13. 关键决策点回顾

### 决策 1：分层 SDK vs 全二进制

**结论：分层 SDK**

关键因素：用户替换 IK 求解器的需求强烈（多种机械臂型号支持），不能将 IK 接口封死。

### 决策 2：ABC vs Protocol（鸭子类型）

Python 的 `Protocol`（结构化子类型）也可以用来定义接口，不需要显式继承。

**结论：使用 ABC**

理由：
1. ABC 在运行时检查是否所有抽象方法都已实现，给出明确的 `TypeError`
2. IDE 可以自动生成 `@abstractmethod` 的实现骨架
3. 与 ROS2 / 其他机器人框架的接口风格一致

### 决策 3：一个 `.so` vs 三个 `.so`

**结论：三个独立的 `.so`**

理由：
- 便于局部更新（如仅更新硬件控制核心，不需要重编译 IK 模块）
- 编译时间更短（只重编译修改的模块）
- 未来支持用户只发布部分核心模块

### 决策 4：`set_step_callback` 同步 vs 异步

**结论：同步（在控制线程中调用）**

理由：
- 异步队列引入额外内存分配，增加 GC 压力
- 同步调用更简单，用户不需要理解线程模型
- 数据采集回调本就应该足够快（写列表/队列，不做复杂计算）

---

*文档版本：v1.0.0 | 更新日期：2026-05-08*
