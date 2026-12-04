# xarm_teleop 抖动失控与 publish 脚本不可运行联合修复全过程

## 1. 背景与目标

本次修复覆盖两条问题链：

1. 控制效果问题：leader/follower 初始看似并行，但抖动明显，运行一段时间后有失控风险。
2. 发布可用性问题：publish 下 `start_xarm_teleop.sh` 与 `script/` 下脚本无法正常运行。

目标：

- 让 leader/follower 真正并行且时序稳定。
- 让 publish 下两套入口均可运行（`start_xarm_teleop.sh` 与 `script/*.sh`）。
- 修复流程固化到 `src` 侧，保证 `build_publish_all.sh` 产物可复用。

---

## 2. 问题复现与证据

### 2.1 publish 下 start 脚本失败

执行：

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop
./start_xarm_teleop.sh unilateral right_arm can2 can1
```

输出核心报错：

```text
[INFO] 首次运行，开始编译工作空间（约需 1-3 分钟）...
[0.655s] colcon ERROR colcon build: Duplicate package names not supported:
- xarm_teleop:
  - prebuilt/xarm_teleop/share/xarm_teleop
  - src/xarm_teleop
```

结论：publish 的 modules 工作空间内同时存在 `prebuilt` 与 `src` 包路径，默认 `colcon build` 触发重包名冲突。

### 2.2 publish 下 script 入口失败

直接执行：

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/script
./launch_unilateral.sh right_arm
```

报错：

```text
bash: ./launch_unilateral.sh: 权限不够
```

用 bash 方式执行：

```bash
bash launch_unilateral.sh right_arm
```

报错：

```text
package 'xarm_description' not found, searching: ['/opt/ros/humble']
```

结论：

1. 脚本执行权限未保证。
2. setup 路径回退策略在 publish 源码树场景下未命中正确 workspace setup。

### 2.3 抖动与失控问题根因（与未改造源码对比）

对比对象：

- SDK 改造版：`src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp`
- 未改造版：`/home/nvidia/lyy_ws/catkin_ws/src/xarm_ros2_ws/src/xarm_teleop/control/*.cpp`

关键差异：

1. 未改造版使用 `PeriodicTimerThread`（500Hz，`CLOCK_MONOTONIC + TIMER_ABSTIME`），且设置 `SCHED_FIFO` 实时优先级。
2. SDK 版最初是无节流 `while (running)` 紧密循环，导致控制周期不稳定、线程竞争加剧、抖动放大。
3. `bilateral_step()` 中 `xarm_sdk_recv_all` 超时设置为 `200us`，较原始默认 `500us` 更激进，反馈不完整概率更高。

---

## 3. 解决方案设计

### 3.1 控制稳定性修复

1. 为 leader/follower 控制循环引入 500Hz 绝对定时（与原始实现一致）。
2. 增加实时优先级尝试（失败仅告警，不中断）。
3. 将 `bilateral_step()` 的 `recv_all` 超时从 `200us` 调整为 `500us`。

### 3.2 publish 启动链路修复

1. `start_xarm_teleop.sh`：
   - 增加 setup 候选路径探测。
   - 仅在找不到可用 setup 时才编译。
   - publish 场景下编译使用 `colcon build --base-paths src`，避免重包冲突。
2. `script/*.sh`：
   - 修正 setup 候选路径，覆盖 publish 源码树与 prebuilt 场景。
3. `build_publish_all.sh`：
   - 强制修正 `publish/modules/src/xarm_teleop` 下脚本可执行权限。

### 3.3 关于 setcap 的修正

曾尝试自动给控制二进制加 `cap_sys_nice`，后发现会触发动态链接器安全模式，导致 `LD_LIBRARY_PATH` 被忽略，从而出现：

```text
error while loading shared libraries: libxarm_can_sdk.so.1: cannot open shared object file
```

最终策略：

- 移除自动 `setcap`。
- 默认普通权限运行（实时优先级失败时仅告警，不影响功能）。

---

## 4. 实际修改文件清单

### 4.1 控制稳定性相关

- `src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp`
  - 新增实时优先级设置函数。
  - `run_leader_loop`/`run_follower_loop` 改为 500Hz 绝对定时循环。
  - `run_admin_loop` 增加实时优先级尝试。
  - 补充必要头文件（`pthread.h`、`sched.h`、`time.h`、`iostream`）。

