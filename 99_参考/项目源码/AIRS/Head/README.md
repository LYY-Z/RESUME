## 1. 系统概述

本系统实现机器人头部控制系统，包括：
- **STM32端**：基于STM32F103C8T6控制2路LED灯带（左右耳）、4个舵机（左右耳）、触控传感器
- **ROS端**：基于ROS驱动节点和串口，控制灯带效果、舵机动作、读取触控传感器状态

## 2. 目录结构

`head_control` 是STM32F103微控制器上运行的固件，负责接收ROS命令并驱动LED灯带和舵机，同时读取触控传感器状态并反馈给ROS。

`robot_head_control` 是ROS节点，负责与STM32固件通信并提供用户接口。

## 3. 文档位置

**STM32 设计文档** 在 `/head_control/docs`
**ROS 设计文档、用户手册** 在 `/robot_head_control/docs`

## 4. 舵机ID设置步骤：
   - ESP32板上电，供电**5V**
   - 手机连接ESP32热点：**ESP32_DEV**
   - 访问**192.168.4.1**
   - 舵机连接ESP32板
   - 点击**Start Searching**, Active ID 为舵机当前的ID
   - 点击**ID to Set-**, 上方白字显示ID to Set: 0
   - 点击**Set New ID**, 再次Start Searching, Active ID变为0，说明ID设置成功
   - 点击**ID to Set+**, 上方白字显示ID to Set: 4
   - 点击**Set New ID**, 再次Start Searching, Active ID变为4，说明ID设置成功
   - 点击**ID to Set+**, 上方白字显示ID to Set: 8
   - 点击**Set New ID**, 再次Start Searching, Active ID变为8，说明ID设置成功
  
**注意**：如果ID设置失败，或者无法设置成0、4、8，将ESP32板断电重启，重新设置即可

## 5. 官方资料
https://www.waveshare.net/wiki/SC09_Servo