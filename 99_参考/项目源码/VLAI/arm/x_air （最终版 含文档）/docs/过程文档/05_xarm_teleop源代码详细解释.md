# xarm_teleop 源代码分析说明

## 1. 文档目标

本文档聚焦两个问题：

1. 当前 xarm_teleop 的源码结构、调用链和状态流是什么。
2. SDK 化之后，哪些逻辑保留在源码中，哪些逻辑已经转入预编译动态库。

本文不是使用手册，而是帮助开发者理解代码控制面和发布面之间的关系。

---

## 2. 当前源码结构

```text
src/xarm_teleop/
  CMakeLists.txt
  package.xml
  include/
    xarm_teleop_sdk.h
  config/
    leader.yaml
    follower.yaml
  control/
    gravity_compasation.cpp
    xarm_bilateral_control.cpp
    xarm_communication_test.cpp
    xarm_uilateral_control_ros2.cpp
    xarm_unilateral_control.cpp
  script/
    launch_bilateral.sh
    launch_grav_comp.sh
    launch_unilateral.sh
    launch_unilateral_ros2.sh
  src/
    xarm_teleop_sdk_impl.cpp
    xarm_constants.hpp
    robot_state.hpp
    yamlloader.hpp
    periodic_timer_thread.hpp
    controller/
      control.cpp
      control.hpp
      dynamics.cpp
      dynamics.hpp
      control_ros2_publisher.cpp
    xarm_port/
      xarm_init.cpp
      xarm_init.hpp
      joint_mapper.cpp
```

发布后并不会保留这整套源码，而是裁剪为更小的运行面。但理解原始源码结构仍然很重要，因为绝大多数行为仍由这些文件定义。

---

## 3. 代码角色划分

### 3.1 include/xarm_teleop_sdk.h

这是唯一对外公开的头文件。

职责：

1. 定义不透明句柄 xarm_teleop_handle_t。
2. 定义 create/start/stop/wait/destroy 等 C ABI 接口。
3. 定义 joint state callback 和 go_home 扩展接口。

意义：

1. 让二次开发者不必依赖内部 C++ 类。
2. 让发布包可以隐藏 controller 和 xarm_port 实现。

### 3.2 src/xarm_teleop_sdk_impl.cpp

这是 SDK 化后的核心会话管理层。

职责：

1. 持有 TeleopSession。
2. 负责创建和销毁底层 CAN 句柄。
3. 负责初始化 Dynamics、RobotSystemState、Control。
4. 负责启动和停止 leader、follower、admin 三个线程。
5. 负责单向同步逻辑 sync_references。

这是当前发布包中仍保留在 src 目录里的唯一 cpp。

### 3.3 src/controller/control.cpp

这是控制核心实现文件。

职责：

1. 读取关节反馈。
2. 计算重力、科氏项、摩擦补偿。
3. 生成 MIT 控制指令。
4. 执行 unilateral_step 和 bilateral_step。
5. 执行 AdjustPosition 对齐动作。

虽然在 publish 中被隐藏，但运行时的 libxarm_teleop_lib.so 就是由这部分逻辑构建而成。

### 3.4 src/xarm_port/xarm_init.cpp

职责：

1. 封装 xarm_can SDK 初始化流程。
2. 统一初始化 arm motors 和 gripper motor。
3. 统一 enable_all、callback mode 和首次 recv。

这层可以理解为“控制逻辑”和“底层 SDK”之间的适配层。

### 3.5 control 目录

control 目录中的 cpp 不保存核心控制算法，而是保存各类 main 入口。

当前最重要的两个入口：

1. xarm_unilateral_control.cpp
2. xarm_uilateral_control_ros2.cpp

这两个文件决定了：

1. 如何解析启动参数。
2. 如何创建 Control 对象。
3. 如何进入单边控制循环。
4. ROS2 版本如何创建节点和服务。

---

## 4. 单边遥操作调用链

### 4.1 非 ROS2 版本

调用链可以简化为：

```text
launch_unilateral.sh
  -> unilateral_control
    -> XArmInitializer::initialize_xarm
    -> Dynamics(leader_urdf / follower_urdf)
    -> Control(leader)
    -> Control(follower)
    -> AdjustPosition
    -> leader/follower/admin 三线程循环
```

### 4.2 ROS2 版本

```text
launch_unilateral_ros2.sh
  -> ros2 run xarm_teleop unilateral_control_ros2
    -> 创建 Control 对象
    -> 创建 UnilateralControlNode
    -> 注册 /robot_go_home 服务
    -> 启动 leader/follower/admin 三线程
    -> spin ROS2 节点
```

与非 ROS2 版本相比，主要新增的是节点、服务与回调能力，控制本体仍然走同一套 Control 与 session 逻辑。

---

## 5. 三线程模型

