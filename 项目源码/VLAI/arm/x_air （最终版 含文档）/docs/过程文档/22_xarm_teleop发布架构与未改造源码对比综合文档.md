# xarm_teleop 发布架构与未改造源码对比综合文档

## 1. 文档目标

本文档将原来的 14、15、16、17 四份文档合并为一份完整文档，统一说明：

1. xarm_teleop 发布架构为什么反复出现问题。
2. build_publish_all.sh 和运行脚本经历了哪些关键收敛。
3. 未改造源码与当前 SDK 版在结构上有什么差异。
4. 最终为什么收敛到当前这套发布与运行方案。

---

## 2. 问题演化概览

xarm_teleop 的问题并不是一次性暴露出来的，而是沿着以下路径逐步显现：

1. 最早是 publish 下脚本不可运行。
2. 随后暴露 publish 中路径推断、权限、库加载和安装目录不一致。
3. 再往后是控制层的串行/并行和失控问题。
4. 最后收敛到“发布结构必须最小化、构建逻辑必须与裁剪结果一致、控制结构必须修正”的统一结论。

---

## 3. 早期发布架构的问题

### 3.1 脚本与目录结构不一致

早期问题之一是：

1. 脚本默认按源码工作区目录推断路径。
2. publish 的目录结构并不完全等于源码工作区。
3. 结果就是脚本在 publish 中经常找不到 xacro、config、二进制或 setup。

### 3.2 prebuilt 与源码路径同时存在

另一个典型问题是：

1. 一部分逻辑希望从 prebuilt 运行。
2. 另一部分逻辑又希望从 src 编译和运行。
3. 当两套结构同时出现在同一工作区时，就容易出现重复包、错误路径和行为不一致。

### 3.3 start_xarm_teleop.sh 过度承担“编译 + 运行”双重职责

早期 start_xarm_teleop.sh 既想判断环境，又想在缺少 install 时自动构建。

这样会导致：

1. 判断逻辑复杂。
2. publish 与源码场景下行为不一致。
3. 一旦 build 命令与当前发布结构不匹配，就会把问题放大。

---

## 4. 当前发布架构为什么更合理

当前收敛后的核心策略是：

1. 统一通过 build_publish_all.sh 生成 publish。
2. publish/modules/src 只保留 xarm_ros2、xarm_description、xarm_teleop 三个模块。
3. xarm_teleop 只保留最小运行面。
4. publish/modules 的 install 统一由用户自己 colcon build 生成。

这样做的好处是：

1. 发布结构清晰。
2. 编译入口清晰。
3. 运行入口清晰。
4. 暴露面更小，更利于交付。

---

## 5. 当前 xarm_teleop 发布裁剪方案

当前方案下，xarm_teleop 的发布策略如下：

### 5.1 保留内容

1. include/xarm_teleop_sdk.h
2. config/leader.yaml 与 follower.yaml
3. control/xarm_unilateral_control.cpp
4. control/xarm_uilateral_control_ros2.cpp
5. script/launch_unilateral.sh
6. script/launch_unilateral_ros2.sh
7. src/xarm_teleop_sdk_impl.cpp
8. prebuilt/xarm_teleop/lib/libxarm_teleop_lib.so

### 5.2 删除内容

1. 其余 script 脚本
2. 其余 control cpp
3. src 中除 sdk_impl 之外的源码
4. build、install、log、.vscode

### 5.3 这样做的原因

1. bilateral 与 gravity 不是当前交付主线。
2. 当前只需要验证 unilateral 与 unilateral_ros2 两条入口。
3. 控制核心已经在 so 内，无需再暴露 controller/xarm_port 等源码。

---

## 6. 为什么构建逻辑也必须同步改造

发布裁剪之后，如果 CMake 仍按完整源码工作区思路去 add_executable，就会出现非常典型的问题：

1. 被删掉的 control cpp 还在被引用。
2. 构建直接失败。

这一问题在本轮已经真实出现过，表现为：

1. 找不到 gravity_compasation.cpp
2. 找不到 xarm_bilateral_control.cpp

所以当前 CMake 必须跟随发布策略一起收敛：

1. 文件存在才构建对应 target。
2. 安装阶段也只安装实际存在的 target。

这说明发布裁剪不是“删几个文件”那么简单，而是完整的构建边界改造。

---

## 7. 未改造源码与当前 SDK 版的关键差异

### 7.1 线程模型差异

未改造源码：

1. 以旧控制入口和旧状态同步结构为主。
2. 历史上依赖 PeriodicTimerThread 等旧控制组织方式。

当前 SDK 版：

1. 统一由 TeleopSession 管理 leader、follower、admin 三线程。
2. 线程生命周期由 SDK 接口统一控制。

### 7.2 访问边界差异

未改造源码：

1. 直接依赖底层内部 C++ 类型和实现细节。
2. 上层模块和底层 xarm_can 内部实现耦合度高。

当前 SDK 版：

1. 统一走 xarm_can SDK C ABI。
2. 再由 xarm_teleop_sdk.h 对外封装一层。

### 7.3 发布边界差异

未改造源码：

1. 发布和源码边界不清晰。
2. 很难做到既能运行又能隐藏核心实现。

当前 SDK 版：

1. 通过 prebuilt so 保留运行能力。
2. 通过最小源码集保留构建和集成能力。
3. 通过头文件保留二次开发能力。

---

## 8. 与未改造源码对比后得到的结论

通过多轮对比可以得到一个重要判断：

1. 不能只看“哪一版暂时能跑”。
2. 要看结构是不是可交付、可维护、可扩展。

未改造源码的价值主要在于：

1. 提供原始控制思路参考。
2. 提供历史运行行为参考。
3. 提供排查单向同步、双向同步、AdjustPosition 等问题的对照物。

但它并不适合作为当前交付结构直接照搬的对象，因为：

1. 它没有完成 SDK 化边界收敛。
2. 它没有完成最小发布面收敛。
3. 它也并非没有控制结构风险。

---

## 9. 本轮发布架构问题的最终修复点

当前已经落地的关键修复包括：

1. build_publish_all.sh 只复制三个模块。
2. build_publish_all.sh 自动保留 teleop prebuilt so，并删除 build/install/log/.vscode。
3. build_publish_all.sh 自动裁剪 teleop script/control/src。
4. xarm_teleop CMake 根据实际保留文件条件构建。
5. launch_unilateral_ros2.sh 补齐 SDK 动态库路径。
6. start_xarm_ros2.sh 执行权限和提示命令修正。

这几项修复共同解决的不是单一 bug，而是“发布结构、构建结构、运行结构不一致”的系统性问题。

---

## 10. 当前推荐使用方式

当前推荐流程如下：

1. 在源码工作区执行 build_publish_all.sh。
2. 得到最新 publish。
3. 进入 publish/modules 执行统一 colcon build。
4. 先运行 xarm_ros2/start_xarm_ros2.sh。
5. 再运行 xarm_teleop/script/launch_unilateral.sh。
6. 最后运行 xarm_teleop/script/launch_unilateral_ros2.sh。

这是当前最符合实际交付结构的使用顺序。

---

## 11. 最终结论

xarm_teleop 的发布架构问题，本质上是三个边界长期没有收敛：

1. 发布边界
2. 构建边界
3. 运行边界

经过本轮合并修复后，当前版本已经形成统一口径：

1. 发布时只保留最小交付面。
2. 构建时只构建实际保留的目标。
3. 运行时只暴露 unilateral 与 unilateral_ros2 两个入口。

这套架构虽然比早期更“收敛”，但从交付、维护和安全角度看，反而更成熟、更稳定，也更适合后续持续演进。
