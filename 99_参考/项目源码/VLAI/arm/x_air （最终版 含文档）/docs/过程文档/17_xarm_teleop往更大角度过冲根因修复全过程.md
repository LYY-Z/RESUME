# xarm_teleop 往更大角度过冲根因修复全过程

## 1. 问题描述

### 1.1 现象

在 xarm_teleop 运行过程中，前半段遥操作正常，但在手臂接近零点位置时，两支手臂（Leader 和 Follower）均出现**向更大角度快速运动**的异常现象，而非预期的平稳回零。

> 注意：此问题与上一轮修复的"往零度过冲"是两个不同问题。"往更大角度运动"是上一轮引入了 20ms 延迟修复之后新产生的问题。

### 1.2 复现条件

- 运行模式：unilateral / bilateral
- 触发时机：进入 AdjustPosition（回零）流程后，admin 线程第一次执行 sync_references
- 受影响关节：以 joint3（初始位置非零，约 0.628 rad）最为明显

---

## 2. 问题分析过程

### 2.1 上一轮修复回顾

**背景**：上一轮修复了"往零度过冲"问题，根因是 `AdjustPosition()` 末尾没有调用 `set_all_responses()`，导致 sync_references 首次运行时读到全零的 responses，follower.reference = 0，从而产生过冲。

**上一轮修复方案**：
1. 在 `AdjustPosition()` 末尾添加 `set_all_responses(joint_arm_final)` 和 `set_all_responses(joint_hand_final)`
2. 同时添加了 20ms 延迟，让 leader/follower 线程先运行，防止 admin 线程过早读到空值

**上一轮修复代码片段（`xarm_teleop_sdk_impl.cpp`）**：
```cpp
inline void start_dual_arm_threads(TeleopSession *sess) {
    sess->running.store(true);
    sess->leader_worker = std::thread([sess]() { run_leader_loop(sess); });
    sess->follower_worker = std::thread([sess]() { run_follower_loop(sess); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));  // ← 上一轮加入的延迟
    sess->admin_worker = std::thread([sess]() { run_admin_loop(sess); });
}
```

### 2.2 本轮根因分析

**关键观察**：20ms 延迟期间，leader 臂处于**纯力矩控制模式**（由 `run_leader_loop` 立即进入），重力补偿实现存在误差，导致 leader 在这 20ms 内产生**自由漂移**。

**问题推导链**：

```
run_leader_loop 启动
      ↓
leader 进入 MIT 力矩模式（使用重力补偿力矩）
      ↓
重力补偿计算有微小误差 → leader 开始漂移
      ↓
20ms 后 run_admin_loop 启动
      ↓
admin 第一次执行 sync_references:
  follower.reference = leader.response（此时已漂移，例如 joint3 ≈ 0.7 → 0.75 rad）
      ↓
follower 以漂移后的更大角度为目标追随
      ↓
现象：两支手臂均往更大角度快速运动
```

**为何 `set_all_responses` 不足以解决**：
- `set_all_responses` 在 `AdjustPosition()` 末尾设置的是 `INITIAL_POSITION`（`joint3 ≈ 0.628`）
- 但 leader 线程启动后，会在 `run_leader_loop` 中周期性地以实时电机反馈**覆盖** responses
- 20ms 后，leader.responses 中已是漂移后的真实电机位置，而非 INITIAL_POSITION

**关键代码路径（`control.cpp` 中的 `sync_references`）**：
```cpp
// admin 线程每次调用：
void sync_references(TeleopSession* sess) {
    // 将 leader 当前 response 设为 follower 的 reference
    for (int i = 0; i < DOF; i++) {
        sess->follower_state->arm_state().set_reference(i, 
            sess->leader_state->arm_state().get_response(i));  // ← 读到漂移后的值
    }
}
```

### 2.3 与原始实现的对比

查看原始 `PeriodicTimerThread` 实现：

```bash
grep -n "PeriodicTimerThread\|start\|admin\|leader\|follower" \
  src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp | head -30
```

**原始实现特点**：
- 使用 `PeriodicTimerThread`，三个线程几乎同时创建（时间间隔 < 1ms）
- admin 线程第一次执行 sync_references 时，leader 还没有足够时间漂移
- 即使 responses 暂时为零，第一次 sync_references 的影响极小（follower.reference = ≈ INITIAL_POSITION）

**当前实现问题**：
- `std::thread` 启动后立即进入控制循环，没有同步机制
- 20ms 对于 500Hz 控制系统是 10 个控制周期，足够导致明显漂移

