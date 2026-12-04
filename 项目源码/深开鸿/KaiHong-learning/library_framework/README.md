# 设备处理器框架 (Device Handler Framework)

> **目录说明**: `library_framework/` 是设备处理器框架基础库，`library/` 是基于框架的插件实现

## 简介

本框架提供了一套统一的设备接入插件开发规范，解决了以下问题：
1. 每个插件都需要实现相同的线程管理逻辑
2. 每个插件都需要实现相同的状态管理逻辑
3. 每个插件都需要实现相同的上报逻辑
4. 轮询任务与命令执行的资源冲突问题
5. 代码重复度高，维护成本大

## 核心特性

### 1. 独立线程池架构 ⭐
- **插件隔离**: 每个插件拥有独立的线程池，互不影响
- **动态配置**: 插件可自定义短任务/长任务线程数和轮询周期
- **智能调度**: 短任务（命令）绝对优先，长任务（轮询）自动让路

### 2. 统一调度器 ⭐
- **集中管理**: 主调度器统一管理所有设备的轮询任务
- **高效资源**: 不再为每个设备创建独立线程，显著降低资源占用
- **动态调度**: 支持基于优先级的动态调度，按需唤醒，杜绝空转
- **灵活轮询**: 支持单设备独立周期轮询和全局轮询两种模式

### 3. 短任务保护机制 ⭐
- **队列清空**: 短任务开始时立即清空所有待执行的长任务
- **执行阻断**: 长任务执行前检查短任务状态，有则跳过
- **优先保障**: 确保命令执行的响应速度和实时性

### 4. 自动化管理
- **设备自动注册**: `OnInit` 成功后自动添加到轮询列表
- **状态自动更新**: 基于轮询返回值自动设置设备在线/离线
- **资源自动释放**: 框架统一管理设备生命周期

## 架构设计

### 整体架构图

```
┌─────────────────────────────────────────────────────────────────────┐
│                        Thing Access Manager                          │
└─────────────────────────────────────────────────────────────────────┘
                                   │
                                   │ 调用插件接口
                                   ▼
┌─────────────────────────────────────────────────────────────────────┐
│                   IDeviceHandler (接口层)                            │
│                  plugin_mgr/include/idevice_handler.h                │
│  ┌────────────┬────────────┬────────────┬────────────────────────┐  │
│  │  Init()    │ Release()  │ExecCommand │ OnPropertiesChanged()  │  │
│  └────────────┴────────────┴────────────┴────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────┘
                                   │
                                   │ 继承
                                   ▼
┌─────────────────────────────────────────────────────────────────────┐
│              BaseDeviceHandler (框架层 - final 实现)                 │
│           library_framework/device_handler/base/                     │
├─────────────────────────────────────────────────────────────────────┤
│  【框架自动实现 - final 方法】                                        │
│  • Init()          - 初始化插件独立线程池 → OnInit()                 │
│  • Release()       - 停止调度器 → OnRelease() → 清理资源            │
│  • ExecCommand()   - 短任务线程池（HIGH优先级）+ 命令路由            │
├─────────────────────────────────────────────────────────────────────┤
│  【子类钩子方法】                                                     │
│  • OnInit()        - 必须实现：注册命令、获取通道、设置轮询函数       │
│  • OnRelease()     - 可选实现：清理资源                              │
│  • GetPluginConfig()- 可选实现：自定义线程数和轮询周期               │
├─────────────────────────────────────────────────────────────────────┤
│  【框架提供的工具方法 - protected】                                   │
│  • RegisterCommand()        - 注册命令处理函数                       │
│  • SetPollTask()            - 设置单设备轮询函数（带deviceId参数）   │
│  • SetPollTaskForAlldevices() - 设置全局轮询函数（无deviceId参数）  │
│  • ReportProperty()         - 上报属性                               │
│  • SendEvent()              - 上报事件                               │
│  • SetDeviceOnline()        - 设置设备在线                           │
│  • SetDeviceOffline()       - 设置设备离线                           │
├─────────────────────────────────────────────────────────────────────┤
│  【依赖的基础组件】                                                   │
│  • ThreadPoolManager (独立) - 每个插件拥有独立线程池                │
│  • ReportManager            - 属性/事件上报管理                       │
│  • AccessInfoManager        - 设备通道信息管理                        │
└─────────────────────────────────────────────────────────────────────┘
                                   │
                                   │ 继承
                                   ▼
┌─────────────────────────────────────────────────────────────────────┐
│              具体插件实现 (业务层)                                     │
│           library_framework/mock_component/                          │
│           library_framework/ground_lock_component/ ...               │
├─────────────────────────────────────────────────────────────────────┤
│  【插件必须实现】                                                     │
│  • OnInit()              - 初始化逻辑                                │
│  • GetChannelInfo()      - 获取设备通道信息                          │
│  • CommandHandler()      - 具体的命令处理方法                        │
│  • PollingTask()         - 轮询采集逻辑                              │
│                                                                      │
│  【插件可选实现】                                                     │
│  • OnRelease()           - 清理资源                                  │
│  • GetPluginConfig()     - 自定义线程数和轮询周期                    │
└─────────────────────────────────────────────────────────────────────┘
```

