# Dexterous Hand 灵巧手控制系统 - ROS端软件设计文档

## 1. 系统概述

### 1.1 项目简介
Dexterous Hand灵巧手控制系统是一个基于ROS和STM32的机器人手控制系统，通过CAN总线实现ROS与嵌入式控制器之间的实时通信，控制4根灵巧手指的精确运动。

### 1.2 系统架构
```
┌─────────────────┐    ROS Topics    ┌──────────────────┐    CAN Bus    ┌─────────────────┐
│   User Nodes    │◄────────────────►│  CAN-ROS Bridge  │◄─────────────►│   STM32F103     │
│                 │                  │                  │               │   Controller    │
└─────────────────┘                  └──────────────────┘               └─────────────────┘
         │                                      │                                │
┌─────────────────┐                  ┌──────────────────┐               ┌─────────────────┐
│  Monitoring     │                  │ SocketCAN Bridge │               │  Servo Drivers  │
│    Tools        │                  │                  │               │   (4 Fingers)   │
└─────────────────┘                  └──────────────────┘               └─────────────────┘
```

## 2. CAN通信协议详解

### 2.1 CAN标识符分配
| CAN ID | 方向 | 描述 |
|--------|------|------|
| `0x100` | ROS → STM32 | 控制命令帧 |
| `0x101` | STM32 → ROS | 状态响应帧 |

### 2.2 数据帧格式规范

#### 2.2.1 控制命令帧 (ID: 0x100)
**数据长度**: 8字节
**数据布局**:
| 字节 | 字段名 | 类型 | 取值范围 | 描述 |
|------|--------|------|----------|------|
| 0 | `finger_id` | uint8 | 0-3 | 手指ID: 0-大拇指, 1-食指, 2-中指, 3-无名指 |
| 1 | `freedom_type` | uint8 | 0-1 | 自由度类型: 0-开合, 1-圆周 |
| 2 | `value` | uint8 | 0-100 | 控制数值 (百分比) |
| 3 | `duration_high` | uint8 | 0-3 | 持续时间高字节 |
| 4 | `duration_low` | uint8 | 0-232 | 持续时间低字节 |
| 5-7 | `reserved` | uint8 | 0x00 | 保留字节 |

**持续时间计算**: 
```cpp
duration_ms = (duration_high << 8) | duration_low  // 范围: 0-1000ms
```

#### 2.2.2 状态响应帧 (ID: 0x101)

**成功响应格式**:
| 字节 | 字段名 | 类型 | 描述 |
|------|--------|------|------|
| 0 | `status` | uint8 | 状态标志: 0xFF (成功) |
| 1 | `finger_id` | uint8 | 手指ID |
| 2 | `freedom_type` | uint8 | 自由度类型 |
| 3 | `value` | uint8 | 当前数值 |
| 4 | `duration_high` | uint8 | 持续时间高字节 |
| 5 | `duration_low` | uint8 | 持续时间低字节 |
| 6-7 | `reserved` | uint8 | 保留字节 |

**错误响应格式**:
| 字节 | 字段名 | 类型 | 描述 |
|------|--------|------|------|
| 0 | `status` | uint8 | 状态标志: 0xFE (错误) |
| 1 | `error_value` | uint8 | 错误代码 |
| 2-7 | `reserved` | uint8 | 保留字节 |

### 2.3 协议状态码定义

#### 2.3.1 响应状态码
| 状态码 | 值 | 描述 |
|--------|----|------|
| `RESPONSE_SUCCESS` | 0xFF | 命令执行成功 |
| `RESPONSE_ERROR` | 0xFE | 命令执行错误 |

#### 2.3.2 错误代码定义
| 错误码 | 值 | 描述 |
|--------|----|------|
| `ERROR_INVALID_FINGER_ID` | 0x01 | 手指ID无效 |
| `ERROR_INVALID_FREEDOM_TYPE` | 0x02 | 自由度类型无效 |

## 3. ROS消息接口规范

### 3.1 话题定义

#### 3.1.1 输入话题
| 话题名 | 消息类型 | 描述 | QoS |
|--------|----------|------|-----|
| `/hand_command` | `std_msgs/UInt8MultiArray` | 手部控制命令输入 | 可靠 |
| `/received_messages` | `can_msgs/Frame` | 从CAN总线接收的原始帧 | 可靠 |

