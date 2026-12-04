✅ 本仓库实现了基于 **ROS** + **CAN 总线** + **SEMOTOR 电机** 的 小团机器人 **底盘** 和 **腰部** 驱动节点，支持多电机统一控制与状态反馈，支持 **阻抗 / 速度 / 位置** 三种控制模式。
✅ 因 `imu` 模块与底盘控制强相关，该包一并将 `imu` 纳入便于管理 

# 1.底层接口介绍

## 1.1`udev` 规则
### 1.1.1路径：
`/etc/udev/rules.d/99-myrobot.rules`
### 1.1.2核心命令：
```
# CANable 1
ACTION=="add", SUBSYSTEM=="tty", SUBSYSTEMS=="usb", ATTRS{idVendor}=="16d0", ATTRS{idProduct}=="117e", ATTRS{serial}=="208A32955548", MODE="0666", ENV{ID_MM_DEVICE_IGNORE}="1", GROUP="dialout", SYMLINK+="ttyCAN0", TAG+="systemd", ENV{SYSTEMD_WANTS}="slcan@0.service"
ACTION=="remove", SUBSYSTEM=="tty", SUBSYSTEMS=="usb", ATTRS{idVendor}=="16d0", ATTRS{idProduct}=="117e", ATTRS{serial}=="208A32955548", RUN+="/usr/bin/systemctl stop slcan@0.service"

# CANable 2
ACTION=="add", SUBSYSTEM=="tty", SUBSYSTEMS=="usb", ATTRS{idVendor}=="16d0", ATTRS{idProduct}=="117e", ATTRS{serial}=="207132925548", MODE="0666", ENV{ID_MM_DEVICE_IGNORE}="1", GROUP="dialout", SYMLINK+="ttyCAN1", TAG+="systemd", ENV{SYSTEMD_WANTS}="slcan@1.service"
ACTION=="remove", SUBSYSTEM=="tty", SUBSYSTEMS=="usb", ATTRS{idVendor}=="16d0", ATTRS{idProduct}=="117e", ATTRS{serial}=="207132925548", RUN+="/usr/bin/systemctl stop slcan@1.service"

# IMU
KERNEL=="ttyUSB*", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="7523", MODE:="0777", SYMLINK+="imu_usb"
```
### 1.1.3功能：
- 根据厂商ID 和 CAN卡序列号 ，固定分配CAN口。不随插拔先后影响
- 调用 服务文件，配置CAN口参数
- 指定 `imu` 所用串口命名 `imu_usb`

## 1.2服务文件
### 1.2.1核心命令：
```
[Unit]
Description=slcan interface %i
BindsTo=dev-ttyCAN%i.device
After=dev-ttyCAN%i.device

[Service]
Type=simple
ExecStart=/usr/bin/slcand -F -o -c -s8 /dev/ttyCAN%i can%i
ExecStartPost=/sbin/ip link set up can%i
ExecStop=/sbin/ip link set down can%i
Restart=on-failure

[Install]
WantedBy=multi-user.target
```
### 1.2.2功能
- 插入CAN卡后，由规则文件传入CAN口号
- 服务文件根据CAN口号，配置波特率 并启动CAN口
- 拔出CAN卡后，关闭CAN口
### 1.2.3核心命令参数
`ExecStart=/usr/bin/slcand -F -o -c -s8 /dev/ttyCAN%i can%i`
| 参数              | 说明                                      |
| --------------- | --------------------------------------- |
| `-F`            | 前台运行，方便 systemd 管理进程                    |
| `-o`            | 非阻塞模式，立即打开设备                            |
| `-c`            | 清理前一次接口状态                               |
| `-s8`           | CAN 波特率，`-s8` 表示 1 Mbps                 |
| `/dev/ttyCAN%i` | 串口设备，使用 systemd 模板 `%i` 动态填充（如 ttyCAN0） |
| `can%i`         | 转换后的 SocketCAN 接口名（如 can0）              |

# 2.软件开发
## 2.1线程
- **主线程**：
  - 初始化 ROS
  - 调用 `configure()` ，从launch获取CAN口、电机控制模式、发布频率等参数
  - 创建并守护控制线程 `loop_task()` （阻塞）
  - 循环调用 `init()` （若bus error退出阻塞后，循环尝试连接设备，提升稳定性）

- **控制线程 (`loop_task`)**：
  - 监听电机控制指令
  - 实时下发 CAN 控制命令
  - 按设定频率发布底盘电机状态

# 3.启动
## 3.1启动底盘
```roslaunch my_robot chassis_and_waist.launch```
## 3.1.1示意图
![alt text](image.png)
## 3.1.2可配置参数：
| 参数                    | 说明                  |
| --------------------- | ------------------- |
| `group`               | 是否启动底盘或腰部电机，`1` 为启动 |
| `can_interface`       | 使用的 CAN 接口名称        |
| `publish_freq`        | 状态话题发布频率            |
| `mode`                | 电机控制模式              |
| `chassis_motors`      | 启动指定 ID 的电机列表       |
| `chassis_cmd_topic`   | 接收控制指令的 ROS 话题      |
| `chassis_state_topic` | 发布状态的 ROS 话题        |

## 3.2启动IMU
```roslaunch imu rviz_and_imu.launch```
- 启动 IMU 节点及 RViz 可视化