### 继承关系

```
IDeviceHandler (系统接口)
   ↓ 继承
BaseDeviceHandler (框架实现 - library_framework)
   ↓ 继承
MockHandler / GroundLockHandler / FlowMeterHandler ... (具体插件)
```

### 独立线程池架构 ⭐

```
┌────────────────────────────────────────────────────────────────────┐
│                      MockHandler (插件1)                            │
│  GetPluginConfig: 短任务=1, 长任务=1, 轮询周期=5秒                   │
├────────────────────────────────────────────────────────────────────┤
│                  ThreadPoolManager (独立实例)                       │
│  ┌──────────────────────┐  ┌──────────────────────┐                │
│  │ 短任务线程池 (1线程)  │  │ 长任务线程池 (1线程)  │                │
│  │  ┌────────┐          │  │  ┌────────┐          │                │
│  │  │Thread 1│          │  │  │Thread 1│          │                │
│  │  └────────┘          │  │  └────────┘          │                │
│  │  处理命令执行         │  │  处理轮询任务         │                │
│  └──────────────────────┘  └──────────────────────┘                │
└────────────────────────────────────────────────────────────────────┘

┌────────────────────────────────────────────────────────────────────┐
│                   GroundLockHandler (插件2)                         │
│  GetPluginConfig: 短任务=4, 长任务=1, 轮询周期=5秒                   │
├────────────────────────────────────────────────────────────────────┤
│                  ThreadPoolManager (独立实例)                       │
│  ┌──────────────────────┐  ┌──────────────────────┐                │
│  │ 短任务线程池 (4线程)  │  │ 长任务线程池 (1线程)  │                │
│  │  ┌────────┐ ┌──────┐ │  │  ┌────────┐          │                │
│  │  │Thread 1│ │Thr 2│ │  │  │Thread 1│          │                │
│  │  │Thread 3│ │Thr 4│ │  │  └────────┘          │                │
│  │  └────────┘ └──────┘ │  │  处理8个设备轮询     │                │
│  │  处理命令执行         │  │                      │                │
│  └──────────────────────┘  └──────────────────────┘                │
└────────────────────────────────────────────────────────────────────┘

【优势】
• 插件隔离：每个插件资源独立，互不影响
• 灵活配置：根据插件特点定制线程数
• 资源高效：长任务大部分时间在等待，1个线程可支持多个设备
```

### 统一调度器架构 ⭐