#### 3.1.2 输出话题
| 话题名 | 消息类型 | 描述 | QoS |
|--------|----------|------|-----|
| `/sent_messages` | `can_msgs/Frame` | 发送到CAN总线的原始帧 | 可靠 |
| `/hand_response` | `std_msgs/UInt8MultiArray` | 手部状态响应 | 可靠 |

### 3.2 消息格式详细说明

#### 3.2.1 控制命令消息 (`/hand_command`)
**消息类型**: `std_msgs/UInt8MultiArray`

**数据格式**: 
```cpp
std::vector<uint8_t> data = {
    finger_id,      // 字节0: 手指ID (0-3)
    freedom_type,   // 字节1: 自由度类型 (0-1)  
    value,          // 字节2: 控制数值 (0-100)
    duration_high,  // 字节3: 持续时间高字节
    duration_low    // 字节4: 持续时间低字节
};
```

**示例命令**:
```cpp
// 控制大拇指进行开合运动到50%位置，持续500ms
std::vector<uint8_t> command = {0, 0, 50, 0x01, 0xF4};
// duration_ms = (0x01 << 8) | 0xF4 = 500ms
```

#### 3.2.2 响应消息 (`/hand_response`)
**消息类型**: `std_msgs/UInt8MultiArray`

**成功响应格式** (6字节):
```cpp
std::vector<uint8_t> data = {
    status,         // 字节0: 0xFF (成功)
    finger_id,      // 字节1: 手指ID
    freedom_type,   // 字节2: 自由度类型
    value,          // 字节3: 当前数值
    duration_high,  // 字节4: 持续时间高字节
    duration_low    // 字节5: 持续时间低字节
};
```

**错误响应格式** (2字节):
```cpp
std::vector<uint8_t> data = {
    status,         // 字节0: 0xFE (错误)
    error_value     // 字节1: 错误代码
};
```

### 3.3 CAN帧映射

#### 3.3.1 发送到CAN总线
```cpp
can_msgs::Frame can_frame;
can_frame.id = 0x100;  // ROS_CAN_ID_RX
can_frame.dlc = 8;     // 数据长度码
can_frame.is_rtr = false;
can_frame.is_extended = false;
can_frame.is_error = false;
can_frame.data = {
    finger_id, freedom_type, value, 
    duration_high, duration_low, 0x00, 0x00, 0x00
};
```

#### 3.3.2 从CAN总线接收
```cpp
// 成功响应帧
can_frame.id = 0x101;  // ROS_CAN_ID_TX
can_frame.data = {0xFF, finger_id, freedom_type, value, duration_high, duration_low, 0x00, 0x00};

// 错误响应帧  
can_frame.id = 0x101;
can_frame.data = {0xFE, error_value, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
```

## 4. ROS包创建与部署

### 4.1 环境要求
- **ROS版本**: Noetic (Ubuntu 20.04)
- **系统依赖**: `can-utils`, `socketcan_bridge`
- **硬件要求**: CAN接口适配器 (如PCAN-USB, SocketCAN兼容设备)

### 4.2 创建ROS工作空间
```bash
# 创建工作空间目录
mkdir -p ~/dexterous_hand_ws/src
cd ~/dexterous_hand_ws/src

# 返回工作空间根目录
cd ..
```

### 4.3 创建ROS包
```bash
# 进入src目录
cd ~/dexterous_hand_ws/src

# 创建dexterous_hand_can包
catkin_create_pkg dexterous_hand_can roscpp std_msgs can_msgs

# 进入包目录
cd dexterous_hand_can
```

### 4.4 配置包文件

#### 4.4.1 package.xml 配置
```xml
<?xml version="1.0"?>
<package format="2">
  <name>dexterous_hand_can</name>
  <version>1.0.0</version>
  <description>CAN-ROS bridge for Dexterous Hand control system</description>
  <maintainer email="yongyi.lai@example.com">Yongyi Lai</maintainer>
  <license>BSD</license>

  <buildtool_depend>catkin</buildtool_depend>
  
  <build_depend>can_msgs</build_depend>
  <build_depend>roscpp</build_depend>
  <build_depend>std_msgs</build_depend>
  
  <exec_depend>can_msgs</exec_depend>
  <exec_depend>roscpp</exec_depend>
  <exec_depend>std_msgs</exec_depend>
  <exec_depend>socketcan_bridge</exec_depend>
</package>
```