---

## 3. 解决方案

### 3.1 核心修复：去掉 20ms 延迟

**原理**：`AdjustPosition()` 末尾的 `set_all_responses()` 已经将真实位置写入 responses。admin 线程立即启动时，首次读到的 `leader.responses` 就是 `INITIAL_POSITION`，不存在漂移窗口。

**修改文件**：`src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp`

**修改前**：
```cpp
inline void start_dual_arm_threads(TeleopSession *sess) {
    sess->running.store(true);
    sess->leader_worker = std::thread([sess]() { run_leader_loop(sess); });
    sess->follower_worker = std::thread([sess]() { run_follower_loop(sess); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    sess->admin_worker = std::thread([sess]() { run_admin_loop(sess); });
}
```

**修改后**：
```cpp
inline void start_dual_arm_threads(TeleopSession *sess) {
    sess->running.store(true);
    sess->leader_worker = std::thread([sess]() { run_leader_loop(sess); });
    sess->follower_worker = std::thread([sess]() { run_follower_loop(sess); });

    // 不需要延迟：AdjustPosition末尾已通过set_all_responses把真实位置写入
    // responses，admin线程第一次运行sync_references时可以读到正确值（INITIAL_POSITION）。
    // 延迟会导致leader在纯力矩模式下因重力补偿误差产生漂移，20ms后admin把漂移后
    // 的leader.response赋给follower.reference，造成follower往更大角度快速运动。
    sess->admin_worker = std::thread([sess]() { run_admin_loop(sess); });
}
```

### 3.2 保留上一轮修复（set_all_responses）

`AdjustPosition()` 末尾的 `set_all_responses` 仍然保留，用于：
- 防止极端条件下（admin 线程比 leader 线程先执行 sync_references）读到全零
- 保证 responses 在进入控制循环之前就有正确初值

**保留代码（`control.cpp`）**：
```cpp
// AdjustPosition() 末尾（return true 前）：
robot_state_->arm_state().set_all_references(joint_arm_final);
robot_state_->hand_state().set_all_references(joint_hand_final);
// 同时初始化 responses，防止 sync_references 在首次运行时读到全零 responses
robot_state_->arm_state().set_all_responses(joint_arm_final);
robot_state_->hand_state().set_all_responses(joint_hand_final);
return true;
```

---

## 4. 代码隐藏方案

### 4.1 背景

publish 目录下的 `xarm_teleop` 模块暴露了全部源码，需要：
- 只保留 SDK 接口层 `xarm_teleop_sdk_impl.cpp`
- 核心实现（`control/*.cpp`、`xarm_teleop.cpp` 等）以预编译 `.so` 提供

### 4.2 三模式 CMakeLists.txt

修改 `CMakeLists.txt` 支持三种构建模式：

| 模式 | 触发条件 | 行为 |
|------|---------|------|
| 模式1（源码） | `src/controller/control.cpp` 存在 | 从全部 `.cpp` 编译 |
| 模式2（发布包内 prebuilt） | `prebuilt/xarm_teleop/lib/libxarm_teleop_lib.so` 存在 | 直接使用包内预编译库 |
| 模式3（外部 prebuilt） | `../../prebuilt/xarm_teleop/lib/libxarm_teleop_lib.so` 存在 | 使用外部预编译库 |

**关键修改点**：
1. 检测逻辑三路分支（`elseif`）
2. 预编译模式需设置 `INTERFACE_LINK_LIBRARIES "xarm_can_sdk"`（传递依赖）
3. install 部分三路处理（模式1用 `install(TARGETS)`，模式2/3用 `install(FILES)`）

**修改前（错误，缺少 INTERFACE_LINK_LIBRARIES）**：
```cmake
add_library(xarm_teleop_lib SHARED IMPORTED GLOBAL)
set_target_properties(xarm_teleop_lib PROPERTIES
  IMPORTED_LOCATION "${_PREBUILT_LIB_LOCAL}"
  INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
```

**修改后（正确）**：
```cmake
add_library(xarm_teleop_lib SHARED IMPORTED GLOBAL)
set_target_properties(xarm_teleop_lib PROPERTIES
  IMPORTED_LOCATION "${_PREBUILT_LIB_LOCAL}"
  INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/include"
  INTERFACE_LINK_LIBRARIES "xarm_can_sdk"        # ← 必须，否则链接失败
)
```

### 4.3 build_publish_all.sh 代码隐藏逻辑

