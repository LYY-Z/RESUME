# xarm_can SDK 开发文档


## 1. 开发目标与设计原则

### 1.1 开发目标

1. 提供稳定 C ABI，便于跨语言调用
2. 封装底层 C++ 控制能力，降低接入门槛
3. 提供可复现的构建、安装、打包流程
4. 提供可运行示例和排障路径

### 1.2 设计原则

1. 对外稳定：头文件与 ABI 尽量不破坏
2. 对内可演进：实现细节可持续重构
3. 错误可诊断：错误码 + last_error
4. 示例可复现：从“最小验证”到“上机演示”

---

## 2. SDK 架构设计原理

### 2.1 分层结构

```mermaid
flowchart TD
A[应用层 C/C++/Python] --> B[C ABI: xarm_can_sdk.h]
B --> C[桥接层: xarm_can_sdk.cpp]
C --> D[底层 C++: xarm::can::socket::XArm]
D --> E[CAN 通信 + 电机控制]
```

### 2.2 为什么采用 C ABI

1. C ABI 兼容性高，跨语言简单
2. 避免暴露 C++ ABI 细节
3. Python ctypes 可直接调用

### 2.3 句柄模式

`xarm_sdk_handle_t` 使用不透明指针（`void*`）:

1. 隐藏内部结构
2. 保持 ABI 稳定
3. 便于后续扩展上下文状态

---

## 3. 核心模块功能详解

### 3.1 include/xarm_sdk_export.h

作用：跨平台导出符号控制。

1. Windows：`__declspec(dllexport/dllimport)`
2. Linux：`__attribute__((visibility("default")))`

### 3.2 include/xarm_can_sdk.h

作用：定义 SDK 对外 C 接口契约。

内容包含：

1. 句柄类型
2. 错误码
3. MIT 参数结构
4. 所有导出函数声明

### 3.3 src/xarm_can_sdk.cpp

作用：C 到 C++ 的桥接层。

关键实现点：

1. 句柄到上下文对象转换
2. 参数校验
3. 异常捕获并映射为错误码
4. `thread_local` 错误文本缓存
5. 关节状态读取桥接（arm/gripper）
6. 回调模式设置桥接（STATE）
7. 夹爪 MIT 控制桥接

### 3.4 examples/*

当前包含：

1. `sdk_cpp_basic_test.cpp`
2. `sdk_python_basic_test.py`

定位：

1. 基础功能回归
2. 上机联调模板

### 3.5 scripts/build_linux.sh

作用：一键构建 + 安装 + 打包复制。

---

## 4. 编译安装流程

### 4.1 标准构建

在 xarm_can 根目录执行：

```bash
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux -j
cmake --install build/linux --prefix sdk/package
```

### 4.2 一键脚本

```bash
./sdk/scripts/build_linux.sh
```

执行后会产出：

1. `sdk/package`（开发侧主产物）
2. `../../publish/xarm_sdk/package`（发布侧精简副本）

---

## 5. 产物结构与意义

### 5.1 sdk/package（开发侧主产物）

目录包含：

1. include（仅 `xarm_can_sdk.h`、`xarm_sdk_export.h`）
2. lib（仅 `libxarm_can_sdk.so`）
3. libexec（setup 下 `.sh/.py` 脚本）
4. examples（`sdk_cpp_basic_test.cpp`、`sdk_python_basic_test.py`）

说明：脚本会自动移除非交付项（`.a`、`lib/cmake`、`lib/pkgconfig`、`.so` 版本链）。

### 5.2 publish/xarm_sdk/package（客户发布目录）

结构与 `sdk/package` 一致，仅包含：

1. include
2. lib
3. libexec
4. examples

发布时直接从 `x_air/publish` 输出，不再暴露 `src` 开发目录。

最终交付策略：仅保留 `libxarm_can_sdk.so` 单文件，减少客户侧认知成本。

---

## 6. 常见开发问题解析

### 6.1 C API 为什么不能直接暴露 C++ 类

原因：

1. 跨语言难
2. C++ ABI 不稳定
3. 接口演进成本高

### 6.2 为什么需要 PIC

因为共享库需要位置无关代码，才能在运行时灵活装载。

### 6.3 为什么要保留错误字符串接口

错误码只能给出类别，现场定位必须依赖文本错误信息。


## 7. 推荐开发/维护流程

```mermaid
flowchart TD
A[需求确认] --> B[接口设计]
B --> C[桥接实现]
C --> D[示例更新]
D --> E[文档更新]
E --> F[构建与安装验证]
F --> G[上机联调]
G --> H[发布打包]
```