#### 4.4.2 目录结构设置
```bash
# 创建必要的目录结构
mkdir -p launch include/dexterous_hand_can src

# 目录结构说明
dexterous_hand_can/
├── CMakeLists.txt
├── package.xml
├── launch/                 # Launch文件目录
│   └── can_bridge.launch
├── include/               # 头文件目录
│   └── dexterous_hand_can/
│       └── can_ros_bridge.h
└── src/                   # 源代码目录
    ├── can_ros_bridge.cpp
    └── command_publisher.cpp
```

### 4.5 构建ROS包
```bash
# 返回工作空间根目录
cd ~/dexterous_hand_ws

# 构建包
catkin_make

# 刷新环境变量
source devel/setup.bash
```

## 5. 核心模块详细设计

### 5.1 CAN-ROS桥接模块

#### 5.1.1 类头文件 (`can_ros_bridge.h`)
```cpp
#ifndef CAN_ROS_BRIDGE_H
#define CAN_ROS_BRIDGE_H

#include <ros/ros.h>
#include <can_msgs/Frame.h>
#include <std_msgs/UInt8MultiArray.h>

/**
 * @brief CAN-ROS桥接类
 * 
 * 实现ROS与STM32之间的双向通信：
 * - 接收ROS控制命令 → 转换为CAN帧发送到STM32
 * - 接收STM32响应帧 → 转换为ROS消息发布
 */
class CANRosBridge {
public:
    CANRosBridge();
    ~CANRosBridge();

private:
    // 回调函数
    void canReceiveCallback(const can_msgs::Frame::ConstPtr& msg);
    void commandCallback(const std_msgs::UInt8MultiArray::ConstPtr& msg);
    
    // 功能函数
    void sendCANFrame(uint32_t id, const std::vector<uint8_t>& data);
    void processResponse(const can_msgs::Frame& frame);

    // ROS通信对象
    ros::NodeHandle nh_;
    ros::Subscriber can_sub_;
    ros::Subscriber command_sub_;
    ros::Publisher can_pub_;
    ros::Publisher response_pub_;

    // 协议常量
    static const uint32_t ROS_CAN_ID_RX = 0x100;
    static const uint32_t ROS_CAN_ID_TX = 0x101;
    
    // 响应状态码
    static const uint8_t RESPONSE_SUCCESS = 0xFF;
    static const uint8_t RESPONSE_ERROR = 0xFE;
    
    // 错误代码
    static const uint8_t ERROR_INVALID_FINGER_ID = 0x01;
    static const uint8_t ERROR_INVALID_FREEDOM_TYPE = 0x02;
};

#endif
```

#### 5.1.2 命令处理流程
```cpp
void CANRosBridge::commandCallback(const std_msgs::UInt8MultiArray::ConstPtr& msg) {
    // 1. 数据格式验证
    if (msg->data.size() < 5) {
        ROS_ERROR("Invalid command format. Need 5 bytes: [finger_id, freedom_type, value, duration_high, duration_low]");
        return;
    }
    
    // 2. 参数解析
    uint8_t finger_id = msg->data[0];
    uint8_t freedom_type = msg->data[1];
    uint8_t value = msg->data[2];
    uint8_t duration_high = msg->data[3];
    uint8_t duration_low = msg->data[4];
    uint16_t duration_ms = (duration_high << 8) | duration_low;
    
    // 3. 参数范围验证和限制
    if (finger_id > 3) {
        ROS_WARN("Finger ID %d out of range (0-3)", finger_id);
    }
    if (freedom_type > 1) {
        ROS_WARN("Freedom type %d out of range (0-1)", freedom_type);
    }
    if (value > 100) {
        ROS_WARN("Value %d out of range (0-100), limiting to 100", value);
        value = 100;
    }
    if (duration_ms > 1000) {
        ROS_WARN("Duration %dms out of range (0-1000), limiting to 1000ms", duration_ms);
        duration_ms = 1000;
        duration_high = (duration_ms >> 8) & 0xFF;
        duration_low = duration_ms & 0xFF;
    }
    
    // 4. 封装CAN帧数据
    std::vector<uint8_t> can_data = {
        finger_id, freedom_type, value, duration_high, duration_low, 0x00, 0x00, 0x00
    };
    
    // 5. 发送CAN帧
    sendCANFrame(ROS_CAN_ID_RX, can_data);
    
    ROS_INFO("Command sent - Finger: %d, Type: %d, Value: %d%%, Duration: %dms", 
             finger_id, freedom_type, value, duration_ms);
}
```