```
┌────────────────────────────────────────────────────────────────────┐
│                     BaseDeviceHandler::Init()                       │
│  1. 调用 GetPluginConfig() 获取配置                                 │
│  2. 初始化独立的 ThreadPoolManager                                  │
│  3. 调用 OnInit() 由插件设置轮询函数                                │
│  4. OnInit成功后，自动将设备添加到 deviceList_ 和 调度表              │
│  5. 启动统一调度器线程 ExecutePollTask()                            │
└────────────────────────────────────────────────────────────────────┘
                                   ↓
┌────────────────────────────────────────────────────────────────────┐
│           ExecutePollTask() - 动态调度器 (独立线程)                  │
│                                                                     │
│  while (isSchedulerRunning) {                                      │
│     // 1. 扫描调度表，找出最早需要执行的任务                          │
│     nextWakeupTime = MAX;                                          │
│     for (schedule : deviceSchedules_) {                            │
│        if (now >= schedule.nextRunTime) {                          │
│           // 提交任务到线程池                                       │
│           threadPool_->SubmitLongRunningTask(pollTask_(deviceId));  │
│           // 更新下次执行时间                                       │
│           schedule.nextRunTime += interval;                        │
│        }                                                           │
│        nextWakeupTime = min(nextWakeupTime, schedule.nextRunTime); │
│     }                                                              │
│                                                                     │
│     // 2. 智能休眠（按需唤醒，杜绝空转）                              │
│     schedulerCv_.wait_until(nextWakeupTime);                       │
│  }                                                                 │
└────────────────────────────────────────────────────────────────────┘
                                   ↓
┌────────────────────────────────────────────────────────────────────┐
│              ThreadPoolManager::LongTaskWorker()                    │
│  1. 从队列取出轮询任务                                              │
│  2. 检查是否有短任务正在执行（有则跳过）                            │
│  3. 执行 pollTask_(deviceId)                                       │
│  4. 根据返回值设置设备在线/离线                                     │
└────────────────────────────────────────────────────────────────────┘

【优势】
• 资源高效：不再为每个设备创建独立线程，且调度器无任务时完全休眠
• 独立周期：支持每个设备拥有独立的采集周期
• 集中管理：统一控制轮询周期和执行策略
```

### 短任务保护机制 ⭐

```
【场景】地锁插件有8个设备，用户对设备1发送控制命令

时间线：
14:15:52  ─┬─ 短任务1开始（控制设备1）
           │  ✅ ClearPendingLongTasks() - 清空队列中的8个轮询任务
           │
14:15:55  ─┼─ 调度器检查到短任务，跳过提交
           │
14:15:57  ─┼─ 调度器继续等待...
           │
14:16:00  ─┼─ 短任务1完成
           │  ✅ 调度器恢复，重新提交8个设备的轮询任务
           │
14:16:01  ─┴─ 轮询任务开始执行

【三层保护机制】

┌─────────────────────────────────────────────────────────────────┐
│  第1层：主调度器提交前检查                                       │
│  ExecutePollTask() {                                            │
│     if (HasRunningShortTask()) {                                │
│        sleep(2秒);  // 等待                                      │
│        continue;    // 不提交                                    │
│     }                                                           │
│  }                                                              │
└─────────────────────────────────────────────────────────────────┘
                             ↓
┌─────────────────────────────────────────────────────────────────┐
│  第2层：短任务开始时清空队列（新增）⭐                            │
│  ShortTaskWorker() {                                            │
│     count = runningShortTaskCount_++;                           │
│     if (count == 0) {  // 第一个短任务                           │
│        ClearPendingLongTasks();  // 清空所有待执行的长任务       │
│     }                                                           │
│  }                                                              │
└─────────────────────────────────────────────────────────────────┘
                             ↓
┌─────────────────────────────────────────────────────────────────┐
│  第3层：执行前最终检查                                           │
│  LongTaskWorker() {                                             │
│     task = GetTaskFromQueue();                                  │
│     if (HasRunningShortTask()) {                                │
│        skip;  // 跳过执行                                        │
│     }                                                           │
│     task.func();  // 执行轮询                                    │
│  }                                                              │
└─────────────────────────────────────────────────────────────────┘

【效果】
✅ 短任务执行期间，长任务完全不会干扰
✅ 即使有批量命令，长任务也会等待全部命令完成
✅ 确保命令执行的响应速度和稳定性
```

### 初始化流程

