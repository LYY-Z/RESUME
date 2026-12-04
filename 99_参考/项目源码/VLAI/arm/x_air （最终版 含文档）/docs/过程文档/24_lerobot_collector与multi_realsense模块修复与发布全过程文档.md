# lerobot_collector 与 multi_realsense 模块修复与发布全过程文档

## 1. 概述

本文档记录了 lerobot_collector 模块和 multi_realsense 模块从测试验证到发布 publish 目录的全部过程，包括：

- 第一阶段：初步测试，发现 xarm_ros2_record.py 存在 lerobot API 兼容性错误，进行修复，同时完成发布脚本设计（增加了启动脚本，后经用户要求删除）。
- 第二阶段：用户要求不要添加额外脚本，直接运行 py 文件，重新验证 src 和 publish 下所有 py 文件可正常运行，最终清理多余文件并修正发布逻辑。

---

## 2. 阶段一：初步测试与发现问题

### 2.1 测试环境确认

**测试时间：** 2026-04-28

**测试内容：** 验证 multi_realsense 和 lerobot_collector 是否可以正常运行。

#### 2.1.1 确认系统依赖

```bash
# 确认 RealSense ROS2 包已安装
source /opt/ros/humble/setup.bash && ros2 pkg list | grep -i realsense
# 结果：
# realsense2_camera
# realsense2_camera_msgs

dpkg -l | grep -i realsense
# 结果（已安装）：
# ros-humble-librealsense2 2.57.7-1jammy ...
# ros-humble-realsense2-camera 4.57.7-4jammy ...
# ros-humble-realsense2-camera-msgs 4.57.7-4jammy ...

# 确认 xarm_can Python 扩展可用
python3 -c "import xarm_can; print('xarm_can imported ok')"
# 结果：xarm_can imported ok

# 确认 lerobot 可用
python3 -c "import lerobot; print(lerobot.__version__)"
# 结果：0.4.4

# 确认 rclpy 可用
python3 -c "import rclpy; print('rclpy ok')"
# 结果：rclpy ok
```

#### 2.1.2 测试 multi_realsense

```bash
# 确认 multi_realsense 已编译
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && source /opt/ros/humble/setup.bash && source install/setup.bash
ros2 pkg list | grep multi_realsense
# 结果：multi_realsense  ← 已编译

# 测试 single_camera.launch.py 可加载
ros2 launch multi_realsense single_camera.launch.py --show-args
# 结果：正常输出 camera_name, serial_no, color_width, color_height, fps 等参数

# 测试 multi_cameras.launch.py 可加载
ros2 launch multi_realsense multi_cameras.launch.py --show-args
# 结果：正常输出 auto_detect, serial_chest, serial_left, serial_right 等参数
```

**结论：multi_realsense 模块完全正常，无需任何修改。**

#### 2.1.3 测试 lerobot_collector - 发现错误

```bash
# 测试 xarm_deploy_direct.py
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/lerobot_collector
python3 xarm_deploy_direct.py --help
# 结果：正常显示帮助信息

# 测试 xarm_ros2_record.py
python3 xarm_ros2_record.py --help
# 结果：报错！
# Traceback (most recent call last):
#   File ".../xarm_ros2_record.py", line 57, in <module>
#     from lerobot.constants import ACTION
# ModuleNotFoundError: No module named 'lerobot.constants'
```

### 2.2 问题分析：lerobot API 版本不兼容

**根因定位：**

```bash
# 查看 lerobot 版本
python3 -c "import lerobot; print(lerobot.__version__)"
# 结果：0.4.4

# 查找 ACTION 常量的正确路径
grep -n "ACTION" /home/nvidia/.local/lib/python3.10/site-packages/lerobot/datasets/utils.py
# 结果：
# 47:from lerobot.utils.constants import ACTION, OBS_ENV_STATE, OBS_STR

grep -n "ACTION" /home/nvidia/.local/lib/python3.10/site-packages/lerobot/utils/constants.py
# 结果：
# 33:ACTION = "action"
```

**问题结论：**

`xarm_ros2_record.py` 使用的是旧版 lerobot API：
```python
from lerobot.constants import ACTION  # ❌ 旧路径，v0.4.4 不存在
```

在 lerobot v0.4.4 中，`ACTION` 常量已移至 `lerobot.utils.constants`：
```python
from lerobot.utils.constants import ACTION  # ✅ v0.4.4 正确路径
```

### 2.3 修复操作

**修改文件：** `src/lerobot_collector/xarm_ros2_record.py`

```python
# 修改前（第 57 行）
from lerobot.constants import ACTION

# 修改后
from lerobot.utils.constants import ACTION
```

**验证修复：**

```bash
python3 xarm_ros2_record.py --help
# 结果：正常显示帮助信息，无报错
```

### 2.4 阶段一发布设计（后被纠正）

阶段一在 `lerobot_collector` 目录下创建了三个 shell 启动脚本：
- `run_deploy.sh` — 启动 xarm_deploy_direct.py
- `run_record.sh` — 启动 xarm_ros2_record.py
- `run_visualize.sh` — 启动 visualize_episode.py