在 `src/build_publish_all.sh` 的 rsync 循环后添加：

```bash
TELEOP_DST="$PUBLISH_MODULES_ROOT/src/xarm_teleop"
TELEOP_PREBUILT_DIR="$TELEOP_DST/prebuilt/xarm_teleop/lib"

BUILT_SO=""
for candidate in \
  "$PROJECT_ROOT/install/xarm_teleop/lib/libxarm_teleop_lib.so" \
  "$PROJECT_ROOT/build/xarm_teleop/libxarm_teleop_lib.so"; do
  if [[ -f "$candidate" ]]; then BUILT_SO="$candidate"; break; fi
done

if [[ -n "$BUILT_SO" ]]; then
  mkdir -p "$TELEOP_PREBUILT_DIR"
  cp "$BUILT_SO" "$TELEOP_PREBUILT_DIR/libxarm_teleop_lib.so"
  # 删除除 xarm_teleop_sdk_impl.cpp 以外的所有 .cpp/.hpp/.h
  find "$TELEOP_DST/src" -type f \( -name "*.cpp" -o -name "*.hpp" -o -name "*.h" \) \
    ! -name "xarm_teleop_sdk_impl.cpp" \
    -delete
  echo "[OK] xarm_teleop: prebuilt lib copied → prebuilt/xarm_teleop/lib/"
  echo "[OK] xarm_teleop: core .cpp files removed from publish/src (prebuilt .so provided)"
else
  echo "[WARN] xarm_teleop: built .so not found, src kept as-is"
fi
```

---

## 5. start_xarm_teleop.sh 重写

### 5.1 改写原则

参考 `start_xarm_ros2.sh` 的结构，统一约定：
- **只运行，不编译**
- 固定路径约定：脚本位于 `<publish>/modules/src/xarm_teleop/`
- 使用 `exec ros2 launch` 替代 `ros2 run`

### 5.2 路径约定

```
<publish>/                       ← PUBLISH_DIR
├── modules/                     ← WS_DIR
│   ├── install/setup.bash       ← INSTALL_DIR
│   └── src/xarm_teleop/
│       └── start_xarm_teleop.sh ← 脚本位置
└── xarm_can/package/lib/        ← SDK_LIB_DIR
```

### 5.3 脚本核心逻辑

```bash
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
PUBLISH_DIR=$(cd "$SCRIPT_DIR/../../.." && pwd)
WS_DIR="$PUBLISH_DIR/modules"
INSTALL_DIR="$WS_DIR/install"
SDK_ROOT="$PUBLISH_DIR/xarm_can/package"
SDK_LIB_DIR="$SDK_ROOT/lib"

# 检查 install，不负责编译
if [[ ! -f "$INSTALL_DIR/setup.bash" ]]; then
  echo "Please build in publish/modules first: colcon build ..."
  exit 1
fi

source "$INSTALL_DIR/setup.bash"
export LD_LIBRARY_PATH="$SDK_LIB_DIR${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec ros2 launch xarm_teleop teleop.launch.py mode:="$MODE" ...
```

---

## 6. 完整编译和验证过程

### 6.1 源码树编译（验证修复）

在进行任何修改后，先在源码树验证编译：

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/xarm_can/package
colcon build \
  --base-paths src/xarm_teleop \
  --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT
```

**预期输出**：
```
Summary: 1 package finished [XX.Xs]
```

### 6.2 生成 publish 产物

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/src
./build_publish_all.sh --skip-sdk-build --skip-ros2-build
```

**实际运行输出**：
```
[1/4] Skip SDK build requested.
[2/4] Skip ROS2 build requested.
[3/4] Copy xarm_can SDK to publish...
[4/4] Copy modules source to publish...
[OK] xarm_teleop: prebuilt lib copied → prebuilt/xarm_teleop/lib/
[OK] xarm_teleop: core .cpp files removed from publish/src (prebuilt .so provided)
xarm_ik solver.py hidden in publish/src (pyc only)
All publish artifacts are generated under: /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish
```

### 6.3 验证 publish 目录结构

```bash
echo "=== src/ 内容 ===" && \
  ls /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/src/
echo ""
echo "=== controller/ 内容 ===" && \
  ls /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/src/controller/
echo ""
echo "=== prebuilt/ 内容 ===" && \
  ls /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/prebuilt/xarm_teleop/lib/
```

