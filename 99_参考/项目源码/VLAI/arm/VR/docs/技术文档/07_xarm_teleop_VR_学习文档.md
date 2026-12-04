# xarm_teleop VR SDK 学习文档

> **适用对象**：对机器人控制、VR 遥操作、Python SDK 开发感兴趣但经验不足的开发者
> **目的**：系统整理本项目涉及的技术知识点，帮助读者理解项目代码的原理

---

## 目录

1. [Python ABC 模块](#1-python-abc-模块)
2. [MuJoCo 物理引擎基础](#2-mujoco-物理引擎基础)
3. [mink IK 求解库](#3-mink-ik-求解库)
4. [VR 设备坐标系](#4-vr-设备坐标系)
5. [四元数与旋转表示](#5-四元数与旋转表示)
6. [Cython 编译技术](#6-cython-编译技术)
7. [ROS2 话题通信](#7-ros2-话题通信)
8. [MIT 控制理论](#8-mit-控制理论)
9. [EMA 滤波](#9-ema-滤波)
10. [YAML 配置文件设计](#10-yaml-配置文件设计)
11. [Python 多线程控制](#11-python-多线程控制)
12. [Python dataclass](#12-python-dataclass)

---

## 1. Python ABC 模块

### 1.1 什么是 ABC

`ABC`（Abstract Base Class，抽象基类）是 Python 中定义"接口"的标准方式。

与普通基类的区别：**ABC 可以声明"抽象方法"——子类必须实现这些方法，否则无法实例化。**

```python
from abc import ABC, abstractmethod

class 动物(ABC):
    @abstractmethod
    def 叫(self) -> str:
        """子类必须实现这个方法。"""
        ...

# 这行会报错：TypeError: Can't instantiate abstract class
a = 动物()

# 正确用法：子类实现所有抽象方法
class 狗(动物):
    def 叫(self):
        return "汪汪"

d = 狗()   # 正常创建
```

### 1.2 为什么本项目使用 ABC

本项目中，`IKSolverBase` 和 `XRPoseProvider` 均继承自 `ABC`。

设计意图：
- **规范二次开发接口**：用户实现自定义 IK 时，如果忘记实现某个方法，Python 会在实例化时立即报错，提示缺少哪个方法
- **IDE 支持**：继承 ABC 后，IDE（PyCharm、VS Code）会自动提示需要实现哪些方法
- **语义清晰**：ABC 比普通类更清楚地表达"这是一个接口，需要实现后才能使用"

### 1.3 抽象方法 vs 普通方法

```python
class XRPoseProvider(ABC):
    @abstractmethod
    def get_pose(self, device_name: str) -> np.ndarray:
        """必须实现：获取设备位姿。"""
        ...

    def get_timestamp_ns(self) -> int:
        """可以不重写：提供默认实现。"""
        return time.time_ns()
```

- `@abstractmethod` 标记的方法：子类**必须**实现
- 没有 `@abstractmethod` 的方法：子类**可以选择**覆盖（提供默认实现）

---

## 2. MuJoCo 物理引擎基础

### 2.1 MuJoCo 是什么

MuJoCo（Model-based Optimal Control）是 DeepMind 开发的物理仿真引擎，广泛用于机器人强化学习和运动控制研究。

本项目使用 MuJoCo 的目的：**作为机械臂运动学模型的载体**，用于 IK 求解的正向运动学计算，而非做物理仿真。

### 2.2 核心数据结构

| 类 | 说明 | 类比 |
|----|------|------|
| `mujoco.MjModel` | 模型数据（只读，从 XML 加载） | 图纸 |
| `mujoco.MjData` | 运行时数据（可写，关节角、位姿等） | 当前状态 |

```python
import mujoco

# 加载模型（一次性，较慢）
model = mujoco.MjModel.from_xml_path("openarm_bimanual.xml")

# 创建运行时数据（每次仿真需要一个）
data = mujoco.MjData(model)

# 设置关节角
data.qpos[:] = np.zeros(model.nq)

# 更新正向运动学（计算所有 body 的位置和姿态）
mujoco.mj_fwdPosition(model, data)

# 读取末端位置
ee_pos = data.site("xarm_left_hand_tcp").xpos.copy()  # [x, y, z]
ee_rot = data.site("xarm_left_hand_tcp").xmat.copy().reshape(3, 3)  # 旋转矩阵
```

### 2.3 XML 模型文件

MuJoCo 使用 XML 格式定义机器人模型（`.xml`）：

```xml
<mujoco>
  <worldbody>
    <body name="xarm_left_base">
      <joint name="left_j1" type="hinge" axis="0 0 1"
             range="-3.14159 3.14159"/>
      <geom type="mesh" mesh="link1_mesh"/>
      <!-- ... 其余关节和几何体 ... -->
      <site name="xarm_left_hand_tcp"   <!-- 末端执行器标记点 -->
            pos="0 0 0.05" size="0.01"/>
    </body>
  </worldbody>
</mujoco>
```

**`site`（标记点）**：用于指定 IK 的末端位置，不参与碰撞检测，只记录位置。

### 2.4 为什么用 MuJoCo 做 IK

选择 MuJoCo 而非解析式 URDF 解析器的理由：
1. **mink 专为 MuJoCo 设计**，集成最自然
2. **正向运动学精度高**：MuJoCo 的约束求解器比简单的 DH 参数链更准
3. **可视化支持**：MuJoCo Viewer 可以实时显示目标位姿（调试方便）

---

## 3. mink IK 求解库

### 3.1 mink 是什么

`mink` 是基于 MuJoCo 的 Python IK 库，将 IK 问题转化为凸二次规划（QP）求解。

**安装：**

```bash
pip install mink
```

### 3.2 IK 的数学原理

逆运动学（IK）要求解：给定末端目标位姿 $T_{target}$，求关节角 $q$ 使得 $\text{FK}(q) = T_{target}$。

mink 的方法：将其转化为迭代数值优化：

$$\min_{v} \sum_i w_i \| J_i(q) v - e_i(q) \|^2 + w_{reg} \|v\|^2$$

其中：
- $v$：关节速度（求解量）
- $J_i$：任务 $i$ 的雅可比矩阵
- $e_i$：任务 $i$ 的当前误差
- $w_i$：任务权重
- $w_{reg}$：正则化系数（防止奇异）

每次迭代后更新关节角：$q_{t+1} = q_t + v \cdot \Delta t$

### 3.3 代码示例

```python
import mink

# 创建 mink 配置
configuration = mink.Configuration(model)

# 定义任务
left_task = mink.FrameTask(
    frame_name="xarm_left_hand_tcp",
    frame_type="site",
    position_cost=1.0,      # 位置误差权重（单位：m）
    orientation_cost=0.1,   # 姿态误差权重
)
posture_task = mink.PostureTask(cost=0.01)

# 设置目标
left_task.set_target(mink.SE3.from_rotation_and_translation(rot, pos))

# 求解一步
velocity = mink.solve_ik(
    configuration,
    tasks=[left_task, posture_task],
    dt=0.005,           # 积分时间步长 5ms
    solver="quadprog",  # QP 求解器
)

# 更新关节角
configuration.integrate_inplace(velocity, dt=0.005)
q = configuration.q.copy()
```

### 3.4 任务权重选择指南

| 场景 | 位置权重 | 姿态权重 | 说明 |
|------|---------|---------|------|
| 遥操作（末端精度优先） | 1.0 | 0.1 | 位置最优先，允许少量姿态误差 |
| 精密装配 | 1.0 | 0.5 | 位置和姿态同等重要 |
| 关节角优化（避奇异） | 0.1 | 0.1 | 以姿态保持任务为主 |

---

## 4. VR 设备坐标系

### 4.1 坐标系的挑战

VR 头显（如 PICO4、Meta Quest）使用自己的坐标系，与机器人世界坐标系不一致。
不做坐标系对齐，机器人运动会"飞出去"或方向完全错误。

### 4.2 典型坐标系约定

| 坐标系 | X 方向 | Y 方向 | Z 方向 | 用途 |
|--------|-------|-------|-------|------|
| ROS 标准 | 前 | 左 | 上 | 机器人世界坐标 |
| OpenGL | 右 | 上 | 后 | 3D 图形 |
| VR 设备（典型） | 右 | 上 | 后 | 头显初始化朝向 |

### 4.3 本项目的坐标变换

本项目通过旋转矩阵 `R_HEADSET_TO_WORLD` 将 VR 坐标系对齐到机器人世界坐标系：

```python
R_HEADSET_TO_WORLD = np.array([
    [ 0,  0, -1],
    [-1,  0,  0],
    [ 0,  1,  0],
])
```

使用方式：

```python
# VR 手柄位置（头显坐标系）
pos_vr = np.array([0.3, -0.1, 0.5])

# 转换到世界坐标系
pos_world = R_HEADSET_TO_WORLD @ pos_vr
```

**如何确定 `R_HEADSET_TO_WORLD`：**

1. 将机械臂末端移到已知位置
2. 记录此时 VR 手柄的读数
3. 计算两者之间的旋转，即为变换矩阵

### 4.4 参考位姿（相对运动模式）

直接使用 VR 手柄的绝对位置控制机器人存在问题：VR 设备的原点不在机器人旁边，用户需要站在特定位置才能控制。

**解决方案：相对运动模式**

1. 用户握紧扳机，系统记录此刻 VR 手柄位置 $P_{ref}^{VR}$ 和机器人末端位置 $P_{ref}^{robot}$
2. 后续控制中，只使用 VR 位置的**变化量**：$\Delta P = P_{current}^{VR} - P_{ref}^{VR}$
3. 目标位置：$P_{target}^{robot} = P_{ref}^{robot} + R \cdot \Delta P \cdot scale$

这样用户可以在任意位置开始控制，机器人跟随手柄的相对运动。

---

## 5. 四元数与旋转表示

### 5.1 为什么不用欧拉角

欧拉角（Yaw / Pitch / Roll）直觉最强，但有两大问题：
1. **万向锁**：当某个轴转到特定角度时，另外两个轴重合，失去一个自由度
2. **插值不平滑**：两个欧拉角之间的直线插值会产生奇怪的弧线运动

四元数没有这些问题，是机器人姿态控制的标准表示。

### 5.2 四元数格式

四元数由一个实部和三个虚部组成：$q = w + xi + yj + zk$

本项目使用 `[qx, qy, qz, qw]` 格式（注意：实部 `qw` 在最后）：

```python
# 单位四元数（无旋转）
q_identity = np.array([0, 0, 0, 1.0])  # [qx, qy, qz, qw]

# 绕 Z 轴旋转 90°
import numpy as np
angle = np.pi / 2
q_rot_z_90 = np.array([0, 0, np.sin(angle/2), np.cos(angle/2)])
```

**注意格式差异：**

| 库/系统 | 四元数格式 |
|--------|-----------|
| 本 SDK（以及 ROS）| `[qx, qy, qz, qw]` |
| MuJoCo | `[qw, qx, qy, qz]` |
| SciPy | `[qx, qy, qz, qw]` |

在代码中做四元数转换时，一定先确认源和目标的格式。

### 5.3 四元数差值

两个姿态之间的差值旋转（用于误差计算）：

```python
def quat_diff(q1, q2):
    """计算从 q1 到 q2 的差值四元数（[qx,qy,qz,qw] 格式）。"""
    # 旋转 q_diff = q2 * q1_inverse
    # q1 的逆 = 共轭 = [-qx, -qy, -qz, qw]
    q1_inv = np.array([-q1[0], -q1[1], -q1[2], q1[3]])
    return quat_multiply(q2, q1_inv)
```

---

## 6. Cython 编译技术

### 6.1 Cython 是什么

Cython 是 Python 的超集语言（`.pyx` 文件），可以将 Python 代码编译为 C 扩展（`.so`），从而：
1. **源码保护**：发布时只发布 `.so`，不发布 `.pyx`
2. **性能提升**：数值密集计算比纯 Python 快 10~100 倍

### 6.2 编译流程

```
.pyx 源文件
    │ cython 编译器（cython -3 file.pyx）
    ▼
.c 中间文件（生成的 C 代码）
    │ gcc / MSVC 编译
    ▼
.so 共享库（Linux/macOS）/ .pyd（Windows）
    │ import
    ▼
Python 中可直接 import 使用
```

### 6.3 `setup_cython.py` 解析

```python
from Cython.Build import cythonize
from setuptools import setup, Extension
import numpy as np

extensions = [
    Extension(
        name="xarm_teleop_sdk._core.xarm_teleop_core",   # 模块名（含包路径）
        sources=["xarm_teleop_sdk/_core/xarm_teleop_core.pyx"],
        include_dirs=[np.get_include()],       # NumPy 头文件路径
        extra_compile_args=["-O2", "-fPIC"],   # 编译优化选项
    )
]

setup(
    ext_modules=cythonize(
        extensions,
        compiler_directives={
            "language_level": "3",    # Python 3 语法
            "boundscheck": False,     # 禁用列表越界检查（性能）
            "wraparound": False,      # 禁用负索引支持（性能）
            "cdivision": True,        # 整数除法使用 C 语义
        }
    )
)
```

**编译命令：**

```bash
# 就地编译（.so 文件生成到源码目录旁边）
python setup_cython.py build_ext --inplace
```

### 6.4 编译注意事项

| 注意点 | 说明 |
|-------|------|
| `.so` 与 Python 版本绑定 | Python 3.10 编译的 `.so` 不能被 Python 3.9 导入 |
| `.so` 与操作系统绑定 | Linux 的 `.so` 不能在 macOS 上使用 |
| 需要 C 编译器 | Linux 需安装 `gcc`，macOS 需 `Xcode Command Line Tools` |
| 调试困难 | `.pyx` 编译后无法直接用 `pdb` 调试 |

---

## 7. ROS2 话题通信

### 7.1 什么是 ROS2

ROS2（Robot Operating System 2）是机器人软件框架，提供：
- **节点**（Node）：独立进程单元
- **话题**（Topic）：发布/订阅通信
- **服务**（Service）：请求/响应通信
- **动作**（Action）：长时间任务

本项目只使用话题通信。

### 7.2 发布者与订阅者

**仿真进程（发布者）：**

```python
import rclpy
from rclpy.node import Node
from std_msgs.msg import Float32MultiArray

class SimNode(Node):
    def __init__(self):
        super().__init__("sim_node")
        self.publisher = self.create_publisher(
            Float32MultiArray,
            "/dual_xarm/joints",  # 话题名
            qos_profile=10        # 队列深度
        )

    def publish(self, q18):
        msg = Float32MultiArray()
        msg.data = q18.tolist()
        self.publisher.publish(msg)
```

**硬件进程（订阅者）：**

```python
class HwNode(Node):
    def __init__(self):
        super().__init__("hw_node")
        self.create_subscription(
            Float32MultiArray,
            "/dual_xarm/joints",
            self._joints_callback,
            qos_profile=10,
        )

    def _joints_callback(self, msg):
        # msg.data 是发布者发送的 18 维列表
        q = np.array(msg.data)
        self._update_target(q)
```

### 7.3 本项目的话题设计

| 话题 | 发布方 | 订阅方 | 消息格式 | 说明 |
|------|--------|--------|---------|------|
| `/dual_xarm/joints` | 仿真进程 | 硬件进程 | `Float32MultiArray`（18 维） | 左 7 + 右 7 + 双夹爪 2 + 余量 2 |
| `/dual_xarm/gripperpos` | 仿真进程 | 硬件进程 | `Float32MultiArray`（2 维） | 左右夹爪目标角度 |

---

## 8. MIT 控制理论

### 8.1 什么是 MIT 控制

MIT 控制（由 MIT 腿式机器人实验室设计）是一种混合位置/阻抗控制模式。
原始论文：Cheetah Mini Cheetah 使用的驱动器协议。

公式：

$$\tau = K_p (q_d - q) + K_d (\dot{q}_d - \dot{q}) + \tau_{ff}$$

| 符号 | 含义 |
|------|------|
| $\tau$ | 电机输出力矩 |
| $K_p$ | 位置增益（刚度） |
| $K_d$ | 速度增益（阻尼） |
| $q_d$ | 目标关节角（弧度） |
| $q$ | 实际关节角（弧度） |
| $\dot{q}_d$ | 目标关节速度（一般设为 0） |
| $\dot{q}$ | 实际关节速度 |
| $\tau_{ff}$ | 前馈力矩（遥操作模式通常设为 0） |

### 8.2 为什么选 MIT 控制

| 对比 | 纯位置控制 | **MIT 控制** | 纯力矩控制 |
|------|-----------|------------|-----------|
| 调试难度 | 简单 | **中等** | 复杂 |
| 柔顺性 | 差（碰到障碍会强硬） | **好** | 最好 |
| 稳定性 | 好 | **好** | 需要精细调整 |
| 遥操作适配性 | 差 | **好** | 中等 |

MIT 控制通过 $K_p$ 和 $K_d$ 的配合，既能保持位置精度，又有一定的柔顺性（遇到接触时不会刚性损坏）。

### 8.3 参数调整方法

```yaml
# hw_config.yaml 中的参数
motors:
  kp_list:  [260, 260, 240, 240, 35, 35, 35,   # 左臂 7 个关节
              260, 260, 240, 240, 35, 35, 35,   # 右臂 7 个关节
              10, 10]                            # 夹爪 2 个
  kd_list:  [15, 15, 15, 10, 1.2, 1.2, 1.0,
              15, 15, 15, 10, 1.2, 1.2, 1.0,
              0.5, 0.5]
```

**调参指导：**

- **$K_p$ 过大**：机械臂震颤、尖叫声
- **$K_p$ 过小**：跟随精度差，末端位置偏差大
- **$K_d$ 过大**：过度阻尼，运动缓慢
- **$K_d$ 过小**：欠阻尼，运动有超调振荡

推荐先将 $K_p$ 设为理想值的一半，再逐步增大，$K_d$ 约为 $K_p / 20$。

---

## 9. EMA 滤波

### 9.1 什么是 EMA 滤波

指数移动平均（Exponential Moving Average）是最简单且最常用的实时信号滤波方法。

公式：

$$y_t = \alpha \cdot x_t + (1 - \alpha) \cdot y_{t-1}$$

| 符号 | 含义 |
|------|------|
| $y_t$ | 滤波后的值（当前步） |
| $x_t$ | 原始输入值（当前步） |
| $y_{t-1}$ | 滤波后的值（上一步） |
| $\alpha$ | 平滑系数（0 到 1 之间） |

### 9.2 实现代码

```python
class EMAFilter:
    def __init__(self, alpha, init_value=None):
        self.alpha = alpha
        self.value = init_value

    def update(self, x):
        if self.value is None:
            self.value = x  # 第一步不做平滑
        else:
            self.value = self.alpha * x + (1 - self.alpha) * self.value
        return self.value.copy()
```

### 9.3 本项目的使用位置

| 位置 | alpha | 说明 |
|------|-------|------|
| VR 手柄位置 | 0.3 | 轻度平滑，响应快 |
| 硬件关节目标 | 0.1 | 重度平滑，防止跳变 |

### 9.4 alpha 选择指南

| alpha | 等效时间常数（5ms 步长） | 适用场景 |
|-------|----------------------|---------|
| 0.5 | ~10ms | 轻微平滑 |
| 0.3 | ~17ms | VR 手柄（稍有抖动） |
| 0.1 | ~50ms | 硬件关节（安全优先） |
| 0.05 | ~100ms | 超平滑（响应慢） |

---

## 10. YAML 配置文件设计

### 10.1 为什么用配置文件

将参数放在配置文件中（而非硬编码在代码中）的优点：
- 修改参数无需重新编译或修改核心代码
- 不同机器人型号可以使用不同配置文件
- 配置文件可以版本控制（git），参数变更有记录

### 10.2 YAML 基础语法

```yaml
# 注释以 # 开头

# 键值对
robot:
  xml_path: "openarm/scene.xml"   # 字符串
  frequency_hz: 200               # 整数
  scale_factor: 1.0               # 浮点数

# 列表
motors:
  kp_list: [260, 260, 240, 240, 35, 35, 35]  # 内联列表
  kd_list:                                     # 块列表
    - 15
    - 15
    - 15

# 嵌套
control:
  left:
    ee_name: "xarm_left_hand_tcp"
  right:
    ee_name: "xarm_right_hand_tcp"
```

### 10.3 Python 中加载 YAML

```python
import yaml

with open("config.yaml", "r", encoding="utf-8") as f:
    config = yaml.safe_load(f)

# 访问嵌套值
xml_path = config["robot"]["xml_path"]
kp_list = config["motors"]["kp_list"]
```

**`safe_load` vs `load`：**

| 函数 | 安全性 | 说明 |
|------|--------|------|
| `yaml.safe_load()` | 安全 | 只加载基本数据类型，不执行 YAML 中的任意对象 |
| `yaml.load()` | **不安全** | 可能执行 YAML 文件中嵌入的任意代码 |

**始终使用 `safe_load`**，避免加载恶意配置文件时造成安全问题。

### 10.4 配置验证的最佳实践

```python
def validate_config(config):
    """验证配置文件中必填字段是否存在。"""
    required_paths = [
        ["robot", "xml_path"],
        ["ik", "frequency_hz"],
    ]
    for path in required_paths:
        node = config
        for key in path:
            if not isinstance(node, dict) or key not in node:
                raise ValueError(
                    f"配置文件缺少必填字段: {' -> '.join(path)}"
                )
            node = node[key]
```

---

## 11. Python 多线程控制

### 11.1 基础概念

| 概念 | 说明 |
|------|------|
| 线程（Thread） | 在同一进程中并发运行的执行单元 |
| 守护线程（daemon） | 主线程退出时自动终止的线程 |
| GIL（全局解释器锁） | Python 中同一时刻只有一个线程执行纯 Python 代码 |

### 11.2 threading.Event 控制线程停止

`threading.Event` 是线程间通信的最简单工具，用于发送"停止"信号：

```python
import threading

class MyController:
    def __init__(self):
        self._stop_event = threading.Event()
        self._thread = None

    def start(self):
        self._stop_event.clear()  # 清除停止标志
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def stop(self):
        self._stop_event.set()  # 设置停止标志，通知线程退出

    def wait(self, timeout=None):
        if self._thread:
            self._thread.join(timeout=timeout)

    def _run(self):
        while not self._stop_event.is_set():
            # 执行控制步骤
            self._control_step()
            # 使用 wait 而非 sleep，这样可以被立即唤醒
            self._stop_event.wait(timeout=0.005)  # 5ms 步长
```

### 11.3 GIL 对本项目的影响

MuJoCo 和 NumPy 的 C 扩展在执行期间**释放 GIL**，允许真正的并行：
- MuJoCo IK 求解（C 代码）和 ROS2 回调（C 代码）可以真正并行
- 纯 Python 代码（如字典操作）仍受 GIL 限制

对本项目而言：MuJoCo QP 求解占用控制循环约 80% 时间，且全部是 C 代码，GIL 影响可忽略。

### 11.4 线程安全的回调设计

`TeleopController` 的回调在控制线程中同步调用，用户回调函数需注意：

```python
# 推荐：回调只做简单数据写入（线程安全，GIL 保护）
frames = []
def on_step(state):
    frames.append(state.copy())  # 列表 append 是线程安全的

# 不推荐：在回调中做耗时操作
def on_step_slow(state):
    time.sleep(0.01)  # 这会阻塞控制线程！
```

---

## 12. Python dataclass

### 12.1 什么是 dataclass

`dataclass` 是 Python 3.7 引入的装饰器，用于快速创建只包含数据的类，自动生成 `__init__`、`__repr__`、`__eq__` 等方法：

```python
from dataclasses import dataclass, field
import numpy as np

@dataclass
class IKResult:
    success: bool
    q: np.ndarray
    pos_errors: dict = field(default_factory=dict)
    rot_errors: dict = field(default_factory=dict)
    iterations: int = 0
    converged: bool = False
    message: str = ""
```

等价于手写：

```python
class IKResult:
    def __init__(self, success, q, pos_errors=None, ...):
        self.success = success
        self.q = q
        self.pos_errors = pos_errors or {}
        # ... 等等

    def __repr__(self):
        return f"IKResult(success={self.success}, ...)"

    def __eq__(self, other):
        return self.success == other.success and ...
```

### 12.2 为什么 IKResult 用 dataclass

1. **减少样板代码**：不需要手写 `__init__`
2. **字段清晰**：一眼可见 `IKResult` 包含哪些信息
3. **类型注解**：IDE 可以提供自动补全
4. **方便打印调试**：自动生成的 `__repr__` 格式友好

### 12.3 field(default_factory=dict) 的必要性

一个常见错误：

```python
@dataclass
class Bad:
    data: dict = {}   # 错误！所有实例共享同一个 dict 对象

@dataclass
class Good:
    data: dict = field(default_factory=dict)   # 正确：每次创建新 dict
```

`default_factory=dict` 等价于每次初始化时调用 `dict()`，避免可变默认值的陷阱。

---

*文档版本：v1.0.0 | 更新日期：2026-05-08*