这些脚本后来被用户要求删除。

---

## 3. 阶段二：删除脚本，验证 py 文件直接可运行

### 3.1 用户需求

用户要求：**不要在 lerobot_collector 中加脚本，直接运行 py 文件**，并验证在 src 下和 publish 下都可以直接运行。

### 3.2 清理操作

```bash
# 删除 src 下添加的脚本
rm -f /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/lerobot_collector/run_deploy.sh
rm -f /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/lerobot_collector/run_record.sh
rm -f /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/lerobot_collector/run_visualize.sh
```

### 3.3 修改 build_publish_all.sh

**修改前（发布时复制脚本和py文件）：**
```bash
for f in xarm_deploy_direct.py xarm_ros2_record.py visualize_episode.py \
          run_deploy.sh run_record.sh run_visualize.sh; do
  ...
done
chmod +x "$LEROBOT_DST"/*.sh 2>/dev/null || true
```

**修改后（仅复制 py 文件）：**
```bash
# 仅复制 Python 脚本（直接 python3 <脚本> 运行）
for f in xarm_deploy_direct.py xarm_ros2_record.py visualize_episode.py; do
  ...
done
chmod +x "$LEROBOT_DST"/*.py 2>/dev/null || true
```

### 3.4 重新发布

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/src
bash build_publish_all.sh --skip-sdk-build --skip-ros2-build
# 输出：
# [5/5] Publishing lerobot_collector...
# [OK] lerobot_collector: bundled xarm_can.cpython-310-aarch64-linux-gnu.so
# [OK] lerobot_collector published to .../publish/lerobot_collector
```

### 3.5 最终验证

**验证 src 下 py 文件：**

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/lerobot_collector
python3 xarm_deploy_direct.py --help
# 结果：正常输出帮助 ✅

python3 xarm_ros2_record.py --help
# 结果：正常输出帮助 ✅

python3 visualize_episode.py --help
# 结果：正常输出帮助 ✅
```

**验证 publish 下 py 文件：**

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/lerobot_collector
python3 xarm_deploy_direct.py --help   # ✅ 正常
python3 xarm_ros2_record.py --help     # ✅ 正常
python3 visualize_episode.py --help    # ✅ 正常

# 验证实际运行（用真实参数）
python3 xarm_ros2_record.py --repo-id test/test2 --root /tmp/lerobot_test
# 结果：
# [INFO] 🎯 Arm side: right_arm (prefix: right)
# [INFO] ✅ Created LeRobot dataset: test/test2
# [INFO] 📡 Subscribing to: /cam_chest/... /xarm_right_leader/... /xarm_right_follower/...
# [INFO] 📁 Dataset path: /tmp/lerobot_test
# [INFO] ⌨️  Controls: 'r'-Start/Stop 'h'-Home 'n'-Save 'q'-Quit
# 节点正常启动，等待ROS2话题 ✅
```

**验证 publish 目录结构：**

```bash
ls /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/lerobot_collector/
# 结果：
# lib/  visualize_episode.py  xarm_deploy_direct.py  xarm_ros2_record.py

ls /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/lerobot_collector/lib/
# 结果：
# xarm_can.cpython-310-aarch64-linux-gnu.so  （266KB，自包含，无外部xarm依赖）

ls /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/
# 结果：
# multi_realsense  xarm_description  xarm_ros2  xarm_teleop
```

---

## 4. 关键修改清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `src/lerobot_collector/xarm_ros2_record.py` | 修改第57行 | `from lerobot.constants import ACTION` → `from lerobot.utils.constants import ACTION` |
| `src/lerobot_collector/run_deploy.sh` | 删除 | 阶段一添加，阶段二删除 |
| `src/lerobot_collector/run_record.sh` | 删除 | 阶段一添加，阶段二删除 |
| `src/lerobot_collector/run_visualize.sh` | 删除 | 阶段一添加，阶段二删除 |
| `src/build_publish_all.sh` | 修改发布逻辑 | 1) modules_to_copy 增加 multi_realsense；2) 新增 lerobot_collector 发布块（仅py文件）；3) 删除脚本复制和chmod逻辑 |

---

## 5. 问题根因总结

| 问题 | 根因 | 解决方案 |
|------|------|------|
| `xarm_ros2_record.py` 启动失败 | lerobot v0.4.4 中 `ACTION` 常量已从 `lerobot.constants` 移至 `lerobot.utils.constants` | 修改导入路径 |
| `xarm_ros2_record.py` 提示 `FileExistsError` | `--root` 默认值为 `~/lerobot_datasets`，该目录已存在时报错 | 运行时指定新路径（`--root /tmp/...`），或删除旧目录，这是正常的使用限制而非bug |
| publish 下 py 文件无法找到 xarm_can | 系统安装的 xarm_can.so 在 site-packages，直接可找到；但为保证发布环境可移植，额外将 .so 打包到 `lib/` 目录 | 发布时 bundled 打包 xarm_can.so |
