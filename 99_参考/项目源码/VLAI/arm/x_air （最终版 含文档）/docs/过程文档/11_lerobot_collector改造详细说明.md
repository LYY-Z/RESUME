# lerobot_collector 改造详细说明

## 1. 这份文档讲什么

这份文档专门解释 lerobot_collector 是如何从直接依赖 xarm_can 扩展，改造成依赖 xarm_can SDK 的。

面向小白，重点回答四个问题：

1. 为什么要改。
2. 改了哪些文件。
3. 改完后怎么运行。
4. 出问题怎么排查。

---

## 2. 改造前是什么样

### 2.1 旧调用方式

在 xarm_deploy_direct.py 里直接写了：

```python
import xarm_can as oa
```

后续所有硬件调用都直接依赖这个 Python 扩展对象，例如：

1. oa.XArm(...)
2. oa.MotorType.DM8009
3. oa.MITParam(...)
4. self.arm.get_arm().mit_control_all(...)

### 2.2 旧方式的问题

1. 发布时容易把依赖绑死在源码扩展环境。
2. 与 xarm_can SDK 的交付路径不一致。
3. 外部环境需要先装好 xarm_can Python 扩展，部署门槛高。

---

## 3. 改造目标

这次改造的目标非常明确：

1. 业务脚本不再 import xarm_can。
2. 业务脚本改为使用 SDK 适配层。
3. 硬件能力统一走 libxarm_can_sdk.so。
4. 保持原业务逻辑不大改，降低风险。

---

## 4. 改了哪些文件

### 4.1 新增文件

src/lerobot_collector/xarm_can_sdk_adapter.py

这是本次改造的核心文件，作用是把 SDK C 接口封装成和旧代码兼容的 Python 调用形式。

### 4.2 修改文件

1. src/lerobot_collector/xarm_deploy_direct.py
2. start_deploy_direct.sh

改动方向：

1. xarm_deploy_direct.py 从 import xarm_can 改为 import xarm_can_sdk_adapter。
2. start_deploy_direct.sh 不再检查 import xarm_can，而是检查 SDK so 是否存在。

---

## 5. 新适配层怎么设计

## 5.1 对外兼容对象

适配层保留了旧代码熟悉的结构：

1. MotorType
2. CallbackMode
3. MITParam
4. XArm

这样做的好处是 xarm_deploy_direct.py 只需要非常小的改动。

### 5.2 内部用 ctypes 调 SDK

适配层内部通过 ctypes 绑定这些函数：

1. xarm_sdk_create
2. xarm_sdk_destroy
3. xarm_sdk_init_arm_motors
4. xarm_sdk_init_gripper_motor
5. xarm_sdk_enable_all
6. xarm_sdk_disable_all
7. xarm_sdk_refresh_all
8. xarm_sdk_recv_all
9. xarm_sdk_get_arm_joint_states
10. xarm_sdk_get_gripper_state
11. xarm_sdk_arm_mit_control
12. xarm_sdk_gripper_mit_control
13. xarm_sdk_get_last_error

---

## 6. 关键兼容映射

下面这张映射表是改造理解的核心。

### 6.1 对象映射

1. 旧 oa.XArm -> 新 adapter.XArm
2. 旧 oa.MotorType -> 新 adapter.MotorType
3. 旧 oa.MITParam -> 新 adapter.MITParam

### 6.2 能力映射

1. init_arm_motors -> xarm_sdk_init_arm_motors
2. init_gripper_motor -> xarm_sdk_init_gripper_motor
3. enable_all -> xarm_sdk_enable_all
4. disable_all -> xarm_sdk_disable_all
5. refresh_all -> xarm_sdk_refresh_all
6. recv_all -> xarm_sdk_recv_all + 读取状态缓存
7. arm mit_control_all -> xarm_sdk_arm_mit_control
8. gripper mit_control_all -> xarm_sdk_gripper_mit_control

### 6.3 状态读取映射

旧代码通过 get_motors() 再读 get_position()。

适配层为了兼容这个写法，提供了：

1. _ArmGroup.get_motors()
2. _GripperGroup.get_motors()
3. _MotorView.get_position()/get_velocity()/get_torque()

这些接口背后读的是 SDK 返回并缓存的状态。

---

## 7. SDK so 路径是怎么找到的

适配层在 _resolve_sdk_so() 里按顺序查找：

1. 环境变量 XARM_SDK_SO。
2. 环境变量 XARM_SDK_ROOT/lib/libxarm_can_sdk.so。
3. 从当前文件向上遍历，尝试：
   1. xarm_can/package/lib/libxarm_can_sdk.so
   2. xarm_can/sdk/package/lib/libxarm_can_sdk.so

如果都找不到，会报错并提示设置 XARM_SDK_SO 或 XARM_SDK_ROOT。

---

## 8. 启动脚本改造点

start_deploy_direct.sh 的变化：

1. 依赖检查从 import xarm_can 改为 import torch + import lerobot。
2. 新增 SDK 库检查：
   1. 若未设置 XARM_SDK_ROOT，默认指向 src/xarm_can/sdk/package。
   2. 检查是否存在 libxarm_can_sdk.so。
3. 找不到 SDK so 时直接失败并给出提示。

这保证了脚本在启动前就能发现环境问题。

---

## 9. 运行流程（改造后）

```mermaid
flowchart TD
A[运行 start_deploy_direct.sh] --> B[检查 Python 依赖]
B --> C[检查 libxarm_can_sdk.so]
C --> D[启动 xarm_deploy_direct.py]
D --> E[import xarm_can_sdk_adapter]
E --> F[ctypes 绑定 SDK C 接口]
F --> G[初始化电机并进入控制循环]
```

---

## 10. 如何使用

### 10.1 环境准备

1. ROS2 环境。
2. lerobot 的 Python 环境。
3. 已构建好的 xarm_can SDK 动态库。

### 10.2 推荐启动

```bash
cd x_airv2
export XARM_SDK_ROOT=$(pwd)/src/xarm_can/sdk/package
bash start_deploy_direct.sh --policy-path /path/to/checkpoint
```

如果你是 publish 环境，设置为 publish 下路径：

```bash
export XARM_SDK_ROOT=/path/to/publish/xarm_can/package
```

---

## 11. 验收清单

你可以按下面清单逐条验收：

1. xarm_deploy_direct.py 不再出现 import xarm_can。
2. xarm_can_sdk_adapter.py 能被正常导入。
3. 启动脚本能正确检测到 libxarm_can_sdk.so。
4. 电机初始化、状态读取、MIT 控制都能正常执行。
5. 退出流程能执行 disable_all 和 destroy。

---

## 12. 常见问题

### 12.1 报错找不到 libxarm_can_sdk.so

处理：

1. 设置 XARM_SDK_ROOT。
2. 或设置 XARM_SDK_SO 为绝对路径。

### 12.2 创建句柄失败

处理：

1. 检查 can_interface 是否存在。
2. 检查 CAN 接口是否 UP。
3. 检查 FD 模式与硬件是否一致。

### 12.3 控制时报错 ret 非 0

处理：

1. 读取错误信息（适配层内部调用 xarm_sdk_get_last_error）。
2. 检查电机 ID 映射与电机类型映射是否正确。
3. 检查是否已 enable_all。

---

## 13. 改造价值总结

这次改造的价值是：

1. 业务代码与底层实现解耦。
2. 发布与部署路径统一到 SDK 交付规范。
3. 后续如果 SDK 迭代，业务层改动更小。
4. 更符合 publish 的目标：可用、可维护、暴露面更小。