/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "base_device_handler.h"
#include "property_value.h"
#include "report_manager.h"
#include "thing_accessmanager_logs.h"
#include "../../base/thread_pool/thread_pool_manager.h"
#include <iostream>
#include <future>

namespace OHOS {
namespace ThingAccessManager {

BaseDeviceHandler::BaseDeviceHandler()
{
    // 构造函数必须在此实现，因为使用了 unique_ptr<ThreadPoolManager>
    // 此时 ThreadPoolManager 的完整定义已通过 #include 可见
}

BaseDeviceHandler::~BaseDeviceHandler()
{
    // 析构函数必须在此实现，因为使用了 unique_ptr<ThreadPoolManager>
    // 此时 ThreadPoolManager 的完整定义已通过 #include 可见
}

int32_t BaseDeviceHandler::Init(const std::string &deviceId)
{
    LOGI(SERVICE, "BaseDeviceHandler::Init start, deviceId: %s", deviceId.c_str());
    int32_t ret = EM_ERR_OK;
    
    // 步骤0: 创建插件独立的线程池（每个插件可以自定义线程数量和采集周期）
    if (!threadPool_) {
        // 获取插件自定义的配置
        size_t shortTaskThreads = 2;      // 默认2个短任务线程
        size_t longTaskThreads = 2;       // 默认2个长任务线程
        int32_t pollingIntervalMs = 10000; // 默认10秒采集周期
        GetPluginConfig(shortTaskThreads, longTaskThreads, pollingIntervalMs);
        
        // 保存采集周期配置
        defaultPollingInterval_ = pollingIntervalMs;
        
        // 创建线程池
        threadPool_ = std::make_unique<ThreadPoolManager>();
        threadPool_->Init(shortTaskThreads, longTaskThreads);
        LOGI(SERVICE, "plugin initialized: %zu short + %zu long threads, polling interval: %dms", 
             shortTaskThreads, longTaskThreads, pollingIntervalMs);
    }
    
    // 步骤1: 初始化上报处理器
    ret = InitReportHandler(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "init report handler failed, ret: %d", ret);
        // 不阻断初始化流程
    }
    
    // 步骤2: 调用子类初始化（由子类实现所有初始化逻辑）
    // 子类在 OnInit 中需要：
    // 1. 注册命令映射（调用 RegisterCommand）
    // 2. 获取通道信息、初始化硬件资源
    // 3. 注册协议代理（如 MQTT、Modbus 等）
    // 4. 调用 SetPollTask 或 SetPollTaskForAlldevices 设置轮询任务
    ret = OnInit(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "plugin init failed, ret: %d", ret);
        return ret;
    }

    // ✅ 自动将设备添加到轮询列表（OnInit成功后）
    {
        std::lock_guard<std::mutex> lock(deviceListMutex_);
        deviceList_.push_back(deviceId);
    }
    
    // ✅ 默认设置设备为在线状态
    SetDeviceOnline(deviceId);
    
    // ✅ 加入动态调度表，设置默认周期
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        DeviceSchedule schedule;
        schedule.intervalMs = defaultPollingInterval_.load();
        // 首次采集稍微错开，或立即执行
        schedule.nextRunTime = std::chrono::steady_clock::now(); 
        deviceSchedules_[deviceId] = schedule;
    }
    schedulerCv_.notify_one();
    
    LOGI(SERVICE, "device added to poll list & schedule, deviceId: %{public}s", deviceId.c_str());

    // 步骤3: 启动主调度器（如果还未启动）
    if (!isSchedulerRunning_.load() && pollTask_) {
        isSchedulerRunning_.store(true);
        schedulerThread_ = std::thread(&BaseDeviceHandler::ExecutePollTask, this);
        LOGI(SERVICE, "poll scheduler started");
    }
    
    LOGI(SERVICE, "BaseDeviceHandler::Init success");
    return EM_ERR_OK;
}