```
Thing Access Manager
       │
       │ Init(deviceId)
       ▼
BaseDeviceHandler::Init(deviceId)
       │
       ├─ 1. 调用 GetPluginConfig() 获取线程配置
       │      ├─ shortTaskThreads (默认2)
       │      ├─ longTaskThreads (默认2)
       │      └─ pollingIntervalMs (默认10秒)
       │
       ├─ 2. 初始化独立的 ThreadPoolManager
       │      threadPool_->Init(shortTaskThreads, longTaskThreads)
       │
       ├─ 3. InitReportHandler(deviceId)
       │      └─ ReportManager::RegisterDevice()
       │
       ├─ 4. OnInit(deviceId)  ◄─── 子类实现
       │      │
       │      ├─ RegisterCommand("Control", handler)
       │      ├─ RegisterCommand("QueryStatus", handler)
       │      │
       │      ├─ GetChannelInfo(deviceId, ...)
       │      │     └─ AccessInfoManager::GetAccessInfo()
       │      │
       │      └─ SetPollTask(pollingFunc)  ◄─── 设置轮询函数
       │             // 或 SetPollTaskForAlldevices(pollingFunc)
       │
       ├─ 5. 自动将设备添加到轮询列表
       │      deviceList_.push_back(deviceId);
       │
       ├─ 6. 启动统一调度器（如果还未启动）
       │      if (!isSchedulerRunning_) {
       │         isSchedulerRunning_ = true;
       │         schedulerThread_ = ExecutePollTask();
       │      }
       │
       └─ 7. return EM_ERR_OK
```

### 释放流程

```
Thing Access Manager
       │
       │ Release(deviceId)
       ▼
BaseDeviceHandler::Release(deviceId)
       │
       ├─ 1. 停止调度器
       │      StopScheduler()
       │         ├─ isSchedulerRunning_ = false
       │         └─ schedulerThread_.join()
       │
       ├─ 2. OnRelease(deviceId)  ◄─── 子类可选实现
       │      └─ 清理硬件资源、关闭端口等
       │
       ├─ 3. ReportManager::UnRegisterDevice(deviceId)
       │
       └─ 4. 关闭线程池
              threadPool_->Shutdown()
```

### 命令执行流程

```
Thing Access Manager
       │
       │ ExecCommand(deviceId, "Control", input, output)
       ▼
BaseDeviceHandler::ExecCommand()
       │
       ├─ 1. 参数验证
       │
       ├─ 2. 查找命令处理函数
       │      commandHandlerMap_["Control"]
       │
       ├─ 3. 提交到短任务线程池
       │      threadPool_->SubmitTask(HIGH)
       │      {
       │         ✅ count = runningShortTaskCount_++;
       │         ✅ if (count == 0) ClearPendingLongTasks();
       │         
       │         std::promise<int32_t> promise;
       │         handler(deviceId, input, output);  ◄─── 子类实现
       │         promise.set_value(ret);
       │         
       │         ✅ runningShortTaskCount_--;
       │      }
       │
       ├─ 4. 同步等待结果
       │      future.get();
       │
       └─ 5. 返回结果
```

## 目录结构

```
library_framework/
├── base/                           # 基础设施层
│   ├── thread_pool/               # 独立线程池管理器
│   │   ├── thread_pool_manager.h
│   │   └── thread_pool_manager.cpp
│   └── BUILD.gn
│
├── device_handler/                 # 设备处理器层
│   ├── base/                      # BaseDeviceHandler 基类
│   │   ├── base_device_handler.h
│   │   └── base_device_handler.cpp
│   └── BUILD.gn
│
├── mock_component/                 # Mock 插件示例
│   ├── include/
│   │   └── mock_handler.h
│   ├── src/
│   │   └── mock_handler.cpp
│   └── BUILD.gn
│
├── ground_lock_component/          # 地锁插件示例
│   ├── include/
│   │   └── ground_lock_handler.h
│   ├── src/
│   │   └── ground_lock_handler.cpp
│   └── BUILD.gn
│
├── BUILD.gn                        # 顶层编译配置
└── README.md                       # 本文件
```

## BaseDeviceHandler API 概览

