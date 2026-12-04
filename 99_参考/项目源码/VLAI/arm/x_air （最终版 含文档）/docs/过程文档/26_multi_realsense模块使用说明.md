# multi_realsense 模块使用说明

> **适用对象**：需要使用多路 RealSense 相机采集图像数据的开发者

---

## 目录

1. [模块功能概述](#1-模块功能概述)
2. [模块架构](#2-模块架构)
3. [前置依赖](#3-前置依赖)
4. [如何运行](#4-如何运行)
5. [常见问题排查](#5-常见问题排查)

---

## 1. 模块功能概述

`multi_realsense` 是 x_air 项目中负责**多路 Intel RealSense 相机**管理的 ROS2 功能包。它能够同时启动最多 3 个 RealSense 相机节点，将图像数据发布为标准 ROS2 话题，供 `lerobot_collector` 的数据采集脚本订阅使用。

**支持的相机配置：**

| 角色 | 相机名称 | 分辨率 | 型号 | 典型话题 |
|------|----------|--------|------|---------|
| 胸部全局相机 | `cam_chest` | 640×480 @ 30fps | D435 | `/cam_chest/cam_chest/color/image_raw` |
| 左手腕相机 | `cam_wrist_left` | 848×480 @ 30fps | D405 | `/cam_wrist_left/cam_wrist_left/color/image_rect_raw` |
| 右手腕相机 | `cam_wrist_right` | 848×480 @ 30fps | D405 | `/cam_wrist_right/cam_wrist_right/color/image_rect_raw` |

---

## 2. 模块架构

```
multi_realsense/
├── CMakeLists.txt                   # 编译配置
├── package.xml                      # ROS2 包声明（依赖 realsense2_camera）
├── config/
│   └── cam_chest.yaml               # 胸部相机参数配置示例
├── launch/
│   ├── multi_cameras.launch.py      # 多相机启动文件（最多3个）
│   └── single_camera.launch.py      # 单相机启动文件（测试用）
└── scripts/
    └── check_cameras.py             # 检测连接的 RealSense 相机
```

### 2.1 multi_cameras.launch.py 设计

- 支持**手动指定序列号**或**自动检测**两种模式
- 对每个指定了序列号的相机，动态生成 `realsense2_camera_node` 节点
- 未指定序列号的相机直接跳过（即可只启动1~3个相机的任意组合）
- 相机节点设置了 `respawn=True`，相机断连时自动重启
- 仅开启彩色（RGB）图像流，关闭深度、红外、IMU，降低带宽占用

### 2.2 话题结构

每个相机在独立的 ROS2 namespace 下发布，以胸部相机为例：

```
/cam_chest/
  └── cam_chest/
        ├── color/image_raw          # RGB 图像（主要使用）
        ├── color/camera_info        # 相机内参
        └── tf_static                # 相机坐标系变换
```

---

## 3. 前置依赖

### 3.1 安装依赖

```bash
# 安装 RealSense ROS2 驱动（包含 SDK）
sudo apt install ros-humble-realsense2-camera
sudo apt install ros-humble-librealsense2
```

验证安装：

```bash
# 枚举已连接的相机
rs-enumerate-devices -s
```

### 3.2 编译 multi_realsense 包

multi_realsense 是一个 ROS2 包，需要在工作空间中编译：

**在 x_air/src 工作空间编译（推荐）：**

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air
source /opt/ros/humble/setup.bash
colcon build --packages-select multi_realsense
source install/setup.bash
```

**或通过 build_publish_all.sh 统一编译：**

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/src
bash build_publish_all.sh  # 会编译 multi_realsense 等所有 ROS2 包
```

**在 publish/modules 工作空间编译：**

如果在 publish 环境下首次使用，需要先编译：

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules
source /opt/ros/humble/setup.bash
colcon build --packages-select multi_realsense
source install/setup.bash
```

---

## 4. 如何运行

### 4.1 Step 1：检查已连接的相机

在启动之前，先确认相机连接和序列号：

```bash
# 方法1：使用 check_cameras.py（需要先编译和 source）
source /opt/ros/humble/setup.bash
source /home/nvidia/lyy_ws/catkin_ws/src/x_air/install/setup.bash
ros2 run multi_realsense check_cameras.py

# 方法2：直接用 RealSense 工具
rs-enumerate-devices -s
```

输出示例：
```
检测到 3 个相机:
  序列号: 123456789  型号: Intel RealSense D435
  序列号: 987654321  型号: Intel RealSense D405
  序列号: 111222333  型号: Intel RealSense D405
```

### 4.2 Step 2：加载 ROS2 环境

```bash
source /opt/ros/humble/setup.bash
# 从 x_air 工作空间加载
source /home/nvidia/lyy_ws/catkin_ws/src/x_air/install/setup.bash
# 或从 publish/modules 工作空间加载
source /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/install/setup.bash
```

### 4.3 启动多相机（手动指定序列号）

```bash
ros2 launch multi_realsense multi_cameras.launch.py \
    serial_chest:=123456789 \
    serial_left:=987654321 \
    serial_right:=111222333
```

只有胸部相机时（只启动1个）：

```bash
ros2 launch multi_realsense multi_cameras.launch.py \
    serial_chest:=123456789
```

### 4.4 启动多相机（自动检测序列号）

```bash
ros2 launch multi_realsense multi_cameras.launch.py \
    auto_detect:=true
```

> **注意：** 自动检测模式会按系统枚举顺序分配给 chest、left、right，顺序可能不固定，推荐在确认序列号后用手动模式。

### 4.5 启动单相机（测试用）

```bash
ros2 launch multi_realsense single_camera.launch.py \
    camera_name:=test_cam \
    serial_no:=123456789
```

**单相机 Launch 参数：**

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `camera_name` | `camera` | 相机名称（用于 namespace 和话题） |
| `serial_no` | `''` | 相机序列号 |
| `color_width` | `640` | RGB 图像宽度 |
| `color_height` | `480` | RGB 图像高度 |
| `fps` | `30` | 帧率 |

**多相机 Launch 参数：**

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `auto_detect` | `false` | 是否自动检测序列号 |
| `serial_chest` | `''` | 胸部相机序列号 |
| `serial_left` | `''` | 左手腕相机序列号 |
| `serial_right` | `''` | 右手腕相机序列号 |

### 4.6 验证相机话题

启动后，验证话题是否正常发布：

```bash
# 查看所有话题
ros2 topic list | grep cam

# 检查胸部相机图像频率
ros2 topic hz /cam_chest/cam_chest/color/image_raw

# 查看手腕相机
ros2 topic hz /cam_wrist_left/cam_wrist_left/color/image_rect_raw
```

**期望看到的话题：**
```
/cam_chest/cam_chest/color/image_raw
/cam_chest/cam_chest/color/camera_info
/cam_wrist_left/cam_wrist_left/color/image_rect_raw
/cam_wrist_right/cam_wrist_right/color/image_rect_raw
```

---

## 5. 常见问题排查

### 5.1 相机启动失败：`Device not found`

**原因：** 序列号填写错误，或相机未被操作系统识别。

**解决：**
```bash
# 重新枚举相机
rs-enumerate-devices -s

# 检查 USB 连接
lsusb | grep RealSense

# 重新插拔 USB 并等待 5 秒
```

### 5.2 话题发布但频率很低

**原因：** USB 带宽不足（多相机共用同一 USB Hub）。

**解决：**
- 将每个相机连接到独立的 USB 3.x 端口
- 适当降低分辨率或帧率（编辑 launch 文件中的 `color_width/height/fps` 参数）

### 5.3 图像显示撕裂或延迟

**原因：** CPU/GPU 负载过高，或 USB 传输出现丢帧。

**解决：**
```bash
# 监控图像频率
ros2 topic hz /cam_chest/cam_chest/color/image_raw

# 如果远低于 30Hz，考虑降低 fps 参数
ros2 launch multi_realsense multi_cameras.launch.py \
    serial_chest:=123456789 \
    fps:=15
```

### 5.4 `Cannot open realsense device` 权限错误

**解决：**
```bash
# 添加 udev 规则（只需执行一次）
sudo cp /etc/udev/rules.d/99-realsense-libusb.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger

# 然后重新拔插相机
```

### 5.5 colcon 编译提示"找不到 realsense2_camera"

**解决：**
```bash
sudo apt install ros-humble-realsense2-camera ros-humble-librealsense2
```

验证安装：
```bash
ros2 pkg list | grep realsense
# 应看到：realsense2_camera
```
