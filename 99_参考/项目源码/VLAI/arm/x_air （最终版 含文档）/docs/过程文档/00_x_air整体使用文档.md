# X-Air 整体使用文档

## 项目概述

**X-Air** 是一套完整的 XArm 机械臂控制系统，集成了遥操作、AI 推理部署、相机采集、逆运动学和 Web UI 控制界面。

---

## 文档入口

docs 目录里的文档数量已经不少，建议不要按文件名顺序逐个试读，而是按任务进入。

如果你的目标是：

1. 先把系统跑起来：从本文档开始，再看 01、02、04。
2. 做对外交付或 SDK 集成：从本文档开始，再看 01、04、23。
3. 做 teleop 问题排查：先看 04，再看 13、14、15、16、17、18、21、22。
4. 做上层应用接入：看 03、11，再结合 23 理解整体边界。

按角色推荐阅读：

| 角色 | 建议阅读顺序 |
|------|------|
| 现场部署人员 | 00 -> 01 -> 02 -> 04 |
| SDK 集成人员 | 00 -> 01 -> 04 -> 23 |
| teleop 问题排查人员 | 00 -> 04 -> 16 -> 17 -> 18 -> 21 -> 22 |
| 上层应用开发人员 | 00 -> 03 -> 11 -> 23 |

### 核心功能

| 功能 | 模块 |
|------|------|
| 遥操作（Leader-Follower 控制） | `xarm_teleop` |
| AI 策略推理与硬件部署 | `lerobot_collector` |
| 多相机数据采集 | `multi_realsense` |
| 逆运动学求解 | `xarm_ik` |
| Web 控制界面 | `xarm_ui` |
| 机械臂 ROS 2 驱动 | `xarm_ros2` / `xarm_hardware` |
| URDF/网格模型 | `xarm_description` |
| CAN 总线通信底层 SDK | `xarm_can` |

---

## 系统架构

```
┌─────────────────────────────────────────────────────────────────────┐
│                          应用层                                      │
│  xarm_teleop    lerobot_collector    xarm_ui    xarm_ik             │
│  (遥操作)       (AI部署+采集)         (Web UI)   (IK求解)            │
└─────────┬──────────────┬──────────────┬─────────────────────────────┘
          │              │              │
┌─────────▼──────────────▼──────────────▼─────────────────────────────┐
│                         ROS 2 层（可选）                              │
│           xarm_ros2 / xarm_hardware / multi_realsense                │
│           xarm_description（URDF 模型）                              │
└─────────────────────────┬───────────────────────────────────────────┘
                          │
┌─────────────────────────▼───────────────────────────────────────────┐
│                     xarm_can SDK 层                                  │
│   libxarm_can_sdk.so  ←  xarm_can_sdk.h（C ABI）                    │
│   （Python: xarm_can_sdk_adapter.py 通过 ctypes 绑定）               │
└─────────────────────────┬───────────────────────────────────────────┘
                          │
               CAN 总线（SocketCAN）
                          │
               ┌──────────┴──────────┐
            右臂 (can0/can2)      左臂 (can1/can3)
```

---

## 快速上手

### 第一步：环境准备

```bash
# 安装系统依赖
sudo apt install -y can-utils libsocketcan-dev libeigen3-dev python3-pip

# Python 依赖（lerobot_collector 和 xarm_ui）
pip install flask flask-cors flask-socketio lerobot torch

# 编译所有 ROS 2 包
cd ~/x_air_ws
colcon build
source install/setup.bash
```

### 第二步：配置 CAN 接口

```bash
# 确认 CAN 硬件已连接，然后配置接口
sudo bash src/xarm_can/setup/setup_can_interfaces.sh

# 检查接口状态
ip link show | grep can
```

### 第三步：零点校准（首次使用）

```bash
# 将机械臂手动摆放到机械零位后执行
sudo bash src/xarm_can/setup/set_zero.sh can0 --all
sudo bash src/xarm_can/setup/set_zero.sh can2 --all
```

---

## 各模块使用方法

### 遥操作（xarm_teleop）

详见 [04_xarm_teleop使用文档.md](04_xarm_teleop使用文档.md)

```bash
# 单边遥操作（右臂）
bash src/xarm_teleop/script/launch_unilateral.sh right_arm

# 双边遥操作（右臂）
bash src/xarm_teleop/script/launch_bilateral.sh right_arm

# 重力补偿模式（示教）
bash src/xarm_teleop/script/launch_grav_comp.sh right_arm can0
```

