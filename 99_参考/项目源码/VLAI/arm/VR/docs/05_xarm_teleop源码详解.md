# xarm_teleop 源码详细解析

> 面向对象：对代码结构尚不熟悉的开发者（小白友好版）

---

## 目录

1. [整体架构概述](#1-整体架构概述)
2. [目录结构总览](#2-目录结构总览)
3. [模块一：公共工具包 xrobotoolkit_teleop](#3-模块一公共工具包-xrobotoolkit_teleop)
   - 3.1 [xr_client.py — VR 设备通信客户端](#31-xr_clientpy--vr-设备通信客户端)
   - 3.2 [geometry.py — 空间几何运算工具](#32-geometrypy--空间几何运算工具)
4. [模块二：硬件控制脚本 scripts/hardware](#4-模块二硬件控制脚本-scriptshardware)
   - 4.1 [xarm_control_mit.py — 真机双臂控制节点](#41-xarm_control_mitpy--真机双臂控制节点)
5. [模块三：仿真遥操作脚本 scripts/simulation](#5-模块三仿真遥操作脚本-scriptssimulation)
   - 5.1 [xarm_mujoco_teleop_mit.py — MuJoCo 仿真遥操作主控](#51-xarm_mujoco_teleop_mitpy--mujoco-仿真遥操作主控)
   - 5.2 [xarm_ik_solver.py — 独立 IK 求解器](#52-xarm_ik_solverpy--独立-ik-求解器)
   - 5.3 [verify_ik_solver.py — IK 精度验证脚本](#53-verify_ik_solverpy--ik-精度验证脚本)
6. [模块四：数据分析工具 scripts/misc](#6-模块四数据分析工具-scriptsmisc)
7. [数据流完整链路](#7-数据流完整链路)
8. [关键设计模式说明](#8-关键设计模式说明)

---

## 1. 整体架构概述

`xarm_teleop` 是整个系统的"大脑"——它负责将操作者的 **VR 手柄动作** 实时翻译成机械臂的 **关节角度指令**，并通过 ROS2 消息总线传递给底层驱动执行。

系统由三个主要"玩家"协作完成：

```
┌──────────────────────────────────────────────────────────┐
│                 操作者（人）                               │
│  戴 VR 头盔，手持左右控制器，移动手臂                      │
└──────────────────────┬───────────────────────────────────┘
                       │ 物理动作
                       ▼
┌──────────────────────────────────────────────────────────┐
│            XR 设备（VR 头显 + 手柄）                       │
│  通过 xrobotoolkit_sdk 将姿态数据发送到 PC                 │
└──────────────────────┬───────────────────────────────────┘
                       │ 7D 姿态 [x,y,z,qx,qy,qz,qw]
                       ▼
┌──────────────────────────────────────────────────────────┐
│    仿真进程（xarm_mujoco_teleop_mit.py）                   │
│  1. 读取 VR 姿态                                          │
│  2. 用 Mink IK 求解器计算关节角                            │
│  3. 通过 ROS2 发布关节角 Topic                             │
└──────────────────────┬───────────────────────────────────┘
                       │ ROS2 Topic: /dual_xarm/joints
                       │ ROS2 Topic: /dual_xarm/gripperpos
                       ▼
┌──────────────────────────────────────────────────────────┐
│    硬件控制进程（xarm_control_mit.py）                     │
│  1. 订阅关节角 Topic                                       │
│  2. 平滑滤波 + 状态机保护                                  │
│  3. 通过 CAN 总线 MIT 控制真实机械臂                        │
└──────────────────────────────────────────────────────────┘
```

**一句话总结**：VR 手柄 → 仿真 IK 求解 → ROS2 消息 → 真机控制

---

## 2. 目录结构总览

```
xarm_teleop/
├── pyproject.toml                    # Python 包定义文件
├── setup.sh                          # 环境安装脚本
├── setup_conda.sh                    # Conda 环境安装脚本
│
├── openarm/                          # 机器人模型文件
│   ├── scene.xml                     # MuJoCo 仿真场景
│   ├── openarm_bimanual.urdf         # 双臂 URDF 模型（ROS 格式）
│   ├── openarm_bimanual.xml          # 双臂 MuJoCo 模型
│   ├── openarm_single.urdf           # 单臂 URDF 模型
│   └── meshes/                       # 机械臂 3D 网格文件
│
├── assets/                           # 静态资源文件
│   └── openarm/                      # OpenArm 相关资源
│
├── xrobotoolkit_teleop/              # 核心 Python 包（可复用工具库）
│   ├── __init__.py                   # 包初始化（空文件）
│   ├── common/
│   │   └── xr_client.py             # VR 设备通信接口
│   └── utils/
│       └── geometry.py              # 空间几何计算工具
│
└── scripts/                          # 可执行脚本
    ├── hardware/
    │   └── xarm_control_mit.py      # 真机控制节点（ROS2）
    ├── simulation/
    │   ├── xarm_mujoco_teleop_mit.py # 仿真遥操作主程序
    │   ├── xarm_ik_solver.py         # 独立 IK 求解器
    │   └── verify_ik_solver.py       # IK 精度测试
    └── misc/
        └── test_data_log_analysis.py # 数据日志分析工具
```

---

## 3. 模块一：公共工具包 xrobotoolkit_teleop

这个包是整个系统的"公共零件库"，提供两类功能：VR 设备通信 和 空间几何计算。

### 3.1 xr_client.py — VR 设备通信客户端

**文件路径**：`xrobotoolkit_teleop/common/xr_client.py`

**作用**：封装与 VR 设备（头显 + 手柄）的所有通信，外部代码只需调用简单方法，无需了解底层 SDK 细节。

#### 类：`XrClient`

```
XrClient
├── __init__()               初始化并启动 XR SDK
├── get_pose_by_name()       获取设备位姿（位置+旋转）
├── get_key_value_by_name()  获取扳机/握力值（0.0~1.0）
├── get_button_state_by_name() 获取按钮状态（True/False）
├── get_timestamp_ns()       获取时间戳（纳秒）
├── get_hand_tracking_state() 获取手部骨骼追踪数据
└── get_joystick_state()     获取摇杆状态
```

#### 核心方法详解

**`get_pose_by_name(name)`**

```python
# 功能：返回指定设备的 7D 姿态
# 输入：设备名称字符串
# 输出：numpy 数组 [x, y, z, qx, qy, qz, qw]
#       x,y,z = 空间位置（米）
#       qx,qy,qz,qw = 四元数（旋转方向）

pose = client.get_pose_by_name("left_controller")
# 支持的名称：
# "left_controller"  - 左手控制器
# "right_controller" - 右手控制器
# "headset"          - VR 头显
```

> **小白理解**：就像 GPS 定位，返回手柄在三维空间中的位置和朝向。四元数是描述旋转的数学工具，可以简单理解为"方向角"。

**`get_key_value_by_name(name)`**

```python
# 功能：读取手柄模拟按键的压力值
# 输入：按键名称
# 输出：float 值，0.0 = 未按，1.0 = 完全按下

trigger = client.get_key_value_by_name("left_grip")
# 支持的名称：
# "left_trigger"  - 左手食指扳机
# "right_trigger" - 右手食指扳机
# "left_grip"     - 左手侧面握力键
# "right_grip"    - 右手侧面握力键
```

> **设计意图**：握力键（grip）用于"激活遥操作"——握紧才开始控制机械臂，松开则停止。扳机（trigger）用于控制夹爪开合。

**`get_button_state_by_name(name)`**

```python
# 功能：读取手柄数字按钮的状态
# 输入：按钮名称
# 输出：bool，True = 按下，False = 未按

a_pressed = client.get_button_state_by_name("A")
# 支持："A", "B", "X", "Y", "left_menu_button",
#       "right_menu_button", "left_axis_click", "right_axis_click"
```

> **使用场景**：A 键用于触发机械臂"复位"操作（回到初始姿态）。

---

### 3.2 geometry.py — 空间几何运算工具

**文件路径**：`xrobotoolkit_teleop/utils/geometry.py`

**作用**：提供三维空间中位姿计算所需的数学函数。这些函数是将"手柄移动了多少"转换为"机械臂末端应该移动到哪里"的核心数学工具。

#### 全局常量

```python
# VR 坐标系 → 世界坐标系 的旋转矩阵
# VR SDK 使用的坐标轴方向与机器人世界坐标系不同，需要旋转对齐
R_HEADSET_TO_WORLD = np.array([
    [0, 0, -1],
    [-1, 0, 0],
    [0, 1, 0],
])
```

> **小白理解**：VR 设备有自己的"参考方向"（比如正前方是 Z 轴），但机器人的世界坐标系不同（正前方可能是 X 轴），这个矩阵做坐标系对齐。

#### 函数详解

**`quaternion_to_angle_axis(quat)`**

```
功能：将四元数转换为"轴角"表示法
输入：四元数 (w, x, y, z)
输出：轴角向量 [ax*angle, ay*angle, az*angle]
```

> **小白理解**：旋转可以用"绕哪个轴转多少度"来描述。比如"绕 Z 轴转 90°"就是轴角表示。这个函数把四元数格式转换成轴角格式。

**`quat_diff_as_angle_axis(q1, q2)`**

```
功能：计算从 q1 转到 q2 的旋转量（以轴角表示）
输入：两个四元数 q1（起始方向）、q2（目标方向）
输出：表示旋转差值的轴角向量

数学上等价于：delta_q = q2 * q1_inverse
```

> **使用场景**：当手柄从方向 q1 旋转到方向 q2 时，计算"转了多少"，然后让机械臂末端也转同样的量。

**`apply_delta_pose(source_pos, source_rot, delta_pos, delta_rot)`**

```
功能：在已知当前位姿的基础上，叠加一个位移和旋转量，得到新位姿
输入：
  source_pos  - 当前位置 [x, y, z]
  source_rot  - 当前旋转（四元数 w,x,y,z）
  delta_pos   - 位置变化量 [dx, dy, dz]
  delta_rot   - 旋转变化量（轴角格式）
输出：
  target_pos  - 新位置 [x, y, z]
  target_rot  - 新旋转（四元数）
```

> **小白理解**：就像"我现在在 A 点，朝东走了 1 米"→"新位置是 B 点"。这个函数做同样的事，但同时包含位置和旋转。

---

## 4. 模块二：硬件控制脚本 scripts/hardware

### 4.1 xarm_control_mit.py — 真机双臂控制节点

**文件路径**：`scripts/hardware/xarm_control_mit.py`

**作用**：这是运行在真实机械臂侧的 ROS2 节点，负责：
1. 订阅仿真侧发来的关节角指令
2. 对指令做平滑滤波和安全保护
3. 通过 CAN 总线以 MIT 模式驱动双臂电机

#### 枚举：`TeleopState`

```python
class TeleopState(Enum):
    INIT   = 0  # 初始化阶段，等待就绪
    MOVING = 1  # 正在运动，跟随 VR 手柄
    HOLD   = 2  # 保持静止，VR 手柄停止运动
```

> **设计意图**：防止在 VR 指令停止更新时机械臂持续"抖动"。检测到指令不再变化时切换为 HOLD 状态，保持当前位置。

#### 类：`DualXArmController`（继承自 `rclpy.Node`）

##### 关键常量（类变量）

```python
# 电机 CAN ID 配置
LEFT_SEND_IDS  = [0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08]  # 发送给左臂电机
LEFT_RECV_IDS  = [0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18]  # 接收左臂电机反馈
RIGHT_SEND_IDS = [0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08]  # 右臂（同端口不同CAN接口）
RIGHT_RECV_IDS = [0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18]

# 初始关节位姿（弧度）
# 左臂默认站立姿态（7 个关节角 + 夹爪）
INIT_LEFT_POSE  = [0.141, -0.144, 0.253, 0.870, -0.012, 0.127, -0.906]
INIT_RIGHT_POSE = [-0.141, 0.144, -0.253, 0.870, 0.012, 0.127, 0.906]

# MIT 控制增益参数（8 个值对应 7 关节 + 1 夹爪）
KP = [280.0, 280.0, 240.0, 240.0, 35.0, 35.0, 35.0, 10.0]  # 位置刚度
KD = [20.0, 20.0, 10.0, 20.0, 1.2, 1.2, 1.2, 0.2]           # 速度阻尼

# 夹爪开合位置
LEFT_GRIP_OPEN  = -0.85   # 张开（弧度）
LEFT_GRIP_CLOSE = 0.0     # 闭合
```

##### `__init__()` — 初始化流程

初始化按以下顺序执行：

```
1. 创建左右臂 XArm CAN 对象（can0/can1）
2. 初始化 7 个关节电机 + 1 个夹爪电机（左右各一套）
3. 全轴使能（发送 enable 指令）
4. 接收初始状态
5. 设置回调模式为 STATE（持续反馈）
6. 初始化滤波器参数
7. 调用 go_to_init_pose()：平滑移动到初始位姿
8. 创建 ROS2 订阅者和定时器
```

##### 核心方法详解

---

**`ema_filter(prev, curr, alpha)`** — 指数移动平均滤波

```
EMA 公式：filtered = (1 - alpha) * prev + alpha * curr

alpha = 0.1 时：
  - 新值权重 10%，历史值权重 90%
  - 滤波效果强，但响应慢（有延迟）
alpha = 0.9 时：
  - 新值权重 90%，历史值权重 10%
  - 响应快，但噪声多
```

> **小白理解**：就像用"移动平均"平滑股价曲线。alpha 越小，曲线越平滑，但跟不上快速变化；alpha 越大，响应快但抖动明显。代码中 alpha=0.1，偏向平滑。

---

**`openarm_joints_callback(msg)`** — 关节角订阅回调

```
输入：Float64MultiArray 消息，包含 16 个数值
     data[0:7]  = 左臂 7 个关节角
     data[9:16] = 右臂 7 个关节角（注意：index 7和8是夹爪，跳过）

处理流程：
1. 防护检查：初始化未完成则跳过
2. 量化：保留 4 位小数，减少计算噪声
3. EMA 滤波：平滑关节角序列
4. 变化量判断：
   - 变化 > joints_eps (0.001 rad) → MOVING 状态
   - 连续 10 次不变 → HOLD 状态
5. 更新内部目标关节角
```

> **为什么跳过 index 7,8？** 消息格式为 `[左臂1..7, 左夹爪1,2, 右臂1..7]`，夹爪通过单独的 Topic 控制，所以从 index 9 开始取右臂数据。

---

**`servo_loop()`** — 500Hz 控制循环（核心！）

这是整个系统运行最频繁的函数，每 2ms 执行一次：

```
每次调用执行：

Step 1: 夹爪控制
  ├── 如果收到夹爪指令 (gripper_received=True)
  ├── 把扳机值 [0.0, 1.0] 映射到夹爪位置 [-0.85, 0.0]
  └── MIT 控制夹爪电机

Step 2: 检查是否有关节指令
  └── 没有则直接返回

Step 3: 刷新机械臂状态（CAN 通信）
  ├── refresh_all()  发出状态请求
  └── recv_all()     接收反馈

Step 4: 根据状态机执行不同策略
  ├── HOLD 状态: 使用最后记录的指令保持位置（加速度反馈）
  └── MOVING 状态:
      ├── 读取当前关节角
      ├── step_towards() 限幅步进（每步最多 0.08 rad）
      └── MIT 控制双臂运动
```

> **为什么要"限幅步进"？** 如果目标位置和当前位置差距很大，直接跳过去会导致机械臂高速冲击，可能损坏机器。`step_towards` 每次只允许移动 0.08 弧度，相当于"每步最多走一小步"，实现安全的渐进运动。

---

**`move_xarm_to_positions_mit(xarm, target_positions)`** — MIT 位置控制

```python
# 为每个关节构建 MIT 控制参数
cmd = xa.MITParam(
    kp=280.0,         # 位置刚度：位置偏差每 1 rad 产生 280 Nm 力矩
    kd=20.0,          # 速度阻尼：速度偏差每 1 rad/s 产生 20 Nm 力矩
    q=target_pos,     # 目标位置（rad）
    dq=0,             # 目标速度 = 0（纯位置控制）
    tau=0             # 前馈力矩 = 0（未启用重力补偿）
)
```

> **MIT 控制公式**（再解释一遍，因为很重要）：
> $$\tau_{output} = K_p \cdot (q_{target} - q_{actual}) + K_d \cdot (\dot{q}_{target} - \dot{q}_{actual}) + \tau_{ff}$$
> 类比弹簧阻尼系统：Kp 是弹簧刚度，Kd 是阻尼器，tau 是额外推力。

---

**`interpolate_both_xarms_mit(left_target, right_target, steps, dt)`** — 平滑插值运动

```
功能：从当前位置平滑过渡到目标位置

原理：线性插值
  第 i 步的位置 = (1 - i/steps) * 起始位置 + (i/steps) * 目标位置

参数：
  steps = 300：分 300 步完成运动
  dt = 0.005s：每步间隔 5ms
  总耗时 = 300 * 5ms = 1.5 秒
```

---

**`go_to_init_pose()`** — 初始化移动

```
执行顺序：
1. 调用 interpolate_both_xarms_mit() 平滑移动到初始关节角
   （300 步，1.5 秒完成）
2. 等待 0.5 秒，确保关节稳定
3. 打开夹爪（MIT 控制到 GRIP_OPEN 位置）
4. 等待 1.0 秒，确保夹爪到位
```

---

**`_refresh_both_arms(left, right)`** — 双臂状态刷新

```
功能：发送状态请求 + 接收反馈，更新内部电机状态缓存
异常处理：刷新失败时记录错误日志并返回 False，不抛异常
```

---

## 5. 模块三：仿真遥操作脚本 scripts/simulation

### 5.1 xarm_mujoco_teleop_mit.py — MuJoCo 仿真遥操作主控

**文件路径**：`scripts/simulation/xarm_mujoco_teleop_mit.py`

**作用**：这是遥操作系统的"核心计算中心"，负责：
1. 读取 VR 手柄的实时姿态
2. 在 MuJoCo 仿真中用 IK 求解出对应关节角
3. 将关节角通过 ROS2 发布给真机控制节点

#### 辅助类：`DualArmRosPublisher`（继承自 `rclpy.Node`）

```python
class DualArmRosPublisher(Node):
    # 功能：只负责 ROS2 消息发布，与控制逻辑解耦

    def publish_joints(self, joints):
        # 发布 16 维关节角到 /dual_xarm/joints
        # 格式: [左臂7关节, 左夹爪2, 右臂7关节]

    def publish_gripper_vals(self, gripper_vals):
        # 发布 [left_trigger, right_trigger] 到 /dual_xarm/gripperpos
```

#### 主控类：`OpenarmMujocoTeleopController`

##### 关键参数

```python
# manipulator_config 配置字典结构
manipulator_config = {
    "left": {
        "pose_source":     "left_controller",  # VR 数据来源
        "control_trigger": "left_grip",         # 激活遥操作的按键
        "link_name":       "openarm_left_hand_tcp",  # MuJoCo 末端连杆名
        "vis_target":      "left_target",       # 可视化目标标记名
        "control_mode":    "pose",              # 控制模式：pose/position
        "gripper_config": { ... }               # 夹爪配置
    },
    "right": { ... }  # 结构相同
}
```

##### `__init__()` — 初始化流程

```
1. 保存配置参数
2. 创建频率限制器 RateLimiter(200Hz)
3. 初始化 XrClient（连接 VR 设备）
4. 初始化滤波器状态（位置、四元数各一套）
5. 初始化目标姿态、参考系缓存
6. 初始化夹爪目标位置字典
7. 调用 rclpy.init() 初始化 ROS2
8. 创建 DualArmRosPublisher 节点
9. 调用 _robot_setup() 加载 MuJoCo 模型
10. 初始化 Mink IK 任务和求解器
```

##### `_robot_setup()` — 机器人模型初始化

```
1. 从 XML 文件加载 MuJoCo 模型和数据
2. 关闭重力（仿真中不需要重力影响 IK）
3. 设置初始关节角：
   left:  [0.141, -0.144, 0.253, 0.870, -0.012, 0.127, -0.906, 0, 0]
   right: [-0.141, 0.144, -0.253, 0.870, 0.012, 0.127, 0.906, 0, 0]
4. 执行 mj_forward() 计算正运动学
5. 查找并记录 Mocap 目标物体的 ID
```

---

##### `_process_xr_pose(xr_pose, src_name)` — VR 姿态处理（核心！）

这是将"手柄移动了多少"转换为"机械臂末端位移"的关键函数：

```
输入：xr_pose = [x, y, z, qx, qy, qz, qw]（VR 坐标系）
处理步骤：

Step 1：坐标系变换
  ├── 位置变换：p_world = R_HEADSET_TO_WORLD @ p_vr
  └── 旋转变换：q_world = R_quat * q_vr * R_quat_conj

Step 2：EMA 滤波（alpha=0.5）
  ├── 对位置：filtered_pos = 0.5 * new + 0.5 * prev
  └── 对旋转：filtered_quat（标准化）

Step 3：计算相对于参考点的 Delta
  ├── 首次调用（参考系未设置）：记录当前姿态为参考，返回零位移
  ├── delta_xyz = (current_pos - ref_pos) * scale_factor
  └── delta_rot = quat_diff_as_angle_axis(ref_quat, current_quat)

输出：(delta_xyz, delta_rot)
```

> **"参考系"设计的意义**：当用户第一次握住手柄（grip 键首次按下），记录此时手柄位置为"零点"，之后的位移都是相对这个零点计算的。这样机械臂初始位置不受手柄实际空间位置影响，用户不需要把手柄放到特定位置。

---

##### `_compute_ik_targets()` — 计算 IK 目标位姿

```
对每条机械臂（left/right）执行：

1. 读取握力值（left_grip / right_grip）
2. 判断是否激活（grip > 0.9 即视为"完全握紧"）

3. 激活状态：
   a. 首次激活：记录末端当前位姿为参考 (ref_ee)
   b. 调用 _process_xr_pose() 获取 delta
   c. 调用 apply_delta_pose() 计算目标位姿
   d. 将目标位姿加入 targets 字典

4. 非激活状态：
   └── 清除参考系（下次激活重新建立参考）

返回：{ "left": (pos, rot_matrix), "right": (pos, rot_matrix) }
```

---

##### `_solve_and_apply_ik(targets)` — Mink IK 求解

```
使用 Mink 库求解逆运动学：

1. 更新 Mink 的当前关节配置
2. 设置姿态保持任务（防止无目标时漂移）
3. 为有目标的机械臂设置末端任务：
   ├── 将 (pos, rot_matrix) 转换为 SE3 矩阵
   └── 创建 FrameTask（位置权重=1，姿态权重=0.5）
4. 调用 mink.solve_ik() 求解关节速度
5. 积分得到新关节角：q_new = q_current + vel * dt
6. 写入 mj_data.ctrl
```

> **Mink 是什么？** Mink 是基于 MuJoCo 的逆运动学库，通过求解一个二次规划（QP）优化问题来找到满足末端约束的关节角。比直接用雅可比矩阵伪逆更稳定，能处理关节限位约束。

---

##### `_check_reset_trigger()` — 复位按键检测

```
检测逻辑：
1. 读取右手 A 键状态
2. 上升沿检测：本次按下 AND 上次未按下 = 新的按下事件
3. 冷却保护：两次触发间隔必须 > 0.5 秒，防止抖动误触发
4. 触发复位：调用 reset_robot() 将机械臂无冲击地回到初始位置

冷却参数：reset_cooldown = 0.5 秒
```

---

##### `_publish_control_data()` — 发布控制数据

```
每次控制循环结束时调用：

1. 从 mj_data.ctrl 读取最新关节角
2. 发布到 ROS2 Topic /dual_xarm/joints
3. 读取左右扳机值（left_trigger, right_trigger）
4. 变化量检查：只有夹爪值变化超过 0.01 时才发布
   （避免无意义的高频更新）
5. 发布到 /dual_xarm/gripperpos
```

---

##### `run_dual_threaded()` — 主控制循环

```
200Hz 的实时控制主循环：

while not stopped:
    1. _check_reset_trigger()    检测复位按键
    2. _update_ik()              计算+求解IK
    3. _publish_control_data()   发布结果
    4. rate.sleep()              等待下一个 200Hz 时间片
```

> **200Hz 意味着什么？** 每 5ms 执行一次完整计算。这个频率足够让机械臂看起来"平滑跟随"，低于 50Hz 时会有明显延迟感。

---

### 5.2 xarm_ik_solver.py — 独立 IK 求解器

**文件路径**：`scripts/simulation/xarm_ik_solver.py`

**作用**：将 IK 求解功能从主控类中抽出，提供一个**无 ROS、无 VR 依赖**的纯粹 IK 库，可以独立调用。

#### 数据类：`IKResult`

```python
@dataclass
class IKResult:
    success: bool           # 求解是否成功
    q: np.ndarray          # 求解得到的关节角数组
    pos_errors: dict        # 各末端的位置误差（mm）
    rot_errors: dict        # 各末端的旋转误差（度）
    iterations: int         # 迭代次数
    converged: bool         # 是否达到收敛标准
    message: str            # 错误/提示信息
```

#### 类：`XarmIKSolver`

##### 构造参数

| 参数 | 默认值 | 含义 |
|------|--------|------|
| `xml_path` | - | MuJoCo 场景 XML 路径（必填） |
| `left_ee_name` | `"openarm_left_hand_tcp"` | 左臂末端 body 名称 |
| `right_ee_name` | `"openarm_right_hand_tcp"` | 右臂末端 body 名称 |
| `dt` | `1/200` | 积分步长（秒） |
| `position_cost` | `1.0` | 位置任务权重 |
| `orientation_cost` | `0.5` | 姿态任务权重 |
| `posture_cost` | `0.01` | 姿态保持权重（防漂移） |
| `solver` | `"osqp"` | QP 求解器 |

##### 主要方法

**`solve_step(targets)` — 单步求解（实时控制用）**

```
输入：targets = {
    "left": (pos_3d, rot_matrix_3x3),
    "right": (pos_3d, rot_matrix_3x3)
}
输出：关节角 q（numpy 数组，18 维：左 9 + 右 9）

特点：轻量，不计算误差，适合 200Hz 实时调用
异常：求解失败时保持上一帧状态，不抛异常
```

**`solve_until_converged(targets, max_steps, tol)` — 迭代求解（离线规划用）**

```
输入：同 solve_step，另加：
  max_steps = 500：最多迭代 500 步
  tol = 1e-3：收敛阈值（关节速度小于此值停止）
  pos_tol_mm = 5.0：位置精度目标（mm）
  rot_tol_deg = 2.0：旋转精度目标（度）

输出：IKResult 对象（含误差统计）

特点：精度高，耗时较长，适合轨迹规划和验证
```

**`get_ee_pose(side)` — 读取当前末端位姿**

```
输入：side = "left" 或 "right"
输出：(pos, rot_matrix) 通过正运动学计算
```

**`reset()` — 重置到初始关节角**

---

### 5.3 verify_ik_solver.py — IK 精度验证脚本

**文件路径**：`scripts/simulation/verify_ik_solver.py`

**作用**：对 `XarmIKSolver` 进行系统性精度测试，验证 IK 求解在各种场景下的精度是否满足要求（位置误差 < 5mm，旋转误差 < 2°）。

测试用例包括：
1. **零误差基准测试**：以当前位姿为目标，验证 FK→IK 往返误差
2. **位置偏移测试**：在初始位置基础上平移 5cm
3. **单臂测试**：只移动左臂
4. **旋转测试**：末端绕 Z 轴旋转 ±30°
5. **圆弧轨迹测试**：在 XZ 平面画圆（16 个点）

---

## 6. 模块四：数据分析工具 scripts/misc

### test_data_log_analysis.py — 数据日志分析

**文件路径**：`scripts/misc/test_data_log_analysis.py`

**作用**：分析遥操作系统采集的 `.pkl` 日志文件结构，用于调试数据格式和验证录制质量。

#### 类：`TeleopDataAnalyzer`

```python
# 典型使用方式
analyzer = TeleopDataAnalyzer("/path/to/log.pkl")
analyzer.load_data()           # 加载 pkl 文件
analyzer.analyze_data_structure()  # 分析数据结构（类型、形状等）
```

**功能**：读取 pickle 格式的遥操作日志，打印每帧数据的键名、类型、数组形状等元信息，帮助开发者理解数据格式。

---

## 7. 数据流完整链路

下面用时间轴展示一次完整遥操作循环（约 5ms）：

```
时刻 T0（仿真侧，200Hz 主循环开始）
│
├─► [_check_reset_trigger]
│     读取 A 键 → 无按下，跳过
│
├─► [_compute_ik_targets]
│     ├── 读取左手 grip 值 = 0.95 > 0.9 → 激活
│     ├── 读取左手控制器姿态 [x,y,z,qx,qy,qz,qw]
│     ├── 坐标系转换（VR坐标 → 世界坐标）
│     ├── EMA 滤波
│     ├── 计算相对初始位置的 delta_pos, delta_rot
│     ├── apply_delta_pose → target_pos, target_quat
│     └── targets = {"left": (target_pos, target_rot_matrix)}
│
├─► [_solve_and_apply_ik]
│     ├── 更新 Mink 配置（当前关节角）
│     ├── 设置左臂末端目标位姿
│     ├── mink.solve_ik() → 关节速度
│     ├── 积分 → 新关节角
│     └── mj_data.ctrl[:] = new_q
│
├─► [_publish_control_data]
│     ├── 读取 mj_data.ctrl = [q1..q9_left, q1..q9_right]
│     ├── publish_joints([q1..q18]) → Topic /dual_xarm/joints
│     ├── 读取左右扳机值 [0.3, 0.0]
│     └── publish_gripper_vals([0.3, 0.0]) → Topic /dual_xarm/gripperpos
│
└─► rate.sleep() 等待下一个 5ms 时间片

─────────────────────────────────────────────────
ROS2 消息传输（网络/本地进程间）
─────────────────────────────────────────────────

时刻 T1（硬件控制侧，500Hz 定时器触发）
│
├─► [gripper_position_callback] 收到夹爪消息
│     left_grip_trigger = 0.3, right_grip_trigger = 0.0
│
├─► [openarm_joints_callback] 收到关节消息
│     ├── 量化（4位小数）
│     ├── EMA 滤波（alpha=0.1）
│     ├── 变化量检测 → MOVING 状态
│     └── 更新 left_target, right_target
│
└─► [servo_loop] 2ms 定时触发
      ├── 夹爪控制：trigger(0.3) → pos(-0.255 rad)
      │   MIT 控制夹爪
      ├── refresh_all + recv_all（读取真机状态）
      ├── step_towards 限幅步进
      └── MIT 控制双臂 7 关节
```

---

## 8. 关键设计模式说明

### 8.1 解耦的仿真-硬件架构

| 进程 | 职责 | 输出 |
|------|------|------|
| 仿真进程 | VR 输入 + IK 求解 | ROS2 关节角 Topic |
| 硬件进程 | CAN 驱动 + 安全保护 | 电机 MIT 指令 |

**好处**：仿真进程崩溃时，硬件进程进入 HOLD 状态，机械臂不会乱动。两个进程可以独立开发和测试。

### 8.2 双重滤波策略

```
VR 原始数据（噪声大）
    ↓  EMA alpha=0.5（仿真侧）
中等平滑的姿态
    ↓  IK 求解
关节角指令
    ↓  EMA alpha=0.1（硬件侧）
高度平滑的关节角
    ↓  step_towards（最大步长限制）
安全的电机控制指令
```

### 8.3 参考系管理（防跳变）

当用户松开 grip 键后再次握住，手柄位置可能已经移动了很远。如果直接用绝对位置映射，机械臂会突然跳到一个新位置，非常危险。

解决方案：每次 grip 键按下时，重新记录当前状态为"零点"（参考系），之后只传递相对移动量（delta）。

```python
# 首次激活（参考系初始化）
if self.ref_ee_xyz[src_name] is None:
    # 记录机械臂当前末端位置为参考
    self.ref_ee_xyz = current_ee_pos
    # 记录手柄当前位置为参考
    self.ref_controller_xyz = current_controller_pos
    # 此时 delta = 0，机械臂保持不动

# 激活中
delta = controller_pos - ref_controller_pos
target = ref_ee_pos + delta  # 相对运动，不跳变
```

### 8.4 状态机保护（防抖动）

当网络波动或 VR 数据停止更新时，关节角指令会停止变化。状态机检测到连续 10 帧（20ms）不变化后切换到 HOLD 状态，在 HOLD 状态中使用最后的有效指令维持位置，而不是以速度=0 的方式"掉落"到重力方向。

```
MOVING → (连续 10 帧无变化) → HOLD
HOLD   → (检测到新变化)     → MOVING
```

---

*文档版本：v1.0 | 生成日期：2026-05-07*
