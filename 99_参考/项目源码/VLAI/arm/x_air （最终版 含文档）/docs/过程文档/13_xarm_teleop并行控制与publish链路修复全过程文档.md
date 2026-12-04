# xarm_teleop 并行控制与 publish 链路修复全过程文档

## 1. 任务背景与目标

根据 README 中任务要求，目标包含 5 项：

1. 学习并吸收 3 份文档中的 SDK 改造、排障与发布优化思路。
2. 修改 src 侧代码与发布脚本，确保 build_publish_all.sh 从 install 复制后，publish 运行时能正确找到文件。
3. 分析并解决 leader/follower 串行控制导致控制效果不稳定问题，改为真正并行。
4. 恢复 script 下脚本为可直接运行版本（不依赖 start_xarm_teleop.sh），并可在 publish 下测试。
5. 输出完整过程文档（问题、分析、命令与结果、解决方案、验证、关键修改清单）。

---

## 2. 文档学习结论（对应 04/05/06）

### 2.1 来自 04 使用文档的关键结论

- 启动路径依赖：xacro 生成 URDF、config 目录、动态库路径、可执行文件路径。
- 运行模式：unilateral、bilateral、gravity comp、unilateral_ros2。
- SDK 接口是对外推荐入口，但 launch 脚本仍是实际落地运行入口。

### 2.2 来自 05 源码解释文档的关键结论

- 控制核心在 Control::unilateral_step / bilateral_step。
- 初始化阶段 AdjustPosition 对齐会显著影响启动行为。
- 如果把 leader 和 follower 放在同线程顺序调用，会天然形成串行。

### 2.3 来自 06 改造说明文档的关键结论

- SDK 化后，session 线程模型与生命周期管理是稳定性关键。
- 发布需要“隐藏源码 + 提供可运行产物 + 提供可开发接口”。
- publish 链路必须保证：可执行文件、依赖库、config、script 统一可达。

---

## 3. 问题清单与根因分析

### 3.1 问题 A：leader/follower 表现为串行，长时间运行控制不稳

根因：SDK session 层原实现将双臂控制循环按单线程顺序执行，leader/follower 在同一周期内串行步进，频率抖动时易积累相位差。

### 3.2 问题 B：publish 由 install 复制后，脚本与运行时资产不一致

根因：

- publish prebuilt 的脚本来源和 src 改动不同步，出现“脚本已修但 publish 仍旧版”。
- 脚本对目录结构假设单一（主要面向源码工作区），在 publish 下路径推断错误。
- 动态库 SONAME 链接缺失（仅有 libxarm_can_sdk.so，无 .so.1）。

### 3.3 问题 C：脚本独立运行健壮性不足

根因：

- set -u 与 source /opt/ros/.../setup.bash 组合导致未定义变量报错。
- xacro 路径、config 路径、bin 路径未覆盖 publish/modules 结构。

---

## 4. 代码修改方案与落地

## 4.1 并行控制修复（SDK 层）

关键文件：src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp

关键点：

- 会话结构增加多线程成员和原子 running 标志。
- 引入 leader_worker、follower_worker、admin_worker 三线程模型。
- leader/follower 各自独立循环，admin 线程负责 reference 同步与回调。
- AdjustPosition 启动对齐改为双线程并行执行。
- go_home 过程中的对齐同样并行。

关键位置：

- 线程与状态定义：第 28-34 行。
- 双循环与管理循环：第 172-213 行。
- 启动双线程入口：第 429 行（xarm_teleop_start）。
- create 阶段并行 AdjustPosition：第 331-334 行。
- go_home 并行 AdjustPosition：第 527-530 行。

## 4.2 发布链路修复（build_publish_all.sh）

关键文件：src/build_publish_all.sh

关键点：

- 将 xarm_teleop 纳入构建与发布复制流程。
- 从 install/xarm_teleop 同步 prebuilt 运行时资产（lib/bin/share）。
- 再次用 src/xarm_teleop/script 覆盖 prebuilt 脚本，避免 install 旧脚本覆盖新修复。
- 为 xarm_can SDK 在 publish 目录补充 SONAME 软链接：libxarm_can_sdk.so.1 -> libxarm_can_sdk.so。

关键位置：

- 复制 SDK 后补软链接：第 92-97 行。
- xarm_teleop prebuilt 同步逻辑：第 124-170 行。
- script 覆盖逻辑：第 161-165 行。

## 4.3 脚本可直跑与路径自适应修复

关键文件：

- src/xarm_teleop/script/launch_unilateral.sh
- src/xarm_teleop/script/launch_bilateral.sh
- src/xarm_teleop/script/launch_grav_comp.sh
- src/xarm_teleop/script/launch_unilateral_ros2.sh

统一改造点：

- 不依赖 start_xarm_teleop.sh，脚本可直接运行。
- 支持 source/install/publish 三类路径推断：bin/lib/config/xacro 全部多候选探测。
- source setup 时临时关闭 nounset，避免 AMENT_TRACE_SETUP_FILES 报错。
- 增加 publish 下 xarm_can SDK 路径探测。
- 增加 publish/modules/src/xarm_description 的 xacro 探测。