如果在二次开发中不希望依赖 `xarm_teleop` 内部源码，使用 SDK 公开接口：

```c
#include <xarm_teleop_sdk.h>

xarm_teleop_handle_t h = NULL;
xarm_teleop_create_unilateral("can0", "can2",
                              "/tmp/leader.urdf", "/tmp/follower.urdf",
                              "right_arm", "./config", &h);
xarm_teleop_start(h);
xarm_teleop_wait(h);
xarm_teleop_destroy(h);
```

---

### AI 策略部署（lerobot_collector）

```bash
# 启动直接硬件推理部署（绕过 ROS 2 控制器，最低延迟）
bash start_deploy_direct.sh \
    --policy-path ./outputs/train/pretrained_model \
    --fps 100 \
    --can-interface can2

# 常用控制命令（程序运行时）
#   s   — 开始推理
#   S   — 从初始位置开始
#   p   — 暂停
#   h   — 回到初始位置
#   q   — 退出
```

**环境变量**：
```bash
# SDK 库路径（如果没有安装到默认位置）
export XARM_SDK_ROOT=/path/to/xarm_can/sdk/package
```

---

### 多相机采集（multi_realsense）

```bash
# 检查相机连接
python3 src/multi_realsense/scripts/check_cameras.py

# 启动多相机节点（ROS 2）
ros2 launch multi_realsense multi_cameras.launch.py

# 单相机（用于测试）
ros2 launch multi_realsense single_camera.launch.py
```

---

### 逆运动学（xarm_ik）

详见 [03_xarm_ik使用文档.md](03_xarm_ik使用文档.md)

```python
from xarm_ik import XArmIK

ik = XArmIK(arm_side="right_arm")
q = ik.solve(target_pose)  # 目标末端位姿 → 关节角度
```

---

### Web UI 控制界面（xarm_ui）

```bash
# 安装依赖
pip install -r src/xarm_ui/requirements.txt

# 启动 UI 服务器
bash src/xarm_ui/start_ui.sh

# 浏览器访问
http://localhost:5000
```

Web UI 提供以下功能：
- CAN 接口配置与状态监控
- 零点校准
- 遥操作启动/停止控制
- 相机预览
- 日志查看

---

### ROS 2 驱动（xarm_ros2）

详见 [02_xarm_ros2使用文档.md](02_xarm_ros2使用文档.md)

```bash
# 启动单臂驱动（右臂）
bash src/xarm_ros2/start_xarm_ros2.sh right_arm

# 查看关节状态
ros2 topic echo /joint_states
```

---

## 工作区与发布结构说明

当前工程需要分清两个视角：

1. 源码工作区：用于开发、对比分析、问题排查，模块最完整。
2. publish 交付目录：用于对外交付，强调最小暴露面和统一构建运行方式。

源码工作区的主模块包括：

1. xarm_can
2. xarm_ros2
3. xarm_description
4. xarm_teleop
5. xarm_ik
6. xarm_ui
7. multi_realsense
8. lerobot_collector

当前 publish 主线的典型结构如下：

```
publish/
├── xarm_can/
│   └── package/
└── modules/
    ├── src/
    │   ├── xarm_ros2/
    │   ├── xarm_description/
    │   └── xarm_teleop/
    └── install/
```

说明：

1. xarm_can 以 SDK 包方式交付。
2. modules 当前聚焦 xarm_ros2、xarm_description、xarm_teleop 三个主线模块。
3. xarm_ik、xarm_ui、multi_realsense、lerobot_collector 属于整体工程的重要模块，但不属于当前最小交付主线。

---

## CAN 总线接口映射

| 接口 | 用途 |
|------|------|
| `can0` | 右臂 Leader（遥操作时手持端） |
| `can2` | 右臂 Follower（工作端）/ AI 部署 |
| `can1` | 左臂 Leader |
| `can3` | 左臂 Follower |

---

## 文档总索引

### A. 基础使用与对外能力入口

