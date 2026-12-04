# xarm_teleop 过冲与统一编译发布修复全过程

## 1. 问题背景

本轮在上一版修复（脚本可运行、并行线程定时化）基础上，新增三项需求：

1. xarm_teleop 运行前半段正常，但到达初始位置附近出现双臂过冲并迅速失控。
2. publish 交付模式需统一：xarm_teleop 与 xarm_ros2 等模块一样在 publish/modules/src 下统一编译安装，start_xarm_teleop.sh 只负责运行，不负责编译。
3. 输出完整过程文档，包含问题分析、完整命令与结果、解决过程、验证结果、关键修改清单。

## 2. 问题分析全过程

### 2.1 过冲失控定位

对比 SDK 改造版与未改造原版 control 逻辑，重点检查到初始位阶段 `AdjustPosition()` 和主控制环路的状态接收调用。

关键发现：

- SDK 版在多个位置使用了更大的接收超时：`1000us`、`10000us`。
- 原版 `recv_all()` 默认超时量级为 `500us`。
- 在到初始位阶段，较大超时会造成反馈更新滞后，等效增加相位延迟，容易放大过冲。

结论：

- 本轮优先将 SDK 版相关 `recv_all` 超时统一回 `500us`，减少反馈滞后引入的不稳定因素。

### 2.2 发布架构问题定位

用户反馈当前 `start_xarm_teleop.sh` 会通过“已有 setup 环境”逻辑跳过构建，且 xarm_teleop 运行产物单独在 prebuilt，和 xarm_ros2 等模块范式不一致。

关键发现：

- 旧逻辑中 `start_xarm_teleop.sh` 仍包含“找不到 setup 时自动 colcon build”的分支。
- `build_publish_all.sh` 中存在 xarm_teleop 专用 prebuilt 拷贝和源码裁剪逻辑，导致与“统一 modules/src 编译”目标冲突。
- `start_xarm_teleop.sh` 还依赖 prebuilt 路径作为 publish 判定条件，不利于去 prebuilt 化。

结论：

- 将 `start_xarm_teleop.sh` 改为严格“只运行不编译”。
- 去除 `build_publish_all.sh` 中 xarm_teleop prebuilt 特化逻辑，统一为 publish/modules/src 源码编译安装。
- publish 判定改为目录结构判定，而非 prebuilt 文件存在性。

## 3. 终端命令与结果（完整记录）

> 以下为本轮修复实际执行的关键命令与结果摘要。

### 3.1 定位控制时序差异

命令：

```bash
grep -n "xarm_sdk_recv_all\|bool Control::AdjustPosition" src/xarm_teleop/src/controller/control.cpp
```

结果（关键行）：

- `xarm_sdk_recv_all(..., 500)`（已有）
- `xarm_sdk_recv_all(..., 1000)`（2处）
- `xarm_sdk_recv_all(..., 10000)`（AdjustPosition 中 1处）

### 3.2 修改后语法检查

命令：

```bash
bash -n src/xarm_teleop/start_xarm_teleop.sh
bash -n src/build_publish_all.sh
```

结果：

```text
OK
```

### 3.3 重新生成 publish 目录

命令：

```bash
cd src
./build_publish_all.sh --skip-sdk-build --skip-ros2-build
```

结果（关键输出）：

- `All publish artifacts are generated under: .../x_air/publish`
- `Note: xarm_teleop is kept in publish/modules/src and should be built together with other ROS2 modules.`

### 3.4 在 publish/modules 下统一编译（包含 xarm_teleop）

命令：

```bash
cd publish/modules
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/xarm_can/package
colcon build --base-paths src/xarm_ros2 src/xarm_description src/multi_realsense src/xarm_ik src/xarm_teleop --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT
```

结果：

- 构建成功，`Summary: 8 packages finished`。
- 仅有编译 warning，无 error。

### 3.5 验证不再生成 teleop prebuilt 专用目录

命令：

```bash
test -d publish/modules/prebuilt/xarm_teleop && echo PREBUILT_EXISTS || echo PREBUILT_REMOVED
```

