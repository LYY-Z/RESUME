# SDK 化改造总文档

## 1. 文档目标

本文档用于从全局视角总结 x_air 当前阶段的 SDK 化改造结果，重点回答四类问题：

1. 哪些模块历史上直接依赖原始 can 库，哪些已经切到 SDK。
2. 哪些模块需要隐藏源码，当前已经做到什么程度。
3. publish 为什么只保留三个主线模块，其余模块现在处于什么状态。
4. 当前推荐的构建、运行、交付和维护口径是什么。

这份文档不替代各模块使用手册，而是作为“总说明书”和“总入口”。

---

## 2. 模块改造总览表

下表优先回答本轮改造里最重要的三个问题：

1. 是否历史上依赖原始 can 库。
2. 是否需要隐藏源码。
3. 当前已经改造到什么程度。

| 模块 | 历史是否依赖原始 can 库 | 当前改造方式 | 是否需要隐藏源码 | 当前状态 | 是否进入当前 publish 主线 |
|---|---|---|---|---|---|
| xarm_can | 它本身就是原始 can 能力提供者 | 封装为稳定 C ABI SDK，输出 include/lib/libexec/examples | 是，内部 C++ 实现不对外暴露 | 已完成并稳定交付 | 是，以 publish/xarm_can/package 交付 |
| xarm_ros2（含 xarm_hardware / xarm_bringup / xarm_bimanual_moveit_config） | 是 | 从原始 C++ can 接口切到 xarm_can_sdk.h + libxarm_can_sdk.so；启动脚本和构建路径统一到 publish | 当前不是以“隐藏源码”为主，而是以“可统一构建”为主 | 已完成主线适配 | 是 |
| xarm_description | 否 | 不做 SDK 化，只作为 URDF/Xacro 模型依赖进入发布结构 | 否 | 已纳入统一发布 | 是 |
| xarm_teleop | 是 | 底层控制改为依赖 xarm_can SDK；对外提供 xarm_teleop_sdk.h + libxarm_teleop_lib.so；脚本和入口裁剪 | 是，核心控制实现应通过 so 隐藏 | 已完成主线 SDK 化和主线发布裁剪 | 是 |
| lerobot_collector | 是 | 由 import xarm_can 改为 import xarm_can_sdk_adapter，适配层内部通过 ctypes 调 SDK | 可选，目前重点是运行适配，不在当前最小交付主线 | 已完成 SDK 适配方案和代码切换 | 否 |
| xarm_ui | 间接依赖 | 不直接调电机 SDK，但已增加 CAN 配置脚本和 teleop 脚本的多路径查找，适配 SDK / publish / 源码三种环境 | 否 | 已完成路径适配主线 | 否 |
| xarm_ik | 否 | 不涉及 can SDK；按独立能力模块维护，未来可按 api.py + pyc + models 方式交付 | 可选，取决于是否需要保护 solver 实现 | 当前未纳入本轮 publish 主线 | 否 |
| multi_realsense | 否 | 不涉及 SDK 化，作为 ROS2 传感器模块独立维护 | 否 | 当前未纳入本轮 publish 主线 | 否 |

表中的“当前状态”结论对应的是目前仓库里已经落地的代码和脚本口径，不是未来规划。

---

## 3. 当前整体分层

从工程结构上看，当前体系可以抽象为三层。

### 3.1 底层硬件访问层

1. xarm_can

职责：

1. 统一封装 CAN 和电机访问。
2. 向上提供稳定的 C ABI。
3. 输出可独立交付的 SDK 包结构。

当前产物：

1. xarm_can_sdk.h
2. libxarm_can_sdk.so
3. libexec/setup_can_interfaces.sh、set_zero.sh 等脚本
4. C++ / Python 示例程序

### 3.2 中间运行能力层

1. xarm_ros2
2. xarm_description
3. xarm_teleop

职责：

1. xarm_ros2 提供 ros2_control、硬件接口和启动入口。
2. xarm_description 提供 URDF/Xacro、惯量和关节限制模型。
3. xarm_teleop 提供遥操作控制、对外 teleop SDK 和最小运行脚本。

### 3.3 上层集成能力层

1. lerobot_collector
2. xarm_ui
3. xarm_ik
4. multi_realsense

这些模块不是当前 publish 最小交付主线，但它们决定了系统是否能形成完整应用闭环，因此总文档中必须说明其改造状态，而不能只盯着 publish 下的三个模块。

---

## 4. 各模块改造情况说明

## 4.1 xarm_can

xarm_can 是整个 SDK 化改造的起点。

为什么必须先改它：

1. 上层多个模块历史上直接依赖原始 can 能力。
2. 如果底层仍然是源码级直接依赖，发布时就无法真正收缩暴露面。
3. 只有把这层先固化成稳定 ABI，后续 xarm_ros2、xarm_teleop、lerobot_collector 才能统一切换。

当前结果：

1. 已形成标准 SDK 目录结构。
2. 已提供头文件、so、脚本和 examples。
3. 已成为后续模块统一依赖的底座。