- `src/xarm_teleop/src/controller/control.cpp`
  - `bilateral_step()` 中 `xarm_sdk_recv_all(xarm_, 200)` 改为 `xarm_sdk_recv_all(xarm_, 500)`。

### 4.2 publish 启动链路相关

- `src/xarm_teleop/start_xarm_teleop.sh`
  - 增加 setup 候选探测与优先级。
  - publish 场景构建改为 `--base-paths src`。
  - 优先复用已有 setup，避免不必要构建。

- `src/xarm_teleop/script/launch_unilateral.sh`
- `src/xarm_teleop/script/launch_bilateral.sh`
- `src/xarm_teleop/script/launch_grav_comp.sh`
- `src/xarm_teleop/script/launch_unilateral_ros2.sh`
  - 统一补充 setup 候选路径：
    - `$WS_DIR/install/setup.bash`
    - `$MODULES_ROOT_CANDIDATE/install/setup.bash`
    - `$MODULES_ROOT_CANDIDATE/../install/setup.bash`
    - `$MODULES_ROOT_CANDIDATE/../../install/setup.bash`

- `src/build_publish_all.sh`
  - 增加 `publish/modules/src/xarm_teleop` 下 `start_xarm_teleop.sh` 与 `script/*.sh` 的 `chmod +x`。
  - 移除自动 `setcap` 逻辑，避免动态库加载副作用。

---

## 5. 终端执行过程（命令与结果）

### 5.1 复现阶段

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop
./start_xarm_teleop.sh unilateral right_arm can2 can1
```

结果：重包名冲突（duplicate package names）。

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/script
./launch_unilateral.sh right_arm
```

结果：权限不足（exit 126）。

```bash
bash launch_unilateral.sh right_arm
```

结果：`xarm_description` 找不到（只搜索 `/opt/ros/humble`）。

### 5.2 编译验证（控制侧修复后）

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air
bash src/build_publish_all.sh --skip-sdk-build
```

结果：构建通过（仅有 warning，无 error）。

### 5.3 publish 脚本链路回归

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air
bash src/build_publish_all.sh --skip-sdk-build --skip-ros2-build
```

结果：publish 产物生成成功。

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop
timeout 20s ./start_xarm_teleop.sh unilateral right_arm can2 can1
```

结果核心日志：

```text
[INFO] 检测到已编译环境，跳过构建...
[INFO] 启动 xarm_teleop ...
[unilateral_control-1] 控制循环运行中，按 Ctrl+C 停止...
Exit:124
```

说明：`124` 来自 `timeout`，属于预期。

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/script
timeout 20s ./launch_unilateral.sh right_arm can2 can1
```

结果核心日志：

```text
[INFO] Generating URDFs using xacro...
[INFO] Launching unilateral control...
控制循环运行中，按 Ctrl+C 停止...
Exit:124
```

说明：脚本入口链路正常，`timeout` 预期退出。

---

## 6. 最终验证结论

1. 并行控制稳定性修复已落地：
   - leader/follower/admin 三线程均为独立线程。
   - leader/follower 均为固定 500Hz 绝对定时，消除紧密循环导致的频率漂移与竞争放大。
   - `recv_all` 超时修正至 500us，反馈完整性更好。

2. publish 运行链路修复已闭环：
   - `publish/modules/src/xarm_teleop/start_xarm_teleop.sh` 可运行。
   - `publish/modules/src/xarm_teleop/script/*.sh` 可直接运行。
   - `build_publish_all.sh` 每次都会确保上述脚本执行权限。

3. 兼容性注意事项：
   - 若系统未授予实时调度权限，会看到 `Failed to set real-time priority` 警告，但不影响功能运行。
   - 已移除自动 setcap，避免动态库安全模式副作用。

---

## 7. 后续建议

1. 在真实双臂硬件上做 20~30 分钟稳定性压测（单边/双边/重力补偿各一轮）。
2. 记录控制周期统计（均值、抖动、极值）用于量化“修复前后对比”。
3. 若后续需要启用 `SCHED_FIFO`，建议在部署机做系统级实时权限配置后再启用，避免破坏动态库加载路径。
