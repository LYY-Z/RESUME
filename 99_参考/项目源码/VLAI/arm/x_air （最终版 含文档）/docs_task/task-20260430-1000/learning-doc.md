# 学习文档 — xarm_can SDK 入门教程

> **面向读者**：了解基本 C++/Python 语法，但对 CAN 总线、机器人控制、动态库完全陌生的入门级开发者。
> 阅读完本文档，你将能够独立使用 xarm_can SDK 控制机械臂和夹爪。

---

## 一、前置知识清单

只需要以下基础，其他所有概念本文档会逐步解释：
- 会用终端执行命令（`ls`、`cd`、`./程序名`）
- 了解 C++ 或 Python 的基本语法（变量、函数、循环）
- 知道"库"和"接口"的概念（用过 `#include` 或 `import`）

**不需要**提前了解：CAN 总线、SocketCAN、MIT 控制、无刷电机、动态链接库。

---

## 二、核心概念讲解（按学习顺序）

### 2.1 CAN 总线是什么？

**生活类比**：CAN 总线就像一条"广播电台"。
每个电机（设备）都有自己的"频道号"（CAN ID）。
你发一条命令说"频道 0x01 的电机，转到 0.2 弧度"，只有 ID=0x01 的电机才会响应。
每个电机发回状态时，也用自己的"回报频道号"（recv_can_id）发送。

```
你的程序         CAN 总线（一根线）       电机们
[发送: ID=0x01, 转到0.2rad] ------->  [ID=0x01 的电机接收并执行]
                                      [ID=0x02 的电机忽略]

[接收: ID=0x11 的状态帧]   <-------  [ID=0x11 是 0x01 电机的回报 ID]
```

**为什么有两个 ID（send_id 和 recv_id）？**
Damiao 电机的设计约定：发送命令用 `0x01`，电机回报状态时用 `0x11`（即 send_id + 0x10）。
这两个 ID 你需要与实际硬件配置对齐。

---

### 2.2 SocketCAN 是什么？

**生活类比**：就像 Linux 上的"网卡"。
你的电脑有网卡（eth0）连接网络，同样也可以有 CAN 接口（can0、can1）连接机械臂。
SocketCAN 是 Linux 内核提供的 API，让你像收发网络数据包一样收发 CAN 帧。

```bash
# 查看 CAN 接口
ip link show can0
# 抓包看电机发回的数据帧
candump can1
```

---

### 2.3 MIT 控制模式是什么？

MIT 控制（Massachusetts Institute of Technology 模式）是一种同时指定**位置+速度+增益+力矩**的混合控制方式：

```
目标输出力矩 τ = kp × (q_target - q_current) + kd × (dq_target - dq_current) + τ_ff

参数说明：
  pos    = q_target：目标位置（弧度）
  vel    = dq_target：目标速度（rad/s），通常设为 0
  kp     ：位置增益，越大"弹簧越硬"（建议 8.0）
  kd     ：阻尼增益，越大"运动越平滑"（建议 0.8）
  torque = τ_ff：前馈力矩，通常设为 0
```

**最小可运行示例（C++）**：
```cpp
xarm_sdk_mit_param_t cmd;
cmd.pos    = 0.5f;   // 目标位置 0.5 rad (约 28.6°)
cmd.vel    = 0.0f;   // 目标速度 0
cmd.kp     = 8.0f;   // 位置增益
cmd.kd     = 0.8f;   // 阻尼增益
cmd.torque = 0.0f;   // 前馈力矩
xarm_sdk_arm_mit_control(h, &cmd, 1);  // 发给第 1 个关节
```

---

### 2.4 动态库（.so）是什么？

**生活类比**：动态库就像"插件"。
你的程序不需要把所有代码自己编译进去，而是在运行时"加载"这个插件。
`libxarm_can_sdk.so` 就是 xarm_can SDK 的"插件文件"。

```
你的 Demo 程序 ----运行时加载----> libxarm_can_sdk.so ----调用内部C++----> 控制电机
```

**为什么需要 .so.1 软链接？**
库文件有"内部名字"（SONAME）和"实际文件名"两个概念。
就像你叫"小明"（SONAME=libxarm_can_sdk.so.1），但身份证上写的是"张小明"（文件名=libxarm_can_sdk.so）。
Linux 系统按"小明"找你，所以必须有一个 `libxarm_can_sdk.so.1 → libxarm_can_sdk.so` 的软链接指向你。

---

### 2.5 回调（Callback）与状态更新机制