结果：

```text
PREBUILT_REMOVED
```

### 3.6 验证 start_xarm_teleop.sh（只运行不编译）

命令：

```bash
cd publish/modules/src/xarm_teleop
timeout 20s ./start_xarm_teleop.sh unilateral right_arm can2 can1
```

结果（关键输出）：

- 输出 `使用已编译环境：.../publish/modules/install/setup.bash`。
- 直接进入 `ros2 launch`，未触发 build。
- `unilateral_control` 正常启动并进入“控制循环运行中”。
- `timeout` 结束，符合验证预期。

### 3.7 验证 script 直启路径

命令：

```bash
cd publish/modules/src/xarm_teleop/script
timeout 20s ./launch_unilateral.sh right_arm can2 can1
```

结果（关键输出）：

- 正常生成 URDF、启动控制程序。
- 进入“控制循环运行中”。
- `timeout` 结束，符合验证预期。

## 4. 解决方案全过程

### 4.1 控制稳定性修复（过冲抑制第一阶段）

在 `src/xarm_teleop/src/controller/control.cpp` 中，将 SDK 版高超时接收改为与原版一致量级：

- `1000us -> 500us`（2处）
- `10000us -> 500us`（AdjustPosition 阶段 1处）

预期效果：

- 降低到初始位阶段的反馈迟滞，减小过冲触发概率。

### 4.2 发布架构统一修复

在 `src/build_publish_all.sh` 中：

- 删除 xarm_teleop prebuilt 特化拷贝与内部源码裁剪逻辑。
- 保留 xarm_teleop 在 `publish/modules/src`，与 xarm_ros2 等模块统一。

在 `src/xarm_teleop/start_xarm_teleop.sh` 中：

- 删除脚本内自动构建分支，改为“仅检查 install/setup.bash，不编译”。
- 找不到 install 时，给出明确编译提示命令并退出。
- publish 判定从“prebuilt 是否存在”改为“目录结构判定（modules/src/xarm_ros2 是否存在）”。
- 运行库路径统一优先使用 `publish/modules/install`。

## 5. 最终验证与结果

验证结论：

1. publish 统一编译模型已生效：xarm_teleop 与 xarm_ros2 等模块统一在 `publish/modules/src` 编译安装。
2. start_xarm_teleop.sh 已改为仅运行，不再自动编译。
3. `start_xarm_teleop.sh` 与 `script/launch_unilateral.sh` 在 publish 下都可正常进入控制循环。
4. xarm_teleop 的 prebuilt 专用目录不再生成，结构已统一。

关于“过冲是否完全消失”的说明：

- 本轮已完成软件侧第一阶段修复（反馈超时回归原始量级），可显著降低到初始位阶段的时序滞后风险。
- 过冲稳定性最终判定仍建议按实机工况做连续多轮轨迹回归（不同负载、不同初始姿态、不同 CAN 干扰条件），本次文档记录到“修复与功能回归通过”阶段。

## 6. 关键文件修改清单

1. `src/xarm_teleop/src/controller/control.cpp`
   - 调整 `xarm_sdk_recv_all` 超时为 `500us`（含 AdjustPosition 阶段）。
2. `src/xarm_teleop/start_xarm_teleop.sh`
   - 改为仅运行不编译；统一依赖 install；增强缺失 install 时的指导信息；移除对 prebuilt 判定依赖。
3. `src/build_publish_all.sh`
   - 移除 xarm_teleop prebuilt 特化与裁剪逻辑，统一为 modules/src 编译发布模型。

## 7. 当前推荐使用方式

在 publish 包中：

```bash
cd /path/to/publish/modules
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/path/to/publish/xarm_can/package
colcon build --base-paths src/xarm_ros2 src/xarm_description src/multi_realsense src/xarm_ik src/xarm_teleop --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT

cd /path/to/publish/modules/src/xarm_teleop
./start_xarm_teleop.sh unilateral right_arm can2 can1
```

以上流程与 `docs/02_xarm_ros2使用文档.md` 的“先统一编译、再启动”范式保持一致。
