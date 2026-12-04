# XArm VR 遥操作数据采集系统

基于 VR 头显的双臂机器人遥操作与数据采集系统，支持 MIT 模式电机控制，采集数据格式兼容 LeRobot v3.0。

## 项目结构
```
VR/
├── xarm_can/               # CAN 总线通信库（C++/Python）
│   └── setup/
│       ├── configure_socketcan.sh      # CAN 接口配置脚本
│       └── configure_socketcan_4_arms.sh
└── xarm_teleop/
    ├── setup.sh            # 依赖安装脚本（系统级）
    ├── setup_conda.sh      # Conda 环境创建与安装脚本
    ├── openarm/            # 机器人 MuJoCo 模型（XML/URDF）
    ├── assets/             # 机器人描述文件与网格
    ├── xrobotoolkit_teleop/
    │   ├── common/xr_client.py     # XRoboToolkit SDK 封装
    │   └── utils/geometry.py       # 坐标变换工具
    └── scripts/
        ├── hardware/
        │   ├── xarm_control_mit.py     # 硬件控制（MIT 模式）
        │   └── xarm_ros2_record.py     # LeRobot 格式数据采集
        └── simulation/
            ├── xarm_mujoco_teleop_mit.py  # VR 遥操作主程序
            ├── xarm_ik_solver.py          # IK 求解器
            └── verify_ik_solver.py        # IK 验证工具
```
## 配置 CAN 接口（如果未配置），左臂can0，右臂can1（需要测试是否左右臂的can口对应的上）
```
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 1000000 dbitrate 5000000 fd on
sudo ip link set can0 up

sudo ip link set can1 down
sudo ip link set can1 type can bitrate 1000000 dbitrate 5000000 fd on
sudo ip link set can1 up
```
## 电机控制文件（需提前配置好所需环境，执行后机械臂会到初始位置）
```
conda activate env
python xarm_control_mit.py  # 硬件控制（MIT 模式）
```
# 打开另外一个终端，运行VR操作文件
```
conda activate env
python xarm_mujoco_teleop_mit.py  # VR 遥操作主程序（MIT 模式）
```

# 打开头显pico软件，连接运行电脑的IP地址即可开始操作机械臂




