这意味着 xarm_can 的角色已经从“源码库”升级为“交付 SDK”。

## 4.2 xarm_ros2

xarm_ros2 的重点不是做第二层 SDK，而是把 ROS2 运行层和 xarm_can SDK 的交付结构对齐。

当前关键改造点：

1. xarm_hardware 已通过 XARM_SDK_ROOT 查找 SDK 头文件和动态库。
2. 硬件接口代码已经直接包含 xarm_can_sdk.h，而不是继续依赖原始内部 C++ 接口。
3. start_xarm_ros2.sh 已统一假设 publish/xarm_can/package 为 SDK 根目录。
4. install 缺失时的构建提示已经收敛到当前真实的 publish/modules 结构。
5. xarm_hardware 的 CMake 已预留 XARM_HARDWARE_CORE_ROOT，说明该模块后续可以切换到受保护核心实现目录，而不用重新改变上层调用方式。

这部分的核心价值是：

1. xarm_ros2 可以继续作为可编译、可调试的 ROS2 层存在。
2. 底层硬件依赖已经收敛到 SDK，而不是散落在源码里各处直接链接原始库。

## 4.3 xarm_description

xarm_description 不需要 SDK 化，因为它本质上不是硬件访问层，而是模型依赖层。

当前定位：

1. 作为 xarm_ros2 和 xarm_teleop 的共同模型依赖。
2. 进入 publish/modules，保证 xacro、URDF 和关节模型在现场仍可用。

为什么要保留它：

1. xarm_teleop 脚本运行前需要生成 URDF。
2. xarm_ros2 启动时需要机器人模型。
3. 如果不进入主线发布，运行时路径会立即断裂。

## 4.4 xarm_teleop

xarm_teleop 是本轮改造最复杂的模块，因为它同时涉及四件事：

1. 控制链路稳定性。
2. 对外 SDK 接口。
3. publish 裁剪与隐藏源码。
4. 启停与运行时行为修复。

### 4.4.1 SDK 化结果

对外当前公开的是：

1. xarm_teleop_sdk.h
2. libxarm_teleop_lib.so

SDK 接口覆盖：

1. create_unilateral
2. create_bilateral
3. create_gravity_comp
4. start / stop / wait / destroy / is_running
5. get_last_error / version
6. set_joint_state_callback / go_home

### 4.4.2 源码隐藏结果

当前主线目标是：

1. publish/modules/src/xarm_teleop/script 只保留对外交付脚本。
2. control 只保留必要入口 cpp。
3. src 只保留 xarm_teleop_sdk_impl.cpp。
4. 核心控制实现通过 libxarm_teleop_lib.so 提供。

也就是说，xarm_teleop 是当前最明确需要“隐藏核心源码”的模块。

### 4.4.3 控制稳定性结果

xarm_teleop 之前最典型的问题是失控。

已经明确的主线结论：

1. 双向同步结构会把 leader 和 follower 形成正反馈风险。
2. 当前主线方案已经改成单向同步，即 leader response -> follower reference。
3. AdjustPosition 后 reference 和 response 的对齐必须保证一致，否则进入控制环时会把错误状态继续放大。

因此，当前 SDK 化后的稳定主线不是简单“封装成 SDK”，而是“边稳定控制逻辑，边固定交付边界”。

### 4.4.4 最近一次运行时修复：Ctrl+C 无法正常退出

此前两个主线脚本对应的入口程序存在一个典型问题：

1. Ctrl+C 后表面上捕获到了信号。
2. 但程序没有正常退出，往往需要强制关闭终端。

根因不是 shell 脚本本身，而是入口程序内部把 xarm_teleop_stop 放到了信号处理函数里直接执行。

问题本质：

1. xarm_teleop_stop 内部会 join 控制线程并执行资源回收。
2. 这类操作放在 SIGINT 信号处理上下文中并不安全。
3. 主线程原本又在 wait 或 spin，容易形成收口不完整甚至看似卡死的现象。

当前修复方式：

1. 信号处理函数只负责设置停止标志。
2. 主线程轮询停止标志或运行状态。
3. 在主线程安全上下文中统一执行 stop 和 destroy。

这个修复已经在 xarm_teleop 的命令行入口和 ROS2 入口中落地，属于本轮真实代码修改的一部分。

## 4.5 lerobot_collector

lerobot_collector 的重点不是隐藏源码，而是把“直接依赖 Python 扩展”改为“依赖 SDK 适配层”。

当前改造结果：

1. xarm_deploy_direct.py 已改为 import xarm_can_sdk_adapter as oa。
2. xarm_can_sdk_adapter.py 内部通过 ctypes 绑定 libxarm_can_sdk.so。
3. 启动时可通过 XARM_SDK_ROOT 自动解析 SDK 路径。

这意味着：

1. lerobot_collector 已经摆脱对原始 Python 扩展的硬绑定。
2. 它虽然不在当前 publish 主线，但已经具备沿 SDK 主线继续维护的条件。

