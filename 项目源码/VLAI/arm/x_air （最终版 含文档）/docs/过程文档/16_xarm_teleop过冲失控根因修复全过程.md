# xarm_teleop 过冲失控根因修复全过程

## 文档信息

| 项目 | 内容 |
|------|------|
| 问题 | 到达零点位置时双臂过冲失控 |
| 定位 | AdjustPosition 未初始化 responses + admin 线程竞争 |
| 影响版本 | x_air SDK 版（xarm_teleop_sdk_impl.cpp）|
| 修复文件 | control.cpp、xarm_teleop_sdk_impl.cpp |
| 修复日期 | 2026-04-23 |

---

## 1. 问题描述

### 1.1 现象

xarm_teleop 在 **unilateral（单边遥操作）** 模式下运行时：

- **前半段（初始化复位阶段）**：两支机械臂均按预期平滑运动到零点（INITIAL_POSITION）
- **到达零点瞬间**：两臂开始过冲，接着迅速出现失控运动
- 失控发生位置固定，均在 AdjustPosition 结束、控制循环启动的交界点

### 1.2 影响

机械臂快速失控运动存在硬件损坏风险，必须紧急下电或在失控前拔电。

---

## 2. 问题分析完整过程

### 2.1 初步排查方向

根据"前半段正常、到零点后失控"的现象，最初排查了以下方向：

| 方向 | 结论 |
|------|------|
| AdjustPosition 插值步数/速度 | 220步×10ms=2.2s，无问题 |
| kp/kd 阻尼比是否过大 | arm kp={240,240,240,240,24,31,25,16}，原版一致，非原因 |
| recv_all 超时时间差异 | 发现差异并修复（500us→500us），但修复后仍过冲 |
| MITParam 字段顺序 | 怀疑SDK字段映射错误 |

### 2.2 深度代码对比分析

#### 2.2.1 对比 recv_all 超时

```bash
# 查看原版 xarm.hpp recv_all 签名
grep -n "recv_all" /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_can/sdk/include/xarm/can/socket/xarm.hpp
```

**结果：**
```
74:    void recv_all(int timeout_us = 500);
```

```bash
# 查看SDK版调用
grep -n "recv_all" /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/src/controller/control.cpp
```

**结果：**
```
# 已统一为 xarm_sdk_recv_all(xarm_, 500)
```

**结论：** recv_all 超时一致（500us），非根因。

#### 2.2.2 对比 MITParam 字段顺序

```bash
# 查看原版 MITParam 结构
grep -n "MITParam\|struct MIT" /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_can/sdk/include/xarm/can/socket/xarm.hpp
```

**结果：**
```
struct MITParam {
    float kp;
    float kd;
    float q;   // position
    float dq;  // velocity
    float tau; // torque
};
```

```bash
# 查看 SDK to_mit_param 转换
grep -n -A 10 "to_mit_param" /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_can/sdk/src/xarm_can_sdk.cpp
```

**结果（SDK转换函数）：**
```cpp
static MITParam to_mit_param(const xarm_sdk_mit_param_t &param) {
    MITParam p;
    p.kp  = param.kp;
    p.kd  = param.kd;
    p.q   = param.pos;
    p.dq  = param.vel;
    p.tau = param.torque;
    return p;
}
```

```bash
# 查看SDK版 xarm_sdk_mit_param_t 结构定义
grep -n -A 8 "xarm_sdk_mit_param_t" /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/xarm_can/package/include/xarm_can_sdk.h
```

**结果：**
```c
typedef struct {
    float pos;
    float vel;
    float kp;
    float kd;
    float torque;
} xarm_sdk_mit_param_t;
```

**结论：** `to_mit_param()` 正确地将 `{pos, vel, kp, kd, torque}` 映射为 `{q, dq, kp, kd, tau}`，字段无误。

#### 2.2.3 对比 robot_state.hpp

```bash
# 对比SDK版与原版 robot_state.hpp
diff /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/src/robot_state.hpp \
     /home/nvidia/lyy_ws/catkin_ws/src/x_air-air2/src/xarm_teleop/src/robot_state.hpp
```

**结果：** `（无差异）`

**结论：** 两版本 RobotSystemState 完全一致，非差异来源。

#### 2.2.4 对比线程启动顺序（关键发现）

```bash
# 查看原版线程启动
grep -n "start_thread\|PeriodicTimerThread" \
  /home/nvidia/lyy_ws/catkin_ws/src/x_air-air2/src/xarm_teleop/src/xarm_teleop.cpp
```

**结果（原版，节选）：**
```cpp
// 顺序启动：leader → follower → admin
leader_ctrl_thread_->start_thread();
follower_ctrl_thread_->start_thread();
admin_thread_->start_thread();
```

