# XArm ROS 2 工作区

一个用于控制 VLAI XArm 双臂机械臂的综合 ROS 2 工作区，支持遥操作、数据采集、模型训练部署和 IK 求解。

**当前版本：max-v1.2**

---

## 版本记录

| 版本 | 日期 | 主要更新 |
|------|------|---------|
| max-v1.2 | 2026-03-24 | 新增 `xarm_ik` IK 求解包（MuJoCo + mink QP 双臂 IK） |
| max-v1.1 | 2026-03-24 | 修复录制器、episode 控制、进程管理和日志输出；统一相机命名为 `cam_` 前缀 |

---

## 1. 项目概述

VLAI XArm 机械臂的 ROS 2 集成工作区，核心功能包括：

- **CAN 总线通信**：直接驱动 Damiao 电机，支持 MIT 控制模式
- **遥操作**：主从臂实时跟随控制（单臂 / 双臂）
- **数据采集**：LeRobot 格式数据集录制
- **模型训练与部署**：ACT 等策略模型训练与直接硬件部署
- **IK 求解**：基于 MuJoCo + mink 的 QP 双臂逆运动学，支持位置 + 姿态约束
- **Web UI**：浏览器控制面板，统一管理所有功能

### 工作区结构

```
x_air/
├── src/
│   ├── xarm_can/                # CAN 通信库 (C++)，Damiao 电机驱动
│   ├── xarm_description/        # URDF / xacro 机械臂模型，关节限位配置
│   ├── xarm_ik/                 # MuJoCo + mink 双臂 IK 求解器（Python）
│   ├── xarm_teleop/             # 遥操作控制
│   │   ├── bin/                 # 编译后的控制二进制（aarch64 / x86_64）
│   │   ├── config/              # 主臂 / 从臂 YAML 参数
│   │   └── script/              # 启动脚本
│   ├── xarm_ros2/               # ROS 2 包集
│   │   ├── xarm/                # 元包
│   │   ├── xarm_bringup/        # 系统启动配置
│   │   ├── xarm_hardware/       # ros2_control 硬件接口插件
│   │   └── xarm_bimanual_moveit_config/  # MoveIt 2 运动规划配置
│   ├── multi_realsense/         # 多 RealSense 相机管理
│   ├── lerobot_collector/       # LeRobot 数据采集与策略部署
│   └── xarm_ui/                 # Flask + Vue.js Web 控制面板
├── build/                       # CMake 编译输出
├── install/                     # 已安装包
└── log/                         # 编译日志
```

### 系统要求

- Ubuntu 22.04 + ROS 2 Humble
- XArm v10 机械臂（带 CAN 接口）
- conda 环境 `lerobot`（含 mujoco、mink、torch、pyrealsense2）
- 依赖：`ament_cmake`、`rclcpp`、`hardware_interface`、`ros2_controllers`

---

## 2. 安装步骤

### 2.1 克隆工作区

```bash
git clone <repository_url> ~/x_air
```

### 2.2 安装 CAN 库

```bash
cd ~/x_air/src/xarm_can
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

### 2.3 编译工作区

```bash
cd ~/x_air
colcon build
```

### 2.4 加载环境

```bash
source ~/x_air/install/setup.bash
```

---

## 3. 配置说明

### 3.1 CAN 接口配置

```bash
cd ./src/xarm_can/setup
./setup_can_interfaces.sh
```

配置成功后可看到 can0~can3 接口 UP。

### 3.2 CAN 硬件连接

| 臂 | 主臂 | 从臂 |
|----|------|------|
| 右臂 | can0 | can1 |
| 左臂 | can2 | can3 |

### 3.3 主从臂参数配置

编辑 `src/xarm_teleop/config/`：
- `leader.yaml`：主臂参数和标定配置
- `follower.yaml`：从臂参数和控制增益

---

## 4. 使用指南

### 4.1 Web UI 控制面板（推荐）

```bash
cd ./src/xarm_ui
./start_ui.sh
```

浏览器访问 `http://localhost:5000`，功能包括：
- 遥操作一键启动 / 停止（单臂 / 双臂）
- 数据采集管理（episode 录制、保存、回零）
- 相机节点管理与健康检查
- ROS 话题 / 节点实时监控
- WebSocket 实时日志流

详细文档：[src/xarm_ui/README.md](src/xarm_ui/README.md)

### 4.2 遥操作（命令行）

```bash
cd ./src/xarm_teleop
# 单臂
./script/launch_unilateral.sh right_arm can0 can1
./script/launch_unilateral.sh left_arm  can2 can3
```