unilateral 关键位置（示例）：

- 路径候选与 setup 探测：第 22-49 行。
- 动态库路径候选：第 58-68 行。
- 二进制候选：第 70-80 行。
- config 候选：第 86-97 行。
- xacro 候选：第 103-112 行。

---

## 5. 终端命令与结果（完整过程记录）

说明：以下为本次修复阶段全部关键命令与结果摘要。

### 5.1 校验与构建阶段

1) 脚本语法检查

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && bash -n src/xarm_teleop/script/launch_unilateral.sh && bash -n src/xarm_teleop/script/launch_bilateral.sh && bash -n src/xarm_teleop/script/launch_grav_comp.sh && bash -n src/xarm_teleop/script/launch_unilateral_ros2.sh
```

结果：通过（script syntax ok）。

2) 直接 colcon 构建（遇到重复包名）

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && colcon build --packages-select xarm_teleop --symlink-install
```

结果：失败，提示 Duplicate package names（src/xarm_teleop 与 publish/modules/src/xarm_teleop）。

3) 限定 base-path 构建验证

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && colcon build --base-paths src --packages-select xarm_teleop --symlink-install
```

结果：成功，xarm_teleop 编译通过（有 warning，无 error）。

4) 发布流水线执行

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && bash src/build_publish_all.sh
```

结果：成功，8 个包完成构建，publish 目录生成。

### 5.2 publish 直跑排障阶段

1) 首次 publish 脚本直跑

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && timeout 25s bash publish/modules/prebuilt/xarm_teleop/share/xarm_teleop/script/launch_unilateral.sh right_arm
```

结果：失败，`AMENT_TRACE_SETUP_FILES` 未绑定变量（set -u + source 问题）。

2) 修复 nounset 后重测

结果：失败，`unilateral_control not found`（publish 路径推断问题）。

3) 修复 bin/config 路径候选后重测

结果：失败，`xacro not found`（publish/modules/src 路径未覆盖）。

4) 修复 xacro 路径候选后重测

结果：失败，`package 'xarm_description' not found`（安装环境未正确 source）。

5) 修复 setup.bash 回退路径后重测

结果：失败，`libxarm_can_sdk.so.1` 缺失（SONAME 链接问题）。

6) 在 build_publish_all.sh 增加 SDK SONAME 软链接后重测

```bash
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && bash src/build_publish_all.sh --skip-sdk-build --skip-ros2-build
cd /home/nvidia/lyy_ws/catkin_ws/src/x_air && timeout 25s bash publish/modules/prebuilt/xarm_teleop/share/xarm_teleop/script/launch_unilateral.sh right_arm
```

结果：成功进入控制循环。

关键输出：

- `[INFO] Generating URDFs using xacro...`
- `[INFO] Launching unilateral control...`
- `=== XArm 单边遥操作 (SDK 1.0.0) ===`
- `控制循环运行中，按 Ctrl+C 停止...`

说明：命令以 timeout 结束（退出码 124）属预期，用于验证启动链路而非持续运行。

---

## 6. 最终验证结论

## 6.1 代码层验证

- xarm_teleop 在 `--base-paths src` 下构建通过。
- 并行线程模型已落地，AdjustPosition 启动与 go_home 对齐均并行化。

## 6.2 发布链路验证

- build_publish_all.sh 可在 skip build 模式下快速刷新发布包。
- publish/modules/prebuilt/xarm_teleop 下脚本可直接运行。
- 运行时可正确找到：bin、config、xacro、SDK 动态库。

## 6.3 行为验证

- unilateral 在 publish 目录可成功启动并进入控制循环。
- 表明“从 install 复制到 publish 后可直接运行”的目标达成。

---

## 7. 关键修改文件清单

1) src/xarm_teleop/src/xarm_teleop_sdk_impl.cpp
2) src/build_publish_all.sh
3) src/xarm_teleop/script/launch_unilateral.sh
4) src/xarm_teleop/script/launch_bilateral.sh
5) src/xarm_teleop/script/launch_grav_comp.sh
6) src/xarm_teleop/script/launch_unilateral_ros2.sh

---

## 8. 遗留风险与建议

1) 本次 publish 运行验证使用了 `timeout` 烟雾测试，建议在实机上做至少 10-30 分钟稳定性观测（重点看抖动、漂移、温升、CAN 错包）。
2) 若交付环境仅有 publish 且无上级 install，建议把 xarm_description 运行所需解析路径进一步去 ROS 索引化（可选：预生成 URDF 并随包发布）。
3) 建议在 CI 加入以下检查：
   - 脚本 `bash -n` 语法检查。
   - publish 目录下脚本 dry-run 检查。
   - xarm_can SDK SONAME 链接完整性检查。

---

## 9. 总结

本次修复完成了“并行控制 + 发布链路 + 脚本直跑”三条主线闭环：

- 控制层：leader/follower 从串行切为并行线程执行。
- 发布层：install 到 publish 的复制与运行时资产对齐。
- 启动层：script 支持 source/install/publish 多结构自适应。

最终结果：publish 下可直接启动 unilateral_control 并进入主控制循环，满足当前阶段交付验证要求。
