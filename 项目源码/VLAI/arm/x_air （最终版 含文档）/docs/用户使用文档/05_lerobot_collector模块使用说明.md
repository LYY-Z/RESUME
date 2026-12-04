# lerobot_collector 模块使用说明

> **适用对象**：需要采集机械臂演示数据或部署推理策略的开发者

---

## 目录

1. [模块功能概述](#1-模块功能概述)
2. [模块架构](#2-模块架构)
3. [与 xarm_teleop 的关系](#3-与-xarm_teleop-的关系)
4. [前置依赖](#4-前置依赖)
5. [如何运行](#5-如何运行-py-文件)
6. [发布情况](#6-发布情况)

---

## 1. 模块功能概述

`lerobot_collector` 是 x_air 项目中用于**机器人学习数据采集**和**策略部署推理**的模块，包含三个独立的 Python 脚本：

| 脚本文件 | 功能 | 典型使用场景 |
|----------|------|------|
| `xarm_ros2_record.py` | 通过 ROS2 话题采集机器人演示数据，存储为 LeRobot 格式数据集 | 人类示教阶段，遥操作时采集数据 |
| `xarm_deploy_direct.py` | 加载训练好的策略网络，直接通过 CAN 总线控制机械臂执行推理 | 模型训练完成后，部署验证阶段 |
| `visualize_episode.py` | 可视化已采集的 LeRobot 数据集中的某一 episode | 数据审查、调试 |

---

## 2. 模块架构

`publish/lerobot_collector` 内容如下：

```
publish/lerobot_collector/
├── xarm_deploy_direct.py      # 策略推理部署脚本
├── xarm_ros2_record.py        # 数据采集脚本
├── visualize_episode.py       # 数据可视化脚本
└── lib/
    └── xarm_can.cpython-310-aarch64-linux-gnu.so  # xarm_can 二进制（核心源码不暴露）
```

### 2.1 xarm_ros2_record.py 架构

```
xarm_ros2_record.py
  └── XArmROSCollector (ROS2 Node)
        ├── 订阅 /cam_chest/.../color/image_raw         （胸部相机）
        ├── 订阅 /cam_wrist_{side}/.../color/image_rect_raw  （手腕相机，可选）
        ├── 订阅 /xarm_{side}_leader/arm/position       （主臂关节角度 → action）
        ├── 订阅 /xarm_{side}_leader/hand/position      （主臂夹爪 → action）
        ├── 订阅 /xarm_{side}_follower/arm/position     （从臂关节角度 → state）
        ├── 订阅 /xarm_{side}_follower/hand/position    （从臂夹爪 → state）
        └── 定时器 (fps Hz)
              └── 将当前帧写入 LeRobotDataset
```

**数据格式（8维）：**
- `observation.state`：从臂 7 关节位置 + 1 夹爪位置（单位：rad）
- `action`：主臂 7 关节位置 + 1 夹爪位置（单位：rad）
- `observation.images.cam_chest`：胸部相机 RGB，(3, 480, 640)，video 格式
- `observation.images.cam_wrist_{side}`（可选）：手腕相机 RGB，(3, 480, 848)

### 2.2 xarm_deploy_direct.py 架构

```
xarm_deploy_direct.py
  └── XArmDirectDeployer (ROS2 Node)
        ├── 初始化 CAN 硬件（import xarm_can）
        │     ├── XArm(can_interface, True)   # CAN-FD
        │     ├── init_arm_motors(...)         # 7个关节电机
        │     └── init_gripper_motor(...)      # 夹爪电机
        ├── 加载策略网络（lerobot.policies.factory）
        ├── 订阅 ROS2 相机话题（图像观察）
        └── 控制循环（500Hz MIT 底层 + 推理频率插值）
              ├── 读取相机图像
              ├── 策略网络推理（fps Hz）
              ├── 关节角度插值（control_frequency Hz）
              └── CAN 发送 MIT 控制指令（500Hz）
```

---

## 3. 与 xarm_teleop 的关系

```
xarm_teleop 模块                    lerobot_collector 模块
─────────────────────────────────   ──────────────────────────────────
负责：遥操作实时控制                  负责：学习数据采集 + 策略推理

xarm_teleop 运行时                   xarm_ros2_record.py 同时运行
  └── 发布话题：                       └── 订阅话题：
      /xarm_{side}_leader/arm/position      ← leader 关节位置（作为 action）
      /xarm_{side}_leader/hand/position     ← leader 夹爪（作为 action）
      /xarm_{side}_follower/arm/position    ← follower 关节位置（作为 state）
      /xarm_{side}_follower/hand/position   ← follower 夹爪（作为 state）
```

**标准工作流程：**

1. **采集阶段（人类遥操作）**
   - 启动 `xarm_teleop`（leader 控制 follower）
   - 同时启动 `multi_realsense`（提供相机图像话题）
   - 同时运行 `xarm_ros2_record.py`（采集遥操作数据）

2. **训练阶段**
   - 使用 LeRobot 框架对采集的数据集训练策略网络（不在本模块内）

3. **部署阶段（策略推理）**
   - 只需 `xarm_deploy_direct.py`，直接控制 CAN 硬件
   - 不需要 xarm_teleop，也不需要 ROS2 控制器

---

## 4. 前置依赖

### 4.1 Python 依赖

| 依赖包 | 作用 | 安装方式 |
|--------|------|------|
| `rclpy` | ROS2 Python 接口 | 随 ROS2 安装 |
| `lerobot` (v0.4.4+) | 数据集和策略框架 | pip install lerobot |
| `xarm_can` | CAN 硬件控制（Python 扩展） | 见下文 |
| `torch` | PyTorch，策略推理 | pip install torch |
| `numpy` | 数值计算 | pip install numpy |

### 4.2 ROS2 依赖

| 包 | 作用 | 安装方式 |
|----|------|------|
| `realsense2_camera` | RealSense 相机驱动 | `apt install ros-humble-realsense2-camera` |
| `sensor_msgs` | 图像消息类型 | 随 ROS2 安装 |
| `std_msgs` | Float64MultiArray | 随 ROS2 安装 |

### 4.3 xarm_can 二进制说明

`xarm_deploy_direct.py` 内部 `import xarm_can as oa`，这个包是 xarm_can 的 Python 扩展（C++ 编译的 .so 文件），包含对 CAN 总线的直接控制能力。

**xarm_can Python 扩展的位置：**

| 位置 | 说明 |
|------|------|
| `~/.local/lib/python3.10/site-packages/xarm_can.cpython-310-aarch64-linux-gnu.so` | 系统安装位置（通过 `pip install` 或开发安装） |
| `publish/lerobot_collector/lib/xarm_can.cpython-310-aarch64-linux-gnu.so` | 发布打包位置 |

---

## 5. 如何运行 py 文件

### 5.1 环境准备

```bash
# 1. 加载 ROS2 环境
source /opt/ros/humble/setup.bash

# 2. 如果在 publish 目录下运行，将 xarm_can.so 所在目录加入 PYTHONPATH
# （如果系统已安装 xarm_can，这步可跳过）
export PYTHONPATH=/path/to/publish/lerobot_collector/lib:$PYTHONPATH
```

### 5.2 xarm_ros2_record.py — 数据采集

**前置条件：**
- ROS2 正在运行
- xarm_teleop 节点已启动（提供 leader/follower 话题）
- multi_realsense 节点已启动（提供相机话题）

**运行方式：**

```bash
# 右臂数据采集（默认）
python3 xarm_ros2_record.py \
    --repo-id myuser/xarm_right_dataset \
    --root ~/lerobot_datasets \
    --single-task "pick and place" \
    --arm-side right_arm \
    --fps 30

# 左臂数据采集
python3 xarm_ros2_record.py \
    --repo-id myuser/xarm_left_dataset \
    --root ~/lerobot_datasets \
    --single-task "grasp object" \
    --arm-side left_arm \
    --use-wrist-camera   # 同时启用手腕相机
```

**参数说明：**

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `--repo-id` | （必填） | 数据集 ID，格式为 `user/name` |
| `--root` | `~/lerobot_datasets` | 数据集存储根目录 |
| `--fps` | 30 | 采集帧率 |
| `--arm-side` | `right_arm` | 采集哪侧机械臂的数据，`right_arm` 或 `left_arm` |
| `--use-wrist-camera` | False | 是否同时采集手腕相机图像 |
| `--single-task` | `default_task` | 任务描述文字 |
| `--num-episodes` | 50 | 计划采集的 episode 数量（仅用于显示提示） |

**运行中的键盘控制：**

| 按键 | 动作 |
|------|------|
| `r` | 开始/停止录制当前 episode |
| `h` | 发送机器人回零点指令 |
| `n` | 保存当前 episode 并回零点（准备下一个） |
| `q` | 保存并退出 |

**注意：**
- `--root` 指定的目录下不能已存在同名的 `repo-id` 目录，否则会报 `FileExistsError`
- 删除旧目录或更换 `--repo-id` / `--root` 重新运行即可

### 5.3 xarm_deploy_direct.py — 策略推理部署

**前置条件：**
- CAN 接口可用（`ip link show can1`）
- xarm_can 包可 import
- 训练好的策略 checkpoint 文件

**运行方式：**

```bash
# 基本用法
python3 xarm_deploy_direct.py \
    --policy-path ~/models/my_policy_checkpoint

# 完整参数
python3 xarm_deploy_direct.py \
    --policy-path ~/models/my_policy_checkpoint \
    --fps 30 \
    --control-frequency 50 \
    --device cuda \
    --can-interface can1 \
    --no-visualization
```

**参数说明：**

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `--policy-path` | （必填） | 训练好的策略 checkpoint 路径 |
| `--fps` | 30 | 策略推理频率（Hz） |
| `--control-frequency` | 50 | 硬件控制频率（Hz） |
| `--device` | `cpu` | 推理设备，`cpu` 或 `cuda` |
| `--can-interface` | `can1` | CAN 接口名称 |
| `--use-half` | False | 使用 FP16 精度（CUDA 加速） |
| `--no-visualization` | False | 禁用关节角度可视化 |

### 5.4 visualize_episode.py — 数据可视化

**运行方式：**

```bash
# 可视化第 0 个 episode
python3 visualize_episode.py \
    --repo-id myuser/xarm_right_dataset \
    --episode-index 0 \
    --root ~/lerobot_datasets

# Web 模式可视化（浏览器访问）
python3 visualize_episode.py \
    --repo-id myuser/xarm_right_dataset \
    --episode-index 0 \
    --root ~/lerobot_datasets \
    --mode web \
    --web-port 9090
```

**参数说明：**

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `--repo-id` | （必填） | 数据集 ID |
| `--episode-index` | （必填） | 要可视化的 episode 索引（从0开始） |
| `--root` | None | 数据集根目录（不指定则从 Hub 拉取） |
| `--mode` | `local` | `local`（本地显示）或 `web`（浏览器） |
| `--web-port` | 9090 | Web 模式端口 |

---