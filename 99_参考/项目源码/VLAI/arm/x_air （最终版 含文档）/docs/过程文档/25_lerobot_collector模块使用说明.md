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

```
lerobot_collector/
├── xarm_ros2_record.py      # 数据采集脚本（依赖ROS2）
├── xarm_deploy_direct.py    # 策略推理部署脚本（依赖CAN硬件）
└── visualize_episode.py     # 数据可视化脚本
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

**为什么发布时要打包 xarm_can.so：**

`xarm_can.so` 包含了 CAN 总线底层驱动的完整实现，是核心源码的编译产物，不对外暴露源码。通过将编译好的 `.so` 随 publish 目录一同发布，接收方无需知道源码实现，直接 `python3 xarm_deploy_direct.py` 即可使用。

**xarm_can.so 的依赖情况：**

```bash
ldd xarm_can.cpython-310-aarch64-linux-gnu.so
# 结果：仅依赖系统标准库（libstdc++, libgcc_s, libc, libm）
# 无外部 xarm 相关依赖 → 自包含，可移植
```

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

## 6. 发布情况

### 6.1 发布目录结构

运行 `src/build_publish_all.sh` 后，`publish/lerobot_collector` 内容如下：

```
publish/lerobot_collector/
├── xarm_deploy_direct.py      # 策略推理部署脚本
├── xarm_ros2_record.py        # 数据采集脚本
├── visualize_episode.py       # 数据可视化脚本
└── lib/
    └── xarm_can.cpython-310-aarch64-linux-gnu.so  # xarm_can 二进制（核心源码不暴露）
```

### 6.2 在 publish 目录下运行

与在 src 下运行完全相同，直接 `python3 <脚本名> <参数>`：

```bash
cd /path/to/publish/lerobot_collector

# 如果系统已安装 xarm_can（pip install），直接运行
python3 xarm_ros2_record.py --repo-id myuser/dataset --root ~/data

# 如果系统未安装 xarm_can，使用 lib/ 下的打包版本
PYTHONPATH=$(pwd)/lib python3 xarm_deploy_direct.py --policy-path ~/model
```

### 6.3 发布时如何打包 xarm_can

`build_publish_all.sh` 中的发布逻辑：

```bash
# 查找系统安装的 xarm_can Python 扩展 .so
XARM_CAN_PY_SO="/home/nvidia/.local/lib/python3.10/site-packages/xarm_can.cpython-310-aarch64-linux-gnu.so"

# 复制到 publish/lerobot_collector/lib/
cp -f "$XARM_CAN_PY_SO" "$LEROBOT_DST/lib/"
```

这样对外交付时：
- 接收方拿到的是 `.so` 二进制，无法反向得到源码
- 接收方无需单独安装 xarm_can，直接设置 PYTHONPATH 即可运行

---

## 7. 原始代码与改动说明

### 7.1 与旧版（x_airv2）的区别

| 方面 | 旧版（x_airv2 中） | 当前版本 |
|------|------|------|
| xarm_can 依赖 | 使用 `xarm_can_sdk_adapter.py`（ctypes 封装） | 直接 `import xarm_can`（Python 扩展 .so） |
| 适配层 | 有 `xarm_can_sdk_adapter.py` 文件 | 无，直接用原生 API |
| 发布方式 | 依赖 libxarm_can_sdk.so（C 库） | 依赖 xarm_can.so（Python C扩展） |

### 7.2 本次对 xarm_ros2_record.py 的修改

```python
# 修改前（与 lerobot v0.4.4 不兼容）
from lerobot.constants import ACTION  # ❌ 模块不存在

