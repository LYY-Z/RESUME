# 嵌入式方向 · 05 · ROS 与机器人开发

> **覆盖简历条目**：AIRS ROS 驱动节点、智能车导航栈 / 自定义插件、ROS2 迁移
> **难度**：⭐⭐ 机器人方向公司必考，汽车/消费电子公司不考

---

## 目录

- [目录](#目录)
- [一、ROS 基础架构](#一ros基础架构)
- [二、话题（Topic）通信](#二话题topic通信)
- [三、服务（Service）通信](#三服务service通信)
- [四、参数服务器](#四参数服务器)
- [五、自定义消息与接口](#五自定义消息与接口)
- [六、tf 坐标变换](#六tf坐标变换)
- [七、rosbag 录制与回放](#七rosbag录制与回放)
- [八、导航栈与 Nav2](#八导航栈与nav2)
- [九、SLAM 与多传感器融合定位](#九slam与多传感器融合定位)
- [十、ROS2 迁移要点](#十ros2迁移要点)
- [十一、ROS2 QoS 深度理解](#十一ros2qos深度理解)
- [十二、Executor、回调组与生命周期节点](#十二executor回调组与生命周期节点)
- [十三、ROS2 调试工具与工程化实践](#十三ros2调试工具与工程化实践)
- [十四、AIRS 项目 ROS 驱动结构](#十四airs项目ros驱动结构)
- [十五、面试高频问答（综合）](#十五面试高频问答综合)
- [附录、推荐学习资源](#附录推荐学习资源)

---

## 一、ROS 基础架构

### ROS 核心概念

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

### ROS 通信机制内部原理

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

### C++ Publisher/Subscriber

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

### 自定义 Service 类型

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

## 五、自定义消息与接口

### 自定义消息类型

```
目录结构（my_msgs 功能包）：
my_msgs/
├── msg/
│   ├── MotorCommand.msg     # 自定义消息
│   └── RobotStatus.msg
├── srv/
│   └── SetPIDGain.srv      # 自定义服务
├── action/
│   └── MoveJoint.action    # 自定义 Action
├── CMakeLists.txt
└── package.xml
```

**MotorCommand.msg**：
```
# 电机控制指令消息
std_msgs/Header header    # 时间戳+坐标系
uint8   motor_id          # 电机 ID（0-7）
float32 position          # 目标位置（rad）
float32 velocity          # 目标速度（rad/s）
float32 torque            # 目标力矩（N·m）
uint8   control_mode      # 0=位置，1=速度，2=力矩，3=混合
```

**SetPIDGain.srv**：
```
# 动态设置 PID 增益
uint8   axis      # 轴编号
float32 kp
float32 ki
float32 kd
---              # 分隔符（--- 以上是 Request，以下是 Response）
bool    success
string  message
```

**MoveJoint.action**：
```
# 关节运动 Action
float32 target_angle      # 目标角度（rad）
float32 max_velocity      # 最大速度（rad/s）
---                       # Goal 和 Result 分隔
float32 final_angle       # 最终到达角度
float32 execution_time    # 总执行时间（s）
---                       # Result 和 Feedback 分隔
float32 current_angle     # 当前角度（实时反馈）
float32 remaining_time    # 预估剩余时间（s）
```

**CMakeLists.txt 关键部分**：
```cmake
find_package(rosidl_default_generators REQUIRED)

rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/MotorCommand.msg"
  "msg/RobotStatus.msg"
  "srv/SetPIDGain.srv"
  "action/MoveJoint.action"
  DEPENDENCIES std_msgs geometry_msgs
)
```

---

## 六、tf 坐标变换

### 坐标系树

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

### ROS2 坐标变换（TF2）完全指南

#### 为什么需要 TF？

机器人系统有多个坐标系：`map`（全局地图）→ `odom`（里程计）→ `base_link`（机器人本体）→ `base_laser`（激光雷达）

每个传感器数据都在自己的坐标系中，TF 负责维护所有坐标系之间的变换关系（位置+姿态）。

#### 发布 TF 变换

```cpp
#include <tf2_ros/transform_broadcaster.h>
#include <geometry_msgs/msg/transform_stamped.hpp>
#include <tf2/LinearMath/Quaternion.h>

// 动态 TF（如里程计更新 odom→base_link）
class OdomPublisher : public rclcpp::Node {
public:
    OdomPublisher() : Node("odom_publisher") {
        tf_broadcaster_ = std::make_unique<tf2_ros::TransformBroadcaster>(*this);
    }
    
    void publish_odom_tf(double x, double y, double theta) {
        geometry_msgs::msg::TransformStamped t;
        t.header.stamp = this->now();
        t.header.frame_id = "odom";     // 父坐标系
        t.child_frame_id = "base_link"; // 子坐标系
        
        t.transform.translation.x = x;
        t.transform.translation.y = y;
        t.transform.translation.z = 0.0;
        
        // 欧拉角→四元数（仅偏航角）
        tf2::Quaternion q;
        q.setRPY(0, 0, theta);
        t.transform.rotation.x = q.x();
        t.transform.rotation.y = q.y();
        t.transform.rotation.z = q.z();
        t.transform.rotation.w = q.w();
        
        tf_broadcaster_->sendTransform(t);
    }

private:
    std::unique_ptr<tf2_ros::TransformBroadcaster> tf_broadcaster_;
};

// 静态 TF（固定的，如 base_link→base_laser）
// 方法1：launch 文件中配置
// static_transform_publisher --x 0.15 --y 0 --z 0.2 
//     --yaw 0 --pitch 0 --roll 0 --frame-id base_link --child-frame-id base_laser
```

#### 查询 TF 变换

```cpp
#include <tf2_ros/buffer.h>
#include <tf2_ros/transform_listener.h>
#include <tf2_geometry_msgs/tf2_geometry_msgs.hpp>

class TFQuerier : public rclcpp::Node {
public:
    TFQuerier() : Node("tf_querier") {
        tf_buffer_ = std::make_unique<tf2_ros::Buffer>(this->get_clock());
        tf_listener_ = std::make_shared<tf2_ros::TransformListener>(*tf_buffer_);
    }
    
    // 查询激光雷达坐标系下的点，转换到 map 坐标系
    geometry_msgs::msg::PointStamped transform_point(
            const geometry_msgs::msg::PointStamped& pt_in_laser) {
        geometry_msgs::msg::PointStamped pt_in_map;
        try {
            // 查询 base_laser → map 的变换（超时 1s）
            tf_buffer_->transform(pt_in_laser, pt_in_map, "map",
                                   tf2::durationFromSec(1.0));
        } catch (const tf2::TransformException& ex) {
            RCLCPP_WARN(this->get_logger(), "TF lookup failed: %s", ex.what());
        }
        return pt_in_map;
    }

private:
    std::unique_ptr<tf2_ros::Buffer> tf_buffer_;
    std::shared_ptr<tf2_ros::TransformListener> tf_listener_;
};
```

---

> 文档版本：v3.0 | 更新日期：2026-06-01
> 新增：§17 Nav2深度 | §18 调试工具 | §19 自定义消息 | §20 TF2完全指南

---

## 七、rosbag 录制与回放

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

## 八、导航栈与 Nav2

### 导航栈架构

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

### 关键参数配置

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

### Nav2 导航框架深度解析

> 来源：ROS2 官方文档、项目实战经验（P5_智能车）

#### Nav2 整体架构

```
Nav2（Navigation 2）是 ROS2 标准导航框架：

                    ┌───────────────────┐
                    │   用户/应用层      │
                    │ NavigateToPose    │
                    │ (Action Client)   │
                    └────────┬──────────┘
                             │ Action
                    ┌────────▼──────────┐
                    │  BT Navigator     │
                    │  (行为树导航器)   │
                    └────┬─────────┬───┘
                         │         │
              ┌──────────▼───┐  ┌──▼──────────┐
              │ Global Planner│  │Local Planner│
              │ (全局规划)   │  │(局部规划)   │
              │ NavfnPlanner  │  │DWB/TEB/MPPI │
              └──────────┬───┘  └──┬──────────┘
                         │         │
                    ┌────▼─────────▼────┐
                    │   Costmap 2D      │
                    │ (代价地图)        │
                    │ Global + Local    │
                    └────────┬──────────┘
                             │
                    ┌────────▼──────────┐
                    │  Controller Server│
                    │  (速度指令输出)   │
                    └────────┬──────────┘
                             │ /cmd_vel
                    ┌────────▼──────────┐
                    │   机器人底盘       │
                    └───────────────────┘
```

#### 代价地图（Costmap 2D）深度

```yaml
# 全局代价地图配置（nav2_params.yaml）
global_costmap:
  global_costmap:
    ros__parameters:
      # 地图更新频率（低一些节省资源）
      update_frequency: 1.0    # Hz
      publish_frequency: 1.0   # Hz
      
      # 坐标系
      global_frame: map
      robot_base_frame: base_link
      
      # 机器人尺寸（用于膨胀层）
      robot_radius: 0.22        # 圆形机器人半径（m）
      
      # 代价地图层叠加
      plugins: ["static_layer", "inflation_layer"]
      
      static_layer:
        plugin: "nav2_costmap_2d::StaticLayer"
        map_subscribe_transient_local: True
        
      inflation_layer:
        plugin: "nav2_costmap_2d::InflationLayer"
        cost_scaling_factor: 3.0   # 衰减系数（越大衰减越快）
        inflation_radius: 0.55      # 膨胀半径（m）
        # 代价值计算：cell_cost = 253 * e^(-k * (d - r))
        # d=离障碍距离，r=机器人半径，k=cost_scaling_factor

# 局部代价地图配置（动态更新，用于实时避障）
local_costmap:
  local_costmap:
    ros__parameters:
      update_frequency: 5.0    # 更高频率，实时避障
      publish_frequency: 2.0
      
      global_frame: odom
      robot_base_frame: base_link
      
      # 滚动窗口大小（局部地图范围）
      rolling_window: true
      width: 3.0               # 米
      height: 3.0
      resolution: 0.05          # 分辨率 5cm/格
      
      plugins: ["obstacle_layer", "inflation_layer"]
      
      obstacle_layer:
        plugin: "nav2_costmap_2d::ObstacleLayer"
        enabled: True
        observation_sources: scan
        scan:
          topic: /scan
          max_obstacle_height: 2.0
          clearing: True       # 允许清除（传感器看不到的地方变为free）
          marking: True        # 允许标记（传感器看到的地方变为occupied）
          data_type: "LaserScan"
          raytrace_max_range: 3.0   # 光线投射最大距离（障碍物清除范围）
          obstacle_max_range: 2.5   # 障碍物最大有效距离
```

#### Nav2 路径规划器（Planner）

**NavFn（全局规划器）**：
```
NavFn 使用 Dijkstra 或 A* 算法规划全局路径：

原理：
1. 将 Costmap 转换为势场（Potential Field）
2. 从目标点向外传播势值（BFS方式）
3. 从当前位置沿势梯度下降找到最短路径

配置：
planner_server:
  ros__parameters:
    planner_plugins: ["GridBased"]
    GridBased:
      plugin: "nav2_navfn_planner/NavfnPlanner"
      tolerance: 0.5           # 目标点容许误差（m）
      use_astar: false         # false=Dijkstra，true=A*
      allow_unknown: true      # 是否允许穿越未探索区域
```

**DWB（局部规划器）**：
```
DWB（Dynamic Window Approach B）：
1. 在速度空间中采样候选速度（v, ω）
2. 对每个候选速度，模拟前向一段时间的轨迹
3. 评分函数对每条轨迹打分：
   - PathDistance：路径偏离评分
   - GoalDistance：目标方向评分  
   - ObstacleProximity：障碍物距离惩罚
   - Heading：朝向目标评分
4. 选择得分最高的速度发布

MPPI（最新，ROS2 Humble 引入）：
更先进的基于采样的优化方法
速度更快，对非线性约束处理更好
适合复杂动力学模型的机器人
```

#### 导航行为树（Behavior Tree）

```xml
<!-- Nav2 默认导航行为树 -->
<root main_tree_to_execute="MainTree">
  <BehaviorTree ID="MainTree">
    <RecoveryNode number_of_retries="6" name="NavigateRecovery">
      
      <!-- 主导航流程 -->
      <PipelineSequence name="NavigateWithReplanning">
        <RateController hz="1.0">
          <ComputePathToPose goal="{goal}" path="{path}" planner_id="GridBased"/>
        </RateController>
        <FollowPath path="{path}" controller_id="FollowPath"/>
      </PipelineSequence>

      <!-- 导航失败时的恢复行为序列 -->
      <ReactiveFallback name="RecoveryFallback">
        <GoalUpdated/>  <!-- 检查是否有新目标 -->
        <RoundRobin name="RecoveryActions">
          <Sequence>
            <ClearEntireCostmap name="ClearLocal" service_name="local_costmap/clear_entirely_local_costmap"/>
            <ClearEntireCostmap name="ClearGlobal" service_name="global_costmap/clear_entirely_global_costmap"/>
          </Sequence>
          <Spin spin_dist="1.57"/>   <!-- 旋转 90° -->
          <Wait wait_duration="5"/>   <!-- 等待 5s -->
          <BackUp backup_dist="0.15"/> <!-- 后退 15cm -->
        </RoundRobin>
      </ReactiveFallback>
      
    </RecoveryNode>
  </BehaviorTree>
</root>
```

#### Nav2 Action 调用（Python 示例）

```python
# Python 调用 Nav2 导航到指定位置
import rclpy
from rclpy.action import ActionClient
from rclpy.node import Node
from nav2_msgs.action import NavigateToPose
from geometry_msgs.msg import PoseStamped
import math

class NavClient(Node):
    def __init__(self):
        super().__init__('nav_client')
        self._action_client = ActionClient(self, NavigateToPose, 'navigate_to_pose')
    
    def navigate_to(self, x, y, yaw_deg):
        # 等待 Action Server 就绪
        self._action_client.wait_for_server()
        
        # 构造目标
        goal_msg = NavigateToPose.Goal()
        goal_msg.pose = PoseStamped()
        goal_msg.pose.header.frame_id = 'map'
        goal_msg.pose.header.stamp = self.get_clock().now().to_msg()
        goal_msg.pose.pose.position.x = x
        goal_msg.pose.pose.position.y = y
        
        # 欧拉角 → 四元数（仅偏航角）
        yaw_rad = math.radians(yaw_deg)
        goal_msg.pose.pose.orientation.z = math.sin(yaw_rad / 2)
        goal_msg.pose.pose.orientation.w = math.cos(yaw_rad / 2)
        
        # 发送目标（带反馈回调）
        send_goal_future = self._action_client.send_goal_async(
            goal_msg,
            feedback_callback=self.feedback_callback
        )
        rclpy.spin_until_future_complete(self, send_goal_future)
        
        goal_handle = send_goal_future.result()
        if not goal_handle.accepted:
            self.get_logger().error('Goal rejected!')
            return False
        
        # 等待结果
        result_future = goal_handle.get_result_async()
        rclpy.spin_until_future_complete(self, result_future)
        return result_future.result().status == 4  # SUCCEEDED
    
    def feedback_callback(self, feedback_msg):
        feedback = feedback_msg.feedback
        self.get_logger().info(
            f'Distance remaining: {feedback.distance_remaining:.2f}m'
        )

def main():
    rclpy.init()
    client = NavClient()
    # 导航到坐标 (2.0, 1.5)，朝向 90°
    success = client.navigate_to(2.0, 1.5, 90.0)
    print(f"Navigation {'succeeded' if success else 'failed'}")
```

### 自定义 BaseLocalPlanner 插件

这是你简历中的核心技术亮点，面试时必须能完整讲述。

#### 为什么需要自定义插件？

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

#### 插件实现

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

#### pluginlib 注册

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

## 九、SLAM 与多传感器融合定位

这部分直接对应智能车项目，也是很多面试官最爱深挖的一块。

### 为什么导航系统需要“定位”和“建图”两件事

很多初学者会把 SLAM、定位、导航混成一个概念。

其实可以这样分：
- 建图：我要知道环境长什么样
- 定位：我要知道我现在在地图里的哪里
- 规划：我要知道接下来怎么走
- 控制：我要把规划结果转成速度和转向输出

如果没有可靠定位，后面的规划和控制都会建立在错误前提上。

### Hector SLAM、Gmapping、Cartographer 有什么差异

这类对比很适合面试。

#### Hector SLAM
- 更依赖激光匹配
- 不强依赖轮速里程计
- 适合小型场景快速建图
- 对激光频率和姿态稳定性比较敏感

#### Gmapping
- 经典 2D SLAM
- 基于粒子滤波思想
- 常和里程计一起使用
- 对中小场景比较常见

#### Cartographer
- 工程化更强
- 支持更复杂的图优化和回环
- 对算力要求通常更高
- 调参复杂度也更高

如果面试官问“为什么你项目没一上来就用最复杂的方案”，一个成熟答案是：
因为项目要在有限算力、有限时间内先跑通可靠链路，小车室内小场景优先选择部署成本更低、调试更快的方案，再逐步演进。

### EKF 融合到底在干什么

扩展卡尔曼滤波本质上是在做两件事：
- 预测：根据系统运动模型预测下一时刻状态
- 更新：用观测数据修正预测误差

在机器人里常见输入是：
- IMU：角速度、加速度，更新快，但会漂
- 轮速计/编码器：短时间稳定，但打滑时会失真
- 激光里程计：对环境依赖强，但全局几何信息更好

融合的目的不是“哪个最准就听谁的”，而是让不同传感器在各自擅长的时间尺度和误差类型上互补。

### 为什么 IMU + 里程计 + 激光 融合后会更稳

因为三者错误模式不同：
- IMU 高频、短时响应好，但积分会漂
- 轮速计受打滑影响明显
- 激光匹配相对稳，但可能在特征稀少或动态障碍多时抖动

融合后常见效果是：
- 高频姿态变化由 IMU 托底
- 车体平面运动由里程计提供连续性
- 激光负责长时间漂移校正

这就是工程上常说的“快但会漂”和“稳但慢”互补。

### 为什么 EKF 也会发散

这也是高频追问。

常见原因包括：
- 运动模型不对
- 观测噪声协方差设置不合理
- 时间戳不同步
- 坐标系定义错误
- 传感器外参不准
- 系统在强非线性区间，线性化误差过大

所以你调 EKF 不是只改两个参数，而是要先确认：
- topic 时间戳是否单调
- tf 链路是否闭合且方向正确
- IMU 是否做了静态校准
- 融合输入是不是重复计入了同一种信息

### tf2 为什么常和融合问题绑在一起

因为融合本质是在同一参考系下合并多源观测。

一旦 tf 链错了，哪怕滤波公式没问题，结果也一定错。

典型错误：
- 把 `base_link -> laser` 写反
- 激光雷达安装偏移没补偿
- odom、map、base_link 的职责混淆
- 查询 tf 时没有考虑时间戳，拿了错误时刻的变换

所以很多“EKF 不稳定”最后查出来不是滤波算法错，而是坐标系和时间同步错。

---

## 十、ROS2 迁移要点

### ROS1 vs ROS2 对比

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

### 迁移代码对比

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

## 十一、ROS2 QoS 深度理解

这一节非常重要，因为 ROS2 和 ROS1 的一个根本差异就在 QoS。

很多面试官会先问“ROS2 为什么比 ROS1 更适合机器人系统”，如果你只答“因为 ROS2 更先进、用了 DDS”，这不够。真正拉开差距的是你能不能继续解释：
- 为什么激光数据适合 best effort
- 为什么服务默认要 reliable
- 为什么 durability 不匹配时节点根本连不上
- 为什么同一 topic 名字相同也可能收不到消息

### QoS 是什么

ROS2 官方文档把 QoS 定义为一组通信策略的组合。你可以把它理解为“这条数据流怎么发、缓存多少、是否必须送达、过期多久、节点挂了怎么算失活”。

核心策略包括：
- History：保留历史的方式
- Depth：队列深度
- Reliability：可靠传输还是尽力而为
- Durability：新订阅者能不能拿到旧消息
- Deadline：两次消息之间允许的最大间隔
- Lifespan：消息多久过期
- Liveliness：如何证明发布者还活着

### 最常见的 4 个 QoS 策略怎么理解

#### History + Depth

这两个一起看，类似 ROS1 里你常说的队列长度，但更严格。

- `keep last`：只保留最近 N 条
- `keep all`：理论上保留所有消息，但受底层资源限制
- `depth`：只有在 `keep last` 时才真正生效

对机器人来说，很多传感器流没有必要保留很久的旧数据，因为控制器更关心“现在的状态”。

#### Reliability

- `best effort`：尽量发，但丢了不补
- `reliable`：必须交付，必要时重传

不要机械地认为 reliable 一定更好。

例如激光雷达、IMU、相机帧这种高频流：
- 旧帧补发回来时，控制器可能已经不需要它了
- 重传会让排队延迟变大
- 最后系统拿到的是“完整但过时”的信息

所以传感器数据经常优先考虑 best effort，而服务调用、控制确认这类更偏可靠性需求的链路更适合 reliable。

#### Durability

- `volatile`：新订阅者只看以后产生的新消息
- `transient local`：发布者保存一部分历史，新加入的订阅者也能拿到

它相当于 ROS1 里“latched topic”的增强版。

如果你要发布静态配置、地图元信息、一次性状态广播，transient local 很有用；但如果是高频传感器流，通常没必要。

#### Deadline / Lifespan / Liveliness

这三项是很多同学会忽略，但面试深挖非常喜欢问的。

- Deadline：你承诺多久至少发一条
- Lifespan：消息存活多久，过期就丢
- Liveliness：系统怎么判断发布者还活着

这几个策略的价值不只是“更严谨”，而是让系统可以显式感知异常，而不是等业务层慢慢发现“怎么没数据了”。

### QoS 不兼容时为什么会“看起来一切正常，但就是没消息”

ROS2 官方文档强调了 QoS 采用“请求-提供”兼容模型。

可以直观理解成：
- 订阅者提出最低要求
- 发布者说明自己最多能提供什么
- 只有两边兼容，连接才会建立

最常见的坑：

1. 发布端 `best effort`，订阅端要求 `reliable`
结果：不兼容，收不到消息。

2. 发布端 `volatile`，订阅端要求 `transient local`
结果：也不兼容。

所以 ROS2 排查“有 topic 但没数据”时，不能只看 topic 名字和消息类型，还要看 QoS。

### 项目里怎么选 QoS

一个比较像真实项目的经验分层：

- 激光、IMU、摄像头：偏向 `best effort + keep last`
- 控制指令、服务请求：偏向 `reliable`
- 地图、静态配置、一次性广播：可以考虑 `transient local`
- 高频控制回路：队列尽量小，避免积压旧消息

你面试里可以这样解释：
“我不是按组件名选 QoS，而是按消息语义选。越强调最新值，越倾向低延迟和浅队列；越强调必须送达，越倾向 reliable。”

### ROS2 为什么底层还是 UDP，却能提供 reliable

这是常见追问。

因为 ROS2 通常基于 DDS，而 DDS 自己在应用层/中间件层实现了可靠性控制。也就是说：
- 传输层常是 UDP
- 但 DDS 在更高一层做重传、发现、缓存、匹配和会话管理

所以它既保留了 UDP 适合组播、低开销的优点，又通过中间件机制实现了接近 TCP 语义的可靠通信策略。

这也是 ROS2 比 ROS1 更灵活的原因之一。

---

## 十二、Executor、回调组与生命周期节点

这部分是“会用 ROS2”和“真正理解 ROS2”的分水岭。

### Executor 是什么

在 ROS2 里，回调不是自动自己执行的，而是由 Executor 调度执行。

你可以把 Executor 理解成：
- 谁来取出准备好的订阅回调、定时器回调、服务回调
- 谁来决定这些回调是串行跑还是并行跑

最常见两种：
- 单线程执行器：简单，行为好预测
- 多线程执行器：吞吐更高，但更容易出现共享数据竞争

### 为什么同一个节点里也会有“并发问题”

因为一个节点可能同时有：
- 订阅回调
- 定时器回调
- 服务回调
- 参数更新回调

如果用了多线程 Executor，这些回调可能并发执行。于是就会产生：
- 控制参数被更新到一半，控制回调刚好读取
- 传感器缓存被两个回调同时修改
- 服务回调阻塞太久，拖慢其他数据处理

这也是为什么 ROS2 引入了 Callback Group。

### Callback Group 有什么用

它的核心作用是限制“哪些回调能并发，哪些不能”。

常见两类：
- Mutually Exclusive：同组回调互斥执行
- Reentrant：允许同组回调并发执行

一个实用思路：
- 控制闭环、状态修改、硬件访问放进互斥组
- 纯计算、日志上报、无共享状态的处理放进可重入组

这样既能利用多线程，又不至于把硬件状态搞乱。

### 生命周期节点为什么适合机器人系统

Lifecycle Node 最大的价值，是把节点从“只要进程活着就算启动成功”，升级成“有明确状态机的可控组件”。

常见状态可以理解为：
- Unconfigured：对象建好了，但资源没准备
- Inactive：资源就绪，但还不对外工作
- Active：开始真正收发数据
- Finalized：准备退出

这对于机器人尤其重要，因为很多节点启动是有依赖顺序的：
- 传感器还没准备好，控制器不能先跑
- 地图没加载完成，导航节点不该直接开始规划
- 串口或 CAN 初始化失败时，节点不应假装自己“已经启动”

### 生命周期节点在你的项目里怎么用才合理

以智能车或 AIRS 驱动为例，一个更成熟的驱动节点启动过程应该是：

1. `on_configure()`：读取参数、打开串口/CAN、分配缓存
2. `on_activate()`：开始创建定时器、发布话题、允许控制命令进入
3. `on_deactivate()`：停止下发控制，保留资源
4. `on_cleanup()`：释放设备句柄和缓存

这样做的好处是：
- 出错点更清晰
- 启停行为更可控
- 更适合系统联调和自动恢复

---

## 十三、ROS2 调试工具与工程化实践

### 常用调试命令速查

```bash
# 节点调试
ros2 node list                          # 列出所有运行的节点
ros2 node info /my_node                 # 查看节点的 pub/sub/srv
ros2 topic echo /cmd_vel                # 实时打印话题消息
ros2 topic hz /scan                     # 统计话题频率（实测 vs 期望）
ros2 topic bw /camera/image_raw         # 统计话题带宽

# 服务调试
ros2 service list                       # 列出所有服务
ros2 service call /add_two_ints example_interfaces/srv/AddTwoInts "{a: 2, b: 3}"

# 参数调试
ros2 param list /my_node                # 列出节点参数
ros2 param get /my_node target_speed    # 获取参数值
ros2 param set /my_node target_speed 1.5  # 动态修改参数

# TF 调试
ros2 run tf2_tools view_frames          # 生成 TF 树 PDF
ros2 run tf2_ros tf2_echo map base_link # 实时显示两帧间的变换

# rqt 工具集
rqt_graph                               # 可视化节点关系图
rqt_plot /odom/twist/twist/linear/x     # 实时绘制数据曲线
rqt_console                             # 查看所有节点的 log

# 录制与回放
ros2 bag record -o my_bag /scan /odom /tf  # 录制指定话题
ros2 bag play my_bag                        # 回放（可加 --rate 0.5 慢放）
ros2 bag info my_bag                        # 查看 bag 信息（帧率、时长等）
```

### ROS2 日志系统

```cpp
// 日志级别（从低到高）
RCLCPP_DEBUG(this->get_logger(), "详细调试信息，发布版本不输出");
RCLCPP_INFO(this->get_logger(), "正常运行信息");
RCLCPP_WARN(this->get_logger(), "警告，系统仍可运行");
RCLCPP_ERROR(this->get_logger(), "错误，部分功能失败");
RCLCPP_FATAL(this->get_logger(), "致命错误，系统无法继续");

// 限频输出（避免高频话题回调刷满日志）
RCLCPP_INFO_THROTTLE(this->get_logger(), *this->get_clock(), 
                      1000,  // 最多每1000ms输出一次
                      "Current speed: %.2f m/s", current_speed_);

// 条件输出
RCLCPP_WARN_EXPRESSION(this->get_logger(), 
                         battery_voltage < 3.5, 
                         "Low battery: %.2fV", battery_voltage);

// 命令行控制日志级别
ros2 run my_pkg my_node --ros-args --log-level DEBUG
```

### 性能分析与优化

```bash
# 测量 ROS2 通信延迟
ros2 run demo_nodes_cpp talker &
ros2 run demo_nodes_cpp listener &
ros2 topic delay /chatter   # 显示发布到接收的延迟

# 检查系统资源占用
htop                            # CPU/内存实时监控（绑核效果可见）
ros2 run rclpy_components component_container  # 查看组合节点
perf stat ros2 run pkg node     # 详细 CPU 性能计数器

# 分析消息丢失
ros2 topic echo /scan --no-arr --qos-reliability best_effort
# 如果用 reliable 但订阅方太慢，best_effort 会丢帧
# 用 ros2 topic hz 看实际频率 vs 发布频率
```

---

## 十四、AIRS 项目 ROS 驱动结构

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

## 十五、面试高频问答（综合）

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

### 项目实战深度追问

---

**Q6：ROS2 中 topic 存在、类型也对，但就是收不到消息，你第一时间查什么？**

A：先查 QoS，而不是先怀疑代码逻辑。因为 ROS2 中同名同类型的话题，若发布端和订阅端 QoS 不兼容，也不会真正建立连接。第一步我会用命令行或可视化工具看两边的 reliability、durability、depth 是否匹配；第二步看时间戳和回调是否真的在触发；第三步再看网络发现、域 ID、节点命名空间等问题。这个排查顺序比一上来盲目改代码更高效。

---

**Q7：为什么激光和 IMU 这类高频传感器不一定用 reliable？**

A：因为控制和定位更看重“新鲜度”而不是“绝不丢一帧”。reliable 在网络抖动时会等待重传，可能让旧数据排队，最后控制器拿到的是完整但滞后的数据；best effort 虽然可能丢少量帧，但通常能更快把最新数据送到下游。对高频传感器流来说，延迟放大往往比偶发丢帧更危险。

---

**Q8：你自定义局部规划器时，怎么证明问题出在规划器而不是底层控制器？**

A：我会先分层观测。先固定底层控制参数，只回放同一段轨迹数据，看局部规划输出的目标速度和曲率是否已经不合理；再对比控制器输入和实际执行误差。如果规划器在弯道前没有提前降速，或者输出轨迹本身贴边过紧，那问题更偏规划层；如果规划输出合理，但实际跟踪振荡严重，问题更偏控制层。通过 rosbag 回放和曲线对比，可以避免把所有问题都推给 PID 或“机械结构不稳”。

---

**Q9：为什么很多机器人系统要把驱动节点、定位节点、规划节点拆开，而不是做成一个大节点？**

A：因为这三类模块的更新频率、故障模式和调试方式都不同。驱动节点更偏硬件访问和实时性；定位节点更偏状态估计；规划节点更偏算法决策。拆开后好处是职责清晰、问题边界清晰、便于替换和回放验证，也更符合 ROS 的模块化思想。如果全塞进一个大节点，短期可能写起来快，但长期维护、定位问题、替换算法都会变得很难。

---

**Q10：tf 查询为什么要带超时和异常处理？**

A：因为 tf 数据不是总能立刻可用。系统刚启动时，某些静态或动态变换可能还没发布；网络抖动或节点重启时，也可能出现暂时缺失。如果直接无保护调用，一旦拿不到变换就可能抛异常或导致控制链路停住。更稳妥的做法是给查询设置超时、捕获异常，并在失败时采用降级策略，比如沿用上一帧可用结果、暂停控制输出或切入安全模式。

---

**Q11：ROS1 迁 ROS2 最难的不是 API 替换，而是什么？**

A：真正麻烦的是通信语义和系统行为变化，不是把 `ros::NodeHandle` 改成 `rclcpp::Node` 这么简单。ROS2 引入了 QoS、Executor、Callback Group、Lifecycle、DDS 发现机制，这些都会改变节点启动顺序、消息延迟、回调并发和故障表现。很多“代码能编译”不代表“系统行为和以前一样”，所以迁移的核心是重新验证时序、队列和部署行为。

---

## 附录、推荐学习资源

| 资料 | 类型 | 说明 |
|---|---|---|
| ROS 官方教程 | 网站 | wiki.ros.org/ROS/Tutorials |
| 古月居 ROS 21 讲 | B站 | 搜"古月居ROS"，经典入门 |
| ROS Navigation 文档 | 网站 | wiki.ros.org/navigation |
| ROS2 官方文档 | 网站 | docs.ros.org/en/humble |
| 《机器人操作系统 ROS2 实践》| 书籍 | 国内较新的ROS2书 |

---

## MuJoCo 物理引擎仿真（新版简历新增）

> 📌 **新版简历 VLAI 机械臂基于 MuJoCo 搭建仿真环境验证运动学算法正确性**。

### MuJoCo vs Gazebo

| | MuJoCo | Gazebo |
|------|--------|--------|
| 接触动力学 | **精确**（凸优化求解器） | 粗糙（ODE/Bullet 近似） |
| 仿真速度 | **快 3~5 倍** | 慢 |
| 模型格式 | MJCF（XML） | URDF/SDF |
| 适用场景 | 机器人控制、强化学习 | ROS 集成、完整仿真 |
| 开发者 | DeepMind | Open Robotics |

### 基本仿真流程

```cpp
#include <mujoco/mujoco.h>

// 1. 加载模型
mjModel* m = mj_loadXML("7dof_arm.xml", NULL, NULL, 0);
mjData* d = mj_makeData(m);

// 2. 仿真循环
while (d->time < 2.0) {
    // 设置控制信号（如 IK 解算出的关节角度）
    for (int i = 0; i < 7; i++) d->ctrl[i] = q_target[i];
    
    mj_step(m, d);  // 步进仿真
    
    // 读取末端位置验证精度
    printf("End-effector: %.4f, %.4f, %.4f\n", 
           d->site_xpos[0], d->site_xpos[1], d->site_xpos[2]);
}
mj_deleteData(d);
mj_deleteModel(m);
```

---

## Orocos KDL 动力学与 SVD 逆运动学（新版简历新增）

> 📌 **新版简历 VLAI 机械臂使用 Orocos KDL 实现前馈补偿，使用 SVD 阻尼最小二乘法求解逆运动学**。

### KDL 动力学前馈补偿

PID 反馈是被动的——误差产生后才纠正。KDL 前馈提前计算三项补偿力矩：

| 补偿类型 | 原理 | 效果 |
|------|------|------|
| **重力补偿** | 根据当前关节角计算各关节重力力矩 | 机械臂水平伸展时自动加大力矩 |
| **科氏力补偿** | 多关节同时运动时产生的耦合惯性力 | 高速运动时不相干扰 |
| **摩擦力补偿** | tanh 函数建模库仑+粘滞摩擦 | 消除启动时的静摩擦死区 |

前馈提供"正确答案的预估值"，PID 只修正预测误差——跟踪精度从毫米级提升到亚毫米级。

### SVD 阻尼最小二乘逆运动学

七自由度机械臂的雅可比矩阵是 6×7（6 维任务 × 7 维关节），不是方阵，不能直接求逆。

**伪逆（Moore-Penrose）**：Δq = Jᵀ(J·Jᵀ)⁻¹ Δx。奇异点附近 J·Jᵀ 的特征值→0，求逆时数值爆炸。

**阻尼最小二乘（DLS）**：Δq = Jᵀ(J·Jᵀ + λ²I)⁻¹ Δx。λ 在"精确跟踪"和"数值稳定"之间折中——远离奇异点时 λ 小，接近奇异点时 λ 大。

**为什么用 SVD**：SVD 分解直接给出奇异值 σᵢ。条件数 κ = σ_max / σ_min 是判断奇异性的直观指标。σ_min 太小 → 接近奇异点 → 增大 λ。

### 查表预计算优化

IK 计算耗时 2~5ms，VR 遥操作需要 100Hz 响应。将工作空间离散化为 3D 栅格，离线预计算每个格点的 IK 解存入 hashmap。运行时查表命中 < 0.01ms，未命中回退实时求解。

---

## ROS dynamic_reconfigure 动态参数（新版简历新增）

> 📌 **新版简历 AIRS 平衡控制使用 ROS 动态参数服务在线整定 PID 参数**。

### 和 ROS Service 的区别

| | ros::Service | dynamic_reconfigure |
|------|-------------|-------------------|
| 触发 | `rosservice call` 手动敲命令 | rqt GUI 拖动滑块 |
| 速度 | 每次 ~1 秒 | **实时拖动即生效** |
| 可视化 | 无 | rqt_reconfigure 图形界面 |
| 适用 | 离散/偶尔变更 | 连续/高频参数整定 |

### 实现要点

1. 编写 `.cfg` 文件声明参数（Python 语法，定义参数名/类型/范围/默认值）
2. `CMakeLists.txt` 中调用 `generate_dynamic_reconfigure_options()`
3. 编译后自动生成 `XXXConfig.h` 头文件
4. C++ 服务端继承 `dynamic_reconfigure::Server<XXXConfig>` 并设置回调
5. 运行时用 `rosrun rqt_reconfigure rqt_reconfigure` 打开 GUI 拖动调参

### 面试追问：为什么不直接写 dead_reckoning 把参数写死在代码里？

因为 PID 参数不是算出来的——是**试出来的**。物理仿真和真实硬件总有差异，最终的参数整定必须在实机上完成。dynamic_reconfigure 把"改参数→重编译→重烧录→重测"的 5 分钟循环缩短为"拖滑块→秒级见效"，是机器人调试效率的关键工具。