**实际输出**：
```
=== src/ 内容 ===
controller                 periodic_timer_thread.hpp  xarm_constants.hpp  xarm_teleop_sdk_impl.cpp
joint_state_converter.hpp  robot_state.hpp            xarm_port           yamlloader.hpp

=== controller/ 内容 ===
control.hpp  control_ros2_publisher.hpp  diff.hpp  dynamics.hpp

=== prebuilt/ 内容 ===
libxarm_teleop_lib.so
```

结论：
- `src/` 下只保留 `xarm_teleop_sdk_impl.cpp`
- 其余 `.cpp/.hpp/.h` 全部隐藏
- `prebuilt/xarm_teleop/lib/libxarm_teleop_lib.so` 已就位

### 6.4 publish 统一编译验证（模式2 激活）

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules
rm -rf build install log
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/xarm_can/package
colcon build \
  --base-paths src/xarm_ros2 src/xarm_description src/multi_realsense \
               src/xarm_ik src/xarm_teleop \
  --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT
```

**实际输出**：
```
Finished <<< xarm_hardware [24.4s]
Finished <<< xarm [2.77s]
Finished <<< xarm_teleop [27.0s]

Summary: 8 packages finished [33.1s]
  5 packages had stderr output: multi_realsense xarm xarm_bimanual_moveit_config xarm_bringup xarm_description