int32_t BaseDeviceHandler::Release(const std::string &deviceId)
{
    LOGI(SERVICE, "BaseDeviceHandler::Release start, deviceId: %s", deviceId.c_str());
    int32_t ret = EM_ERR_OK;

    // 步骤0: 清理设备在线状态缓存，避免同 deviceId 重入时状态残留
    {
        std::lock_guard<std::mutex> lock(deviceOnlineMutex_);
        deviceOnlineMap_.erase(deviceId);
    }

    // 步骤1: 从轮询列表移除当前设备
    {
        std::lock_guard<std::mutex> lock(deviceListMutex_);
        auto it = std::find(deviceList_.begin(), deviceList_.end(), deviceId);
        if (it != deviceList_.end()) {
            deviceList_.erase(it);
            LOGI(SERVICE, "device removed from poll list, deviceId: %{public}s", deviceId.c_str());
        } else {
            LOGW(SERVICE, "device not found in poll list, deviceId: %{public}s", deviceId.c_str());
        }
    }
    
    // 步骤1.1: 从调度表移除
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        deviceSchedules_.erase(deviceId);
    }
    schedulerCv_.notify_one();

    // 步骤2: 调用子类清理（由子类实现清理逻辑）
    // 子类在 OnRelease 中可以：
    // 1. 释放硬件资源
    // 2. 清理缓存数据
    // 3. 注销协议代理（如 MQTT、Modbus 等）
    ret = OnRelease(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "plugin release failed, ret: %d", ret);
        // 继续清理流程
    }
    
    // 步骤3: 注销设备
    ret = ReportManager::GetInstance()->UnRegisterDevice(deviceId);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "unregister device failed, deviceId: %{public}s, ret: %{public}d", deviceId.c_str(), ret);
    }
    
    // 步骤4: 当所有设备都释放后，停止调度器并销毁线程池
    bool hasDevices = false;
    {
        std::lock_guard<std::mutex> lock(deviceListMutex_);
        hasDevices = !deviceList_.empty();
    }

    if (!hasDevices) {
        StopScheduler();

        if (threadPool_) {
            threadPool_->Shutdown();
            threadPool_.reset();
            LOGI(SERVICE, "plugin thread pool shutdown");
        }
    }
    
    LOGI(SERVICE, "BaseDeviceHandler::Release success");
    return EM_ERR_OK;
}

int32_t BaseDeviceHandler::ExecCommand(const std::string &deviceId, const std::string& cmd, 
                                       const std::string& input, std::string& output)
{
    LOGD(SERVICE, "ExecCommand enter, deviceId: %{public}s, cmd: %{public}s", deviceId.c_str(), cmd.c_str());
    
    // 步骤1: 参数验证
    if (deviceId.empty()) {
        LOGE(SERVICE, "deviceId is empty");
        return EM_ERR_INVALID_PARAM;
    }
    
    if (cmd.empty()) {
        LOGE(SERVICE, "cmd is empty");
        return EM_ERR_INVALID_PARAM;
    }
    
    // 步骤2: 查找命令处理函数
    CommandHandler handler = nullptr;
    
    // 2.1 优先查找设备特定命令
    {
        std::lock_guard<std::mutex> lock(deviceCmdMutex_);
        auto itDev = deviceCommandHandlerMap_.find(deviceId);
        if (itDev != deviceCommandHandlerMap_.end()) {
            auto itCmd = itDev->second.find(cmd);
            if (itCmd != itDev->second.end()) {
                handler = itCmd->second;
            }
        }
    }
    
    // 2.2 如果没找到，查找通用命令（commandHandlerMap_ 只在初始化时写入，运行时只读，无需加锁）
    if (!handler) {
        auto it = commandHandlerMap_.find(cmd);
        if (it != commandHandlerMap_.end()) {
            handler = it->second;
        }
    }

    if (!handler) {
        LOGE(SERVICE, "command not found: %s", cmd.c_str());
        return EM_ERR_CMD_NOT_SUPPORT;
    }
    
    // 步骤3: 通过插件独立的线程池高优先级执行命令
    // 使用 promise/future 模式实现同步返回
    if (!threadPool_) {
        LOGE(SERVICE, "thread pool not initialized");
        return EM_ERR_FAILED;
    }
    
    std::promise<int32_t> resultPromise;
    std::future<int32_t> resultFuture = resultPromise.get_future();
    
    // 提交高优先级任务到插件独立的线程池
    threadPool_->SubmitTask(
        [&deviceId, &cmd, &input, &output, &resultPromise, handler]() {
            int32_t ret = EM_ERR_OK;
            try {
                // 直接调用命令处理函数
                // 注意：命令处理函数内部需要自己保证线程安全
                ret = handler(deviceId, input, output);
                
                // 错误处理和日志
                if (ret != EM_ERR_OK) {
                    LOGE(SERVICE, "command handler failed, deviceId: %s, cmd: %s, ret: %d", 
                         deviceId.c_str(), cmd.c_str(), ret);
                }
            } catch (...) {
                LOGE(SERVICE, "exception in command execution, cmd: %s", cmd.c_str());
                ret = EM_ERR_FAILED;
            }
            
            // 设置结果
            resultPromise.set_value(ret);
        },
        TaskPriority::HIGH  // 高优先级，确保命令优先于轮询任务执行
    );
    
    // 步骤4: 等待任务完成并获取结果
    int32_t ret = resultFuture.get();
    
    LOGD(SERVICE, "ExecCommand finished, cmd: %s, ret: %d", cmd.c_str(), ret);
    return ret;
}