带 ROS 2 话题输出：
```bash
./script/launch_unilateral_ros2.sh right_arm can0 can1
ros2 topic echo /xarm_right_follower/joint_states
```

### 4.3 数据采集

启动相机节点：
```bash
ros2 run multi_realsense check_cameras.py          # 检查相机
ros2 launch multi_realsense multi_cameras.launch.py \
  serial_chest:=SERIAL_1 serial_left:=SERIAL_2 serial_right:=SERIAL_3
```

录制数据集：
```bash
cd ./src/lerobot_collector
python xarm_ros2_record.py \
    --repo-id xarm_dataset \
    --root ~/lerobot_datasets \
    --arm-side right_arm \
    --single-task "pick and place" \
    --num-episodes 50 \
    --use-wrist-camera
```

### 4.4 模型训练

```bash
conda activate lerobot
python src/lerobot/scripts/lerobot_train.py \
    --dataset.repo_id=lerobot_datasets --dataset.root=dataset/ \
    --policy.type=act --output_dir=./outputs/train/ \
    --job_name=pick_and_place --policy.device=cuda \
    --batch_size=4 --steps=100000
```

### 4.5 模型部署

```bash
./start_deploy_direct.sh
```

### 4.6 IK 逆运动学求解

`xarm_ik` 提供基于 MuJoCo + mink 的 QP 双臂 IK 求解器，无需 ROS 节点，可直接在 Python 脚本中调用。

**前提**：source 工作区 + 激活含 mujoco/mink 的 conda 环境：

```bash
source ~/x_air/install/setup.bash
conda activate lerobot
```

#### 基本用法

```python
from xarm_ik import XarmIKSolver, get_default_scene_xml
import numpy as np

solver = XarmIKSolver(xml_path=get_default_scene_xml())

# 仅位置约束（rot=None 不约束末端姿态）
result = solver.solve_until_converged(
    {"right": (np.array([0.35, -0.20, 0.40]), None)},
    max_steps=500,
    pos_tol_mm=5.0,
)
print(result)    # IKResult(success=True, iters=9, ...)
print(result.q)  # 全身关节角数组 (rad)
```

#### 双臂同时求解

```python
result = solver.solve_until_converged({
    "left":  (np.array([0.40,  0.15, 0.40]), None),
    "right": (np.array([0.40, -0.15, 0.40]), None),
})
```

#### 带姿态约束

```python
from scipy.spatial.transform import Rotation as R

rot_down = R.from_euler("xyz", [np.pi, 0, 0]).as_matrix()  # 末端朝下
result = solver.solve_until_converged(
    {"right": (np.array([0.35, -0.20, 0.35]), rot_down)},
    pos_tol_mm=5.0,
    rot_tol_deg=2.0,
)
```

#### 正运动学 / 实时控制

```python
# 读取当前末端位姿（正运动学）
pos, rot_matrix = solver.get_ee_pose("right")  # 或 "left"

# 单步求解（适合实时控制循环，比 solve_until_converged 更轻量）
q = solver.solve_step({"right": (target_pos, None)})
```

#### API 速查

| 方法 | 说明 |
|------|------|
| `XarmIKSolver(xml_path, ...)` | 初始化，加载 MuJoCo 模型 |
| `solve_until_converged(targets, max_steps, pos_tol_mm, rot_tol_deg)` | 迭代求解至收敛，返回 `IKResult` |
| `solve_step(targets)` | 单步求解，适合实时控制循环 |
| `get_ee_pose(side)` | 读取末端位姿（正运动学） |
| `reset(qpos=None)` | 重置关节状态 |
| `get_default_scene_xml()` | 返回包内默认 MuJoCo 场景路径 |

`IKResult` 字段：`success`、`q`（关节角 rad）、`pos_errors`（mm）、`rot_errors`（deg）、`iterations`、`converged`、`message`

---

## 5. 故障排查

- **CAN 接口问题**：运行 `ip link show` 检查接口状态，确认 CAN-FD 波特率配置正确
- **URDF 错误**：确保已 `source install/setup.bash`
- **IK 导入失败**：确认在含 mujoco/mink 的 conda 环境中运行
- **相机未找到**：运行 `ros2 run multi_realsense check_cameras.py` 检查序列号

---

## 声明

本项目基于 [openarm](https://github.com/enactic/OpenArm)、[mobile-aloha](https://github.com/MarkFzp/mobile-aloha) 和 [lerobot](https://github.com/huggingface/lerobot.git) 进行修改。感谢这些项目的开源贡献。
