# P1 AIRS 球形机器人 · C++ 开发岗 · 技术与面试全攻略

> 本文档覆盖：项目架构设计 → C++ 核心实现详解 → 工程化实践 → 高频面试问答

---

## 目录

1. [项目背景与 C++ 职责边界](#1-项目背景与-c-职责边界)
2. [驱动库架构设计：RAII 与面向对象](#2-驱动库架构设计raii-与面向对象)
3. [六轴 PID 控制器：类设计与运算符重载](#3-六轴-pid-控制器类设计与运算符重载)
4. [实时性优化：SCHED_FIFO 与 CPU 亲和性](#4-实时性优化schedfio-与-cpu-亲和性)
5. [工程化实践：设计模式 / 单元测试 / pybind11](#5-工程化实践设计模式--单元测试--pybind11)
6. [面试自我介绍模板](#6-面试自我介绍模板)
7. [高频面试问答 50 题](#7-高频面试问答-50-题)

---

## 1. 项目背景与 C++ 职责边界

### 1.1 本项目中 C++ 做了什么

AIRS 球形机器人的 Linux 端（RK3588）全部用 C++ 开发（ROS 节点），主要包括：

| 模块 | C++ 技术点 |
|---|---|
| CAN 通信驱动类 | RAII、socket、多线程、无阻塞锁 |
| 六轴 PID 控制器 | 类设计、运算符重载、模板、ROS Service |
| 质心前馈补偿 | pybind11 绑定 Pinocchio（Python 动力学库）|
| 工程化 | Google Test、工厂模式、策略模式 |

### 1.2 ROS C++ 节点结构

```
ros_workspace/
└── src/
    ├── can_ros_bridge/          CAN 通信 ROS 节点
    │   ├── src/
    │   │   ├── CanBus.cpp       CAN socket 封装（RAII）
    │   │   ├── CanRosBridge.cpp 话题↔CAN 帧转换
    │   │   └── main.cpp
    │   └── CMakeLists.txt
    └── chassis_controller/      底盘平衡控制节点
        ├── src/
        │   ├── pid_controller.cpp  PID 控制器类
        │   └── arm_compensation_pid_controller_node.cpp
        └── CMakeLists.txt
```

---

## 2. 驱动库架构设计：RAII 与面向对象

### 2.1 什么是 RAII

RAII（Resource Acquisition Is Initialization，资源获取即初始化）是 C++ 最重要的资源管理范式：

> **在构造函数中获取资源，在析构函数中释放资源。**

这样无论函数正常返回还是异常退出，析构函数都会被调用，资源不会泄漏。

**对比 C 语言风格（容易泄漏）**：
```c
// C 风格 - 容易忘记 close
int fd = socket(PF_CAN, SOCK_RAW, CAN_RAW);
if (fd < 0) return -1;
// ... 如果中途 return，fd 不会被关闭 → 资源泄漏
close(fd);
```

**RAII C++ 风格（自动管理）**：
```cpp
class CanBus {
public:
    explicit CanBus(const std::string& ifname) {
        // 构造函数：获取资源
        sock_fd_ = socket(PF_CAN, SOCK_RAW, CAN_RAW);
        if (sock_fd_ < 0) {
            throw std::runtime_error("Failed to create CAN socket: " + ifname);
        }
        
        // 绑定到网络接口
        struct ifreq ifr;
        strncpy(ifr.ifr_name, ifname.c_str(), IFNAMSIZ - 1);
        ioctl(sock_fd_, SIOCGIFINDEX, &ifr);
        
        struct sockaddr_can addr{};
        addr.can_family = AF_CAN;
        addr.can_ifindex = ifr.ifr_ifindex;
        bind(sock_fd_, (struct sockaddr*)&addr, sizeof(addr));
    }
    
    ~CanBus() {
        // 析构函数：自动释放资源（无论如何都会执行）
        if (sock_fd_ >= 0) {
            close(sock_fd_);
            sock_fd_ = -1;
        }
    }
    
    // 禁止拷贝（socket fd 不能拷贝）
    CanBus(const CanBus&) = delete;
    CanBus& operator=(const CanBus&) = delete;
    
    // 允许移动（转移所有权）
    CanBus(CanBus&& other) noexcept : sock_fd_(other.sock_fd_) {
        other.sock_fd_ = -1;  // 原对象置为无效
    }
    
    void send(uint32_t id, const uint8_t* data, uint8_t len) {
        struct can_frame frame{};
        frame.can_id = id;
        frame.can_dlc = len;
        std::copy(data, data + len, frame.data);
        ::write(sock_fd_, &frame, sizeof(frame));
    }
    
    bool recv(can_frame& frame, int timeout_ms = 100) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(sock_fd_, &fds);
        struct timeval tv{0, timeout_ms * 1000};
        if (select(sock_fd_ + 1, &fds, nullptr, nullptr, &tv) > 0) {
            ::read(sock_fd_, &frame, sizeof(frame));
            return true;
        }
        return false;
    }

private:
    int sock_fd_ = -1;
};
```

### 2.2 无阻塞命令队列（try_lock 解耦生产消费）

控制线程（Consumer）以固定频率运行，指令接收线程（Producer）随机到来，两者需要解耦：

```cpp
class DualForearm {
public:
    // 主线程：发布关节状态（高频，周期性执行）
    void loop_task() {
        // try_lock：不阻塞，获取不到锁就跳过（保证控制频率不受影响）
        if (cmd_mutex_.try_lock()) {
            current_cmd_ = pending_cmd_;
            cmd_mutex_.unlock();
        }
        
        // 执行控制（使用 current_cmd_，不管 pending_cmd_ 是否已更新）
        execute_control(current_cmd_);
        
        // 发布关节状态
        publish_joint_states();
    }
    
    // 指令接收线程：更新指令（随机时间）
    void update_command(const JointCommand& cmd) {
        std::lock_guard<std::mutex> lock(cmd_mutex_);
        pending_cmd_ = cmd;
    }

private:
    std::mutex cmd_mutex_;
    JointCommand pending_cmd_;
    JointCommand current_cmd_;
};
```

**为什么用 `try_lock` 而不是 `lock`？**

- `lock`：如果另一个线程持有锁，当前线程**阻塞等待** → 控制周期不稳定
- `try_lock`：获取不到锁立即返回 `false` → 控制线程继续用上一拍的指令执行

这是机器人控制软件中非常重要的设计原则：**控制线程绝对不能被阻塞**。

### 2.3 守护重连机制

CAN 总线可能因为电气干扰或设备掉电断开，需要自动重连：

```cpp
class CanRosBridge {
    void run() {
        while (running_) {
            try {
                // 尝试创建连接
                auto bus = std::make_unique<CanBus>(can_interface_);
                
                // 主循环：收发数据
                while (running_) {
                    can_frame frame;
                    if (bus->recv(frame, 10)) {
                        process_frame(frame);
                    }
                    send_pending_commands(*bus);
                }
            } catch (const std::exception& e) {
                ROS_WARN("CAN connection lost: %s. Retrying in 1s...", e.what());
                std::this_thread::sleep_for(std::chrono::seconds(1));
                // 下一次循环自动重连（unique_ptr 析构自动关闭旧 socket）
            }
        }
    }
    
    std::atomic<bool> running_{true};
    std::string can_interface_;
};
```

---

## 3. 六轴 PID 控制器：类设计与运算符重载

### 3.1 PID 控制器类完整实现

```cpp
class PIDController {
public:
    PIDController(double kp, double ki, double kd,
                  double output_max, double i_max,
                  double dt, bool angle_mode = false)
        : kp_(kp), ki_(ki), kd_(kd),
          output_max_(output_max), i_max_(i_max),
          dt_(dt), angle_mode_(angle_mode) {}
    
    // 运算符重载：像函数一样调用 pid(x, xd, setpoint, setpoint_dot)
    // x：当前值，xd：当前速度，setpoint：目标值，setpoint_dot：目标速度
    double operator()(double x, double xd, double setpoint, double setpoint_dot) {
        double error = setpoint - x;
        
        // 角度模式：处理 ±π 回绕（防止 179° → -179° 时误差突变为 358°）
        if (angle_mode_) {
            while (error >  M_PI) error -= 2 * M_PI;
            while (error < -M_PI) error += 2 * M_PI;
        }
        
        // 积分累计（anti-windup：限幅防止饱和）
        integral_ += error * dt_;
        integral_ = std::clamp(integral_, -i_max_, i_max_);
        
        // PID 输出：P 项 + I 项 + D 项（用速度差代替误差微分，更平滑）
        double output = kp_ * error
                      + ki_ * integral_
                      + kd_ * (setpoint_dot - xd);
        
        return std::clamp(output, -output_max_, output_max_);
    }
    
    // 重置积分（切换模式时调用，防止积分突变）
    void reset() { integral_ = 0.0; }
    
    // 在线修改参数（ROS service 调用）
    void set_params(double kp, double ki, double kd) {
        kp_ = kp; ki_ = ki; kd_ = kd;
        reset();  // 修改参数后重置积分
    }

private:
    double kp_, ki_, kd_;
    double output_max_, i_max_;
    double dt_;
    bool angle_mode_;
    double integral_ = 0.0;
};
```

### 3.2 六个控制器实例

```cpp
class ChassisController {
public:
    ChassisController() :
        x_pid_(kp_x, ki_x, kd_x, 100, 10, 0.01),        // X 轴平移
        y_pid_(kp_y, ki_y, kd_y, 100, 10, 0.01),         // Y 轴平移
        roll_pid_(kp_roll, ki_roll, kd_roll, 50, 5, 0.01, true),   // 横滚（角度模式）
        pitch_pid_(kp_pitch, ki_pitch, kd_pitch, 50, 5, 0.01, true), // 俯仰（角度模式）
        yaw_pid_(kp_yaw, ki_yaw, kd_yaw, 30, 3, 0.01, true),      // 偏航（角度模式）
        wheel_pid_(kp_wheel, ki_wheel, kd_wheel, 200, 20, 0.01)    // 轮速
    {}
    
    void update(const State& state, const Setpoint& sp) {
        // 每个 PID 独立计算，结果输入到 FK/IK 矩阵做轴系解算
        x_out_    = x_pid_   (state.x,     state.vx,    sp.x,     sp.vx);
        y_out_    = y_pid_   (state.y,     state.vy,    sp.y,     sp.vy);
        roll_out_ = roll_pid_(state.roll,  state.wroll, sp.roll,  0);
        // ...
    }
    
private:
    PIDController x_pid_, y_pid_;
    PIDController roll_pid_, pitch_pid_, yaw_pid_;
    PIDController wheel_pid_;
};
```

### 3.3 ROS Service 在线调参实现

```cpp
// 注册 Service
ros::ServiceServer pid_srv_ = nh_.advertiseService(
    "XLoop/set_parameters",
    &ChassisController::setPidCallback, this);

// 回调函数
bool setPidCallback(chassis_controller::SetPidParams::Request& req,
                    chassis_controller::SetPidParams::Response& res) {
    // 更新参数（注意：这里需要加锁，避免与控制线程竞争）
    std::lock_guard<std::mutex> lock(pid_mutex_);
    x_pid_.set_params(req.kp, req.ki, req.kd);  // set_params 内部调用 reset()
    
    ROS_INFO("PID params updated: kp=%.3f ki=%.3f kd=%.3f", req.kp, req.ki, req.kd);
    res.success = true;
    return true;
}
```

---

## 4. 实时性优化：SCHED_FIFO 与 CPU 亲和性

### 4.1 为什么普通 Linux 线程不满足控制需求

Linux 默认调度器（CFS，完全公平调度）会让所有线程公平共享 CPU：
- 控制线程可能被内核随时抢占（去执行其他进程）
- 导致控制周期不稳定（理论 10ms，实际可能 10ms、12ms、8ms 交替）
- 控制系统的稳定性依赖周期稳定性（尤其是积分项 `integral += error * dt`，`dt` 不稳定会导致积分不准）

### 4.2 完整的实时线程配置代码

```cpp
#include <sched.h>
#include <pthread.h>
#include <sys/mman.h>

void configure_realtime_thread() {
    // 1. 锁定所有内存页（防止 page fault 导致延迟）
    mlockall(MCL_CURRENT | MCL_FUTURE);
    
    // 2. 设置实时调度策略
    struct sched_param param;
    param.sched_priority = 80;  // 实时优先级 1-99
    int ret = pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    if (ret != 0) {
        // 可能需要 CAP_SYS_NICE 权限或 sudo 运行
        ROS_WARN("Failed to set realtime priority: %s", strerror(ret));
    }
    
    // 3. 绑定到指定 CPU 核心（避免被调度到其他核心，保证缓存热度）
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(2, &cpuset);  // 绑定到 core 2
    pthread_setaffinity_np(pthread_self(), sizeof(cpuset), &cpuset);
    
    ROS_INFO("Control thread configured: SCHED_FIFO priority=80, CPU core=2");
}

// 控制主循环（精确周期）
void control_loop() {
    configure_realtime_thread();
    
    auto period = std::chrono::microseconds(10000);  // 10ms = 100Hz
    auto next_wakeup = std::chrono::steady_clock::now();
    
    while (running_) {
        next_wakeup += period;
        
        // 执行控制逻辑
        read_sensors();
        compute_control();
        send_commands();
        
        // 精确等待到下一周期（比 sleep_for 更精确）
        std::this_thread::sleep_until(next_wakeup);
    }
}
```

### 4.3 质心前馈补偿

球形机器人手臂运动时，质心位置变化会产生力矩干扰底盘平衡。通过 Pinocchio（机器人动力学库）实时计算质心位置，作为前馈量：

```cpp
// Pinocchio 是 Python 库，通过 pybind11 在 C++ 中调用
#include <pybind11/pybind11.h>

namespace py = pybind11;

class ComFeedforward {
public:
    ComFeedforward() {
        // 导入 Pinocchio Python 模块
        py::module pinocchio = py::module::import("pinocchio");
        // 加载机器人 URDF 模型
        model_ = pinocchio.attr("buildModelFromUrdf")("robot.urdf");
        data_  = model_.attr("createData")();
    }
    
    // 计算质心位置（100Hz 调用）
    Eigen::Vector3d compute_com(const Eigen::VectorXd& q) {
        // 调用 Pinocchio 的质心计算函数
        py::object com = py::module::import("pinocchio").attr("centerOfMass")(
            model_, data_, q);
        return com.cast<Eigen::Vector3d>();
    }
    
private:
    py::object model_, data_;
};
```

---

## 5. 工程化实践：设计模式 / 单元测试 / pybind11

### 5.1 工厂模式 + 策略模式（多机型接口）

**场景**：需要支持不同品牌的机械臂（xArm、UR、Kinova），每种机械臂的 CAN 协议不同，但控制逻辑相同。

**策略模式**：将"发送指令"这个行为抽象为接口，不同机械臂实现各自的版本。

```cpp
// 抽象接口（策略基类）
class RobotArmDriver {
public:
    virtual ~RobotArmDriver() = default;
    virtual bool send_joint_cmd(const std::vector<double>& angles) = 0;
    virtual bool read_joint_state(std::vector<double>& angles) = 0;
    virtual std::string get_model() const = 0;
};

// 具体策略 1：xArm
class XArmDriver : public RobotArmDriver {
public:
    bool send_joint_cmd(const std::vector<double>& angles) override {
        // xArm 的 CAN 协议实现
        return true;
    }
    std::string get_model() const override { return "xArm7"; }
};

// 具体策略 2：UR
class URDriver : public RobotArmDriver {
public:
    bool send_joint_cmd(const std::vector<double>& angles) override {
        // UR 的以太网协议实现
        return true;
    }
    std::string get_model() const override { return "UR5e"; }
};

// 工厂类：根据配置创建对应驱动
class ArmDriverFactory {
public:
    static std::unique_ptr<RobotArmDriver> create(const std::string& model) {
        if (model == "xArm7")  return std::make_unique<XArmDriver>();
        if (model == "UR5e")   return std::make_unique<URDriver>();
        throw std::invalid_argument("Unknown arm model: " + model);
    }
};

// 使用：只需改配置，不改控制逻辑
std::unique_ptr<RobotArmDriver> driver = ArmDriverFactory::create("xArm7");
driver->send_joint_cmd({0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7});
```

**新增一种机械臂**：只需新增一个 `XxxDriver` 类，`create` 工厂里加一行，其他代码完全不改（开闭原则）。

### 5.2 Google Test 单元测试

**为什么要写单元测试？**

CAN 协议解析是系统的关键路径，一个解析 Bug 会导致：
- 舵机收到错误指令 → 机构损坏
- 状态反馈解析错误 → 控制算法输入错误数据

单元测试在代码级别验证解析逻辑，在实际运行前发现 Bug。

```cpp
// test/can_protocol_test.cpp
#include <gtest/gtest.h>
#include "can_protocol.h"

// 测试套件：正常指令解析
TEST(CanProtocolTest, NormalCommandParsing) {
    // 构造一个合法的控制帧
    can_frame frame;
    frame.can_id = CMD_FRAME_ID;
    frame.can_dlc = 8;
    frame.data[0] = 2;     // finger_id = 2（食指）
    frame.data[1] = 0;     // freedom_type = BEND
    frame.data[2] = 0;
    frame.data[3] = 75;    // value = 75（弯曲 75%）
    frame.data[4] = 0x01;
    frame.data[5] = 0xF4;  // duration = 500ms
    
    ROS_CommandTypeDef cmd;
    bool result = parse_command_frame(frame, cmd);
    
    EXPECT_TRUE(result);
    EXPECT_EQ(cmd.finger_id, 2);
    EXPECT_EQ(cmd.freedom_type, 0);
    EXPECT_EQ(cmd.value, 75);
    EXPECT_EQ(cmd.duration_ms, 500);
}

// 测试套件：边界值
TEST(CanProtocolTest, BoundaryValues) {
    can_frame frame;
    frame.can_id = CMD_FRAME_ID;
    frame.can_dlc = 8;
    
    // value = 100（最大值）
    frame.data[3] = 100;
    ROS_CommandTypeDef cmd;
    EXPECT_TRUE(parse_command_frame(frame, cmd));
    EXPECT_EQ(cmd.value, 100);
    
    // value = 101（超出范围，应限幅到 100）
    frame.data[3] = 101;
    EXPECT_TRUE(parse_command_frame(frame, cmd));
    EXPECT_EQ(cmd.value, 100);
}

// 测试套件：非法指令
TEST(CanProtocolTest, InvalidCommand) {
    can_frame frame;
    frame.can_id = CMD_FRAME_ID;
    frame.can_dlc = 8;
    frame.data[0] = 99;   // finger_id = 99（超出范围）
    
    ROS_CommandTypeDef cmd;
    bool result = parse_command_frame(frame, cmd);
    EXPECT_FALSE(result);  // 应返回解析失败
}

// 主函数
int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
```

**CMakeLists.txt 集成测试**：
```cmake
# 添加测试可执行文件
add_executable(can_protocol_test test/can_protocol_test.cpp src/can_protocol.cpp)
target_link_libraries(can_protocol_test gtest gtest_main pthread)

# 注册为 CTest 测试
add_test(NAME CanProtocolTest COMMAND can_protocol_test)
```

### 5.3 pybind11 生成 Python 绑定

**为什么需要 Python 绑定？**

控制算法（C++ 实现，高性能）需要供上层算法研究员（习惯用 Python）调用，不必为他们重写 Python 版本。

```cpp
// bindings.cpp
#include <pybind11/pybind11.h>
#include <pybind11/eigen.h>  // 支持 Eigen 矩阵自动转换为 numpy
#include "pid_controller.h"

namespace py = pybind11;

PYBIND11_MODULE(chassis_control_py, m) {
    m.doc() = "Chassis PID controller Python bindings";
    
    // 绑定 PIDController 类
    py::class_<PIDController>(m, "PIDController")
        .def(py::init<double, double, double, double, double, double, bool>(),
             py::arg("kp"), py::arg("ki"), py::arg("kd"),
             py::arg("output_max"), py::arg("i_max"),
             py::arg("dt"), py::arg("angle_mode") = false)
        // 绑定 operator() 为 __call__
        .def("__call__", &PIDController::operator(),
             py::arg("x"), py::arg("xd"),
             py::arg("setpoint"), py::arg("setpoint_dot"))
        .def("reset", &PIDController::reset)
        .def("set_params", &PIDController::set_params);
}
```

**Python 使用**：
```python
import chassis_control_py as ctrl

# 创建 PID 控制器
pid = ctrl.PIDController(kp=1.0, ki=0.1, kd=0.05,
                          output_max=100, i_max=10,
                          dt=0.01, angle_mode=True)

# 调用（就像普通函数）
output = pid(x=0.5, xd=0.1, setpoint=0.0, setpoint_dot=0.0)
print(f"PID output: {output:.3f}")
```

---

## 6. 面试自我介绍模板

"在 AIRS 的 C++ 工作主要有三块：

**第一是驱动库架构**。我用 RAII 封装了 CAN socket 的生命周期，析构自动 close，不会泄漏。为了解耦控制线程和指令接收线程，用 try_lock 代替 lock，确保控制线程不会被阻塞。主线程有自动守护重连，CAN 断线后自动恢复。

**第二是控制器设计**。PID 控制器类重载了括号运算符，调用时语义很清晰；内置积分限幅和角度回绕处理；支持通过 ROS service 在线修改参数，参数变更时自动重置积分防止突变。

**第三是工程化**。用工厂+策略模式设计了多机型接口，新增机型只需新增策略类；用 Google Test 为协议解析写了单元测试，行覆盖率 85%；用 pybind11 为控制模块生成了 Python 绑定，供算法研究员调用。"

---

## 7. 高频面试问答 50 题

### 第一类：C++ 基础

**Q1：什么是 RAII？为什么它是 C++ 最重要的资源管理技术？**

A：RAII = 资源获取即初始化。将资源（内存、文件描述符、socket、锁等）的生命周期绑定到对象的生命周期：
- 构造函数获取资源
- 析构函数释放资源

**重要性**：
1. 无论函数正常返回还是抛出异常，析构函数都会被调用（栈展开机制）→ 资源不会泄漏
2. 配合智能指针，完全消除手动 `delete`、`close`、`free`
3. 是 C++ 异常安全编程的基础

```cpp
// 没有 RAII 的危险代码
void dangerous() {
    int* p = new int(42);
    if (some_condition) return;  // 泄漏！p 没有 delete
    delete p;
}

// RAII（unique_ptr 自动管理）
void safe() {
    auto p = std::make_unique<int>(42);
    if (some_condition) return;  // 安全！unique_ptr 析构自动 delete
}
```

---

**Q2：unique_ptr、shared_ptr、weak_ptr 各自的使用场景？**

A：

| 智能指针 | 语义 | 使用场景 |
|---|---|---|
| `unique_ptr` | 独占所有权（只有一个主人）| 明确知道资源只有一个拥有者，如工厂创建的对象 |
| `shared_ptr` | 共享所有权（引用计数）| 多个地方需要持有同一对象的引用 |
| `weak_ptr` | 弱引用（不影响引用计数）| 打破 shared_ptr 循环引用；缓存（可能已失效的引用）|

**本项目中的使用**：
- `unique_ptr<CanBus>`：驱动桥接节点独占 CAN socket 对象，断线时 unique_ptr 析构自动 close
- `unique_ptr<Dynamics>`：动力学模块只有遥操作控制器这一个拥有者
- `shared_ptr<RobotState>`：机器人状态需要在多个线程（控制线程/发布线程）共享

---

**Q3：std::move 做了什么？什么情况下用？**

A：`std::move` 将左值转换为右值引用，允许移动构造/移动赋值（"偷取"资源，而不是复制）。

```cpp
std::vector<int> v1 = {1, 2, 3, 4, 5};
std::vector<int> v2 = std::move(v1);  // v2 接管 v1 的内部数组
// v1 现在是空的，v2 拥有数据
// 没有发生数据拷贝，O(1) 复杂度
```

**使用场景**：
1. 将临时对象传入函数（避免不必要的拷贝）
2. 在容器中插入大对象时（如 `push_back(std::move(obj))`）
3. 实现移动构造函数（CanBus 例子中 socket fd 的所有权转移）

**注意**：`std::move` 后原对象处于"合法但未指定"状态，**不要再使用它**（除了析构和赋值）。

---

**Q4：std::mutex 的 lock/unlock 和 lock_guard 的区别？**

A：

```cpp
// 危险写法（手动管理）
mutex.lock();
do_something();
if (error) return;  // 忘记 unlock！死锁
mutex.unlock();

// 安全写法（RAII）
{
    std::lock_guard<std::mutex> lock(mutex);  // 构造时 lock
    do_something();
    if (error) return;  // 安全！lock_guard 析构自动 unlock
}  // lock_guard 析构，自动 unlock

// 更灵活（需要手动 unlock 或转移所有权时）
std::unique_lock<std::mutex> lock(mutex);
// ... 可以 lock.unlock() / lock.lock() / lock.release()
```

本项目中 `try_lock` 场景：
```cpp
if (mutex_.try_lock()) {
    // 加锁成功，执行更新
    data_ = new_data_;
    mutex_.unlock();
}
// 加锁失败就跳过，不阻塞
```

---

**Q5：什么是 std::atomic？和 mutex 的区别？**

A：`std::atomic<T>` 提供原子操作，对单个变量的读写在硬件层面是不可分割的，不需要加锁。

```cpp
std::atomic<bool> running_{true};

// 线程 1：读
while (running_.load()) { ... }

// 线程 2：写
running_.store(false);
```

对比 mutex：
- `atomic` 适合**单个变量**的读写（bool/int/指针）
- `mutex` 适合**一段代码**（临界区，保护多个变量的一致性）
- `atomic` 性能更好（无上下文切换，硬件指令实现）
- `atomic` 不能替代 mutex 保护复杂结构体的多字段更新

---

**Q6：运算符重载的原则是什么？什么运算符建议重载，什么不建议？**

A：

**原则**：重载运算符应符合直觉，不要让 `+` 做减法之类的奇怪操作。

**适合重载**：
- 数学类：`Vector3d` 的 `+`、`-`、`*`、`[]`
- 比较类：`operator==`、`operator<`（用于 map/sort）
- 流输出：`operator<<`（用于 debug 打印）
- 函数对象：`operator()`（PID 控制器、仿函数）

**不建议重载**：
- `&&`、`||`（重载后失去短路求值特性）
- `,`（逗号运算符）
- `&`（取地址运算符）

本项目 PID 控制器重载 `operator()`：让控制器对象像函数一样调用 `pid(x, xd, sp, sp_dot)`，代码可读性好，符合数学直觉。

---

**Q7：C++11 的 lambda 表达式是什么？**

A：lambda 是匿名函数，可以**捕获**上下文变量：

```cpp
// 基本语法
auto add = [](int a, int b) -> int { return a + b; };
add(1, 2);  // = 3

// 捕获上下文
int offset = 10;
auto add_offset = [offset](int x) { return x + offset; };  // 值捕获
auto set_offset = [&offset](int x) { offset = x; };        // 引用捕获

// 在 ROS 中注册回调
auto sub = nh_.subscribe("topic", 1,
    [this](const std_msgs::Int32::ConstPtr& msg) {
        this->handle_msg(msg->data);
    });
```

**捕获方式**：
- `[=]`：值捕获所有外部变量（复制一份）
- `[&]`：引用捕获所有（注意生命周期！）
- `[this]`：捕获 this 指针
- `[x, &y]`：x 值捕获，y 引用捕获

---

**Q8：什么是模板（Template）？和继承多态有什么区别？**

A：

**模板（编译期多态）**：
```cpp
// 泛型 PID，支持 float 和 double
template<typename T>
class PID {
public:
    T compute(T error) { return kp_ * error + ...; }
private:
    T kp_, ki_, kd_;
    T integral_ = 0;
};

PID<double> double_pid;
PID<float>  float_pid;  // 生成两套代码，无运行时开销
```

**继承多态（运行期多态）**：
```cpp
class Base { virtual void method() = 0; };
class Derived : public Base { void method() override { ... } };
Base* p = new Derived();
p->method();  // 运行时查虚函数表，有一点开销
```

**选择原则**：
- 类型在**编译时**确定 → 模板（性能好）
- 类型在**运行时**确定（工厂创建、配置驱动）→ 继承多态
- 本项目 `PIDController` 用普通类（不需要泛型，double 精度够用）；多机型驱动用继承多态（运行时根据配置决定）

---

**Q9：什么是虚函数表（vtable）？有什么性能影响？**

A：每个有虚函数的类，编译器会生成一个**虚函数表**（vtable），表中存储虚函数的地址。每个对象有一个指向 vtable 的指针（vptr，8 字节）。

调用虚函数的过程：
1. 通过对象的 vptr 找到 vtable
2. 在 vtable 中根据函数偏移找到实际函数地址
3. 跳转执行

性能影响：
- 每次调用多一次内存间接访问（vptr → vtable → 函数地址）
- 无法被编译器内联
- 对 CPU 分支预测不友好

对于 500Hz 控制循环，虚函数的开销通常可以忽略（nanosecond 级）。

---

**Q10：Google Test 的基本用法？TEST 和 TEST_F 的区别？**

A：

```cpp
// TEST：独立测试用例
TEST(SuiteName, CaseName) {
    EXPECT_EQ(1 + 1, 2);          // 期望相等（不终止）
    ASSERT_NE(nullptr, pointer);    // 断言不为空（失败则终止）
    EXPECT_NEAR(3.14, pi, 0.001);   // 浮点近似
    EXPECT_TRUE(flag);
    EXPECT_THROW(risky(), std::runtime_error);  // 期望抛出异常
}

// TEST_F：使用 Fixture（测试夹具），多个测试用例共享 SetUp/TearDown
class PidTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 每个测试用例前执行
        pid_ = std::make_unique<PIDController>(1.0, 0.1, 0.05, 100, 10, 0.01);
    }
    void TearDown() override {
        // 每个测试用例后执行（通常 unique_ptr 自动析构）
    }
    std::unique_ptr<PIDController> pid_;
};

TEST_F(PidTest, ZeroErrorOutputIsZero) {
    double out = (*pid_)(0.0, 0.0, 0.0, 0.0);
    EXPECT_NEAR(out, 0.0, 1e-6);
}
```

---

**Q11：CMake 的基本使用？如何支持跨平台？**

A：CMake 是跨平台构建系统生成器（生成 Makefile 或 Visual Studio 项目）：

```cmake
cmake_minimum_required(VERSION 3.14)
project(chassis_controller VERSION 1.0)

# 设置 C++ 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找依赖
find_package(Eigen3 REQUIRED)
find_package(GTest REQUIRED)

# 添加可执行文件
add_executable(controller
    src/pid_controller.cpp
    src/main.cpp)

# 链接库（平台无关方式）
target_link_libraries(controller
    PRIVATE Eigen3::Eigen
    PRIVATE pthread)  # Linux 需要 pthread，Windows 不需要

# 平台条件编译
if(UNIX)
    target_compile_definitions(controller PRIVATE PLATFORM_LINUX)
elseif(WIN32)
    target_compile_definitions(controller PRIVATE PLATFORM_WINDOWS)
endif()
```

**跨平台编译**：
```bash
# Linux
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j4

# Windows（Visual Studio）
cmake .. -G "Visual Studio 17 2022"
msbuild project.sln

# ARM 交叉编译
cmake .. -DCMAKE_TOOLCHAIN_FILE=arm-toolchain.cmake
```

---

**Q12：Valgrind 和 AddressSanitizer 的区别？**

A：都是内存错误检测工具，但机制不同：

| 工具 | 机制 | 性能开销 | 检测类型 |
|---|---|---|---|
| Valgrind Memcheck | 解释执行（模拟 CPU）| 20-50x 慢 | 内存泄漏、越界、未初始化 |
| ASan | 编译器插桩 | 2x 慢 | 越界、use-after-free、堆栈溢出 |

**使用方法**：

```bash
# Valgrind
valgrind --leak-check=full --show-leak-kinds=all ./controller

# AddressSanitizer（编译时开启）
cmake .. -DCMAKE_CXX_FLAGS="-fsanitize=address -g"
./controller  # 运行时自动检测，崩溃时打印详细错误
```

**本项目修复的问题**：
1. **内存泄漏**：某处动态分配的状态对象在节点关闭时未释放 → 改用 `unique_ptr`
2. **use-after-free**：回调函数在节点析构后仍然访问成员变量 → 在析构前取消订阅

---

**Q13：GitHub Actions CI/CD 是什么？如何配置？**

A：CI（持续集成）：每次代码提交自动运行编译 + 测试，确保主干始终可编译可运行。

```yaml
# .github/workflows/ci.yml
name: Build and Test

on:
  push:
    branches: [main]
  pull_request:
    branches: [main]

jobs:
  build:
    runs-on: ubuntu-22.04
    
    steps:
    - uses: actions/checkout@v3
    
    - name: Install dependencies
      run: |
        sudo apt-get update
        sudo apt-get install -y cmake libeigen3-dev libgtest-dev
    
    - name: Configure CMake
      run: cmake -B build -DCMAKE_BUILD_TYPE=Release
    
    - name: Build
      run: cmake --build build --parallel 4
    
    - name: Run Tests
      run: cd build && ctest --output-on-failure
```

**好处**：
- PR 提交后自动检测，合并前就发现编译错误
- 防止"在我机器上能跑"问题（固定的干净环境）
- 历史记录可追溯

---

**Q14：什么是设计模式？工厂模式和策略模式分别解决什么问题？**

A：设计模式是针对常见软件设计问题的通用解决方案。

**工厂模式**（Factory Pattern）：
- **问题**：调用方不知道（也不应该知道）具体要创建哪个类
- **解法**：通过工厂函数/类，根据参数决定实例化哪个子类
- **好处**：创建逻辑集中，易于扩展（新增类型只改工厂）

**策略模式**（Strategy Pattern）：
- **问题**：同一个操作有多种实现方式，需要在运行时切换
- **解法**：将每种实现抽象为策略接口，运行时注入不同策略
- **好处**：对修改封闭（不改原有代码），对扩展开放（新增策略类）

两者常配合使用：工厂决定创建哪个策略，策略定义具体行为。

---

**Q15：多线程中什么是数据竞争（Data Race）？如何检测和避免？**

A：**数据竞争**：两个线程同时访问同一内存，至少一个是写操作，且没有同步机制。

```cpp
// 数据竞争示例
int counter = 0;
// 线程1：counter++
// 线程2：counter++
// 结果可能是 1（不是 2），因为 counter++ 不是原子操作
// 汇编：读→加1→写，三步可能被打断
```

**检测**：ThreadSanitizer（TSan）
```bash
cmake .. -DCMAKE_CXX_FLAGS="-fsanitize=thread -g"
```

**避免**：
1. `std::atomic<int> counter`（原子操作）
2. `std::mutex` + `lock_guard`（互斥锁）
3. 设计无共享架构（每个线程只访问自己的数据，通过消息队列通信）

---

*（更多 C++ 高频题详见 02_面试准备/C++方向/ 目录）*
