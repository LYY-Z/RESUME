# xarm_teleop 改造详细说明

## 1. 改造目标

xarm_teleop 的改造不是单一代码替换，而是三条主线同时推进：

1. 控制访问方式改造：从直接依赖内部 C++ 类，改为通过 xarm_can SDK C ABI 调用。
2. 发布结构改造：从“完整源码公开”改为“最小源码暴露 + 预编译动态库”。
3. 稳定性改造：解决单边遥操作的失控、启动链路和发布运行问题。

这三条主线最终在当前版本汇合成同一个交付结果：

1. publish/modules 只保留 xarm_ros2、xarm_description、xarm_teleop。
2. xarm_teleop 仅保留 unilateral 与 unilateral_ros2 两个运行入口。
3. 控制核心以 libxarm_teleop_lib.so 形式交付。

---

## 2. 改造前的问题

### 2.1 依赖层问题

改造前的 xarm_teleop 直接依赖 xarm_can 的内部 C++ 类型，例如：

1. xarm::can::socket::XArm
2. xarm::damiao_motor::MITParam
3. 一系列内部头文件与命名空间

问题是：

1. 这些类型不属于稳定对外接口。
2. 一旦发布给客户，等于直接暴露内部实现边界。
3. 上层模块与底层库强耦合，不利于 SDK 化。

### 2.2 发布结构问题

改造前的发布链路中，xarm_teleop 一度出现过以下问题：

1. publish 中同时保留过多源码。
2. prebuilt 与 src 包结构同时存在，容易触发重复包问题。
3. 启动脚本与安装目录、预编译目录、源码目录之间路径假设不统一。

### 2.3 运行稳定性问题

在单边遥操作上，曾出现多种失控表现：

1. 到零点附近后往更大角度快速运动。
2. 双臂在进入控制循环后互相牵引。
3. 发布包脚本可启动但缺库、缺权限或找错路径。

---

## 3. SDK 化改造主线

### 3.1 底层访问从 C++ API 切换到 C ABI

核心思路：

1. 底层硬件访问只通过 xarm_can_sdk.h 完成。
2. xarm_teleop 自身对外也再封一层稳定 C ABI。

改造后边界如下：

```text
调用方
  -> xarm_teleop_sdk.h
  -> libxarm_teleop_lib.so
  -> xarm_can_sdk.h
  -> libxarm_can_sdk.so
  -> CAN 与电机
```

这样做的价值：

1. 上层不再依赖 xarm_can 内部 C++ 头文件。
2. 下层可以独立演进，只要 C ABI 不变，上层就无需跟着改。
3. 交付时只需要提供头文件和 so，不需要提供控制核心源码。

### 3.2 新增 xarm_teleop SDK 接口层

关键文件：

1. include/xarm_teleop_sdk.h
2. src/xarm_teleop_sdk_impl.cpp

对外接口包括：

1. create_unilateral
2. create_bilateral
3. create_gravity_comp
4. start
5. stop
6. wait
7. destroy
8. set_joint_state_callback
9. go_home

这一层负责把原来分散在各个 main 程序里的初始化、会话管理和线程管理统一起来。

### 3.3 控制实现保留在动态库

当前控制核心并没有消失，而是被封装进 libxarm_teleop_lib.so。

封装进去的主要逻辑包括：

1. controller/control.cpp
2. controller/dynamics.cpp
3. controller/control_ros2_publisher.cpp
4. xarm_port/xarm_init.cpp
5. joint mapper 等内部实现

因此发布时可以做到：

1. 外部仍可运行。
2. 内部控制细节不直接暴露。

---

## 4. 发布架构改造主线

### 4.1 当前发布脚本策略

当前 build_publish_all.sh 的行为已经收敛到以下口径：

1. 复制 xarm_can SDK 到 publish/xarm_can/package。
2. 复制 modules 时只保留：xarm_ros2、xarm_description、xarm_teleop。
3. 在 publish/modules/src/xarm_teleop 中：
   - script 只保留 launch_unilateral.sh 和 launch_unilateral_ros2.sh
   - control 只保留 xarm_unilateral_control.cpp 和 xarm_uilateral_control_ros2.cpp
   - src 只保留 xarm_teleop_sdk_impl.cpp
   - build/install/log/.vscode 会被删除
   - prebuilt/xarm_teleop/lib/libxarm_teleop_lib.so 会被保留

### 4.2 为什么要这样裁剪

目的有三个：

1. 缩小交付面，降低客户直接接触内部控制实现的可能性。
2. 保留最小可编译、可运行、可二次开发集合。
3. 让测试面更清晰，只聚焦当前稳定交付的 unilateral 主线。