void BaseDeviceHandler::RegisterCommand(const std::string& cmd, CommandHandler handler)
{
    if (cmd.empty()) {
        LOGE(SERVICE, "cmd is empty");
        return;
    }
    
    if (commandHandlerMap_.find(cmd) != commandHandlerMap_.end()) {
        LOGW(SERVICE, "command already registered, will overwrite: %s", cmd.c_str());
    }
    
    commandHandlerMap_[cmd] = handler;
    LOGI(SERVICE, "command registered: %s", cmd.c_str());
}

void BaseDeviceHandler::RegisterCommand(const std::string& deviceId, const std::string& cmd, CommandHandler handler)
{
    if (deviceId.empty() || cmd.empty()) {
        LOGE(SERVICE, "deviceId or cmd is empty");
        return;
    }

    std::lock_guard<std::mutex> lock(deviceCmdMutex_);
    if (deviceCommandHandlerMap_[deviceId].count(cmd)) {
        LOGW(SERVICE, "device command already registered, will overwrite: deviceId=%s, cmd=%s", 
             deviceId.c_str(), cmd.c_str());
    }
    
    deviceCommandHandlerMap_[deviceId][cmd] = handler;
    LOGI(SERVICE, "device command registered: deviceId=%s, cmd=%s", deviceId.c_str(), cmd.c_str());
}

void BaseDeviceHandler::SetDeviceOnline(const std::string& deviceId)
{
    bool stateChanged = false;
    {
        std::lock_guard<std::mutex> lock(deviceOnlineMutex_);
        auto it = deviceOnlineMap_.find(deviceId);
        if (it != deviceOnlineMap_.end() && it->second) {
            return;
        }
        deviceOnlineMap_[deviceId] = true;
        stateChanged = true;
    }
    if (stateChanged) {
        ReportManager::GetInstance()->SetDeviceOnline(deviceId);
        LOGI(SERVICE, "device online: %s", deviceId.c_str());
    }
}

void BaseDeviceHandler::SetDeviceOffline(const std::string& deviceId)
{
    bool stateChanged = false;
    {
        std::lock_guard<std::mutex> lock(deviceOnlineMutex_);
        auto it = deviceOnlineMap_.find(deviceId);
        if (it != deviceOnlineMap_.end() && !it->second) {
            return;
        }
        deviceOnlineMap_[deviceId] = false;
        stateChanged = true;
    }
    if (stateChanged) {
        ReportManager::GetInstance()->SetDeviceOffline(deviceId);
        LOGI(SERVICE, "device offline: %s", deviceId.c_str());
    }
}

int32_t BaseDeviceHandler::ReportProperty(const std::string& deviceId, const std::vector<PropertyValue>& properties)
{
    LOGD(SERVICE, "enter, deviceId: %{public}s, properties count: %zu", 
         deviceId.c_str(), properties.size());

    // 检查设备是否在线，如果未在线则先设置为在线
    bool isOnline = false;
    {
        std::lock_guard<std::mutex> lock(deviceOnlineMutex_);
        auto it = deviceOnlineMap_.find(deviceId);
        if (it != deviceOnlineMap_.end()) {
            isOnline = it->second;
        }
    }

    if (!isOnline) {
        LOGI(SERVICE, "Device %{public}s is offline, setting online before reporting properties", deviceId.c_str());
        SetDeviceOnline(deviceId);
    }

    return ReportManager::GetInstance()->ReportProperties(deviceId, properties);
}

bool BaseDeviceHandler::SendEvent(const std::string &deviceId, const std::string &eventId, 
                                  const std::string &eventData, const std::string &capability)
{
    LOGD(SERVICE, "enter, deviceId: %{public}s, eventId: %{public}s", deviceId.c_str(), eventId.c_str());
    bool result = ReportManager::GetInstance()->SendEvent(deviceId, eventId, eventData, capability);
    if (!result) {
        LOGE(SERVICE, "send event failed, deviceId: %{public}s", deviceId.c_str());
        return false;
    }
    return true;
}


void BaseDeviceHandler::SetPollTask(std::function<int32_t(const std::string&)> pollingFunc)
{
    pollTask_ = pollingFunc;
    isGlobalPollTask_ = false;  // 带deviceId参数，每个设备单独处理
    LOGI(SERVICE, "poll task function set (with deviceId parameter)");
}

void BaseDeviceHandler::SetPollTaskForAlldevices(std::function<int32_t()> pollingFunc)
{
    // 将无参版本包装成带参版本
    pollTask_ = [pollingFunc](const std::string& deviceId) -> int32_t {
        (void)deviceId;  // 忽略deviceId参数
        return pollingFunc();
    };
    isGlobalPollTask_ = true;  // 全局轮询，所有设备统一处理
    LOGI(SERVICE, "poll task function set (for all devices, no deviceId parameter)");
}