当前 SDK 版的核心结构是三线程：

1. leader_worker
2. follower_worker
3. admin_worker

各线程职责如下：

### 5.1 leader_worker

执行 leader_ctrl->unilateral_step()。

核心工作：

1. 从 leader 侧读取实际状态。
2. 计算 leader 的重力补偿和摩擦补偿。
3. 将最新反馈写入 leader_state response。

### 5.2 follower_worker

执行 follower_ctrl->unilateral_step()。

核心工作：

1. 读取 follower 自身反馈。
2. 读取 follower 当前的 reference。
3. 以位置方式跟随 leader 注入的目标。

### 5.3 admin_worker

执行 sync_references()。

当前版本的关键行为：

1. 读取 leader response。
2. 将 leader response 写入 follower reference。
3. 不再把 follower response 反写给 leader。

这正是当前失控修复的核心。

---

## 6. RobotSystemState 与 reference/response

控制系统内部最关键的数据不是单个电机，而是整组 reference 与 response。

可以把它理解为：

1. response：当前硬件真实反馈
2. reference：控制器当前追踪目标

单边控制的基本数据流：

```text
leader actual state
  -> leader response
  -> admin sync_references
  -> follower reference
  -> follower unilateral_step
  -> follower mit command
```

如果 response 初始化错误，或者 reference 在启动时被错误覆盖，就会直接触发大力矩跳变。

---

## 7. AdjustPosition 为什么重要

AdjustPosition 是控制真正开始前的对齐动作。

职责：

1. 让双臂回到约定初始状态。
2. 让 follower 在进入正式控制前与 leader 对齐。

当前已确认的一个关键修复点就是：

1. AdjustPosition 结束时不仅要 set_all_references。
2. 还要 set_all_responses。

否则后续 admin 首次运行时，会读到 reference 已更新、response 仍旧值的状态，从而把错误目标写入 follower。

---

## 8. 为什么单向同步能解决 SDK 版失控

老源码和早期 SDK 版都存在双向同步：

```text
leader_reference <- follower_response
follower_reference <- leader_response
```

这个结构的问题是：

1. leader 和 follower 会互相追逐。
2. 任何一侧的漂移、补偿误差、延迟都会被放大。
3. 启动阶段最容易把临时误差注入成正式目标。

改成单向后：

```text
follower_reference <- leader_response
```

系统语义变成：

1. leader 只负责表达操作者意图。
2. follower 只负责跟随 leader。
3. leader 不再被 follower 的状态反向牵引。

这让控制结构更接近真正的“主从单边遥操作”。

---

## 9. 为什么 x_air_chage 看起来像老源码却更稳定

静态对比后，结论不是“它的框架更先进”，而是“它落在了更稳定的参数和模型区间”。

当前已确认差异：

1. leader 首关节重力补偿比例不同。
2. 默认 CAN 映射不同。
3. xarm_description 的动力学、运动学和 joint limits 参数成体系不同。

因此：

1. x_air_chage 能跑，不代表双向同步正确。
2. 它更像是在当前硬件与接线下恰好较稳定。
3. 从结构风险上看，当前 SDK 单向同步仍然更合理。

---

## 10. 发布后源码与运行时的关系

publish 下隐藏源码后，开发者常见困惑是：

1. 控制逻辑不在 publish 源码里了，程序怎么还能跑？

答案是：

1. 控制核心已经被编进 libxarm_teleop_lib.so。
2. publish 中保留的 control cpp 只是构建 main 入口所需的最小集合。
3. publish 中保留的 script 是启动入口。
4. publish 中保留的 include/xarm_teleop_sdk.h 是对外开发接口。

因此，publish 的运行面可以概括成：

```text
脚本
  -> main 入口 cpp
  -> libxarm_teleop_lib.so
  -> libxarm_can_sdk.so
```

---

## 11. 当前源码阅读建议

如果要快速理解整个模块，建议按以下顺序读：

1. include/xarm_teleop_sdk.h
2. src/xarm_teleop_sdk_impl.cpp
3. src/controller/control.cpp
4. control/xarm_unilateral_control.cpp
5. control/xarm_uilateral_control_ros2.cpp
6. script/launch_unilateral.sh
7. script/launch_unilateral_ros2.sh

这样可以先建立“对外接口 -> 会话管理 -> 控制核心 -> 入口 main -> 启动脚本”的完整链路。

---

## 12. 总结

当前 xarm_teleop 的源码结构可以概括为三层：

1. 对外 SDK 层：xarm_teleop_sdk.h
2. 会话与控制层：xarm_teleop_sdk_impl.cpp + control.cpp
3. 启动入口层：control/*.cpp + script/*.sh

发布时保留的是最小运行面，隐藏的是控制核心实现。理解这一点之后，源码分析、发布验证和二次开发三者就能统一到同一套架构认知上。