### 4.3 为什么 CMake 也要随之改造

当 publish 把 gravity_compasation.cpp 和 xarm_bilateral_control.cpp 裁掉之后，如果 CMake 仍无条件 add_executable，就会直接构建失败。

因此当前 CMakeLists.txt 已经调整为：

1. control 文件存在时才生成对应 target。
2. install(TARGETS ...) 也基于实际保留的 target 集合。

这是发布裁剪和构建逻辑配套收敛的关键一步。

---

## 5. 运行链路改造主线

### 5.1 脚本路径自适应

launch_unilateral.sh 与 launch_unilateral_ros2.sh 当前都支持多路径探测：

1. install 目录
2. publish 下 prebuilt 目录
3. modules 源码目录
4. xarm_can SDK 发布目录

它们会自动寻找：

1. xacro 文件
2. config 目录
3. xarm_can SDK so
4. xarm_teleop 安装产物或可执行文件

### 5.2 动态库路径处理

发布运行问题中，一个关键 bug 是：

1. launch_unilateral_ros2.sh 能找到 ros2 run
2. 但 ros2 run 拉起的 unilateral_control_ros2 找不到 libxarm_can_sdk.so.1

当前处理方式：

1. 启动脚本显式补充 LD_LIBRARY_PATH。
2. 发布脚本在 xarm_can/package/lib 下保证 so.1 软链接存在。

### 5.3 xarm_ros2 启动脚本配套改造

start_xarm_ros2.sh 的提示命令也已收敛到当前真实结构，不再提示去构建 multi_realsense 和 xarm_ik。

这保证了：

1. 脚本报错信息与当前发布结构一致。
2. 用户按提示操作能够真正成功。

---

## 6. 稳定性改造主线

### 6.1 失控根因一：双向同步

早期结构下，admin 线程会双向写 reference：

1. leader_reference <- follower_response
2. follower_reference <- leader_response

问题在于：

1. 它会让主臂也被从臂反向牵引。
2. 启动时任何一侧的误差都会被互相放大。
3. 系统结构更像“互相追逐”，而不是“主从跟随”。

### 6.2 失控根因二：AdjustPosition 后 response 未对齐

AdjustPosition 结束时，如果只写 reference 不写 response，就会让启动阶段存在“目标已更新、反馈未更新”的窗口。

此时 admin 首次运行一旦读取旧 response，就可能将错误目标写给 follower，直接引发大力矩跃迁。

### 6.3 当前修复策略

当前最终收敛的修复方案包括：

1. 单向同步：只允许 leader response 驱动 follower reference。
2. AdjustPosition 后同步写入 references 和 responses。
3. leader、follower、admin 三线程稳定运行。
4. 发布运行脚本、ROS2 运行脚本与 SDK 库路径对齐。

这套方案已经在当前 publish 验证中通过。

---

## 7. 当前改造结果总结

从“是否能交付、是否能运行、是否能扩展”三个维度看，当前 xarm_teleop 已达到以下状态：

### 7.1 交付层

1. 核心控制实现已隐藏在动态库中。
2. publish 只暴露最小必要入口和对外 SDK 头文件。
3. 发布结构与构建结构已对齐。

### 7.2 运行层

1. launch_unilateral.sh 可运行。
2. launch_unilateral_ros2.sh 可运行。
3. publish/modules 下 xarm_ros2、xarm_description、xarm_teleop 可统一编译。

### 7.3 开发层

1. 二次开发者可通过 xarm_teleop_sdk.h 集成。
2. 上层无需接触 control.cpp 等核心实现。
3. 内部仍可在源码工作区继续维护 bilateral、gravity 等非当前交付主线能力。

---

## 8. 后续建议

1. 继续将 bilateral 和 gravity 的发布策略单独评估，不要在当前稳定交付主线中混入未经充分验证的入口。
2. 将 CAN 映射校验和模型版本校验进一步固化到脚本中。
3. 在 CI 或交付验证流程中增加“发布后重新构建 + 启动烟雾测试”步骤，避免再次出现路径和权限问题。

---

## 9. 结论

xarm_teleop 的改造已经不只是“把一套源码换成 SDK 调用”，而是完成了：

1. 访问边界重构
2. 发布边界重构
3. 稳定性边界重构

当前版本的核心特征可以概括为一句话：

以 xarm_can SDK 为底座，以 libxarm_teleop_lib.so 为控制核心，以 unilateral 和 unilateral_ros2 为最小交付运行面，实现可交付、可运行、可二次开发的 xarm_teleop SDK 化结果。
