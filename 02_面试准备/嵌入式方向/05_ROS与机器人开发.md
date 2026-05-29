# 嵌入式方向 · 05 · ROS 与机器人开发

> **覆盖简历条目**：AIRS ROS 驱动节点、智能车导航栈 / 自定义插件、ROS2 迁移
> **难度**：⭐⭐ 机器人方向公司必考，汽车/消费电子公司不考

---

## 目录

- [一、ROS 基础架构](#一ros-基础架构)
- [二、话题（Topic）通信](#二话题topic通信)
- [三、服务（Service）通信](#三服务service通信)
- [四、参数服务器](#四参数服务器)
- [五、tf 坐标变换](#五tf-坐标变换)
- [六、rosbag 录制与回放](#六rosbag-录制与回放)
- [七、导航栈（Navigation Stack）](#七导航栈navigation-stack)
- [八、自定义 BaseLocalPlanner 插件](#八自定义-baselocalplanner-插件)
- [九、ROS2 迁移要点](#九ros2-迁移要点)
- [十、AIRS 项目 ROS 驱动结构](#十airs-项目-ros-驱动结构)
- [十一、面试高频问答](#十一面试高频问答)

---

## 一、ROS 基础架构

### 1.1 ROS 核心概念

```
ROS（Robot Operating System）不是真正的操作系统，
而是运行在 Linux 之上的机器人软件框架：

核心组件：
┌────────────────────────────────────────────────┐
│  ROS Master（roscore）：名字注册/查找服务       │
├────────────────────────────────────────────────┤
│  Node（节点）：独立进程，执行特定功能            │
│  Topic（话题）：异步发布-订阅通信                │
│  Service（服务）：同步请求-响应通信              │
│  Parameter Server（参数服务器）：全局键值存储    │
│  Action（动作）：带反馈的长时间任务             │
└────────────────────────────────────────────────┘

典型节点结构（你的 AIRS 底盘驱动）：
  chassis_driver_node（节点）
    ├── 订阅：/cmd_vel（接收速度指令）
    ├── 发布：/odom（发布里程计）
    ├── 发布：/joint_states（发布关节状态）
    └── 服务：/set_control_mode（切换控制模式）
```

### 1.2 ROS 通信机制内部原理

```
发布-订阅建立流程：
1. Publisher 向 Master 注册："我在 /cmd_vel 发 geometry_msgs/Twist"
2. Subscriber 向 Master 注册："/cmd_vel 我要订阅"
3. Master 告诉 Subscriber：Publisher 的地址（XMLRPC）
4. Subscriber 直接与 Publisher 建立 TCPROS/UDPROS 连接
5. Publisher 直接发数据给 Subscriber（Master 退出后连接仍维持）

注意：ROS1 的通信是 TCP 的，延迟约 1-5ms（局域网）
ROS2 换成 DDS，可以达到 < 1ms（你的简历提到低 40%）
```

---

## 二、话题（Topic）通信

### 2.1 C++ Publisher/Subscriber

```cpp
// Publisher 示例（AIRS 里程计发布）
#include <ros/ros.h>
#include <nav_msgs/Odometry.h>
#include <tf/transform_broadcaster.h>

class ChassisDriver {
public:
    ChassisDriver() {
        ros::NodeHandle nh;
        
        // 订阅速度指令
        cmd_vel_sub_ = nh.subscribe("/cmd_vel", 10,
                                     &ChassisDriver::cmdVelCallback, this);
        // 发布里程计
        odom_pub_ = nh.advertise<nav_msgs::Odometry>("/odom", 50);
        // 定时器：50Hz 发布里程计
        timer_ = nh.createTimer(ros::Duration(0.02),
                                 &ChassisDriver::timerCallback, this);
    }
    
    void cmdVelCallback(const geometry_msgs::Twist::ConstPtr &msg) {
        // 接收到速度指令，发送给底盘硬件
        double vx = msg->linear.x;
        double vy = msg->linear.y;
        double vz = msg->angular.z;
        sendChassisCmdVel(vx, vy, vz);
    }
    
    void timerCallback(const ros::TimerEvent &) {
        // 读取底盘编码器，计算里程计
        updateOdometry();
        publishOdometry();
    }
    
private:
    void publishOdometry() {
        nav_msgs::Odometry odom;
        odom.header.stamp = ros::Time::now();
        odom.header.frame_id = "odom";
        odom.child_frame_id  = "base_link";
        
        // 位置
        odom.pose.pose.position.x = x_;
        odom.pose.pose.position.y = y_;
        odom.pose.pose.orientation = tf::createQuaternionMsgFromYaw(yaw_);
        
        // 速度
        odom.twist.twist.linear.x  = vx_;
        odom.twist.twist.angular.z = vyaw_;
        
        odom_pub_.publish(odom);
        
        // 同时发布 odom → base_link 的 tf 变换
        tf::StampedTransform transform;
        transform.header.stamp    = ros::Time::now();
        transform.header.frame_id = "odom";
        transform.child_frame_id  = "base_link";
        transform.setOrigin(tf::Vector3(x_, y_, 0));
        transform.setRotation(tf::createQuaternionFromYaw(yaw_));
        tf_broadcaster_.sendTransform(transform);
    }
    
    ros::Subscriber cmd_vel_sub_;
    ros::Publisher  odom_pub_;
    ros::Timer      timer_;
    tf::TransformBroadcaster tf_broadcaster_;
    double x_, y_, yaw_, vx_, vyaw_;
};

int main(int argc, char **argv) {
    ros::init(argc, argv, "chassis_driver");
    ChassisDriver driver;
    ros::spin();  // 阻塞，处理回调
    return 0;
}
```

---

## 三、服务（Service）通信

### 3.1 自定义 Service 类型

```bash
# 定义服务文件：srv/SetControlMode.srv
# 请求
string mode  # "IMPEDANCE" / "SPEED" / "POSITION"
float64 param
---
# 响应
bool success
string message
```

```cpp
// 服务端（驱动节点中）
bool setControlModeCallback(
    chassis_driver::SetControlMode::Request  &req,
    chassis_driver::SetControlMode::Response &res)
{
    if (req.mode == "IMPEDANCE") {
        setMode(IMPEDANCE_MODE, req.param);
        res.success = true;
        res.message = "Control mode set to IMPEDANCE";
    } else {
        res.success = false;
        res.message = "Unknown mode: " + req.mode;
    }
    return true;  // 必须返回 true（表示服务调用本身成功）
}

ros::ServiceServer service = nh.advertiseService(
    "/set_control_mode", setControlModeCallback);

// 客户端（上层控制程序）
#include <chassis_driver/SetControlMode.h>

ros::ServiceClient client = nh.serviceClient<chassis_driver::SetControlMode>(
    "/set_control_mode");

chassis_driver::SetControlMode srv;
srv.request.mode = "SPEED";
srv.request.param = 0.0;

if (client.call(srv)) {  // 阻塞，直到服务返回
    if (srv.response.success)
        ROS_INFO("Mode set successfully");
    else
        ROS_WARN("Failed: %s", srv.response.message.c_str());
}
```

---

## 四、参数服务器

```cpp
// 在 launch 文件中设置参数
// <param name="control_rate" value="500" />
// <rosparam file="$(find chassis_driver)/config/params.yaml" />

// 节点中读取参数
ros::NodeHandle nh_private("~");  // "~" = 私有命名空间（节点名/参数名）

double control_rate;
nh_private.param("control_rate", control_rate, 500.0);  // 默认 500.0

std::string can_interface;
nh_private.getParam("can_interface", can_interface);  // 必须存在

// 动态参数（运行时修改）
#include <dynamic_reconfigure/server.h>
#include <chassis_driver/ChassisConfig.h>

void dynamicReconfigureCallback(chassis_driver::ChassisConfig &config, uint32_t level) {
    pid_kp_ = config.pid_kp;
    pid_ki_ = config.pid_ki;
    pid_kd_ = config.pid_kd;
    ROS_INFO("Updated PID: kp=%.3f, ki=%.3f, kd=%.3f", pid_kp_, pid_ki_, pid_kd_);
}
```

---

## 五、tf 坐标变换

### 5.1 坐标系树

```
智能车导航中的坐标系：

map（全局地图坐标系，SLAM 建图时固定）
  └── odom（里程计坐标系，连续但漂移）
        └── base_link（机器人底盘中心）
              ├── laser（激光雷达）
              ├── camera（摄像头）
              └── imu（IMU）

tf 的作用：
任意两个坐标系之间的变换，都可以通过 tf 树查找
例：激光点云数据在 laser 坐标系，要转换到 map 坐标系：
  tf.lookupTransform("map", "laser", ros::Time(0), transform)
  → tf 自动查找 laser→base_link→odom→map 的变换链
```

```cpp
// 发布 tf 变换（AIRS 机械臂关节状态）
#include <tf/transform_broadcaster.h>
#include <sensor_msgs/JointState.h>

tf::TransformBroadcaster br;

// 发布关节变换（各关节的当前角度）
void publishJointTF(const JointAngles &angles) {
    // 肩关节
    tf::Transform shoulder_tf;
    shoulder_tf.setOrigin(tf::Vector3(0, 0, 0.2));  // 关节位置偏移
    shoulder_tf.setRotation(tf::createQuaternionFromRPY(0, 0, angles.shoulder));
    br.sendTransform(tf::StampedTransform(shoulder_tf,
                                          ros::Time::now(),
                                          "torso",        // 父坐标系
                                          "shoulder"));   // 子坐标系
    // 更多关节...
}

// 查询 tf 变换
#include <tf/transform_listener.h>
tf::TransformListener listener;

tf::StampedTransform transform;
try {
    // 查询最新的 base_link 在 map 中的位置
    listener.lookupTransform("map", "base_link", ros::Time(0), transform);
    double x = transform.getOrigin().x();
    double y = transform.getOrigin().y();
    double yaw = tf::getYaw(transform.getRotation());
    ROS_INFO("Robot position: (%.2f, %.2f, %.2f deg)", x, y, yaw * 180/M_PI);
} catch (tf::TransformException &ex) {
    ROS_WARN("TF error: %s", ex.what());
}
```

---

## 六、rosbag 录制与回放

```bash
# 录制（你的智能车数据采集）
rosbag record -o navigation_test \  # -o 指定输出文件名前缀
    /scan \                          # 激光雷达
    /imu/data \                      # IMU
    /odom \                          # 里程计
    /cmd_vel \                       # 速度指令
    /tf /tf_static                   # 坐标变换

# 回放
rosbag play test.bag --clock         # --clock：使用 bag 内的时间戳（很重要！）
rosbag play test.bag -r 0.5          # 0.5 倍速回放

# 查看 bag 文件信息
rosbag info test.bag
# 输出：持续时间、话题列表、消息数量等

# 批量回放（你的 Python 脚本自动统计误差）
```

```python
# Python 脚本处理 rosbag 数据（自动统计路径误差）
import rosbag
import numpy as np

def compute_path_error(bag_file):
    errors = []
    
    with rosbag.Bag(bag_file, 'r') as bag:
        planned_path = None
        actual_poses = []
        
        # 读取规划路径
        for topic, msg, t in bag.read_messages(topics=['/move_base/NavfnROS/plan']):
            planned_path = [(p.pose.position.x, p.pose.position.y) 
                           for p in msg.poses]
        
        # 读取实际轨迹
        for topic, msg, t in bag.read_messages(topics=['/odom']):
            x = msg.pose.pose.position.x
            y = msg.pose.pose.position.y
            actual_poses.append((x, y))
    
    # 计算每个实际位置到规划路径的最近距离
    for ax, ay in actual_poses:
        min_dist = float('inf')
        for px, py in planned_path:
            d = np.sqrt((ax-px)**2 + (ay-py)**2)
            if d < min_dist:
                min_dist = d
        errors.append(min_dist)
    
    return {
        'mean_error': np.mean(errors) * 100,   # 转换为 cm
        'max_error':  np.max(errors) * 100,
        'std_error':  np.std(errors) * 100,
    }
```

---

## 七、导航栈（Navigation Stack）

### 7.1 导航栈架构

```
ROS Navigation Stack 架构：

传感器（激光/IMU/里程计）
         ↓
costmap_2d（代价地图）：静态地图 + 障碍物膨胀
         ↓
┌─────────────────────────────────────────┐
│         move_base                        │
│  ┌─────────────────┐ ┌────────────────┐ │
│  │ GlobalPlanner   │ │ LocalPlanner   │ │
│  │ (NavFn/A*/Theta)│ │ (DWA/TEB/自定义)│ │
│  └─────────────────┘ └────────────────┘ │
└─────────────────────────────────────────┘
         ↓
/cmd_vel（速度指令）→ 底盘驱动
```

### 7.2 关键参数配置

```yaml
# move_base.yaml（常用参数）
controller_frequency: 20.0    # 局部规划器频率（你的自定义插件以此频率调用）
planner_frequency: 1.0         # 全局规划频率
recovery_behavior_enabled: true

# costmap_common.yaml
robot_radius: 0.25             # 机器人半径（用于障碍物膨胀）
inflation_radius: 0.35         # 膨胀半径
cost_scaling_factor: 3.0       # 代价衰减因子

# base_local_planner_params.yaml（DWA 参数）
max_vel_x: 0.8                 # 最大前进速度
min_vel_x: 0.1                 # 最小前进速度（过小会原地打滑）
max_vel_theta: 1.5             # 最大角速度
acc_lim_x: 1.5                 # 线速度加速度限制
acc_lim_theta: 2.0             # 角速度加速度限制
```

---

## 八、自定义 BaseLocalPlanner 插件

这是你简历中的核心技术亮点，面试时必须能完整讲述。

### 8.1 为什么需要自定义插件？

```
问题：
标准 DWA 局部规划器在锥桶赛道中不够好：
- 没有锥桶感知：把锥桶当普通障碍物膨胀，通过狭窄区域时路径不够优
- 没有侧向速度约束：在弯道高速时容易侧滑（差速底盘）

解决：
继承 nav_core::BaseLocalPlanner 接口，实现自定义规划逻辑：
- 增加锥桶窄道侧向安全距离动态约束
- 增加曲率-速度耦合（弯道自动减速）
```

### 8.2 插件实现

```cpp
// cone_track_planner.h
#include <nav_core/base_local_planner.h>
#include <costmap_2d/costmap_2d_ros.h>
#include <geometry_msgs/Twist.h>
#include <nav_msgs/Path.h>

namespace cone_track_planner {

class ConeTrackPlanner : public nav_core::BaseLocalPlanner {
public:
    ConeTrackPlanner();
    ~ConeTrackPlanner();
    
    // nav_core::BaseLocalPlanner 必须实现的三个接口：
    
    // 初始化（提供 costmap 和 tf）
    void initialize(std::string name,
                    tf::TransformListener *tf,
                    costmap_2d::Costmap2DROS *costmap_ros) override;
    
    // 设置全局路径（move_base 调用，给我们目标路径）
    bool setPlan(const std::vector<geometry_msgs::PoseStamped> &plan) override;
    
    // 计算速度指令（20Hz 调用，是核心函数）
    bool computeVelocityCommands(geometry_msgs::Twist &cmd_vel) override;
    
    // 判断是否到达目标
    bool isGoalReached() override;

private:
    // 计算机器人到路径的横向误差
    double computeLateralError();
    
    // 根据前方曲率计算最大速度
    double computeMaxSpeedFromCurvature(double lookahead_dist);
    
    // 双 PID 控制（线速度 + 角速度各一个）
    struct PID {
        double kp, ki, kd;
        double last_error, integral;
        double compute(double error, double dt);
    };
    
    PID linear_pid_;     // 控制前进速度（误差：目标距离）
    PID angular_pid_;    // 控制角速度（误差：横向偏差）
    
    std::vector<geometry_msgs::PoseStamped> global_plan_;
    costmap_2d::Costmap2DROS *costmap_ros_;
    tf::TransformListener *tf_;
    bool initialized_;
    
    // 锥桶感知：从 costmap 获取障碍物信息
    double min_lateral_clearance_;   // 最小侧向安全距离（从 costmap 障碍物推断）
};

} // namespace cone_track_planner
```

```cpp
// cone_track_planner.cpp（核心函数）

bool ConeTrackPlanner::computeVelocityCommands(geometry_msgs::Twist &cmd_vel) {
    if (!initialized_) {
        ROS_ERROR("Planner not initialized!");
        return false;
    }
    
    // 1. 获取机器人当前位姿
    tf::Stamped<tf::Pose> robot_pose;
    costmap_ros_->getRobotPose(robot_pose);
    double robot_x   = robot_pose.getOrigin().x();
    double robot_y   = robot_pose.getOrigin().y();
    double robot_yaw = tf::getYaw(robot_pose.getRotation());
    
    // 2. 找到路径上最近点和前瞻点（Lookahead Point）
    double lookahead_dist = 0.5;  // 前瞻距离 0.5m
    int closest_idx = findClosestPointOnPath(robot_x, robot_y);
    int lookahead_idx = findLookaheadPoint(closest_idx, lookahead_dist);
    
    // 3. 计算横向误差（机器人到路径的垂直距离）
    double lateral_error = computeLateralError(robot_pose, closest_idx);
    
    // 4. 检查侧向安全距离（锥桶感知）
    double left_clearance  = getLateralClearance(robot_pose, +1);  // 左侧
    double right_clearance = getLateralClearance(robot_pose, -1);  // 右侧
    double min_clearance = std::min(left_clearance, right_clearance);
    
    // 5. 根据前方曲率限制速度
    double max_speed = computeMaxSpeedFromCurvature(lookahead_dist);
    if (min_clearance < min_lateral_clearance_) {
        // 通道太窄，进一步降速
        max_speed *= (min_clearance / min_lateral_clearance_);
        max_speed = std::max(max_speed, 0.1);  // 最低 0.1m/s
    }
    
    // 6. 双 PID 计算控制量
    double dt = 1.0 / 20.0;  // 50ms（20Hz）
    
    // 线速度 PID：目标距离 → 前进速度
    double goal_dist = distanceToGoal(robot_pose);
    double linear_vel = linear_pid_.compute(goal_dist, dt);
    linear_vel = std::min(linear_vel, max_speed);
    linear_vel = std::max(linear_vel, 0.0);
    
    // 角速度 PID：横向误差 + 朝向误差 → 转向角速度
    double heading_error = computeHeadingError(robot_yaw, lookahead_idx);
    double combined_error = lateral_error + 0.3 * heading_error;  // 加权组合
    double angular_vel = angular_pid_.compute(combined_error, dt);
    
    // 7. 填充输出
    cmd_vel.linear.x  = linear_vel;
    cmd_vel.angular.z = angular_vel;
    
    return true;
}
```

### 8.3 pluginlib 注册

```cpp
// 在 .cpp 末尾注册为插件
#include <pluginlib/class_list_macros.h>
PLUGINLIB_EXPORT_CLASS(cone_track_planner::ConeTrackPlanner,
                        nav_core::BaseLocalPlanner)
```

```xml
<!-- plugin.xml -->
<library path="lib/libcone_track_planner">
  <class name="cone_track_planner/ConeTrackPlanner"
         type="cone_track_planner::ConeTrackPlanner"
         base_class_type="nav_core::BaseLocalPlanner">
    <description>Custom local planner for cone track racing</description>
  </class>
</library>
```

```yaml
# move_base.yaml 中指定使用自定义插件
base_local_planner: "cone_track_planner/ConeTrackPlanner"
```

---

## 九、ROS2 迁移要点

### 9.1 ROS1 vs ROS2 对比

```
特性对比：

通信层：
  ROS1：自定义 TCPROS/UDPROS，需要 rosmaster
  ROS2：DDS（Data Distribution Service），去中心化，无 master

实时性：
  ROS1：不支持实时，延迟 ~5ms（局域网）
  ROS2：支持实时 OS，DDS 延迟 ~1ms（可配置）

语言支持：
  ROS1：C++ / Python（roscpp / rospy）
  ROS2：C++ / Python（rclcpp / rclpy），支持更多语言

生命周期：
  ROS1：节点无生命周期管理
  ROS2：托管节点（Lifecycle Node），有 configure/activate/deactivate/cleanup 状态
```

### 9.2 迁移代码对比

```cpp
// ==================== ROS1 ====================
#include <ros/ros.h>
#include <geometry_msgs/Twist.h>

class ChassisNode {
public:
    ChassisNode() {
        ros::NodeHandle nh;
        sub_ = nh.subscribe("/cmd_vel", 10, &ChassisNode::callback, this);
        pub_ = nh.advertise<geometry_msgs::Twist>("/odom_vel", 10);
        timer_ = nh.createTimer(ros::Duration(0.02), &ChassisNode::timerCb, this);
    }
};

int main(int argc, char **argv) {
    ros::init(argc, argv, "chassis_node");
    ChassisNode node;
    ros::spin();
}

// ==================== ROS2 ====================
#include <rclcpp/rclcpp.hpp>
#include <geometry_msgs/msg/twist.hpp>

class ChassisNode : public rclcpp::Node {  // 继承 Node！
public:
    ChassisNode() : Node("chassis_node") {
        // 注意：消息类型命名空间变了（geometry_msgs::Twist → geometry_msgs::msg::Twist）
        sub_ = create_subscription<geometry_msgs::msg::Twist>(
            "/cmd_vel", 10,
            std::bind(&ChassisNode::callback, this, std::placeholders::_1));
        
        pub_ = create_publisher<geometry_msgs::msg::Twist>("/odom_vel", 10);
        
        // 定时器
        timer_ = create_wall_timer(
            std::chrono::milliseconds(20),
            std::bind(&ChassisNode::timerCb, this));
    }
    
private:
    void callback(const geometry_msgs::msg::Twist::SharedPtr msg) {
        // 回调参数类型变了（ConstPtr → SharedPtr）
    }
    void timerCb() {}
    
    rclcpp::Subscription<geometry_msgs::msg::Twist>::SharedPtr sub_;
    rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr pub_;
    rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char **argv) {
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<ChassisNode>());
    rclcpp::shutdown();
}
```

---

## 十、AIRS 项目 ROS 驱动结构

```
你在 AIRS 写的 ROS 驱动包结构：

my_robot（功能包）
├── src/
│   ├── chassis_driver_node.cpp   （底盘驱动，SocketCAN→ROS）
│   ├── arm_driver_node.cpp        （机械臂驱动）
│   └── hand_driver_node.cpp       （灵巧手驱动）
├── include/
│   └── my_robot/
│       ├── can_interface.h        （SocketCAN封装）
│       └── motor_protocol.h       （电机通信协议）
├── launch/
│   ├── bringup.launch             （启动全部驱动）
│   └── chassis_only.launch        （仅启动底盘）
├── config/
│   └── chassis_params.yaml        （PID参数等）
├── CMakeLists.txt
└── package.xml

底盘驱动话题设计：
/cmd_vel          [geometry_msgs/Twist]     ← 订阅：速度指令
/odom             [nav_msgs/Odometry]       → 发布：里程计
/joint_states     [sensor_msgs/JointState]  → 发布：关节状态
/battery_status   [sensor_msgs/BatteryState]→ 发布：电池状态
/set_control_mode [SetControlMode srv]      ← 服务：切换控制模式
```

---

## 十一、面试高频问答

---

**Q1：ROS 中 Topic 和 Service 的区别，什么时候用哪个？**

A：Topic 是异步发布-订阅，发布者不需要等接收者处理完，适合持续流式数据（传感器数据、里程计、速度指令）；Service 是同步请求-响应，调用方会阻塞等待响应，适合需要立即得到结果的一次性操作（切换控制模式、查询设备状态、触发单次标定）。原则：如果数据是连续的、频率固定的，用 Topic；如果是"我要做某件事，需要知道成不成功"，用 Service。Action 是第三种，适合可能需要很长时间且需要进度反馈的任务（机械臂移动到目标点）。

---

**Q2：ROS 的 tf2 解决了什么问题？**

A：机器人系统中有大量坐标系：机器人本体、各传感器、地图、里程计等，不同节点需要在这些坐标系间互相转换数据。tf2 维护一棵坐标变换树，任意节点只需发布"我是相对于父坐标系的偏移"，tf2 自动计算任意两个坐标系间的变换链。还支持时间戳查询：不同传感器频率不同，tf2 可以做时间插值，返回"某时刻"的精确变换，避免因时间不一致导致的对齐错误。

---

**Q3：pluginlib 是什么？你为什么用它而不是直接继承类？**

A：pluginlib 是 ROS 的动态插件加载机制，让你在运行时指定用哪个类，而不是在编译时确定。主要优点：1. 无需重新编译导航栈就能换插件，只要把插件库编译好，在配置文件里写名字就能用；2. move_base 不依赖你的具体实现，只依赖 `nav_core::BaseLocalPlanner` 接口，彻底解耦；3. 用户可以自由组合：全局规划用 A*、局部规划用我自定义的插件。如果直接继承写死在一个包里，换一个算法就要重新编译整个导航栈。

---

**Q4：ROS2 为什么要去掉 rosmaster？**

A：ROS1 的 rosmaster 是中心化的服务发现，所有节点的注册和查找都通过它。问题是：rosmaster 挂了整个系统就挂了；另外分布式多机器人系统中，不同机器上的节点通信绕一个中心节点，效率低。ROS2 改用 DDS（Data Distribution Service），这是工业/军用领域成熟的发布订阅中间件，节点之间对等通信，通过 DDS discovery 自动发现彼此，不需要中心节点。系统更加鲁棒，也更适合多机器人协作。

---

**Q5：你的自定义导航插件遇到了什么问题，怎么调试的？**

A：最开始遇到的问题是机器人在弯道高速过弯时会冲出赛道，原因是 PID 参数太激进、加速度没有限制。调试过程：1. 用 `rosbag record` 录制实车数据；2. 用 `rqt_plot` 实时画出横向误差和速度曲线，发现弯道处误差突增；3. 分析后增加了曲率感知减速：提前计算前方路径曲率，曲率大（急弯）时提前降速；4. 增加加速度限制，防止急剧速度变化导致侧滑。另一个问题是插件初始化时需要 costmap 已经准备好，但有时 costmap 更新比插件初始化慢，加了一个 `while (!costmap_ros_->isCurrent())` 等待循环解决。

---

## 推荐学习资源

| 资料 | 类型 | 说明 |
|---|---|---|
| ROS 官方教程 | 网站 | wiki.ros.org/ROS/Tutorials |
| 古月居 ROS 21 讲 | B站 | 搜"古月居ROS"，经典入门 |
| ROS Navigation 文档 | 网站 | wiki.ros.org/navigation |
| ROS2 官方文档 | 网站 | docs.ros.org/en/humble |
| 《机器人操作系统 ROS2 实践》| 书籍 | 国内较新的ROS2书 |