### 框架自动实现 (final)
| 方法 | 说明 | 调用时机 |
|------|------|---------|
| `Init(deviceId)` | 初始化设备：创建线程池→OnInit→自动添加到轮询列表→启动调度器 | 设备加载时 |
| `Release(deviceId)` | 释放设备：停止调度器→OnRelease→清理资源 | 设备卸载时 |
| `ExecCommand(deviceId, cmd, input, output)` | 执行命令：短任务线程池（HIGH优先级） | 收到命令时 |

### 子类必须实现
| 方法 | 说明 |
|------|------|
| `OnInit(deviceId)` | 初始化业务逻辑：注册命令、获取通道、设置轮询函数 |

### 子类可选实现
| 方法 | 说明 | 默认值 |
|------|------|--------|
| `OnRelease(deviceId)` | 清理业务资源：关闭端口、释放缓存等 | 空实现 |
| `GetPluginConfig(shortTaskThreads, longTaskThreads, pollingIntervalMs)` | 自定义线程数和轮询周期 | 2短+2长+10秒 |

### 框架提供的工具方法 (protected)
| 方法 | 说明 |
|------|------|
| `RegisterCommand(cmd, handler)` | 注册命令处理函数 |
| `SetPollTask(pollingFunc)` | 设置单设备轮询函数（带deviceId参数） |
| `SetPollTaskForAlldevices(pollingFunc)` | 设置全局轮询函数（无deviceId参数，返回值应用于所有设备） |
| `SetPollingInterval(intervalSec)` | 动态设置全局轮询周期(秒) |
| `SetPollingInterval(deviceId, intervalSec)` | 动态设置特定设备轮询周期(秒) |
| `ReportProperty(deviceId, properties)` | 上报属性 |
| `SendEvent(deviceId, eventId, data, capability)` | 上报事件 |
| `SetDeviceOnline(deviceId)` | 设置设备在线 |
| `SetDeviceOffline(deviceId)` | 设置设备离线 |

## 快速开始

### 1. 创建自己的插件

```cpp
// your_handler.h
#include "base_device_handler.h"

class YourHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(YourHandler)
protected:
    // 必须实现
    int32_t OnInit(const std::string &deviceId) override;
    
    // 可选实现
    int32_t OnRelease(const std::string &deviceId) override;
    
    // 可选实现：自定义配置
    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override {
        shortTaskThreads = 2;      // 2个短任务线程
        longTaskThreads = 2;       // 2个长任务线程
        pollingIntervalMs = 5000;  // 5秒轮询一次
    }
    
private:
    // 业务方法
    int32_t GetChannelInfo(const std::string &deviceId, ...);
    int32_t Control(const std::string &deviceId, const std::string &input, std::string &output);
    int32_t QueryStatus(const std::string &deviceId, const std::string &input, std::string &output);
    int32_t PollingTask(const std::string &deviceId);
    
    // 成员变量
    std::string portStr_;
    ChannelType channelType_;
};
```

### 2. 实现 OnInit 方法

```cpp
// your_handler.cpp
int32_t YourHandler::OnInit(const std::string &deviceId)
{
    int32_t ret = EM_ERR_OK;
    
    // 1. 注册命令处理函数
    RegisterCommand("Control", std::bind(&YourHandler::Control, this,
        std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    RegisterCommand("QueryStatus", std::bind(&YourHandler::QueryStatus, this,
        std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    
    // 2. 获取通道信息
    ret = GetChannelInfo(deviceId, portStr_, channelType_);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "get channel info failed, ret: %{public}d", ret);
        return ret;
    }
    
    // 3. 初始化硬件资源
    // ... 打开串口、初始化网络连接等 ...
    
    // 4. 设置轮询任务函数（只需调用一次，设备会自动添加到轮询列表）
    SetPollTask(std::bind(&YourHandler::PollingTask, this, std::placeholders::_1));
    
    LOGI(SERVICE, "YourHandler::OnInit success");
    return EM_ERR_OK;
}
```

### 3. 实现轮询任务

```cpp
int32_t YourHandler::PollingTask(const std::string &deviceId)
{
    // 执行轮询逻辑
    int32_t ret = ... // 读取设备状态
    
    if (ret == EM_ERR_OK) {
        // 上报属性
        ReportProperty(deviceId, properties);
    }
    
    // 返回值决定设备在线/离线状态
    return ret;  // EM_ERR_OK → 在线，其他 → 离线
}
```