**问题**：`recv_all` 之后为什么状态就更新了？

**答案**：这是一个"观察者模式"：

```
1. 每个电机都有一个 DMCANDevice 对象
2. DMCANDevice 注册到 master_can_device_collection（按 recv_can_id 建立索引表）
3. recv_all 读到一帧后：
      frame.can_id = 0x11
      -> 查表：0x11 对应的 DMCANDevice 是关节1的设备
      -> 调用 DMCANDevice::callback(frame)
      -> 解析 8 字节数据 -> 得到 pos/vel/torque
      -> 调用 motor_.update_state(pos, vel, torque)  <- 更新关节1的 Motor 对象
4. 你调用 get_arm_joint_states() 时直接读取 Motor 对象中的最新值
```

**比喻**：就像邮局按地址分拣信件。你发出"读状态"请求，电机"寄回状态信"，
邮局（master_can_device_collection）按收件地址（recv_can_id）送到对应的"收件箱"（Motor 对象）。
你随时可以去"收件箱"取信（调用 get_arm_joint_states）。

---

### 2.6 关节电机 vs 夹爪电机的 API 区别

```
关节电机（7 个）                   夹爪电机（1 个）
------------------------------------------
init_arm_motors(...)               init_gripper_motor(...)
arm_mit_control(params, 7)         gripper_mit_control(&param)
get_arm_joint_states(states, 7)    get_gripper_state(&state)
                                   gripper_open(kp, kd)   ← 高层接口
                                   gripper_close(kp, kd)  ← 高层接口
```

`enable_all` / `disable_all` / `recv_all` 是统一的，同时覆盖关节和夹爪。

---

## 三、项目实战复现（从零开始）

### 步骤 1：确认硬件连接

```bash
# 查看 CAN 接口是否存在
ip link show | grep can
# 应该看到 can0、can1 等，如果没有需要先配置 CAN 接口
```

### 步骤 2：确认库文件和软链接

```bash
cd /path/to/xarm_can/sdk/package/lib
ls -la *.so*
# 应该看到：
# libxarm_can_sdk.so      <- 实际文件
# libxarm_can_sdk.so.1 -> libxarm_can_sdk.so  <- 软链接

# 如果缺少软链接，手动创建：
ln -sf libxarm_can_sdk.so libxarm_can_sdk.so.1
```

### 步骤 3：编译并运行 C++ Demo

```bash
cd /path/to/xarm_can
bash sdk/scripts/build_demo.sh /tmp   # 编译到 /tmp/sdk_cpp_basic_test
/tmp/sdk_cpp_basic_test can1 0 12 0.20
# 参数：CAN接口  是否FD  演示秒数  正弦幅值(rad)
```

### 步骤 4：观察输出，理解每个阶段

正常输出示例（电机真正运动时）：
```
xarm_can_sdk version: 1.1.0
can_if=can1 enable_fd=0 demo_secs=12 amp_rad=0.2
使能成功，等待 2 秒接收使能响应...
使能后初始状态（零位 p/v/t 接近0属正常）:
[关节/初始] J1[p=0.001 v=0.000 t=0.002] J2[p=-0.001 ...] ...
[夹爪/初始] pos=0.000 vel=0.000 torque=0.001

== 阶段5: 基础刷新验证（静止零位，p/v/t 接近0正常）==
[关节/刷新#1] J1[p=0.001 v=0.000 t=0.002] ...

== 阶段6: 关节正弦运动 12s amp=0.2rad ==
[关节/0s/12s 运动] J1[p=0.153 v=0.087 t=0.412] J2[p=-0.151 ...] ...

== 阶段7: 夹爪 MIT 控制演示 (3s) ==
[夹爪/MIT 0s] pos=0.098 vel=0.543 torque=0.221

== 阶段8: 夹爪开合控制演示 ==
  张开夹爪 (open, kp=50, kd=1)...
[夹爪/张开0ms] pos=-0.823 vel=-1.234 torque=0.456
[夹爪/张开500ms] pos=-1.044 vel=-0.023 torque=0.089
...
```

### 步骤 5：运行 Python Demo

```bash
python3 sdk/examples/sdk_python_basic_test.py \
    --sdk sdk/package/lib/libxarm_can_sdk.so \
    --can can1 --seconds 12 --amp 0.20
```

---

## 四、常见误区与调试技巧

### 误区 1：认为使能后可以立即读取状态

**错误做法**：
```cpp
xarm_sdk_enable_all(h);
xarm_sdk_get_arm_joint_states(h, states, 7);  // 状态全为 0
```