```

**CMake 输出确认使用模式2**：
```
-- [xarm_teleop] 使用发布预编译库: .../prebuilt/xarm_teleop/lib/libxarm_teleop_lib.so
-- Installing: .../install/xarm_teleop/lib/libxarm_teleop_lib.so
-- Installing: .../install/xarm_teleop/lib/xarm_teleop/gravity_comp
```

8 个包全部编译成功，模式2（发布预编译库）正常激活。

---

## 7. 两轮修复的完整逻辑

| 轮次 | 现象 | 根因 | 修复 |
|------|------|------|------|
| 第1轮 | 往**零度**过冲 | `AdjustPosition()` 末尾缺少 `set_all_responses()`，admin 首次 sync_references 读到全零，follower.reference = 0 | 在 `AdjustPosition()` 末尾补 `set_all_responses(joint_arm_final)` |
| 第1轮辅助 | 竞态保护 | admin 可能在 leader/follower 之前运行 | 添加 20ms 延迟（**引入了下一个问题**） |
| 第2轮 | 往**更大角度**快速运动 | 20ms 延迟期间 leader 在力矩模式下漂移，admin 第一次 sync_references 将漂移值赋给 follower.reference | 去掉 20ms 延迟（set_all_responses 已足够防竞态） |

**关键认识**：
- `set_all_responses` 设置的初值虽然会被 leader 线程实时覆盖，但它在 admin 启动的那一刻提供了正确的"种子值"
- 只要 admin 线程和 leader 线程几乎同时启动（< 1ms），leader 就没有足够时间漂移
- 任何会导致机械臂在非受控状态下自由运动的时间窗口都应消除

---

## 8. 关键文件修改清单

| 文件 | 修改内容 | 轮次 |
|------|---------|------|
| `src/xarm_teleop/src/controller/control.cpp` | `AdjustPosition()` 末尾补 `set_all_responses()` | 第1轮 |
| `src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp` | `start_dual_arm_threads()` 中删除 20ms `sleep_for` | 第2轮 |
| `src/xarm_teleop/CMakeLists.txt` | 添加三模式检测（`_PREBUILT_LIB_LOCAL`）；添加 `INTERFACE_LINK_LIBRARIES "xarm_can_sdk"`；完善 install 三路分支 | 第2轮 |
| `src/xarm_teleop/start_xarm_teleop.sh` | 完全重写，参考 `start_xarm_ros2.sh`，固定路径约定，只运行不编译 | 第2轮 |
| `src/build_publish_all.sh` | 添加 xarm_teleop 代码隐藏逻辑（复制预编译 `.so`，删除核心 `.cpp/.hpp/.h`，仅保留 SDK 入口 cpp） | 第2轮 |

---

## 9. 附录：关键数据

- 控制频率：500 Hz（2ms 周期）
- 20ms 延迟 = 10 个控制周期（足以产生明显漂移）
- `INITIAL_POSITION[8]` = `{0, 0, 0, π/5≈0.628, 0, 0, 0, 0}`（joint3 非零）
- joint3 因非零初始位置，重力补偿误差最大，漂移最明显
- `kp_arm_temp` = `{240,240,240,240,24,31,25,16}`
- `kd_arm_temp` = `{3,3,3,3,0.2,0.2,0.2,0.2}`

---

## 10. 本次任务最终结论（对应 README 第 2/3/4 条，仅分析）

### 10.1 为什么“单向同步”可以解决 SDK 化后的失控

SDK 版本中，管理线程 `run_admin_loop()` 每周期调用 `sync_references()`。若是双向同步：

```cpp
leader.reference   = follower.response;
follower.reference = leader.response;
```

会形成闭环耦合：

1. leader 和 follower 控制环都不是理想零延迟系统（CAN 往返、线程调度、关节动力学都引入相位滞后）。
2. 双向写 reference 等价于把两个带滞后的闭环再互相串接，形成“正反馈样”的相位叠加。
3. 一旦误差被放大，两个臂会相互追逐对方偏差，抖动累积，最终出现快速跑偏。

改为单向后：

```cpp
follower.reference = leader.response;
```

leader 不再被 follower 状态反向牵引，系统从“互相驱动”变成“主从驱动”，闭环阶次降低，稳定裕量显著提升，因此失控消失。

对应代码位置：
- `src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp` 中 `sync_references()`

### 10.2 为什么 SDK 化后两臂能正常运动，而旧源码仍有问题

对比后可确认，SDK 化代码在 `AdjustPosition()` 结束后补充了：

```cpp
robot_state_->arm_state().set_all_responses(joint_arm_final);
robot_state_->hand_state().set_all_responses(joint_hand_final);
```

而旧源码版本仅设置了 references，没有同步初始化 responses。

影响机制：

1. 控制循环刚开始时，`sync_references()` 读取的是 response。
2. 若 response 尚未被 leader 首次控制步刷新，可能保持默认值（常见为零值或陈旧值）。
3. follower 会把这组异常 response 当作目标 reference，导致进入控制循环后出现突发大幅运动（你现场观察到的 J1/J5 更明显）。

SDK 化版本通过在 `AdjustPosition()` 末尾把 response 与当前真实位置对齐，消除了启动瞬间的“脏初值窗口”，因此同样工况下两臂可稳定进入控制。

对应代码位置：
- SDK 版：`src/xarm_teleop/src/controller/control.cpp` 的 `Control::AdjustPosition()` 末尾
- 源码版：`src/xarm_ros2_ws/src/xarm_teleop/src/controller/control.cpp` 的 `Control::AdjustPosition()` 末尾（无 `set_all_responses`）

### 10.3 两份代码的关键差异汇总

1. 参考同步策略不同：SDK 当前为单向（leader->follower），旧问题场景为双向。
2. 启动初始化完整性不同：SDK 在回零结束后同时初始化 reference+response，旧源码仅初始化 reference。
3. 启动时序控制更严格：SDK 文档化了 admin/leader/follower 的竞态风险并约束了线程启动窗口。

以上三点叠加，解释了“SDK 化后稳定，旧源码仍可能在进入控制循环后突发跑偏”的现象。

## 8. 旧源码问题分析（重点）

### 8.1 现象修正

旧源码中的异常并非“只有 follower 臂往零点跑”，而是：

1. leader 与 follower 两支臂都可能同时快速向零点运动

### 8.2 旧源码是双向同步还是单向同步

结论：旧源码该路径是双向同步。

证据（`xarm_ros2_ws/src/xarm_teleop/control/xarm_unilateral_control.cpp`）：

1. `leader_state_->...set_all_references(follower_...resp)`
2. `follower_state_->...set_all_references(leader_...resp)`

即便程序名为 unilateral，admin 线程仍在双向互写 reference。

### 8.3 为什么会出现“两臂同时向零点”

结合旧版控制代码可得到链路：

1. `AdjustPosition()` 结束时只设置了 `reference`，没有同步设置 `response`
2. 控制循环刚启动时，admin 线程读取到的 response 可能是默认值/零值
3. 由于双向互写 reference，leader 和 follower 会同时把对方异常 response 当目标
4. 结果是两臂都被牵引到错误目标（常见表现为同时向零点快速运动）

对应旧版 `control.cpp` 证据：

1. 仅有 `set_all_references(joint_arm_final)` 与 `set_all_references(joint_hand_final)`
2. 缺少 `set_all_responses(...)` 的初始化

### 8.4 与 SDK 化版本差异

SDK 化后稳定性的关键变化：

1. 同步策略改为单向（leader -> follower），去除反向耦合
2. 初始化阶段对 response 的时序处理更严格，缩小启动竞态窗口

这两点共同降低了“启动瞬间错误目标放大”的概率。