### 4. 实现命令处理

```cpp
int32_t YourHandler::Control(const std::string &deviceId, 
                              const std::string &input, 
                              std::string &output)
{
    // 解析输入
    nlohmann::json inputJson = nlohmann::json::parse(input);
    int32_t controlValue = inputJson["value"];
    
    // 执行控制逻辑
    int32_t ret = ... // 发送控制命令
    
    // 构造输出
    nlohmann::json outputJson;
    outputJson["result"] = (ret == EM_ERR_OK ? "success" : "failed");
    output = outputJson.dump();
    
    return ret;
}
```

### 5. 配置编译

```gn
ohos_shared_library("libframework_your_handler") {
    sources = [
        "src/your_handler.cpp"
    ]
    
    deps = [
        "../device_handler:libbase_device_handler"
    ]
    
    external_deps = [
        "c_utils:utils",
        "hilog:libhilog"
    ]
    
    subsystem_name = "edgecompute"
    part_name = "thingaccessmanager"
}
```

## 高级特性

### 1. 动态配置线程池

根据插件特点定制线程数：

```cpp
void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                    int32_t& pollingIntervalMs) override {
    // 示例1：Mock插件（单设备，轻量级）
    shortTaskThreads = 1;     // 1个短任务线程
    longTaskThreads = 1;      // 1个长任务线程
    pollingIntervalMs = 5000; // 5秒轮询
    
    // 示例2：地锁插件（多设备，频繁命令）
    shortTaskThreads = 4;     // 4个短任务线程（并发命令多）
    longTaskThreads = 1;      // 1个长任务线程（轮询是串口读取，会阻塞）
    pollingIntervalMs = 5000; // 5秒轮询（需要及时检测状态）
    
    // 示例3：流量计插件（多设备，低频命令）
    shortTaskThreads = 2;      // 2个短任务线程
    longTaskThreads = 2;       // 2个长任务线程
    pollingIntervalMs = 60000; // 60秒轮询（不需要频繁采集）
}
```

### 2. 全局轮询模式

适用于一次轮询可以获取所有设备状态的场景（如串口读取多设备数据）：

```cpp
int32_t YourHandler::OnInit(const std::string &deviceId)
{
    // ... 注册命令、获取通道 ...
    
    // 使用全局轮询（一次轮询检查所有设备）
    SetPollTaskForAlldevices(std::bind(&YourHandler::GlobalPollingTask, this));
    
    return EM_ERR_OK;
}

int32_t YourHandler::GlobalPollingTask()
{
    // 一次性读取所有设备的状态
    int32_t ret = ... // 读取串口数据，解析所有设备状态
    
    // 返回值应用于所有设备
    return ret;  // EM_ERR_OK → 所有设备在线，其他 → 所有设备离线
}
```

### 3. 动态修改轮询周期

允许在运行时根据业务需求动态调整轮询周期：

```cpp
int32_t YourHandler::Control(const std::string &deviceId, 
                              const std::string &input, 
                              std::string &output)
{
    // ... 解析命令 ...
    
    if (cmd == "SetInterval") {
        int32_t interval = inputJson["interval"];
        
        // 动态修改轮询周期（立即生效，下一次轮询等待时使用新周期）
        // 方式1: 修改全局默认周期（秒）
        SetPollingInterval(interval);
        
        // 方式2: 修改特定设备周期（秒）
        SetPollingInterval(deviceId, interval);
    }
    
    // ...
}
```
## 示例插件

框架提供了两个完整的示例插件：

### 1. Mock 插件
- **位置**: `library_framework/mock_component/`
- **特点**: 单设备、GPIO模拟、简单控制
- **配置**: 1短+1长+5秒轮询
- **适用**: 学习框架基本用法

### 2. 地锁插件
- **位置**: `library_framework/ground_lock_component/`
- **特点**: 多设备、Modbus通信、频繁命令
- **配置**: 4短+1长+5秒轮询
- **适用**: 学习实际业务场景

