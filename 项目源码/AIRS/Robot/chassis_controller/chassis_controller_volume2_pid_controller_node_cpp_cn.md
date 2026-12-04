# 第2卷：pid_controller_node.cpp 近似逐行精讲（新手版）

> 目标：把 `src/pid_controller_node.cpp` 讲到“你能自己改参数、改流程、定位问题”。
>
> 阅读建议：一边看本文，一边打开源码同步对照。

---

## 1. 这个文件在系统里的角色

`pid_controller_node.cpp` 是 C++ 主控节点，负责完整闭环控制：

1. 读传感器：`/imu/data`、`/chassis_state_topic`
2. 收控制目标：`/cmd_vel`
3. 做状态估计与串级 PID
4. 通过逆运动学得到 3 个轮子的目标速度
5. 发布到 `/chassis_cmd_topic`

一句话：这是球形底盘平衡与运动控制的“大脑”。

---

## 2. 文件结构总览（先看地图）

源码可以分为 8 个块：

1. 头文件与命名空间工具
2. `PIDControllerNode` 类成员（参数、状态、ROS接口）
3. 构造函数（装配阶段）
4. 配置读取与模块初始化
5. ROS 回调（传感器和指令输入）
6. 使能/参数服务
7. `controlLoop` 控制主循环
8. `main()` 节点入口

你真正要吃透的是第 4、5、7 块。

---

## 3. 头文件与工具函数（文件前部）

## 3.1 include 区域在干什么

你会看到这些头文件：

- ROS 基础：`ros/ros.h`
- 消息：`sensor_msgs/Imu`、`sensor_msgs/JointState`、`geometry_msgs/Twist`、`geometry_msgs/Pose2D`
- 服务：`std_srvs/SetBool`、`chassis_controller/SetOtherParams`
- 自定义消息：`chassis_controller/semotorCommand`
- 自定义库：`filters.h`、`pid_controller.h`

说明：
- 这个文件没有直接写底层 CAN，而是通过发布消息交给驱动层去做。

## 3.2 `tf::quaternionToEuler(...)`

源码在文件前部自己实现了四元数转欧拉角函数（替代 transforms3d）。

逐步看：

1. 先算 roll 的 `sinr_cosp/cosr_cosp`，再 `atan2`。
2. pitch 用 `asin`，但先做 `|sinp|>=1` 的钳制，防止数值超界。
3. yaw 同样用 `atan2`。

为什么这样写：
- 四元数稳定，欧拉角直观；控制器里 roll/pitch/yaw 误差更容易理解。

---

## 4. 类成员：你必须认识的变量

`class PIDControllerNode` 内有几类成员。

## 4.1 模型与控制参数

- `R`：球半径
- `r`：轮半径
- `fk`：正运动学矩阵（轮速 -> 机体运动）
- `ik`：逆运动学矩阵（机体控制量 -> 轮子速度）

PID 参数结构体：
- `PIDParams { Kp, Ki, Kd, i_clamp, o_clamp }`
- 分别有 `x/y/roll/pitch/yaw/wheel` 六组

## 4.2 目标状态（期望值）

- `x_d_, y_d_`：目标位置
- `vx_d_, vy_d_`：目标速度
- `yaw_d_, yaw_angular_d_`：目标偏航与目标角速度
- `roll_d_, pitch_d_`：外环算出来的姿态目标

## 4.3 实际状态（反馈值）

- 姿态：`roll_, pitch_, yaw_`
- 角速度：`roll_angular_ ...`
- 位置速度：`x_, y_, vx_, vy_`

## 4.4 ROS对象

- 发布器：`cmd_pub_`、`vel_pub_`、`pos_pub_`
- 订阅器：IMU、JointState、cmd_vel
- 服务：使能服务、其他参数服务

## 4.5 功能对象

- 滤波器：`ImuFilter`、`JointStateFilter`、`SemotorCommandFilter`
- 控制器：6 个 `PIDController`

---

## 5. 构造函数：节点如何“组装”起来

构造函数里按顺序做 5 件事：