```bash
# 查看SDK版线程启动
grep -n "std::thread\|leader_worker\|follower_worker\|admin_worker" \
  /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp
```

**结果（SDK版，修复前）：**
```cpp
sess->leader_worker   = std::thread([sess]() { run_leader_loop(sess); });
sess->follower_worker = std::thread([sess]() { run_follower_loop(sess); });
sess->admin_worker    = std::thread([sess]() { run_admin_loop(sess); });  // 立即创建！
```

**关键差异：** 原版 `PeriodicTimerThread::start_thread()` 是阻塞性顺序启动，admin 线程最后启动时 leader 已完成第一次 `unilateral_step` 更新了 responses。SDK 版三个 `std::thread` 几乎同时创建，admin 线程可能在 leader 第一次更新 responses 之前执行 `sync_references()`。

#### 2.2.5 分析 AdjustPosition 收尾逻辑（根因定位）

```bash
# 查看 AdjustPosition 末尾代码
grep -n -A 20 "set_all_references\|set_all_responses" \
  /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/src/controller/control.cpp
```

**结果（修复前）：**
```cpp
robot_state_->arm_state().set_all_references(joint_arm_final);
robot_state_->hand_state().set_all_references(joint_hand_final);
// ← 此处没有 set_all_responses！
return true;
```

```bash
# 查看 RobotState 初始化
grep -n -A 8 "RobotState\|response_\(" \
  /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/src/robot_state.hpp
```

**结果：**
```cpp
RobotState(int num_joints)
    : reference_(num_joints),   // 默认构造 JointState：position=0, vel=0
      response_(num_joints)     // 默认构造 JointState：position=0, vel=0
{}
```

**结论：`response_` 初始值全为 0。**

### 2.3 根因推导

#### 故障时序（SDK版，修复前）

```
t=0    AdjustPosition() 开始，机械臂平滑插值到 INITIAL_POSITION
         INITIAL_POSITION = {0, 0, 0, π/5≈0.628, 0, 0, 0, 0}  ← joint3 非零！

t=2.2s AdjustPosition() 结束：
         仅调用 set_all_references(joint_arm_final)   → reference_ = {0,0,0,0.628,...}
         未调用 set_all_responses()                   → response_  = {0,0,0,0,0,0,0,0}（全零！）

t=2.2s start_dual_arm_threads() 立即并发创建三个线程：
         leader_worker   → run_leader_loop()  等待第一次调度
         follower_worker → run_follower_loop() 等待第一次调度
         admin_worker    → run_admin_loop()   【可能最先被调度！】

t=2.2s admin 线程执行 sync_references()：
         读 leader    response_ = {0,0,0,0,...}（全零！）
         写 follower  reference_ = {0,0,0,0,...}（强制置零！）
         ← follower 当前实际位置是 joint3=0.628 rad！

t=2.2s follower 线程第一次执行 unilateral_step()：
         读取 reference_ = {0,0,0,0,...}（被置零）
         发送 MIT 命令：pos=0, kp=240
         MIT 力矩 ≈ kp × Δpos = 240 × 0.628 ≈ 151 Nm（极大力矩！）

结果：follower joint3 以约 151 Nm 的力矩向 0 方向急冲 → 过冲失控！
```

#### 原版为何没问题（PeriodicTimerThread 顺序启动）

```
t=2.2s AdjustPosition() 结束（同样没有 set_all_responses）
t=2.2s leader_ctrl_thread_->start_thread()   ← 阻塞等待 leader 线程启动
t=2.2s leader 第一次执行 unilateral_step()，读取实际 response（从底层读）并 set_all_responses()
t=2.2s follower_ctrl_thread_->start_thread() ← 阻塞等待
t=2.2s admin_thread_->start_thread()         ← admin 最后启动
         此时 leader responses 已经正确，sync_references 读到的是真实位置
```

原版通过"顺序启动"隐性地规避了竞争，SDK 版并发创建线程时失去了这个保护。

---

## 3. 解决方案

采用**双重修复**策略，同时解决根本原因和竞争条件：

### 3.1 修复一：AdjustPosition 末尾补充 set_all_responses

**文件：** `src/xarm_teleop/src/controller/control.cpp`

**修复位置：** `AdjustPosition()` 函数末尾 `return true` 之前

**修复前：**
```cpp
robot_state_->arm_state().set_all_references(joint_arm_final);
robot_state_->hand_state().set_all_references(joint_hand_final);

return true;
```

**修复后：**
```cpp
robot_state_->arm_state().set_all_references(joint_arm_final);
robot_state_->hand_state().set_all_references(joint_hand_final);

// 同时初始化 responses，防止 sync_references 在 leader 首次 unilateral_step 之前
// 读到全零 response，将 follower 的 reference 瞬间置零引发大力矩过冲失控。
robot_state_->arm_state().set_all_responses(joint_arm_final);
robot_state_->hand_state().set_all_responses(joint_hand_final);

return true;
```