## 4.6 xarm_ui

xarm_ui 并不直接调用电机控制 SDK，但它在系统里承担“操作入口”的角色，所以它也必须适配 SDK 化后的路径变化。

当前改造结果：

1. app.py 已增加 find_can_setup_script()，按 SDK 安装路径、publish 路径、源码路径依次查找 CAN 配置脚本。
2. teleop 脚本目录也已经改为“优先 publish，回退源码”的双路径选择。

这说明 xarm_ui 的改造目标不是封装硬件，而是让它在三种环境中都能找到正确入口：

1. 开发源码环境。
2. SDK 安装环境。
3. publish 交付环境。

## 4.7 xarm_ik

xarm_ik 不直接依赖 can 库，也不属于 SDK 化的核心对象。

但它仍然需要在总文档中说明状态，因为它属于当前系统的重要能力模块。

当前状态：

1. 不涉及 xarm_can SDK 迁移。
2. 可作为独立 Python 能力模块维护。
3. 若未来需要交付，可采用“公开 api.py + 保留模型资源 + 隐藏 solver.py 源码”的方式继续收口。

换句话说，xarm_ik 不是“当前必须改”的模块，但它是“当前已经有明确交付思路”的模块。

## 4.8 multi_realsense

multi_realsense 同样不依赖 can SDK。

当前状态：

1. 保持为独立 ROS2 传感器模块。
2. 目前不纳入 publish 最小主线。
3. 主要因为它属于可选传感器能力，而不是当前交付必须具备的底线能力。

---

## 5. 当前 publish 架构设计

当前 publish 架构遵循三个原则：

1. 最小暴露面。
2. 统一构建面。
3. 明确运行面。

当前主线结构是：

```text
publish/
  xarm_can/
    package/
  modules/
    src/
      xarm_ros2/
      xarm_description/
      xarm_teleop/
    install/
```

为什么只保留这三个 modules：

1. xarm_ros2 是 ROS2 运行主线。
2. xarm_description 是模型依赖。
3. xarm_teleop 是当前最关键的业务主线和对外交付控制能力。

为什么暂不把 xarm_ui、xarm_ik、lerobot_collector、multi_realsense 都塞进当前主线：

1. 它们会扩大构建面和测试面。
2. 它们当前并不是最小交付必需条件。
3. 先把主线收稳，再决定是否为这些模块设计独立发布包，更符合当前阶段的工程目标。

---

## 6. 当前推荐的构建与验证流程

## 6.1 SDK 层验证

1. 检查 publish/xarm_can/package/include 和 lib 是否齐全。
2. 确认 libxarm_can_sdk.so 和 libxarm_can_sdk.so.1 可用。
3. 运行或编译 SDK examples 做最小链路验证。

## 6.2 ROS2 层验证

1. 在 publish/modules 下统一执行 colcon build。
2. 设置 XARM_SDK_ROOT 指向 publish/xarm_can/package。
3. 运行 start_xarm_ros2.sh，确认硬件接口和控制器能够拉起。

## 6.3 Teleop 层验证

1. 先运行 launch_unilateral.sh。
2. 再运行 launch_unilateral_ros2.sh。
3. 检查控制链路、回调能力和退出行为是否正常。
4. 特别确认 Ctrl+C 能触发正常 stop/destroy，而不是只能强制关闭终端。

## 6.4 上层模块验证

对于不在 publish 主线中的模块，建议分别独立验证：

1. lerobot_collector：重点验证 SDK 适配层是否能正确找到 so 并完成 create/init/control。
2. xarm_ui：重点验证脚本路径查找是否正确，尤其是 CAN 配置脚本和 teleop 启动脚本。
3. xarm_ik：重点验证 Python API 是否可导入、模型文件是否完整。
4. multi_realsense：重点验证相机节点和话题链路，不要和 teleop 主链混在一起排障。

---

## 7. 当前阶段结论

到目前为止，x_air 的 SDK 化改造已经形成了清晰主线：

1. 用 xarm_can SDK 固定底层硬件访问边界。
2. 用 xarm_ros2 和 xarm_description 固定 ROS2 运行边界。
3. 用 xarm_teleop SDK 和 so 封装固定遥操作业务边界。
4. 用 lerobot_collector 和 xarm_ui 的路径/接口适配，把上层应用逐步收拢到 SDK 体系。

同时，也已经明确了当前阶段不应该做的事：

1. 不要为了“看起来完整”而把所有模块都塞进当前 publish 主线。
2. 不要重新回到直接依赖原始 can 源码接口的方式。
3. 不要在 xarm_teleop 还承担对外交付职责时继续暴露核心控制源码。

因此，当前 SDK 化改造的核心成果不是“把几个文件挪了位置”，而是建立了下面这套稳定边界：

1. 底层能力可交付。
2. 中层运行可统一构建。
3. 核心业务可隐藏实现。
4. 上层模块可逐步接入而不再破坏底层边界。

这就是当前版本最重要的工程价值。