void BaseDeviceHandler::SetPollingInterval(int32_t intervalSec)
{
    if (intervalSec <= 0) {
        LOGW(SERVICE, "invalid polling interval: %d, ignore", intervalSec);
        return;
    }
    defaultPollingInterval_ = intervalSec * 1000;
    LOGI(SERVICE, "default polling interval changed to %dms", defaultPollingInterval_.load());
    schedulerCv_.notify_one();
}

void BaseDeviceHandler::SetPollingInterval(const std::string& deviceId, int32_t intervalSec)
{
    if (intervalSec <= 0) {
        LOGW(SERVICE, "invalid polling interval for %{public}s: %d, ignore", deviceId.c_str(), intervalSec);
        return;
    }
    
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        auto it = deviceSchedules_.find(deviceId);
        if (it != deviceSchedules_.end()) {
            it->second.intervalMs = intervalSec * 1000;
            // 重新设置下次执行时间，确保新的周期尽快生效（或者可以选择等待当前周期结束）
            // 这里选择不改变 nextRunTime，让它跑完当前周期后再用新周期
            LOGI(SERVICE, "polling interval for %{public}s changed to %dms", deviceId.c_str(), it->second.intervalMs);
        } else {
            LOGW(SERVICE, "device %{public}s not found in schedule map", deviceId.c_str());
        }
    }
    schedulerCv_.notify_one();
}

void BaseDeviceHandler::ExecutePollTask()
{
    LOGI(SERVICE, "Dynamic Scheduler started");
    
    while (isSchedulerRunning_.load()) {
        auto now = std::chrono::steady_clock::now();
        std::chrono::steady_clock::time_point nextWakeupTime = std::chrono::steady_clock::time_point::max();
        bool hasTaskToRun = false;
        
        // 1. 扫描任务 & 提交执行
        {
            std::unique_lock<std::mutex> lock(scheduleMutex_);
            
            for (auto& pair : deviceSchedules_) {
                std::string deviceId = pair.first;
                DeviceSchedule& schedule = pair.second;
                
                // 检查是否到期
                if (now >= schedule.nextRunTime) {
                    if (isGlobalPollTask_) {
                        // 全局任务逻辑：简化处理
                        if (threadPool_ && !threadPool_->HasRunningShortTask()) {
                             if (pollTask_) {
                                 threadPool_->SubmitLongRunningTask([this, deviceId]() { 
                                     int32_t ret = pollTask_(""); 
                                     (void)ret;
                                 }, TaskPriority::LOW);
                             }
                        }
                    } else {
                        // 单设备任务逻辑
                        if (threadPool_ && !threadPool_->HasRunningShortTask()) {
                            if (pollTask_) {
                                threadPool_->SubmitLongRunningTask([this, deviceId]() {
                                    int32_t ret = pollTask_(deviceId);
                                    if (ret != EM_ERR_OK) {
                                        SetDeviceOffline(deviceId);
                                    } else {
                                        SetDeviceOnline(deviceId);
                                    }
                                }, TaskPriority::LOW);
                            }
                        }
                    }
                    // 无论是否执行，更新下次时间
                    schedule.nextRunTime = now + std::chrono::milliseconds(schedule.intervalMs);
                }
                
                // 记录最早的下一次唤醒时间
                if (schedule.nextRunTime < nextWakeupTime) {
                    nextWakeupTime = schedule.nextRunTime;
                    hasTaskToRun = true;
                }
            }
            
            // 2. 智能休眠
            // 注意：此时持有 scheduleMutex_ 锁，wait 会自动释放锁并重新获取
            if (!hasTaskToRun) {
                schedulerCv_.wait_for(lock, std::chrono::seconds(1), [this](){ return !isSchedulerRunning_.load(); });
            } else {
                schedulerCv_.wait_until(lock, nextWakeupTime, [this](){ 
                    return !isSchedulerRunning_.load(); 
                });
            }
        }
    }
    
    LOGI(SERVICE, "Dynamic Scheduler stopped");
}

void BaseDeviceHandler::StopScheduler()
{
    if (isSchedulerRunning_.load()) {
        LOGI(SERVICE, "stopping poll scheduler...");
        isSchedulerRunning_.store(false);
        
        // 等待调度器线程结束
        if (schedulerThread_.joinable()) {
            schedulerThread_.join();
        }
        
        LOGI(SERVICE, "poll scheduler stopped");
    }
}

int32_t BaseDeviceHandler::InitReportHandler(const std::string& deviceId)
{
    LOGD(SERVICE, "enter, deviceId: %{public}s", deviceId.c_str());
    int32_t ret = ReportManager::GetInstance()->RegisterDevice(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "register device failed, deviceId: %{public}s, ret: %{public}d", deviceId.c_str(), ret);
        return ret;
    }
    return EM_ERR_OK;
}

} // ThingAccessManager
} // OHOS