1. 先给全部成员一个初值（防止野值）。
2. `readConfig()`：读 YAML 参数。
3. `initializeControllers()`：按配置实例化 PID。
4. `initializeFilters()`：创建滤波器。
5. `initializeROS()`：把话题和服务连起来。

最后打印当前控制模式：
- `mode=0` 阻抗
- `mode=1` 速度
- `mode=2` 位置

新手理解：
- 构造函数本质是“把控制器焊接完毕”，不是执行控制。

---

## 6. 配置读取：readConfig() 详解

## 6.1 读取标量

- 从参数服务器读 `R/r`。

## 6.2 读取二维矩阵 `fk/ik`

用了 `XmlRpc::XmlRpcValue`，逻辑是：

1. 判断参数是不是数组。
2. 每行是不是数组。
3. 每个元素是不是数字（double/int）。
4. 逐项 push 到 `std::vector<std::vector<double>>`。

为什么写这么啰嗦：
- 防止 YAML 格式错误直接把控制器跑崩。

## 6.3 读取 PID 参数

用 lambda `loadPID(...)` 把重复代码收敛。

每一环都读取：
- `Kp/Ki/Kd`
- `i_clamp/o_clamp`

最后读取 `Others`：
- `K_t2v_`（控制量到轮速比例）
- `K_tff_g_`、`K_tff_a_`

---

## 7. 控制器初始化：initializeControllers()

每个 `PIDController` 被创建时传入：

1. 三个增益
2. `dt`
3. 积分限幅
4. 输出限幅
5. 是否角度环（roll/pitch/yaw 是 true）
6. 对应服务名（如 `/RollLoop/set_parameters`）

这一步的意义：
- 把“配置参数”变成“可运行对象”。
- 顺便让每个环都支持在线改参。

---

## 8. 滤波器初始化：initializeFilters()

当前策略：
- IMU 角速度 cutoff ≈ 0.8Hz
- 轮速 cutoff ≈ 0.8Hz

创建：
- `ImuFilter(gyro_cutoff, ... , freq_)`
- `JointStateFilter(3, ... wheel_cutoff ... )`
- `SemotorCommandFilter(3, ... wheel_cutoff ... )`

说明：
- 低通频率偏低会更稳但更迟钝；偏高会更灵敏但更抖。

---

## 9. ROS 初始化：initializeROS()

发布器：
- `/chassis_cmd_topic`：发给驱动层
- `/controller_vel`：调试速度
- `/controller_pos`：调试位置

订阅器：
- `/imu/data`：姿态
- `/chassis_state_topic`：轮子状态
- `/cmd_vel`：上层控制目标

服务：
- `/enable_controller`：开关控制器
- `/other/set_parameters`：更新 `t2v/tff`

最后调用 `enable(false)`：
- 启动默认不使能，强调安全。

---

## 10. 输入回调详解

## 10.1 imuCallback

- 收到 IMU 后进 `imu_filter_`。
- 不直接控制，只更新最新滤波状态。

## 10.2 jointCallback

- 收到轮状态后进 `wheel_state_filter_`。

## 10.3 cmdVelCallback

这是“目标生成器”。

逻辑：

1. `yaw_angular_d_` 用一阶平滑追踪 `msg.angular.z`。
2. `yaw_d_ += angular_z * cmd_dt_`（积分得到目标偏航角）。
3. `vx_d_ / vy_d_` 平滑追踪线速度。
4. 把速度增量经 `body2World2D` 转到世界系后积分，得到 `x_d_ / y_d_`。

新手理解：
- 这里不是直接给电机，是把“遥控速度”变成“控制器目标轨迹”。

---

## 11. 服务回调详解

## 11.1 enableServiceCallback

- 调 `enable(req.data)`。
- 成功返回 `success=true`。

## 11.2 setParamsServiceCallback

- 更新 `K_t2v_ / K_tff_g_ / K_tff_a_`。

注意：
- 这是“控制策略参数”，不是 PID 三项。

---

## 12. 输出命令封装：setVelocityCommand()

分模式封装 `semotorCommand`：

1. `mode_==0`（阻抗）
- 填 `p_des/v_des/p_kp/p_kd/t_ff/id`