#### 5.1.3 响应处理流程
```cpp
void CANRosBridge::processResponse(const can_msgs::Frame& frame) {
    if (frame.dlc < 2) {
        ROS_WARN("Invalid response frame length: %d", frame.dlc);
        return;
    }

    uint8_t status = frame.data[0];
    std_msgs::UInt8MultiArray response_msg;

    if (status == RESPONSE_SUCCESS) {
        // 成功响应处理
        if (frame.dlc < 6) {
            ROS_WARN("Invalid success response frame length: %d", frame.dlc);
            return;
        }
        
        uint8_t finger_id = frame.data[1];
        uint8_t freedom_type = frame.data[2];
        uint8_t value = frame.data[3];
        uint16_t duration_ms = (frame.data[4] << 8) | frame.data[5];
        
        response_msg.data = {status, finger_id, freedom_type, value, 
                           frame.data[4], frame.data[5]};
        
        ROS_INFO("Success Response - Finger: %d, Type: %d, Value: %d%%, Duration: %dms", 
                 finger_id, freedom_type, value, duration_ms);
                 
    } else if (status == RESPONSE_ERROR) {
        // 错误响应处理
        uint8_t error_value = frame.data[1];
        response_msg.data = {status, error_value};
        
        // 错误信息映射
        switch (error_value) {
            case ERROR_INVALID_FINGER_ID:
                ROS_WARN("Error Response: Invalid finger ID");
                break;
            case ERROR_INVALID_FREEDOM_TYPE:
                ROS_WARN("Error Response: Invalid freedom type");
                break;
            default:
                ROS_WARN("Error Response: Unknown error type 0x%02X", error_value);
                break;
        }
    } else {
        ROS_WARN("Unknown response status: 0x%02X", status);
        return;
    }
    
    response_pub_.publish(response_msg);
}
```

### 5.2 命令发布模块

#### 5.2.1 测试序列设计
```cpp
// 手指名称映射
const char* finger_names[] = {"Thumb", "Index", "Middle", "Ring"};

// 每根手指的完整测试序列
std::vector<std::vector<uint8_t>> finger_test_sequences[] = {
    // 大拇指测试序列
    {
        // 开合自由度测试
        {0, 0, 0,   0x01, 0x2C},   // 完全张开，300ms
        {0, 0, 100, 0x01, 0x2C},   // 完全闭合，300ms
        {0, 0, 50,  0x01, 0x2C},   // 中间位置，300ms
        {0, 0, 25,  0x01, 0x2C},   // 25%位置，300ms
        {0, 0, 75,  0x01, 0x2C},   // 75%位置，300ms
        
        // 圆周自由度测试
        {0, 1, 0,   0x01, 0x2C},   // 左上，300ms
        {0, 1, 25,  0x01, 0x2C},   // 右上，300ms
        {0, 1, 50,  0x01, 0x2C},   // 右下，300ms
        {0, 1, 75,  0x01, 0x2C},   // 左下，300ms
        {0, 1, 100, 0x01, 0x2C},   // 回到左上，300ms
        
        // 回到初始位置
        {0, 0, 0,   0x01, 0x2C}    // 张开位置，300ms
    },
    // 其他手指测试序列...
};
```

## 6. 系统部署与运行

### 6.1 环境配置

#### 6.1.1 安装系统依赖
```bash
# 更新包管理器
sudo apt-get update

# 安装CAN工具和ROS依赖
sudo apt-get install can-utils
sudo apt-get install ros-noetic-can-msgs
sudo apt-get install ros-noetic-socketcan-bridge
```