| 文档 | 内容摘要 |
|------|------|
| [00_x_air整体使用文档.md](00_x_air整体使用文档.md) | 总体结构、模块关系、文档导航 |
| [01_xarm_can_SDK使用文档.md](01_xarm_can_SDK使用文档.md) | xarm_can SDK 接口、示例、排障 |
| [02_xarm_ros2使用文档.md](02_xarm_ros2使用文档.md) | ROS2 驱动、构建与运行方式 |
| [03_xarm_ik使用文档.md](03_xarm_ik使用文档.md) | IK Python API、模型资源、求解流程 |
| [04_xarm_teleop使用文档.md](04_xarm_teleop使用文档.md) | teleop 编译、运行、SDK 二次开发 |

### B. xarm_teleop 源码与改造说明

| 文档 | 内容摘要 |
|------|------|
| [05_xarm_teleop源代码详细解释.md](05_xarm_teleop源代码详细解释.md) | teleop 源码结构、控制链路说明 |
| [06_xarm_teleop改造详细说明.md](06_xarm_teleop改造详细说明.md) | teleop SDK 化与发布裁剪说明 |

### C. 其他模块与总方案文档

| 文档 | 内容摘要 |
|------|------|
| [11_lerobot_collector改造详细说明.md](11_lerobot_collector改造详细说明.md) | AI 部署模块如何接入 xarm_can SDK |
| [12_SDK化改造总体方案.md](12_SDK化改造总体方案.md) | 初版总方案与模块改造设计 |
| [23_SDK化改造总文档.md](23_SDK化改造总文档.md) | 最新总文档，覆盖 publish 主线与非主线模块状态 |

### D. xarm_teleop 历史问题与过程文档

| 文档 | 内容摘要 |
|------|------|
| [13_xarm_teleop并行控制与publish链路修复全过程文档.md](13_xarm_teleop并行控制与publish链路修复全过程文档.md) | 并行控制与 publish 链路修复 |
| [14_xarm_teleop抖动失控与publish脚本不可运行联合修复全过程.md](14_xarm_teleop抖动失控与publish脚本不可运行联合修复全过程.md) | 抖动失控与脚本问题联合修复 |
| [15_xarm_teleop过冲与统一编译发布修复全过程.md](15_xarm_teleop过冲与统一编译发布修复全过程.md) | 过冲与统一构建发布修复 |
| [16_xarm_teleop过冲失控根因修复全过程.md](16_xarm_teleop过冲失控根因修复全过程.md) | 失控根因与修复过程 |
| [17_xarm_teleop往更大角度过冲根因修复全过程.md](17_xarm_teleop往更大角度过冲根因修复全过程.md) | 更大角度快速运动问题分析 |
| [18-失控解决文档.md](18-失控解决文档.md) | 失控问题阶段性总结 |
| [21_xarm_teleop失控问题与x_air_chage对比综合分析.md](21_xarm_teleop失控问题与x_air_chage对比综合分析.md) | 与 x_air_chage 的差异对比 |
| [22_xarm_teleop发布架构与未改造源码对比综合文档.md](22_xarm_teleop发布架构与未改造源码对比综合文档.md) | 发布架构与未改造源码对比 |

### E. 推荐阅读路径

1. 快速上机：00 -> 01 -> 02 -> 04。
2. 做 SDK 化交付：00 -> 12 -> 23，再结合 04 和 11。
3. 分析 teleop 失控：04 -> 16 -> 17 -> 18 -> 21 -> 22。
4. 理解 teleop 源码与改造：05 -> 06，再回看 13 到 17。

---

## 故障排查

### CAN 接口问题

```bash
# 查看 CAN 接口状态
ip -details link show can0

# 重新配置
sudo ip link set can0 down
sudo ip link set can0 up type can bitrate 1000000 dbitrate 5000000 fd on
sudo ip link set can0 up

# 检查错误帧
cansniffer can0
```

### SDK 库加载问题

```bash
# 检查库依赖
ldd build/xarm_teleop/unilateral_control | grep xarm

# 设置运行时库路径
export LD_LIBRARY_PATH=$XARM_SDK_ROOT/lib:$LD_LIBRARY_PATH
```

### Python SDK 适配器问题

```python
# 调试 SDK 加载
import xarm_can_sdk_adapter as oa
print(oa.get_version())  # 打印 SDK 版本
```

### 编译失败

```bash
# 指定 SDK 路径重新编译
export XARM_SDK_ROOT=src/xarm_can/sdk/package
colcon build --packages-select xarm_teleop --cmake-clean-cache
```
