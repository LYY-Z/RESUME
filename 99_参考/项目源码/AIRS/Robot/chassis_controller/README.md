# 1. 启动环境
此处仅给出示例，具体参考相应包中的说明，注意真机和仿真是 **二选一** 的
## 1.1 真机
需要 [`chassis_driver`](http://10.60.170.3:30080/ballwheelrobot/chassis_driver) 中`src`下的2个包`my_robot`、`fdilink_ahrs`位于工作空间中
### 1.1.1 启动底盘电机(小象)发布-订阅节点
```shell
roslaunch my_robot chassis_and_waist.launch
# 控制模式： mode:=1  # 0: IMPEDANCE 1: SPEED 2: POSITION
```
### 1.1.2 启动IMU(轮趣)节点发布
```shell
roslaunch fdilink_ahrs ahrs_data.launch
# roslaunch imu rviz_and_imu.launch  # 幻尔 IMU 已弃用
```

## 1.2 仿真
需要 [`mujoco_rl_env`](http://10.60.170.3:30080/ballwheelrobot/mujoco_rl_env) 包位于工作空间中
```shell
roslaunch mujoco_rl_env robot.launch
```

## 1.3 测试机器人发布信息成功
显示机器人底盘轮子关节状态信息（`sensor_msgs/JointState`）：
```shell
rostopic echo /chassis_states_topic
```
显示机器人 IMU 状态信息（`sensor_msgs/Imu`）：
```shell
rostopic echo /imu/data
```

# 2. 启动控制器
# 2.1 主要控制器
启动 PID 控制器节点
```shell
roslaunch chassis_controller pid_controller.launch
# 控制频率： freq:=100.0 
# 控制模式： mode:=1  # 0: IMPEDANCE 1: SPEED 2: POSITION  # 仿真用 0 ，真机用 1
# 遥控控制频率： cmd_freq:=10.0
```
有万向轮时，启动开环控制器节点
```shell
roslaunch chassis_controller openloop_controller.launch
# 控制频率： freq:=100.0 
# 控制模式： mode:=1  # 0: IMPEDANCE 1: SPEED 2: POSITION  # 仿真用 0 ，真机用 1
# 缩放系数： scale:=50.0
```
# 2.2 其他功能
给权限（初次使用）
```shell
sudo chmod a+rx src/chassis_controller/scripts/*.py
```
安装依赖
```shell
pip install requirements_ctrl.txt
```
需要 [`mujoco_rl_env`](http://10.60.170.3:30080/ballwheelrobot/mujoco_rl_env) 包位于工作空间中

提取机器人模型参数，并将参数保存到 `config/model_params.yaml` 文件中，具体参数如下： 

| 参数名称  |        参数含义     |
|---------|------------------|
|   `m`    |         球质量       |
|   `M`    |        机身质量      |
|   `l`    |    球心到质心距离    |
|   `R`    |         球半径       |
|   `r`    |       全向轮半径     |
|  `Ixx`   | 机身绕 x 轴转动惯量 |
|  `Iyy`   | 机身绕 y 轴转动惯量 |

```shell
rosrun chassis_controller extract_mjcf_params.py
```
建立二重平衡车模型、模型线性化，并将线性化矩阵`A`、`B`保存到 `config/model_params.yaml` 文件中，同时生成建议的 LQR 和 PID 增益
```shell
rosrun chassis_controller linear_model.py
```

# 2.3 测试
测试控制器的速度和位置估计输出
```shell
rostopic echo /controller_vel
rostopic echo /controller_pos
```

# 3. 遥控
# 3.1 安装依赖
```shell
pip install requirements_joystick.txt
```
# 3.2 启动 Xbox 手柄节点
```shell
roslaunch chassis_controller joystick.launch
```

# 4. UI 界面
需要 [`mujoco_rl_env`](http://10.60.170.3:30080/ballwheelrobot/mujoco_rl_env) 包位于工作空间中
# 4.1 安装依赖
```shell
pip install requirements_ui.txt
```
# 4.2 启动 UI 界面
```shell
roslaunch chassis_controller ui.launch
```

# 5. 注意事项
* 启动控制程序后，需使能
* 重新使能控制器后，**偏航角偏置** 和 **估计的位置** 会重置