#### 6.1.2 配置CAN接口
```bash
# 检查可用的CAN接口
ip link show | grep can

# 配置CAN接口 (以can2为例)
sudo ip link set can2 type can bitrate 1000000
sudo ip link set up can2

# 验证配置
ip -details link show can2

# 测试CAN通信
candump can2
```

### 6.2 启动系统

#### 6.2.1 Launch文件配置 (`can_bridge.launch`)
```xml
<launch>
    <!-- SocketCAN驱动节点 -->
    <node pkg="socketcan_bridge" type="socketcan_bridge_node" name="socketcan_bridge" output="screen">
        <param name="can_device" value="can2"/>
        <param name="bitrate" value="1000000"/>
    </node>

    <!-- CAN-ROS桥接节点 -->
    <node pkg="dexterous_hand_can" type="can_ros_bridge" name="can_ros_bridge" output="screen">
        <param name="can_rx_id" value="0x100"/>
        <param name="can_tx_id" value="0x101"/>
    </node>

    <!-- 测试命令发布节点 (可选) -->
    <node pkg="dexterous_hand_can" type="command_publisher" name="command_publisher" output="screen"/>
</launch>
```

#### 6.2.2 启动完整系统
```bash
# 终端: 启动灵巧手系统
roslaunch dexterous_hand_can can_bridge.launch

# 新终端: 监控响应
rostopic echo /hand_response

# 新终端: 查看节点图
rqt_graph
```

### 6.3 手动测试命令
```bash
# 发送单个控制命令
rostopic pub /hand_command std_msgs/UInt8MultiArray "data: [0, 0, 50, 0x01, 0xF4]"

# 监控CAN总线原始数据
candump can2

# 查看所有活跃的话题
rostopic list

# 查看话题详情
rostopic info /hand_response
```
## 7. 测试与验证

### 7.1 功能测试用例

#### 7.1.1 基本功能测试
```bash
# 测试1: 大拇指开合运动
rostopic pub /hand_command std_msgs/UInt8MultiArray "data: [0, 0, 0, 0x01, 0x2C]"    # 张开，300ms
rostopic pub /hand_command std_msgs/UInt8MultiArray "data: [0, 0, 100, 0x01, 0x2C]"  # 闭合，300ms

# 测试2: 食指圆周运动
rostopic pub /hand_command std_msgs/UInt8MultiArray "data: [1, 1, 0, 0x01, 0x2C]"    # 左上，300ms
rostopic pub /hand_command std_msgs/UInt8MultiArray "data: [1, 1, 50, 0x01, 0x2C]"   # 右下，300ms

# 测试3: 错误命令测试 (应该收到错误响应)
rostopic pub /hand_command std_msgs/UInt8MultiArray "data: [5, 0, 50, 0x01, 0x2C]"   # 无效手指ID
```

#### 7.1.2 使用command_publisher进行自动化测试

```bash
# 终端1: 启动CAN桥接系统
roslaunch dexterous_hand_can can_bridge.launch

# 终端2: 运行预定义的完整测试序列
rosrun dexterous_hand_can command_publisher
```

**测试序列说明：**
`command_publisher` 节点会执行以下完整的测试序列：
1. **单指测试**：依次测试大拇指、食指、中指、无名指
   - 开合自由度测试 (0%, 100%, 50%, 25%, 75%)
   - 圆周自由度测试 (0°, 90°, 180°, 270°, 360°)
2. **协调测试**：所有手指协调运动
   - 同时张开/闭合
   - 波浪式运动
3. **归位序列**：所有手指回到初始位置

## 8. 故障排除

### 8.1 常见问题解决方案

#### 8.1.1 CAN接口问题
**问题**: `socketcan_bridge` 无法启动
```bash
# 解决方案:
# 1. 检查CAN接口是否存在
ip link show | grep can

# 2. 如果接口不存在，加载CAN驱动
sudo modprobe can
sudo modprobe can_raw

# 3. 重新配置CAN接口
sudo ip link set can2 type can bitrate 1000000
sudo ip link set up can2
```

#### 8.1.2 通信超时问题
**问题**: 无响应或响应延迟
```bash
# 解决方案:
# 1. 检查CAN总线连接
candump can2

# 2. 验证波特率设置
sudo ip -details link show can2

# 3. 检查终端电阻
# 确保CAN总线两端有120欧姆终端电阻
```
---
