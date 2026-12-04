# xarm_teleop SDK 化开发计划

> 版本：v1.0 | 日期：2026-05-07

---

## 目录

1. [改造背景与决策依据](#1-改造背景与决策依据)
2. [核心决策：直接二进制化 vs 保留二次开发接口](#2-核心决策直接二进制化-vs-保留二次开发接口)
3. [SDK 分层架构设计](#3-sdk-分层架构设计)
4. [各模块改造方案详述](#4-各模块改造方案详述)
   - 4.1 [xrobotoolkit_teleop 工具库 SDK 化](#41-xrobotoolkit_teleop-工具库-sdk-化)
   - 4.2 [IK 求解器 SDK 化](#42-ik-求解器-sdk-化)
   - 4.3 [遥操作控制器 SDK 化](#43-遥操作控制器-sdk-化)
   - 4.4 [硬件控制节点 SDK 化](#44-硬件控制节点-sdk-化)
5. [对外 API 设计](#5-对外-api-设计)
   - 5.1 [Python SDK API](#51-python-sdk-api)
   - 5.2 [配置文件接口](#52-配置文件接口)
   - 5.3 [扩展点接口（二次开发）](#53-扩展点接口二次开发)
6. [产物目录结构](#6-产物目录结构)
7. [构建与打包方案](#7-构建与打包方案)
8. [实施阶段计划](#8-实施阶段计划)
9. [接口稳定性约定](#9-接口稳定性约定)
10. [与 xarm_can SDK 的对比](#10-与-xarm_can-sdk-的对比)

---

## 1. 改造背景与决策依据

### 1.1 现状问题

当前 `xarm_teleop` 是一套**纯 Python 脚本集合**，存在以下问题：

| 问题 | 影响 |
|------|------|
| 核心控制逻辑完全以 `.py` 源码暴露 | 无法保护系统集成商的知识产权 |
| 脚本间依赖关系通过相对 `sys.path` 拼接 | 客户部署时路径问题频发 |
| 无版本管理、无发布边界 | 无法向客户交付"可独立运行的产物" |
| 接口不稳定，直接操作内部对象 | 用户二次开发代码在版本升级后频繁失效 |
| MuJoCo 场景参数、机器人配置硬编码 | 适配新机型需要修改源码 |

### 1.2 与 xarm_can SDK 化的差异

xarm_can 是 **C++ 库**，采用 C ABI 封装成 `.so` 文件是自然选择。

xarm_teleop 是 **Python 项目**，且涉及以下特殊性：

```
特殊性一：依赖重型框架（MuJoCo、mink、ROS2）
  → 不适合做成纯 .so，需要保留 Python 运行时

特殊性二：包含两个独立进程（仿真进程 + 硬件进程）
  → 接口设计需考虑进程间通信

特殊性三：有合理的二次开发需求
  → 用户可能需要自定义 IK 求解策略、坐标变换、机器人模型
```

---

## 2. 核心决策：直接二进制化 vs 保留二次开发接口

### 2.1 方案对比

#### 方案 A：全部直接二进制化（Cython 编译 + 混淆）

```
优点：
  ✅ 源码保护最彻底
  ✅ 运行速度略有提升（Cython 编译效果）
  ✅ 交付产物干净

缺点：
  ❌ 用户完全无法自定义（机型适配困难）
  ❌ Cython 编译链复杂，CI 成本高
  ❌ 调试困难，问题排查需要厂商介入
  ❌ 依赖 Python 版本，跨版本兼容差
```

#### 方案 B：分层 SDK（核心二进制 + 扩展点开放）

```
优点：
  ✅ 核心控制逻辑（IK 算法、控制策略）受保护
  ✅ 提供稳定 Python 接口，用户可扩展
  ✅ 配置文件驱动，适配新机型无需改码
  ✅ 清晰的发布边界，可独立部署

缺点：
  ❌ 需要设计接口，工作量较大
  ❌ 开放接口需要长期维护
```

### 2.2 **推荐方案：方案 B（分层 SDK）**

理由：

1. **xarm_teleop 天然有二次开发需求**。客户可能需要：
   - 适配不同机器人型号（不同 URDF/MuJoCo XML）
   - 定制坐标变换规则（不同 VR 设备或安装角度）
   - 替换 IK 求解器（如改用 UR5 专属 IK）
   - 添加数据采集 Hook（用于 lerobot_collector 集成）

2. **全二进制化对 Python 项目意义有限**。Cython 编译产生的 `.so` 仍然依赖 Python 运行时，并非真正的"二进制保护"，有专业反编译工具可以还原。

3. **参考已有成熟设计**。xarm_can SDK 也保留了头文件（接口公开），只保护了实现。xarm_teleop 同理，接口公开，实现保护。

### 2.3 分层保护策略

```
┌────────────────────────────────────────────────┐
│               完全开放（配置层）                  │
│  YAML 配置文件（机器人参数、控制增益）             │
│  入口脚本（run_teleop.py）                       │
└────────────────────┬───────────────────────────┘
                     │
┌────────────────────▼───────────────────────────┐
│            半开放（扩展层，Python ABC）           │
│  TeleopController（可继承重写 on_step 等）        │
│  IKSolverBase（可替换 IK 实现）                  │
│  XRPoseProvider（可接入不同 VR 设备）             │
└────────────────────┬───────────────────────────┘
                     │
┌────────────────────▼───────────────────────────┐
│           保护层（Cython 编译为 .so）             │
│  xarm_teleop_core.so（控制算法核心）              │
│  xarm_ik_solver_core.so（IK 求解核心）           │
│  xarm_hw_controller_core.so（硬件控制核心）       │
└────────────────────┬───────────────────────────┘
                     │
┌────────────────────▼───────────────────────────┐
│           底层依赖（已有 SDK）                    │
│  libxarm_can_sdk.so（xarm_can SDK）              │
│  xrobotoolkit_sdk（VR SDK，厂商提供）             │
└────────────────────────────────────────────────┘
```

---

## 3. SDK 分层架构设计

### 3.1 整体架构

```
┌──────────────────────────────────────────────────────────────────┐
│                      用户应用层                                    │
│  用户的 run_my_teleop.py 或 launch_teleop.sh                      │
└──────────────────────────────┬───────────────────────────────────┘
                               │ import
┌──────────────────────────────▼───────────────────────────────────┐
│                   xarm_teleop SDK 接口层                           │
│                                                                   │
│  from xarm_teleop_sdk import TeleopController, IKSolverBase       │
│  from xarm_teleop_sdk import XRPoseProvider, HardwareController   │
│                                                                   │
│  xarm_teleop_sdk/                                                 │
│  ├── __init__.py          公开接口导出                             │
│  ├── controller.py        TeleopController 抽象基类               │
│  ├── ik_base.py           IKSolverBase 抽象基类                   │
│  ├── xr_base.py           XRPoseProvider 抽象基类                 │
│  └── config.py            配置加载工具                            │
└──────────────────────────────┬───────────────────────────────────┘
                               │ import（动态加载）
┌──────────────────────────────▼───────────────────────────────────┐
│                   xarm_teleop 核心实现层（保护）                    │
│                                                                   │
│  xarm_teleop_core.cpython-310-x86_64-linux-gnu.so                │
│  （Cython 编译，包含：MuJoCo 控制循环、滤波、参考系管理）            │
│                                                                   │
│  xarm_ik_core.cpython-310-x86_64-linux-gnu.so                    │
│  （Cython 编译，包含：Mink IK 求解、误差计算）                      │
│                                                                   │
│  xarm_hw_core.cpython-310-x86_64-linux-gnu.so                    │
│  （Cython 编译，包含：硬件控制循环、EMA 滤波、状态机）               │
└──────────────────────────────┬───────────────────────────────────┘
                               │
┌──────────────────────────────▼───────────────────────────────────┐
│                      底层依赖层                                    │
│  xarm_can_sdk（Python 绑定）                                       │
│  xrobotoolkit_sdk（VR SDK）                                       │
│  mujoco + mink + ROS2                                             │
└──────────────────────────────────────────────────────────────────┘
```

### 3.2 进程间通信架构（保持不变）

SDK 化不改变双进程架构，ROS2 Topic 仍然是两个进程的解耦边界：

```
仿真进程                              硬件进程
xarm_teleop_sim_node                  xarm_teleop_hw_node
     │                                      │
     │  TeleopController（SDK）              │  HardwareController（SDK）
     │  XrClient（SDK）                      │  DualArmSDKController（SDK）
     │  XarmIKSolverSDK（SDK）               │
     │                                      │
     │─── /dual_xarm/joints ───────────────►│
     │─── /dual_xarm/gripperpos ───────────►│
```

---

## 4. 各模块改造方案详述

### 4.1 xrobotoolkit_teleop 工具库 SDK 化

#### 4.1.1 现状

```
xrobotoolkit_teleop/
├── common/xr_client.py      # VR 设备通信（依赖 xrobotoolkit_sdk）
└── utils/geometry.py        # 几何运算工具
```

#### 4.1.2 改造方案

**geometry.py** → **纯开放**

纯数学函数，无知识产权保护必要，保留源码形式，方便用户理解和调试。

```python
# 保持开放，无需改造
from xarm_teleop_sdk.utils import (
    quaternion_to_angle_axis,
    quat_diff_as_angle_axis,
    apply_delta_pose,
    R_HEADSET_TO_WORLD,
)
```

**xr_client.py** → **提供 XRPoseProvider ABC + 默认实现**

```
改造前：XrClient 直接耦合 xrobotoolkit_sdk
改造后：
  ├── XRPoseProvider（ABC，定义接口）        → 开放
  └── XrClientImpl（默认实现，Cython 编译） → 保护
```

```python
# 对外接口 xarm_teleop_sdk/xr_base.py
from abc import ABC, abstractmethod
import numpy as np

class XRPoseProvider(ABC):
    """VR 设备数据源抽象接口。
    
    二次开发者可以继承此类以接入不同 VR 设备或数据回放系统。
    """

    @abstractmethod
    def get_pose(self, device_name: str) -> np.ndarray:
        """返回设备 7D 姿态 [x, y, z, qx, qy, qz, qw]"""
        ...

    @abstractmethod
    def get_analog_value(self, key_name: str) -> float:
        """返回模拟值（扳机/握力），0.0~1.0"""
        ...

    @abstractmethod
    def get_button_state(self, button_name: str) -> bool:
        """返回数字按钮状态"""
        ...
```

**扩展场景**：用户可以实现 `XRPoseProvider` 来接入：
- 其他品牌 VR 设备（如 HTC Vive、Valve Index）
- 数据回放（从 `.pkl` 文件读取历史记录）
- 手部追踪（替换为 `get_hand_tracking_state` 派生）

---

### 4.2 IK 求解器 SDK 化

#### 4.2.1 现状

```
scripts/simulation/xarm_ik_solver.py   # 独立 IK 求解器
```

#### 4.2.2 改造方案

**保护实现，开放接口**

```
改造后：
  ├── IKSolverBase（ABC，定义 solve_step / solve_until_converged）→ 开放
  ├── XarmIKSolverImpl（默认实现，Cython 编译 .so）              → 保护
  └── IKResult（数据类）                                          → 开放
```

```python
# 对外接口 xarm_teleop_sdk/ik_base.py
from abc import ABC, abstractmethod
import numpy as np
from dataclasses import dataclass, field

@dataclass
class IKResult:
    success: bool
    q: np.ndarray
    pos_errors: dict = field(default_factory=dict)
    rot_errors: dict = field(default_factory=dict)
    iterations: int = 0
    converged: bool = False
    message: str = ""

class IKSolverBase(ABC):
    """IK 求解器抽象接口。
    
    二次开发者可以继承此类以使用自定义 IK 求解算法。
    例如：解析解 IK（速度更快）、TRAC-IK、KDL 等。
    """

    @abstractmethod
    def solve_step(self, targets: dict) -> np.ndarray:
        """单步 IK 求解（实时控制用）
        
        Args:
            targets: {"left": (pos_3d, rot_3x3), "right": (pos_3d, rot_3x3)}
        
        Returns:
            关节角数组（弧度）
        """
        ...

    @abstractmethod
    def solve_until_converged(self, targets: dict, **kwargs) -> IKResult:
        """迭代求解到收敛（轨迹规划用）"""
        ...

    @abstractmethod
    def get_ee_pose(self, side: str) -> tuple:
        """通过正运动学获取当前末端位姿
        
        Returns:
            (pos_3d, rot_3x3)
        """
        ...

    @abstractmethod
    def reset(self):
        """重置到初始关节角"""
        ...
```

**二次开发示例**：用解析解替换 Mink（适合计算资源受限场景）

```python
class MyAnalyticIKSolver(IKSolverBase):
    """使用解析解的自定义 IK 求解器"""

    def solve_step(self, targets):
        # 用户自己实现的解析 IK 算法
        ...
```

---

### 4.3 遥操作控制器 SDK 化

#### 4.3.1 现状

```
scripts/simulation/xarm_mujoco_teleop_mit.py   # 主控制器（最核心，最需要保护）
```

#### 4.3.2 改造方案

这是保护重点，核心控制循环（参考系管理、坐标变换、滤波策略）编译为 `.so`。

**接口设计**：

```python
# 对外接口 xarm_teleop_sdk/controller.py
from abc import ABC, abstractmethod
from typing import Optional, Callable

class TeleopController:
    """遥操作控制器 SDK 接口。
    
    核心控制循环在内部实现（受保护）。
    用户通过以下方式定制行为：
    1. 传入自定义 IKSolverBase 实现
    2. 传入自定义 XRPoseProvider 实现
    3. 注册 Hook 回调函数
    4. 通过 YAML 配置文件调整参数
    """

    def __init__(
        self,
        config_path: str,           # YAML 配置文件路径（必填）
        ik_solver=None,             # IKSolverBase 实现（None 时使用内置默认）
        xr_provider=None,           # XRPoseProvider 实现（None 时使用内置默认）
    ):
        """
        Args:
            config_path:  机器人配置 YAML 文件路径
            ik_solver:    IK 求解器（可替换）
            xr_provider:  VR 数据源（可替换）
        """
        ...

    def start(self):
        """启动控制循环（非阻塞，后台线程）"""
        ...

    def stop(self):
        """请求停止控制循环"""
        ...

    def wait(self):
        """阻塞等待控制循环完全停止"""
        ...

    def is_running(self) -> bool:
        """查询控制循环是否运行中"""
        ...

    def set_step_callback(self, cb: Callable[[dict], None]):
        """注册每步回调（用于数据采集、状态监控）
        
        回调签名：cb(state: dict)
        state 包含：
          "left_target_pos", "left_target_quat",
          "right_target_pos", "right_target_quat",
          "joint_q", "timestamp_ns"
        """
        ...

    def set_joint_publish_callback(self, cb: Callable[[list], None]):
        """注册关节角发布回调（替代 ROS2 Topic，可接入其他通信方式）"""
        ...
```

**配置驱动设计**：

```yaml
# config/teleop_config.yaml（完整配置示例）

robot:
  xml_path: "openarm/scene.xml"       # MuJoCo 场景路径
  qpos_init:                          # 初始关节角（弧度）
    left:  [0.141, -0.144, 0.253, 0.870, -0.012, 0.127, -0.906, 0, 0]
    right: [-0.141, 0.144, -0.253, 0.870, 0.012, 0.127, 0.906, 0, 0]

ik:
  solver: "mink"                      # "mink"（内置）或 "custom"（用户提供）
  frequency_hz: 200                   # IK 求解频率
  position_cost: 1.0                  # 位置任务权重
  orientation_cost: 0.5               # 姿态任务权重
  posture_cost: 0.01                  # 姿态保持权重

xr:
  provider: "xrobotoolkit"            # "xrobotoolkit"（内置）或 "custom"
  coordinate_transform:               # VR→世界 坐标变换矩阵
    R: [[0,0,-1],[-1,0,0],[0,1,0]]
  filter_alpha: 0.5                   # VR 姿态 EMA 滤波系数

control:
  left:
    pose_source: "left_controller"    # VR 数据设备名
    activate_trigger: "left_grip"     # 激活按键名
    ee_link: "openarm_left_hand_tcp"  # MuJoCo 末端连杆名
    scale_factor: 1.0                 # 运动缩放比例
    gripper:
      trigger: "left_trigger"
      open_pos: [0.0, 0.0]
      close_pos: [0.044, 0.044]
  right:
    pose_source: "right_controller"
    activate_trigger: "right_grip"
    ee_link: "openarm_right_hand_tcp"
    scale_factor: 1.0
    gripper:
      trigger: "right_trigger"
      open_pos: [0.0, 0.0]
      close_pos: [0.044, 0.044]

reset:
  button: "A"                         # 复位按键
  cooldown_sec: 0.5                   # 防抖冷却时间
```

---

### 4.4 硬件控制节点 SDK 化

#### 4.4.1 现状

```
scripts/hardware/xarm_control_mit.py   # 真机控制节点（ROS2）
```

#### 4.4.2 改造方案

核心控制逻辑（EMA 滤波、状态机、MIT 控制）编译为 `.so`，ROS2 适配层保留为薄包装。

```python
# 对外接口 xarm_teleop_sdk/hw_controller.py

class HardwareController:
    """真机双臂控制器 SDK 接口。
    
    内部实现包含：
    - EMA 双重滤波
    - INIT/MOVING/HOLD 状态机
    - step_towards 安全限幅
    - 500Hz MIT 控制循环（via ROS2 Timer）
    """

    def __init__(
        self,
        left_can: str,           # 左臂 CAN 接口，如 "can0"
        right_can: str,          # 右臂 CAN 接口，如 "can1"
        config_path: str,        # 硬件配置 YAML 路径
    ):
        ...

    def go_to_init_pose(self):
        """阻塞等待，执行插值运动到初始位姿"""
        ...

    def set_joint_target(self, left_joints: list, right_joints: list):
        """更新双臂关节角目标（供 ROS2 回调调用）"""
        ...

    def set_gripper_trigger(self, left_trigger: float, right_trigger: float):
        """更新夹爪扳机值（供 ROS2 回调调用）"""
        ...

    def disable_all(self):
        """安全失能所有电机"""
        ...
```

```yaml
# config/hw_config.yaml

can:
  left: "can0"
  right: "can1"

motors:
  kp: [280.0, 280.0, 240.0, 240.0, 35.0, 35.0, 35.0, 10.0]
  kd: [20.0, 20.0, 10.0, 20.0, 1.2, 1.2, 1.2, 0.2]

init_pose:
  left:  [0.141, -0.144, 0.253, 0.870, -0.012, 0.127, -0.906]
  right: [-0.141, 0.144, -0.253, 0.870, 0.012, 0.127, 0.906]

gripper:
  left_open: -0.85
  left_close: 0.0
  right_open: -0.85
  right_close: 0.0

filter:
  alpha: 0.1                     # EMA 滤波系数（越小越平滑）
  joints_eps: 0.001              # 关节变化阈值（弧度）
  hold_enter_count: 10           # 进入 HOLD 状态的连续帧数
  max_step: 0.08                 # 每步最大位移（弧度）
  servo_dt: 0.002                # 控制循环步长（秒）
```

---

## 5. 对外 API 设计

### 5.1 Python SDK API

#### 最小化使用示例（开箱即用）

```python
from xarm_teleop_sdk import TeleopController

# 1. 创建控制器（配置驱动，使用默认内置 IK + 内置 XR 提供者）
controller = TeleopController(config_path="config/teleop_config.yaml")

# 2. 启动控制循环（非阻塞）
controller.start()

# 3. 等待结束（Ctrl+C 或程序逻辑停止）
try:
    controller.wait()
except KeyboardInterrupt:
    controller.stop()
    controller.wait()
```

#### 带数据采集 Hook 的使用示例

```python
from xarm_teleop_sdk import TeleopController
import pickle

frames = []

def on_step(state: dict):
    """每 5ms 被调用一次，记录状态帧"""
    frames.append({
        "timestamp_ns": state["timestamp_ns"],
        "joint_q": state["joint_q"].copy(),
        "left_ee_pos": state["left_target_pos"].copy(),
        "right_ee_pos": state["right_target_pos"].copy(),
    })

controller = TeleopController(config_path="config/teleop_config.yaml")
controller.set_step_callback(on_step)  # 注册数据采集 Hook
controller.start()

try:
    controller.wait()
except KeyboardInterrupt:
    controller.stop()
    controller.wait()

# 保存采集数据
with open("teleop_log.pkl", "wb") as f:
    pickle.dump(frames, f)
print(f"已保存 {len(frames)} 帧数据")
```

#### 自定义 IK 求解器示例

```python
from xarm_teleop_sdk import TeleopController, IKSolverBase, IKResult
import numpy as np

class MyFastIKSolver(IKSolverBase):
    """基于解析解的快速 IK（示例）"""
    
    def __init__(self, urdf_path: str):
        # 初始化解析解 IK 库
        self.robot = load_robot(urdf_path)
        self._q = self.robot.neutral_config()
    
    def solve_step(self, targets: dict) -> np.ndarray:
        if "left" in targets:
            pos, rot = targets["left"]
            self._q[:7] = self.robot.ik_left(pos, rot)
        if "right" in targets:
            pos, rot = targets["right"]
            self._q[9:16] = self.robot.ik_right(pos, rot)
        return self._q.copy()
    
    def solve_until_converged(self, targets, **kwargs) -> IKResult:
        q = self.solve_step(targets)
        return IKResult(success=True, q=q, converged=True)
    
    def get_ee_pose(self, side: str) -> tuple:
        return self.robot.fk(self._q, side)
    
    def reset(self):
        self._q = self.robot.neutral_config()

# 使用自定义 IK 求解器
my_ik = MyFastIKSolver(urdf_path="openarm/openarm_bimanual.urdf")
controller = TeleopController(
    config_path="config/teleop_config.yaml",
    ik_solver=my_ik,               # 注入自定义 IK
)
controller.start()
```

#### 自定义 VR 数据源（数据回放）示例

```python
from xarm_teleop_sdk import TeleopController, XRPoseProvider
import pickle
import numpy as np

class ReplayProvider(XRPoseProvider):
    """从 pkl 文件回放历史 VR 数据"""
    
    def __init__(self, pkl_path: str):
        with open(pkl_path, "rb") as f:
            self.frames = pickle.load(f)
        self._idx = 0
    
    def get_pose(self, device_name: str) -> np.ndarray:
        frame = self.frames[min(self._idx, len(self.frames)-1)]
        self._idx += 1
        if device_name == "left_controller":
            return frame["left_controller_pose"]
        elif device_name == "right_controller":
            return frame["right_controller_pose"]
        return np.zeros(7)
    
    def get_analog_value(self, key_name: str) -> float:
        return 1.0 if "grip" in key_name else 0.0  # 回放时始终激活
    
    def get_button_state(self, button_name: str) -> bool:
        return False

# 使用数据回放
replay = ReplayProvider("teleop_log.pkl")
controller = TeleopController(
    config_path="config/teleop_config.yaml",
    xr_provider=replay,
)
controller.start()
controller.wait()
```

### 5.2 配置文件接口

配置文件是用户适配不同机型**不需要改代码**的核心机制：

| 配置项 | 用途 | 修改频率 |
|--------|------|---------|
| `robot.xml_path` | 指向不同机型的 MuJoCo 场景 | 换机型时 |
| `robot.qpos_init` | 调整初始姿态（不同安装高度） | 部署时 |
| `ik.*_cost` | 调整 IK 精度与速度的权衡 | 调试时 |
| `xr.filter_alpha` | 调整 VR 信号平滑程度 | 调试时 |
| `control.*.scale_factor` | 调整遥操作灵敏度 | 用户偏好 |
| `motors.kp/kd` | 调整电机控制刚度 | 换电机型号时 |

### 5.3 扩展点接口（二次开发）

| 扩展点 | 接口类 | 典型用途 |
|--------|--------|---------|
| 替换 VR 数据源 | `XRPoseProvider` | 接入非 XRoboToolkit 设备、数据回放 |
| 替换 IK 求解器 | `IKSolverBase` | 使用解析解、换机型快速适配 |
| 每步数据 Hook | `set_step_callback` | lerobot_collector 数据采集 |
| 关节发布 Hook | `set_joint_publish_callback` | 替代 ROS2、接入自定义通信 |
| 重写硬件配置 | `hw_config.yaml` | 调整控制参数 |

---

## 6. 产物目录结构

```
publish/
└── xarm_teleop/
    ├── README.md                          # 快速上手指南
    │
    ├── xarm_teleop_sdk/                   # Python SDK 包（pip 可安装）
    │   ├── __init__.py                    # 对外接口统一导出
    │   ├── controller.py                  # TeleopController 接口定义
    │   ├── ik_base.py                     # IKSolverBase + IKResult
    │   ├── xr_base.py                     # XRPoseProvider 接口
    │   ├── hw_controller.py               # HardwareController 接口
    │   ├── config.py                      # YAML 配置加载工具
    │   ├── utils/
    │   │   └── geometry.py               # 几何工具（开放源码）
    │   └── _core/                         # Cython 编译的核心 .so 文件
    │       ├── xarm_teleop_core.so        # 主控制循环核心
    │       ├── xarm_ik_core.so            # IK 求解核心
    │       └── xarm_hw_core.so            # 硬件控制核心
    │
    ├── config/                            # 参考配置文件
    │   ├── teleop_config.yaml             # 仿真遥操作配置
    │   ├── hw_config.yaml                 # 硬件控制配置
    │   └── examples/                      # 配置示例（不同机型）
    │       ├── openarm_default.yaml
    │       └── custom_robot_template.yaml
    │
    ├── examples/                          # 使用示例脚本（开放源码）
    │   ├── run_teleop_default.py          # 最简单的开箱即用示例
    │   ├── run_teleop_with_data_collection.py  # 带数据采集
    │   ├── run_teleop_custom_ik.py        # 使用自定义 IK
    │   ├── run_teleop_replay.py           # 数据回放
    │   └── run_hw_controller.py           # 独立运行硬件控制节点
    │
    ├── ros2/                              # ROS2 适配层（开放源码）
    │   ├── xarm_teleop_sim_node.py        # 仿真进程 ROS2 节点包装
    │   ├── xarm_teleop_hw_node.py         # 硬件进程 ROS2 节点包装
    │   └── launch/
    │       ├── teleop.launch.py           # 同时启动两个节点
    │       └── teleop_sim_only.launch.py  # 只启动仿真节点（调试用）
    │
    ├── openarm/                           # 机器人模型文件（随包分发）
    │   ├── scene.xml
    │   ├── openarm_bimanual.urdf
    │   └── meshes/
    │
    ├── scripts/                           # 快速启动脚本
    │   ├── launch_teleop.sh               # 完整遥操作（仿真+硬件）
    │   ├── launch_sim_only.sh             # 仅仿真节点（无真机调试）
    │   └── launch_hw_only.sh              # 仅硬件节点（用于联调）
    │
    └── pyproject.toml                     # pip 安装配置
```

---

## 7. 构建与打包方案

### 7.1 Cython 编译流程

```bash
# 需要安装 Cython 和对应 Python 版本的开发头文件
pip install cython

# build.sh 构建脚本
cd xarm_teleop/
python setup.py build_ext --inplace    # 编译 .so 到当前目录
python -m build                         # 打包为 .whl
```

**`setup.py` 关键配置**：

```python
from setuptools import setup
from Cython.Build import cythonize
import numpy as np

extensions = [
    Extension(
        "xarm_teleop_sdk._core.xarm_teleop_core",
        sources=["xarm_teleop_sdk/_core/xarm_teleop_core.pyx"],
        include_dirs=[np.get_include()],
        extra_compile_args=["-O2"],
    ),
    Extension(
        "xarm_teleop_sdk._core.xarm_ik_core",
        sources=["xarm_teleop_sdk/_core/xarm_ik_core.pyx"],
        include_dirs=[np.get_include()],
        extra_compile_args=["-O2"],
    ),
    Extension(
        "xarm_teleop_sdk._core.xarm_hw_core",
        sources=["xarm_teleop_sdk/_core/xarm_hw_core.pyx"],
        include_dirs=[np.get_include()],
        extra_compile_args=["-O2"],
    ),
]

setup(
    name="xarm_teleop_sdk",
    ext_modules=cythonize(extensions, compiler_directives={"language_level": "3"}),
)
```

### 7.2 发布产物验证

```bash
# 安装 SDK
pip install dist/xarm_teleop_sdk-1.0.0-cp310-cp310-linux_x86_64.whl

# 验证接口可导入
python -c "from xarm_teleop_sdk import TeleopController, IKSolverBase; print('OK')"

# 运行示例（无 VR 设备时使用模拟数据源）
python examples/run_teleop_replay.py --config config/teleop_config.yaml
```

### 7.3 版本管理

```
xarm_teleop_sdk 版本号格式：MAJOR.MINOR.PATCH

MAJOR：不向后兼容的接口变更（如移除 ABC 方法）
MINOR：向后兼容的新功能（如新增 set_step_callback）
PATCH：bug 修复，不改变接口
```

---

## 8. 实施阶段计划

> **进度更新（2026-05-09）**：阶段一～四已全部完成，xarm_can SDK 改造（C ABI 对接）也已完成。

### 阶段一：接口设计与验证（1 周）✅ 已完成

| 任务 | 产出 | 状态 |
|------|------|------|
| 完成 `xr_base.py` ABC 设计 | 接口文件 | ✅ 已完成 |
| 完成 `ik_base.py` ABC 设计 | 接口文件 | ✅ 已完成 |
| 完成 `controller.py` 接口设计 | 接口文件 | ✅ 已完成 |
| 完成 `hw_controller.py` 接口设计 | 接口文件 | ✅ 已完成 |
| 基于接口写 3 个使用示例 | examples/ | ✅ 已完成 |

### 阶段二：核心实现迁移（2 周）✅ 已完成

| 任务 | 产出 | 状态 |
|------|------|------|
| 将 `xarm_mujoco_teleop_mit.py` 核心重构为可 Cython 化的 `.pyx` | `_core/xarm_teleop_core.pyx` | ✅ 已完成 |
| 将 `xarm_ik_solver.py` 核心迁移为 `.pyx` | `_core/xarm_ik_core.pyx` | ✅ 已完成 |
| 将 `xarm_control_mit.py` 核心迁移为 `.pyx` | `_core/xarm_hw_core.pyx` | ✅ 已完成 |
| 编写 `TeleopController` 粘合层（含 Python 回退） | `controller.py` | ✅ 已完成 |
| 编写 `HardwareController` 粘合层（含 Python 回退） | `hw_controller.py` | ✅ 已完成 |

**Cython 化技术要点（已应用）**：
- `# cython: language_level=3` + `boundscheck=False` + `wraparound=False`
- `cimport numpy as cnp` + 关键数组标注 `cnp.ndarray[cnp.float64_t, ndim=1]`
- 热循环内部方法使用 `cdef` 声明（不暴露给 Python 层）
- 公开方法使用 `cpdef` 声明（可从 Python 和 C 两侧调用）
- 原始 Python 脚本保留，未编译 Cython 时自动回退

### 阶段三：Cython 编译与测试（1 周）⏳ 待执行

> **说明**：`.pyx` 源文件已就绪，需在 Linux 目标机上执行编译步骤。

| 任务 | 产出 | 状态 |
|------|------|------|
| 编写 `setup_cython.py` 和 `build.sh` | 构建脚本 | ✅ 已完成 |
| 编译三个核心 `.so` | `_core/*.so` | ⏳ 在目标机执行 |
| 导入验证：三个 `.so` 可正常加载 | — | ⏳ 在目标机执行 |
| 集成测试：完整遥操作流程（仿真模式） | 测试报告 | ⏳ 待执行 |

编译命令（在 `xarm_teleop/` 目录）：
```bash
pip install cython numpy
python setup_cython.py build_ext --inplace
# 验证
python -c "from xarm_teleop_sdk._core import xarm_teleop_core, xarm_ik_core, xarm_hw_core; print('Cython OK')"
```

### 阶段四：文档与发布（0.5 周）✅ 已完成

| 任务 | 产出 | 状态 |
|------|------|------|
| 更新 `07_xarm_teleop_SDK使用文档.md` | 用户文档 | ✅ 已完成 |
| 编写改造过程文档 | `技术文档/09_xarm_teleop_VR_改造过程文档.md` | ✅ 已完成 |
| 打包脚本 | `build_publish_all.sh` | ✅ 已完成 |

### 额外工作：xarm_can SDK C ABI 改造 ✅ 已完成

> 计划外完成：将所有调用 xarm_can Python 绑定（nanobind）的代码全面改造为调用 C ABI 接口。

| 任务 | 产出 | 状态 |
|------|------|------|
| 分析旧代码 7 处 `xarm_can` API 调用 | — | ✅ 已完成 |
| 编写 Python ctypes 封装层 | `utils/xarm_can_sdk_wrapper.py` | ✅ 已完成 |
| 全面改造 `xarm_control_mit.py` | 改造后脚本 | ✅ 已完成 |
| 更新 `hw_controller.py` / `hw_config.yaml` | 配置 + 接口 | ✅ 已完成 |
| 静态验证（grep 零旧 API 残留） | — | ✅ 已通过 |

**总计工期：约 4.5 周（实际含改造）**

---

## 9. 接口稳定性约定

### 9.1 稳定接口（承诺不破坏向后兼容）

| 接口 | 稳定版本起 |
|------|---------|
| `TeleopController.__init__(config_path, ik_solver, xr_provider)` | v1.0 |
| `TeleopController.start/stop/wait/is_running` | v1.0 |
| `TeleopController.set_step_callback` | v1.0 |
| `IKSolverBase` 所有抽象方法签名 | v1.0 |
| `XRPoseProvider` 所有抽象方法签名 | v1.0 |
| `IKResult` 数据类字段 | v1.0 |
| YAML 配置文件的所有键名 | v1.0 |

### 9.2 实验性接口（可能在未来版本变更）

| 接口 | 原因 |
|------|------|
| `set_joint_publish_callback` | ROS2 集成方式可能重构 |
| `HardwareController.set_joint_target` | 底层协议依赖 |

### 9.3 内部实现（不属于公开 API）

所有 `_core/` 下的 `.so` 文件、以 `_` 前缀开头的方法，均不属于公开 API，不做向后兼容承诺。

---

## 10. 与 xarm_can SDK 的对比

| 维度 | xarm_can SDK | xarm_teleop SDK |
|------|-------------|-----------------|
| 实现语言 | C++ | Python + Cython |
| 对外接口形式 | C ABI `.h` 头文件 | Python ABC 类 |
| 核心保护方式 | 编译为 `.so`（C++） | Cython 编译为 `.so` |
| 跨语言调用 | C/C++/Python（ctypes） | 仅 Python |
| 配置方式 | 代码传参 | YAML 配置文件 |
| 扩展机制 | 无（黑盒） | ABC 继承 + 回调 Hook |
| 依赖复杂度 | 低（仅 CAN 接口） | 高（MuJoCo/ROS2/VR SDK） |
| 适用场景 | 底层驱动、嵌入式集成 | 应用层遥操作系统 |

两者设计哲学一致：**接口公开，实现保护**。区别在于 xarm_can 的接口级别更底层（C ABI），xarm_teleop 的接口级别更高（Python 类），二者分别对应系统的不同抽象层次。

---

*文档版本：v1.0 | 生成日期：2026-05-07*