# 修改后（lerobot v0.4.4 正确路径）
from lerobot.utils.constants import ACTION  # ✅
```

这是唯一的代码改动，其余逻辑完全保持原始实现。

### 7.3 xarm_deploy_direct.py 未做修改

该脚本依赖的 lerobot API（`from lerobot.policies.factory import get_policy_class, make_pre_post_processors`）在 v0.4.4 中完全兼容，无需修改。

---

## 8. 故障排查

| 错误信息 | 原因 | 解决方案 |
|----------|------|------|
| `ModuleNotFoundError: No module named 'lerobot.constants'` | lerobot 版本为 v0.4.4+，旧路径已废弃 | 已修复，`from lerobot.utils.constants import ACTION` |
| `ModuleNotFoundError: No module named 'xarm_can'` | xarm_can 未安装，且 lib/ 目录不在 PYTHONPATH | 执行 `export PYTHONPATH=/path/to/publish/lerobot_collector/lib:$PYTHONPATH` |
| `FileExistsError: [Errno 17] File exists: '.../lerobot_datasets'` | `--root` 目录下已存在同名数据集目录 | 使用 `--root /tmp/new_path` 或删除旧目录 |
| `ModuleNotFoundError: No module named 'rclpy'` | ROS2 环境未加载 | `source /opt/ros/humble/setup.bash` |
| CAN 初始化失败 | CAN 接口未启动 | `sudo ip link set can1 type can bitrate 1000000` 等 CAN 配置 |

以下是对上述讨论的总结文档，可作为 `xarm_can` 模块的补充说明，方便团队或用户理解其原理与使用方式。

---

# xarm_can 模块理解与使用指南

## 1. 概述
`xarm_can` 是机械臂 CAN 总线底层控制的 Python 扩展模块，核心逻辑由 C++ 实现，编译为 `.so` 动态库供 Python 调用。在 `lerobot_collector` 中，`xarm_deploy_direct.py` 依赖此模块直接操控硬件，实现策略推理部署。

本文档重点解释：
- Python 为何能调用 C++ 的 `.so`
- 如何安装 `xarm_can` 到系统
- 如何在代码中使用模块内函数
- 发布时不暴露源码的实现方式

## 2. 什么是 xarm_can？
- **本质**：一个遵循 Python/C API 标准的扩展模块，二进制文件名为 `xarm_can.cpython-310-aarch64-linux-gnu.so`。
- **作用**：提供 `XArm` 类及相关方法，用于通过 CAN 接口初始化电机、发送 MIT 控制指令等。
- **特点**：
  - 内部为 C++ 实现，性能高、可直接操作硬件。
  - 对 Python 使用者完全透明，`import xarm_can` 后调用方法即可。
  - 编译产物仅依赖系统标准库（`libstdc++` 等），无其他外部依赖，可移植。

## 3. Python 调用 C++ .so 的原理
Python 解释器预留了“扩展模块”的加载机制。任何符合 **Python/C API** 的 C/C++ 代码编译成动态库（`.so`）后，只要放在 Python 搜索路径（`sys.path`）中，就能被 `import` 语句加载执行。  
简单类比：Python 像一台电视，扩展模块是信号线，只要线头（API）匹配，电视机即可接收信号，完全不需了解线内电路（C++源码）。

因此，使用者无需关心 C++ 源码，只需将 `.so` 放置正确位置即可。

## 4. 安装 xarm_can 的两种方式

### 4.1 系统安装（全局可用）
适用场景：开发调试或多脚本频繁调用时，让模块像普通 `pip` 包一样工作。

**方法一：通过 `.whl` 安装包（推荐）**
```bash
pip install xarm_can-0.1.0-cp310-cp310-linux_aarch64.whl
```
安装后，`.so` 自动复制到 `site-packages`，无需额外配置。

**方法二：手动复制 `.so` 文件**
```bash
cp xarm_can.cpython-310-aarch64-linux-gnu.so ~/.local/lib/python3.10/site-packages/
```
等效于方法一，执行后 `import xarm_can` 即可全局使用。

### 4.2 打包 lib 目录（项目隔离运行）
适用场景：发布给客户或希望不污染系统环境时，让脚本从指定目录加载模块。

结构示例：
```
publish/lerobot_collector/
├── xarm_deploy_direct.py
└── lib/
    └── xarm_can.cpython-310-aarch64-linux-gnu.so
```

运行前只需设置 `PYTHONPATH`：
```bash
export PYTHONPATH=/path/to/publish/lerobot_collector/lib:$PYTHONPATH
python3 xarm_deploy_direct.py --policy-path ...
```
或者临时指定：
```bash
PYTHONPATH=./lib python3 xarm_deploy_direct.py ...
```

该方式的好处是：
- 核心 C++ 源码不被暴露，仅提供二进制。
- 接收方无需单独安装，解压即用。

## 5. 如何使用 xarm_can 中的函数
假设 `.so` 已正确放置，使用方式与普通 Python 模块完全一致。

基本示例（来自 `xarm_deploy_direct.py` 内部逻辑）：
```python
import xarm_can as oa

# 初始化机械臂，选择 CAN 接口和模式（True 表示 CAN-FD）
arm = oa.XArm("can1", True)

# 初始化 7 个关节电机
arm.init_arm_motors(
    motor_ids=[1, 2, 3, 4, 5, 6, 7],
    home_positions=[...],
    ...
)

# 初始化夹爪电机
arm.init_gripper_motor(...)

# 发送 MIT 控制指令
arm.send_mit_command(...)
```

关键点：
- 接口名称与参数格式由模块设计者定义，使用时参照项目文档或运行 `help(xarm_can.XArm)` 查看。
- 调用者无需了解底层 CAN 协议细节，只需按约定传入数据即可。

## 6. 常见问题排查

| 问题 | 原因 | 解决方法 |
|------|------|----------|
| `ModuleNotFoundError: No module named 'xarm_can'` | `.so` 不在 Python 搜索路径 | 设置 `PYTHONPATH` 或手动复制到 `site-packages` |
| `ImportError: ... undefined symbol` | `.so` 编译依赖的库版本不匹配 | 确认 Python 版本（cp310）和系统库环境一致 |
| CAN 初始化失败 | CAN 接口未启动或权限不足 | 执行 `sudo ip link set can1 up type can bitrate 1000000` 等配置 |

## 7. 总结
- `xarm_can` 是 C++ 实现的 Python 扩展，用于高性能硬件控制。
- 通过标准扩展机制，Python 可无缝调用其功能。
- 安装方式灵活：可 `pip install` 全局化，也可随项目 `lib/` 目录携带，通过 `PYTHONPATH` 指定。
- 发布时打包 `.so` 二进制，既保护了核心源码，又简化了部署流程。

此文档应与 `lerobot_collector 模块使用说明` 配合阅读，以便全面理解数据采集、策略部署的运行环境。