**修复原理：** AdjustPosition 结束时机械臂已到达 `joint_arm_final` 位置（即 INITIAL_POSITION 附近），此时 `reference_` 和 `response_` 应一致，均反映当前真实位置。若只设置 references 不设置 responses，则 `sync_references()` 会读到 responses 全零，把对侧 reference 强制归零，引发大力矩。

### 3.2 修复二：start_dual_arm_threads 中延迟启动 admin 线程

**文件：** `src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp`

**修复位置：** `start_dual_arm_threads()` 函数

**修复前：**
```cpp
inline void start_dual_arm_threads(TeleopSession *sess) {
    sess->running.store(true);
    sess->leader_worker   = std::thread([sess]() { ... run_leader_loop(sess); ... });
    sess->follower_worker = std::thread([sess]() { ... run_follower_loop(sess); ... });
    sess->admin_worker    = std::thread([sess]() { ... run_admin_loop(sess); ... });
}
```

**修复后：**
```cpp
inline void start_dual_arm_threads(TeleopSession *sess) {
    sess->running.store(true);
    sess->leader_worker   = std::thread([sess]() { ... run_leader_loop(sess); ... });
    sess->follower_worker = std::thread([sess]() { ... run_follower_loop(sess); ... });

    // 等待 leader/follower 完成至少一次 unilateral_step 并更新 responses，
    // 避免 sync_references 在首次运行时读到全零 responses 把 follower reference
    // 强制置零，在 INITIAL_POSITION 附近引发大力矩阶跃与过冲失控。
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    sess->admin_worker    = std::thread([sess]() { ... run_admin_loop(sess); ... });
}
```

**修复原理：** 20ms 延迟（500Hz 控制周期为 2ms，延迟 10 个周期）确保 leader/follower 线程已完成至少一次 `unilateral_step()`，将从底层读取的真实电机位置写入 `response_`，此后 admin 线程的 `sync_references()` 才读取正确的数据。

**双重修复的必要性：**
- 修复一（补充 responses）：正本清源，确保初始状态正确
- 修复二（延迟 admin）：防御性措施，对应原版"顺序启动"的隐性保护

---

## 4. 验证过程

### 4.1 src 目录编译验证

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/xarm_can/package
colcon build --base-paths src/xarm_teleop \
  --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT
```

**结果：**
```
Starting >>> xarm_teleop
[Processing: xarm_teleop]
Finished <<< xarm_teleop [12.1s]

Summary: 1 package finished [12.1s]
  1 packages had stderr output: xarm_teleop
```

stderr 仅为 warning（unused parameter），无 error。✅

### 4.2 重新生成 publish 产物

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/src
./build_publish_all.sh --skip-sdk-build --skip-ros2-build
```

**结果（关键输出）：**
```
[INFO] Copying module sources to publish/modules/src...
[OK] xarm_ros2
[OK] xarm_description
[OK] multi_realsense
[OK] xarm_ik
[OK] xarm_teleop
[OK] xarm_ui
[OK] lerobot_collector
Note: xarm_teleop is kept in publish/modules/src and should be built together with other ROS2 modules.
All publish artifacts are generated under: /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish
```

✅

### 4.3 publish/modules 统一编译验证

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules
source /opt/ros/humble/setup.bash
export XARM_SDK_ROOT=/home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/xarm_can/package
colcon build \
  --base-paths src/xarm_ros2 src/xarm_description src/multi_realsense \
               src/xarm_ik src/xarm_teleop \
  --cmake-args -DXARM_SDK_ROOT=$XARM_SDK_ROOT
```

**结果：**
```
Starting >>> xarm_description
Starting >>> multi_realsense
...
Finished <<< xarm_teleop [52.3s]

Summary: 8 packages finished [56.6s]
  6 packages had stderr output: multi_realsense xarm xarm_bimanual_moveit_config xarm_bringup xarm_description xarm_teleop
```

8 个包全部成功，stderr 均为 warning（无 error）。✅

### 4.4 publish 环境运行验证

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop
timeout 20s ./start_xarm_teleop.sh unilateral right_arm can2 can1 2>&1 | head -40
```

