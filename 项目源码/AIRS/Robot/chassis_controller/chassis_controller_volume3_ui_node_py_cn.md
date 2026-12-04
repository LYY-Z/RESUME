# 第3卷：ui_node.py 近似逐行精讲（可视化/调参/交互全链路）

> 目标：看懂 `scripts/ui_node.py`，能独立做“可视化 + 在线调参 + 数据录制”闭环调试。

---

## 1. 这个文件的定位

`ui_node.py` 是 `chassis_controller` 的“工程化前端”，它不是控制器本体，但它让控制系统可观测、可调、可记录。

它做了 5 件大事：

1. 订阅 ROS 状态
2. 渲染 MuJoCo 数字孪生
3. 实时画曲线
4. 在线改 PID 与其他参数
5. 键盘发控制命令 + 工具栏录制

一句话：控制系统的“操作台”。

---

## 2. 文件结构总览

这份脚本体量很大，但结构清晰。你可以按类分层看：

1. 数据接收层：`RobotStateReceiver`
2. 仿真渲染层：`MujocoSimulationThread`、`MujocoViewport`、`MujocoSimulationWidget`
3. 曲线展示层：`HistoryBuffer`、`PlottingWidget`
4. 参数交互层：`PIDControlWidget`
5. 人机控制层：`KeyboardController`、`KeyboardControlWidget`
6. 总装层：`MainWindow`

---

## 3. 顶部导入区：你该知道什么

导入模块分为 6 类：

1. 基础：`sys/time/threading/pathlib/deque`
2. 数学：`numpy`、`transforms3d`
3. 仿真：`mujoco`
4. ROS：`rospy` + 各类 msg/srv
5. Qt：`PyQt5 Widgets/Core/Gui/OpenGL/Chart`
6. 外设：`pynput.keyboard`

设计思路：
- “显示、控制、通信、数据”全部在一个窗口中打通。

---

## 4. 关键类逐个拆解

## 4.1 HistoryBuffer（历史缓存）

最简单也最重要的工具类：

- 内部用 `deque(maxlen=...)`
- `push(value)` 追加
- `get_data()` 返回列表

用途：
- 给曲线控件提供滚动时间窗口数据。

## 4.2 RobotStateReceiver（ROS数据接收桥）

职责：
- 把 ROS 回调转成 Qt 信号。

关键成员：
- `last_imu_data`、`last_joint_state_data`、`last_joint_command_data`
- `last_controller_vel_data`、`last_controller_pos_data`
- `yaw_bias`

关键回调：

1. `_imu_callback`
- 提取时间戳、姿态四元数、角速度、加速度
- 发出 `imu_updated`

2. `_joint_state_callback`
- 提取关节位置/速度/力矩
- 发出 `joint_state_updated`

3. `_joint_command_callback`
- 记录控制命令（用于“状态-命令同图显示”）

4. `_controller_vel_callback` / `_controller_pos_callback`
- 记录控制器估计速度/位置并发信号

5. `reset_yaw_bias`
- 把当前临时 yaw 作为偏置

新手重点：
- Qt GUI 线程不应该做 ROS 复杂逻辑，信号槽是解耦关键。

## 4.3 MujocoSimulationThread（仿真线程）

很短但关键：

- 独立线程循环 `mj_forward()`。
- `stop()` 安全停止线程。

作用：
- 把仿真推进和 UI 绘制解耦，避免界面卡顿。

## 4.4 MujocoViewport（OpenGL显示）

职责：
- 真正绘制 MuJoCo 场景。

关键点：

1. 鼠标交互
- 左键旋转、右键平移、中键缩放。

2. OpenGL生命周期
- `initializeGL()` 建渲染上下文
- `resizeGL()` 更新窗口尺寸
- `paintGL()` 每帧更新场景并渲染

3. 定时刷新
- `QTimer` 60Hz 触发 `update()`

## 4.5 MujocoSimulationWidget（仿真容器）

职责：
- 组织模型加载、视角、关节映射、状态更新。

关键过程：

1. `init_mujoco()`
- 从 XML 加载模型。
- 找到关键关节 ID（base、ball、wheel1/2/3）。
- 启动仿真线程。

2. `update_from_robot_state(...)`
- 用 ROS 数据改写 MuJoCo `qpos`：
  - IMU 姿态 -> base 姿态
  - 控制器位置估计 -> base/ball 平移
  - 关节状态 -> wheel 关节角

意义：
- 形成“真机状态驱动数字孪生”的效果。

## 4.6 PlottingWidget（实时曲线）

职责：
- 创建并维护多张实时曲线图。

初始化流程：

1. 读取 `plot_chart.yaml`
2. 为每张图建立 `QChart + QLineSeries + Axis`
3. 创建数据缓冲（姿态、速度、加速度、关节速度等）