**正确做法**：
```cpp
xarm_sdk_enable_all(h);
xarm_sdk_recv_all(h, 2000);  // 先接收使能响应帧，更新内部状态
xarm_sdk_get_arm_joint_states(h, states, 7);  // 现在才有正确状态
```

**原因**：状态读取函数返回的是内存中缓存的值，只有 `recv_all` 收到 CAN 帧后才会更新。

---

### 误区 2：认为 disable_all 后可以立即退出

**错误做法**：
```cpp
xarm_sdk_disable_all(h);
xarm_sdk_destroy(h);  // 电机可能没收到失能命令！
```

**正确做法**：
```cpp
xarm_sdk_disable_all(h);
xarm_sdk_recv_all(h, 1000);  // 等待失能帧传输完毕
xarm_sdk_destroy(h);
```

---

### 误区 3：把 kJointCount 设为 8 然后当关节用

本项目中 0x08 是夹爪电机，不是第 8 个关节。
夹爪需要单独初始化（`init_gripper_motor`），
使用不同的控制接口（`gripper_mit_control`、`gripper_open`/`gripper_close`）。

---

### 调试技巧 1：状态全为 0 时先抓包

```bash
candump can1
# 查看是否有来自电机的回报帧
# 回报帧的 can_id 应该与你配置的 recv_ids 匹配
```

---

### 调试技巧 2：运动时出现诊断警告要认真看

如果 Demo 输出：
```
[诊断警告] 运动阶段所有关节状态均严格为 0！可能原因:
  1. recv_ids 配置错误
  2. CAN 接口不匹配
  3. enable_fd 参数与电机固件不符
```

这意味着命令发出去了，但收不到状态，
通常是 `recv_ids` 配置与实际电机 ID 不符，或者 CAN 接口选错了。

---

## 五、自测练习

**练习 1**：`recv_all(h, 500)` 的 500 是什么含义？
> 答：500 微秒（0.5 毫秒），是 `select()` 的超时时间。当 500µs 内没有新帧到来时，循环结束。
> 增大此值可以接收更多帧，但会增加控制循环延迟。

**练习 2**：为什么 `ArmComponent::init_motor_devices` 中必须调用 `motors_.reserve()`？
> 答：`DMCANDevice` 内部持有 `Motor&`（引用）。如果 `vector` 扩容，
> 所有元素会迁移到新内存地址，旧的引用会变为悬空引用（野指针），导致崩溃。
> `reserve()` 提前分配足够空间，防止扩容。

**练习 3**：`get_motors()` 返回的是引用还是拷贝？有什么影响？
> 答：返回的是**拷贝**（`vector<Motor>`，值语义）。
> 这意味着调用后修改返回值不会影响内部状态，但读取的是调用瞬间的快照值。

**练习 4**：调用 `gripper_open(h, 50, 1)` 后，夹爪电机实际运动到什么角度？
> 答：`motor_open_position_ = -1.0472 rad`（约 -60°）。
> `open` 函数将夹爪物理位置（1.0=打开）通过 `gripper_to_motor_position()` 映射到电机角度。

**练习 5**：如果你想让夹爪停在半开位置（物理开合度 50%），用哪个 API？怎么计算参数？
> 答：用 `gripper_mit_control`，计算目标电机角度：
> `motor_pos = (1.0 - 0.5) * 1.0472 - 1.0472 = 0.5 * 1.0472 - 1.0472 = -0.5236 rad`
> ```cpp
> xarm_sdk_mit_param_t cmd = {-0.5236f, 0, 50, 1, 0};
> xarm_sdk_gripper_mit_control(h, &cmd);
> ```

---

## 六、参考资料

> **本文档已覆盖所有必要知识，参考资料仅作拓展阅读，不阅读不影响使用本 SDK。**

### 入门
- [Linux SocketCAN 文档](https://www.kernel.org/doc/html/latest/networking/can.html)
- [candump/cansend 工具使用](https://github.com/linux-can/can-utils)

### 进阶
- [MIT 腿式机器人论文（MIT Cheetah）](https://dspace.mit.edu/handle/1721.1/118671)（MIT 控制模式来源）
- [Damiao 电机通信协议手册]（联系硬件供应商获取）

### C++ 进阶
- [C++ shared_ptr/unique_ptr 智能指针](https://en.cppreference.com/w/cpp/memory/shared_ptr)
- [C++ friend class 机制](https://en.cppreference.com/w/cpp/language/friend)