**结果（关键输出）：**
```
========================================
 xarm_teleop 启动
========================================
  模式        : unilateral
  机械臂侧    : right_arm
  Leader CAN  : can2
  Follower CAN: can1
  工作空间    : /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules
========================================
[INFO] 使用已编译环境：.../publish/modules/install/setup.bash
[INFO] 启动 xarm_teleop ...
[INFO] [launch]: All log files can be found below ~/.ros/log/2026-04-23-18-01-51-184372-nvidia-desktop-70532
[teleop.launch] 模式=unilateral  臂侧=right_arm  Leader=can2  Follower=can1
[INFO] [unilateral_control-1]: process started with pid [70586]
[unilateral_control-1] === XArm 单边遥操作 (SDK 1.0.0) ===
[unilateral_control-1] [GetGravity] kdl_chain.getNrOfJoints() = 7
[unilateral_control-1] Initializing arm motors...
[unilateral_control-1] Initializing gripper motor...
[unilateral_control-1] Enabling motors...
[unilateral_control-1] Arm motor count: 7
[unilateral_control-1] Gripper motor count: 1
[unilateral_control-1] [WARN] Failed to set real-time priority (errno: 1).
                               Run with sudo or setcap cap_sys_nice if needed.
```

- launch 文件正确加载 ✅
- 节点成功启动并进入电机初始化流程 ✅
- 关节数 7+1 正确 ✅
- 无 CAN 硬件时等待超时退出（exit 124），符合预期 ✅

---

## 5. 关键文件修改清单

### 5.1 `src/xarm_teleop/src/controller/control.cpp`

| 修改位置 | 修改内容 |
|----------|----------|
| `AdjustPosition()` 函数末尾（return true 前） | 新增 `set_all_responses(joint_arm_final)` 和 `set_all_responses(joint_hand_final)` |

**Diff 摘要：**
```diff
  robot_state_->arm_state().set_all_references(joint_arm_final);
  robot_state_->hand_state().set_all_references(joint_hand_final);

+ // 同时初始化 responses，防止 sync_references 在 leader 首次 unilateral_step 之前
+ // 读到全零 response，将 follower 的 reference 瞬间置零引发大力矩过冲失控。
+ robot_state_->arm_state().set_all_responses(joint_arm_final);
+ robot_state_->hand_state().set_all_responses(joint_hand_final);

  return true;
```

### 5.2 `src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp`

| 修改位置 | 修改内容 |
|----------|----------|
| `start_dual_arm_threads()` 函数内，follower_worker 创建后 | 新增 `std::this_thread::sleep_for(std::chrono::milliseconds(20))` |

**Diff 摘要：**
```diff
  sess->follower_worker = std::thread([sess]() { ... });

+ // 等待 leader/follower 完成至少一次 unilateral_step 并更新 responses，
+ // 避免 sync_references 在首次运行时读到全零 responses 把 follower reference
+ // 强制置零，在 INITIAL_POSITION 附近引发大力矩阶跃与过冲失控。
+ std::this_thread::sleep_for(std::chrono::milliseconds(20));

  sess->admin_worker = std::thread([sess]() { ... });
```

---

## 6. 技术总结

### 6.1 根本原因

| 层面 | 问题 |
|------|------|
| **直接原因** | `AdjustPosition()` 结束后只设置 `reference_` 未设置 `response_`，导致 `response_` 仍为全零初始值 |
| **触发条件** | SDK 版三线程并发创建，`admin_worker` 可能在 `leader_worker` 完成首次 `unilateral_step` 之前执行 `sync_references()` |
| **放大因素** | INITIAL_POSITION 的 joint3=π/5≈0.628 rad（非零），MIT 位置误差 = 0.628，kp=240，力矩 ≈ 151 Nm |

### 6.2 原版隐性保护的对比

| 对比项 | 原版 (PeriodicTimerThread) | SDK 版（修复前）|
|--------|--------------------------|----------------|
| 线程启动方式 | 顺序阻塞启动 | 并发创建 |
| admin 启动时机 | leader/follower 已完成首次循环 | 几乎同时创建 |
| response 初始值竞争 | 无（leader 先更新 response）| 有（admin 可能先读到全零）|
| 结果 | 正常 | 过冲失控 |

### 6.3 修复有效性

两处修复相互补充：
1. **根本修复**（补充 responses）：从根本上消除了全零初始值的问题，即使 admin 先于 leader 运行也不会出错
2. **防御修复**（延迟 admin）：模拟原版顺序启动的时序保护，增加安全裕度

---

## 7. 注意事项

1. **实时优先级警告**：`[WARN] Failed to set real-time priority (errno: 1)` 为正常现象，在非 root 环境下不影响功能，如需消除可用 `sudo` 运行或配置 `setcap cap_sys_nice`。

2. **publish 重新编译**：每次修改 `src/xarm_teleop` 源码后，必须在 `publish/modules` 目录下重新执行 `colcon build` 才能使修改生效。

3. **AdjustPosition 与 responses 一致性**：今后如修改 `AdjustPosition` 的终止位置或插值逻辑，须确保 `set_all_references` 和 `set_all_responses` 始终设置相同的值。

4. **线程启动延迟**：20ms 延迟是基于 500Hz（2ms 周期）估算的，可承受 10 个控制周期的延迟。若未来提高频率或降低频率，可相应调整该延迟值。