2. `mode_==1`（速度）
- 填 `v_des/v_kp/v_ki/id`

之后做 `semotor_command_filter_` 再发布。

`setZeroVelocityCommand()` 同理，只是都置零。

---

## 13. 使能流程：enable(bool)

## 13.1 通用前置

- 调 `reset()` 清状态与控制器内部状态。

## 13.2 enable=true

1. 等待首帧 IMU + JointState。
2. 若超时给 warning（但继续）。
3. 用首帧 yaw 设 `yaw_bias_`。
4. `enabled_=true`。

## 13.3 enable=false

1. 下发零速。
2. `enabled_=false`。

工程意义：
- 防止传感器未就绪就开始控制导致冲击。

---

## 14. 坐标变换函数

- `body2World2D(x,y)`
- `world2Body2D(x,y)`

本质是二维旋转变换，旋转角用当前 `yaw_`。

---

## 15. controlLoop：最核心逐步讲解

这个函数每个周期执行一次（`1/freq_`）。

## 第1步：退出条件

- 未使能 -> return
- 没有 IMU 或轮状态 -> warning + return

## 第2步：姿态更新

1. 从 IMU 四元数算 `roll/pitch/yaw`。
2. 减去 bias 得到控制用姿态。
3. 做跌倒保护：`|roll|>0.5` 或 `|pitch|>0.5` 时 reset 并 return。

## 第3步：速度与位置估计

1. 取轮速向量 `joint_velocities`。
2. `angular = fk * joint_velocities`。
3. 计算机体速度：
- `vx_ = -R * angular[1]`
- `vy_ =  R * angular[0]`
4. 用 `body2World2D(v*dt)` 积分到 `x_/y_`。
5. 发布 `/controller_vel` 和 `/controller_pos`。

## 第4步：位置外环

1. 把当前位置和目标位置都转到 body 坐标系。
2. `roll_d_ = - y_controller_(...)`
3. `pitch_d_ =  x_controller_(...)`

直觉：
- 你想往前走，需要给一个前倾角；想往侧向走，需要给对应侧倾角。

## 第5步：姿态内环

1. 取 IMU 角速度 `roll_angular_/pitch_angular_/yaw_angular_`。
2. 算三个控制量：
- `tau_roll`
- `tau_pitch`
- `tau_yaw`

## 第6步：逆运动学分配

1. `angular_cmd = {tau_roll, tau_pitch, tau_yaw}`
2. `desired_motor_velocities = ik * angular_cmd`
3. 再乘 `K_t2v_`

## 第7步：限幅

- 若范数大于轮速上限，按比例缩放向量。

## 第8步：发布命令

- `setVelocityCommand(action)`

这就完成一次闭环控制迭代。

---

## 16. main() 入口

逻辑很标准：

1. `ros::init(...)`
2. 从私有参数读取 `mode/freq/cmd_freq/cmd_smooth`
3. 创建 `PIDControllerNode`
4. `run()`：注册定时器并 `ros::spin()`

---

## 17. 你可以立刻做的3个改造（练手）

1. 增加日志：在 `controlLoop` 打印外环输出和内环输出。
2. 增加保护：命令突变时加入斜坡限制。
3. 增加诊断话题：发布各环误差，便于画图调参。

---

## 18. 面试时如何讲这一个文件

可用 30 秒版本：

“我负责底盘主控制节点，核心是串级 PID：位置外环生成目标姿态，姿态内环输出控制量，再通过逆运动学分配到 3 个轮子。代码里实现了 IMU/轮速融合、坐标变换、限幅保护、使能安全策略和在线参数服务化，支持现场快速调参与稳定性优化。”

可用 90 秒版本补充：

- 为何要先 body/world 坐标转换。
- 为何要首帧 bias 和失稳保护。
- `fk/ik` 的作用和调错表现（方向反了会立刻发散）。

---

## 19. 本卷结语

你如果能把本卷内容讲顺，`chassis_controller` 的主干你就已经掌握了。

下一步建议直接看第3卷（`ui_node.py`），把“调试工具链”打通，你会从“会读代码”升级到“会做工程闭环”。
