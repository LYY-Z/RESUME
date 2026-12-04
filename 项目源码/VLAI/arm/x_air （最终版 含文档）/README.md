# x_airv — XArm 7-DOF 机械臂控制系统

> **版本**：v7 | **架构**：全 SDK 化 | **平台**：Ubuntu 22.04 + ROS2 Humble

---

## 目录

1. [项目概述](#1-项目概述)
2. [系统架构](#2-系统架构)
3. [模块说明](#3-模块说明)
4. [快速开始](#4-快速开始)
5. [文档导航](#5-文档导航)
6. [按角色阅读指南](#6-按角色阅读指南)

---

## 1. 项目概述

x_airv7 是面向 7 自由度机械臂（基于达妙 Damiao 电机 + CAN 总线）的完整控制系统，支持：

- **遥操作（Teleoperation）**：人通过 Leader 臂控制 Follower 臂
- **机器人学习数据采集**：配合 LeRobot 框架采集演示数据
- **策略推理部署**：加载训练好的神经网络直接控制机械臂
- **逆运动学求解（IK）**：基于 MuJoCo + mink 的高精度 IK
- **ROS2 集成**：通过 ros2_control 接入 ROS2 生态

本版本（v7）已完成全面 **SDK 化改造**：核心控制逻辑封装为动态库（`.so`），对外只暴露稳定的 C ABI 接口，便于二次开发集成。

---

## 2. 系统架构

```
┌─────────────────────────────────────────────────┐
│              应用层 Application Layer            │
│  lerobot_collector / xarm_teleop scripts         │
│  ROS2 节点 / 自定义控制程序                        │
└──────────────────┬──────────────────────────────┘
                   │ C ABI / ROS2 话题
┌──────────────────▼──────────────────────────────┐
│              SDK 层 SDK Layer                    │
│  libxarm_can_sdk.so      ← CAN 总线驱动           │
│  libxarm_teleop_lib.so   ← 遥操作控制逻辑          │
└──────────────────┬──────────────────────────────┘
                   │ SocketCAN
┌──────────────────▼──────────────────────────────┐
│              硬件层 Hardware Layer               │
│  CAN Bus  →  Damiao 电机（DM4310/DM4340/DM8009）  │
│  USB      →  Intel RealSense 相机（D435/D405）    │
└─────────────────────────────────────────────────┘
```

---

## 3. 模块说明

| 模块 | 路径 | 功能 | 对外交付形式 |
|------|------|------|------------|
| **xarm_can** | `src/xarm_can/` | CAN 总线电机驱动，MIT 控制 | `libxarm_can_sdk.so`（C ABI） |
| **xarm_teleop** | `src/xarm_teleop/` | 遥操作控制逻辑（单边/双边/重力补偿）| `libxarm_teleop_lib.so`（C ABI） |
| **xarm_ros2** | `src/xarm_ros2/` | ROS2 硬件接口，连接 ros2_control | ROS2 包 |
| **xarm_description** | `src/xarm_description/` | 机械臂 URDF 模型描述 | ROS2 包 |
| **xarm_ik** | `src/xarm_ik/` | 基于 MuJoCo+mink 的逆运动学 | Python 包 |
| **lerobot_collector** | `src/lerobot_collector/` | 数据采集、策略部署脚本 | Python 脚本 + `xarm_can.so` |
| **multi_realsense** | `src/multi_realsense/` | 多路 RealSense 相机管理 | ROS2 包 |

---

## 4. 快速开始

### 4.1 环境要求

- Ubuntu 22.04 + ROS2 Humble
- Python 3.10
- Intel RealSense SDK 2.0（用于相机）
- CAN 适配器（用于机械臂控制）

### 4.2 编译与发布

```bash
# 全量编译并发布到 publish/ 目录
cd src
bash build_publish_all.sh

# 或单独编译 ROS2 相关模块
cd /path/to/publish/modules
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/path/to/publish/xarm_can/package
colcon build \
  --base-paths src/xarm_ros2 src/xarm_description src/xarm_teleop \
  --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT
```

### 4.3 配置 CAN 接口

```bash
cd publish/xarm_can/package/libexec
bash setup_can_interfaces.sh

# 验证接口已 UP
ip link show | grep can
```

### 4.4 遥操作（最常见用途）

```bash
cd publish/modules/src/xarm_teleop

# 单边遥操作（右臂）
./script/launch_unilateral.sh right_arm

# 同时启动相机
ros2 launch multi_realsense multi_cameras.launch.py serial_chest:=<序列号>
```

---

## 5. 文档导航

### 5.1 用户文档（交付客户 / 二次开发）

| 文档 | 说明 |
|------|------|
| [01_xarm_can_SDK使用文档](docs/用户使用文档/01_xarm_can_SDK使用文档.md) | CAN 总线电机驱动 SDK 完整使用指南，含背景知识、API 详解、Demo 讲解 |
| [02_xarm_ros2使用文档](docs/用户使用文档/02_xarm_ros2使用文档.md) | ROS2 模块启动、参数配置、控制命令 |
| [03_xarm_ik使用文档](docs/用户使用文档/03_xarm_ik使用文档.md) | 逆运动学模块 API 详解，单步/迭代求解示例 |
| [04_xarm_teleop使用文档](docs/用户使用文档/04_xarm_teleop使用文档.md) | 遥操作模块使用与 SDK 二次开发 |
| [05_lerobot_collector模块使用说明](docs/用户使用文档/05_lerobot_collector模块使用说明.md) | 数据采集脚本、策略部署脚本详细说明 |
| [06_multi_realsense模块使用说明](docs/用户使用文档/06_multi_realsense模块使用说明.md) | 多路 RealSense 相机管理与配置 |

### 5.2 技术传承文档

| 文档 | 说明 |
|------|------|
| [01_SDK完整开发文档](docs/技术文档/01_SDK完整开发文档.md) | 完整架构、所有模块 SDK 设计、构建发布流程（技术传承）|
| [02_开发过程文档](docs/技术文档/02_开发过程文档.md) | 开发时间线、遇到的所有问题与解决方案（复盘用）|
| [03_学习文档](docs/技术文档/03_学习文档.md) | 项目涉及的所有知识点：CAN、ROS2、IK、LeRobot 等 |
| [04_项目解释文档](docs/技术文档/04_项目解释文档.md) | 源代码与 SDK 化代码的完整解释 |

---

## 6. 按角色阅读指南

### 第一次使用（上机联调）
1. 阅读 [01_xarm_can_SDK使用文档](docs/用户使用文档/01_xarm_can_SDK使用文档.md) 第 2 节（背景知识）
2. 按 [01_xarm_can_SDK使用文档](docs/用户使用文档/01_xarm_can_SDK使用文档.md) 第 6 节完成 CAN 配置和 Demo 运行
3. 如需 ROS2，阅读 [02_xarm_ros2使用文档](docs/用户使用文档/02_xarm_ros2使用文档.md)
  
### 遥操作数据采集
1. 阅读 [04_xarm_teleop使用文档](docs/用户使用文档/04_xarm_teleop使用文档.md) 第 6 节（运行方式）
2. 阅读 [06_multi_realsense](docs/用户使用文档/06_multi_realsense模块使用说明.md)（配置相机）
3. 阅读 [05_lerobot_collector](docs/用户使用文档/05_lerobot_collector模块使用说明.md) 第 5.2 节（采集脚本）

### 策略推理部署
1. 确认 CAN 接口已配置（见 [01_xarm_can_SDK使用文档](docs/用户使用文档/01_xarm_can_SDK使用文档.md) 第 6.1 节）
2. 阅读 [05_lerobot_collector](docs/用户使用文档/05_lerobot_collector模块使用说明.md) 第 5.3 节（部署脚本）

### SDK 二次开发（集成 xarm_can）
1. 阅读 [01_xarm_can_SDK使用文档](docs/用户使用文档/01_xarm_can_SDK使用文档.md) 全文
2. 参考 `publish/xarm_can/package/examples/` 下的示例代码

### SDK 二次开发（集成 xarm_teleop）
1. 阅读 [04_xarm_teleop使用文档](docs/用户使用文档/04_xarm_teleop使用文档.md) 第 7 节（对外 SDK 二次开发）
2. 参考 `publish/modules/src/xarm_teleop/include/xarm_teleop_sdk.h`

### 逆运动学集成
1. 阅读 [03_xarm_ik使用文档](docs/用户使用文档/03_xarm_ik使用文档.md) 全文
2. 参考第 7 节的 Python 示例代码