更新流程：

1. `update_plots(...)` 收到新数据就 push 到缓冲。
2. `_update_all_charts()` 定时把窗口内的新点追加到系列。
3. 同时滚动 X 轴时间窗并清除过期点。

工程细节：
- `series.setUseOpenGL(True)` 提高大量点绘制效率。

## 4.7 PIDControlWidget（在线调参面板）

职责：
- 提供可视化输入框，调用 ROS 服务更新参数。

结构：

1. 6 组 PID（X/Y/Roll/Pitch/Yaw/WheelVelocity）
2. 1 组 Other（t2v/tff_g/tff_a）

提交流程：

1. 读取 spinbox 数值。
2. 组装 `SetPidParamsRequest` 或 `SetOtherParamsRequest`。
3. 调服务。
4. 用状态栏信号返回结果。

重点：
- UI 是参数入口，但最终生效在控制节点。

## 4.8 KeyboardController（键盘速度控制）

职责：
- WASD/QE 发 `/cmd_vel`。

内部机制：

1. `pynput` 监听按下/释放。
2. 用集合记录当前按住的按键。
3. `QTimer` 周期计算速度向量并发布。

优点：
- 相比 key press 事件直发，这种“定时合成”更平滑。

## 4.9 KeyboardControlWidget（键盘状态展示）

职责：
- 显示当前目标速度 x/y/theta。

本质：
- 一个轻量读数面板。

## 4.10 MainWindow（总装与工作流）

这是全文件核心总装器。

它做的事：

1. 路径与目录初始化
- 机器人模型路径
- 录制目录 `saves/state`
- 参数目录 `saves/pid`

2. UI布局
- 上半：MuJoCo + 曲线
- 下半：PID 面板 + 键盘控制
- 顶部工具栏：录制、使能、去使能、保存参数、加载参数

3. ROS初始化
- 构建 `RobotStateReceiver`
- 连接信号到槽函数（`on_imu_received` 等）
- 构建 `enable_controller` 服务客户端

4. 数据录制
- `start_recording()` 新建 CSV
- `stop_recording()` 关闭文件

5. 控制器使能/去使能
- 调用 `/enable_controller` 服务
- 成功后更新状态栏、刷新 yaw bias

6. 参数保存/加载
- 保存当前 UI 参数到时间戳 YAML
- 同步覆盖默认 `pid_params.yaml`
- 启动时自动加载

---

## 5. 关键函数逐步理解（新手最常问）

## 5.1 `on_imu_received`

做三件事：

1. 把 IMU 数据推给 MuJoCo 视图。
2. 推给曲线缓存。
3. 若正在录制，则写 CSV。

## 5.2 `on_joint_state_received`

同样三件事：

1. 更新 MuJoCo。
2. 更新曲线（并可叠加命令曲线）。
3. 写 CSV。

## 5.3 `toggle_recording/start_recording/stop_recording`

工作流很标准：
- 点一次开始，生成带时间戳文件。
- 再点一次停止并关闭句柄。

## 5.4 `enable_controller/disable_controller`

- 请求服务开关控制器。
- 成功时更新状态并提示。

## 5.5 `save_pid_params/load_pid_params`

- 保存：从 UI 取值 -> YAML。
- 加载：从 YAML 读值 -> UI。

这让“调参结果可复现”。

---

## 6. 这个文件体现了哪些技术能力

可以提炼为 8 个能力标签：

1. ROS + Qt 事件桥接
2. 多线程仿真渲染
3. 实时曲线绘制与窗口化缓存
4. 参数服务化与在线调参
5. 数字孪生联动
6. 录制与实验复现链路
7. 人机输入（键盘）控制闭环
8. 工具化工程思维（可视化 + 可调 + 可留痕）

---

## 7. 常见坑与排查建议

1. UI启动报模型路径错误
- 检查 `mjcf_path` 参数拼接是否正确。

2. 服务调用失败
- 先确认控制节点是否已启动并 `advertiseService`。

3. 曲线不更新
- 看 `RobotStateReceiver` 是否收到对应 topic。

4. MuJoCo 画面卡
- 关闭阴影/反射。
- 检查 OpenGL 环境。

5. 录制文件为空
- 检查 `is_recording` 状态与写入路径权限。

---

## 8. 简历表达（专门针对本文件）

你可以写成：

“负责机器人控制可视化与调参平台开发（PyQt5 + ROS），实现状态订阅、数字孪生联动、实时曲线、参数在线下发、实验数据录制与参数持久化，构建从控制算法到调试工具的一体化闭环，显著提升现场调试效率与问题定位速度。”

---

## 9. 本卷结语

`ui_node.py` 不是“花里胡哨的界面脚本”，它是控制工程落地的生产力工具。

看懂它，你会从“会写控制器”升级到“会搭控制系统工作台”。
