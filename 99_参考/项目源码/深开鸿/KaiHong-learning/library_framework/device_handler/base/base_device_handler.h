/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef BASE_DEVICE_HANDLER_H
#define BASE_DEVICE_HANDLER_H

#include <map>
#include <thread>
#include <memory>
#include <functional>
#include <condition_variable>
#include <atomic>
#include <string>
#include <vector>
#include <chrono>
#include "idevice_handler.h"
#include "thing_accessmanager_errors.h"  // 使用系统统一错误码

namespace OHOS {
namespace ThingAccessManager {

// 前向声明
class PropertyValue;
class ThreadPoolManager;

/**
 * @brief 设备处理器基类
 * @description 封装所有插件的共性逻辑,减少代码重复
 * 
 * 核心职责:
 * 1. 设备生命周期管理(Init/Release)
 * 2. 线程管理(统一使用线程池)
 * 3. 通道信息管理(UART/TCP/MQTT等)
 * 4. 属性上报管理
 * 5. 设备在线/离线状态管理
 * 
 * 使用示例:
 * @code
 * class MyDeviceHandler : public BaseDeviceHandler {
 * protected:
 *     int32_t OnInitCommandMap() override {
 *         cmdMap_["myCommand"] = MY_COMMAND;
 *         return EM_ERR_OK;
 *     }
 * };
 * @endcode
 */
class BaseDeviceHandler : public IDeviceHandler {
public:
    BaseDeviceHandler();  // 在 cpp 中实现，因为使用了 unique_ptr<前向声明类型>
    virtual ~BaseDeviceHandler();  // 在 cpp 中实现，因为使用了 unique_ptr<前向声明类型>

    // ========== IDeviceHandler接口实现 ==========
    /**
     * @brief 初始化设备处理器
     * @details 模板方法模式,定义初始化流程,子类只需实现钩子方法
     * @param deviceId 设备ID
     * @param mx 外部互斥锁（已废弃，保留兼容性）
     * @return int32_t 0成功,其他失败
     */
    int32_t Init(const std::string &deviceId, std::mutex &mx) override final {
        return Init(deviceId);  // 委托给新的 Init
    }
    
    /**
     * @brief 初始化设备处理器（推荐使用）
     * @param deviceId 设备ID
     * @return int32_t 0成功,其他失败
     */
    int32_t Init(const std::string &deviceId);
    
    /**
     * @brief 释放设备处理器
     * @param deviceId 设备ID
     * @return int32_t 0成功,其他失败
     */
    int32_t Release(const std::string &deviceId) override final;
    
    /**
     * @brief 执行命令(框架统一实现，不可覆盖)
     * @details 提供统一的命令执行流程:
     *          1. 参数验证
     *          2. 线程安全保护
     *          3. 日志记录
     *          4. 调用子类的 OnExecCommand 处理具体业务
     *          5. 统一错误处理
     * @param deviceId 设备ID
     * @param cmd 命令名称
     * @param input 输入参数(JSON字符串)
     * @param output 输出结果(JSON字符串)
     * @return int32_t 0成功,其他失败
     */
    int32_t ExecCommand(const std::string &deviceId, const std::string& cmd, 
                       const std::string& input, std::string& output) override final;
    
    /**
     * @brief 属性变化通知(子类可选择性重写)
     * @details 基类提供默认实现，子类可以根据业务需要选择性地重写此方法来处理属性变化
     * @param deviceId 设备ID
     * @param oldProperties 旧属性(JSON字符串)
     * @param newProperties 新属性(JSON字符串)
     * @return int32_t 0成功,其他失败
     */
    int32_t OnPropertiesChanged(const std::string &deviceId, const std::string &oldProperties, 
                               const std::string &newProperties) override { return EM_ERR_OK; }

protected:
    // ========== 类型定义 ==========
    /**
     * @brief 命令处理函数类型定义
     * @details 签名为: int32_t(deviceId, input, output)
     */
    using CommandHandler = std::function<int32_t(const std::string&, const std::string&, std::string&)>;
    
    // ========== 生命周期钩子方法 ==========
    /**
     * @brief 插件初始化(由子类实现)
     * @details 子类在此方法中完成所有初始化工作：
     *          1. 注册命令映射（调用 RegisterCommand）
     *          2. 获取通道信息、初始化硬件资源
     *          3. 注册协议代理（如 MQTT、Modbus 等）
     *          4. 调用 SetPollTask 或 SetPollTaskForAlldevices 设置轮询任务
     * @param deviceId 设备ID
     * @return int32_t 0成功,其他失败
     * 
     * @example
     * int32_t OnInit(const std::string &deviceId) override {
     *     // 1. 注册命令
     *     RegisterCommand("Control", std::bind(&MockHandler::Control, this,
     *         std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
     *     
     *     // 2. 获取通道信息
     *     portStr_ = "96";
     *     channelType_ = "GPIO";
     *     
     *     // 3. 设置轮询任务（只需调用一次，设备会自动添加到轮询列表）
     *     SetPollTask(std::bind(&MockHandler::PollingTask, this, std::placeholders::_1));
     *     return EM_ERR_OK;
     * }
     */
    virtual int32_t OnInit(const std::string &deviceId) = 0;
    
    /**
     * @brief 注册命令处理函数（指定设备ID）
     * @details 针对特定设备注册命令，优先级高于通用命令
     * @param deviceId 设备ID
     * @param cmd 命令字符串
     * @param handler 处理函数
     */
    void RegisterCommand(const std::string& deviceId, const std::string& cmd, CommandHandler handler);

    /**
     * @brief 注册命令处理函数（通用）
     * @param cmd 命令字符串
     * @param handler 处理函数，签名为: int32_t(deviceId, input, output)
     */
    void RegisterCommand(const std::string& cmd, CommandHandler handler);
    
    /**
     * @brief 插件清理(由子类实现)
     * @details 在Release流程中调用，用于清理自定义资源，例如：
     *          1. 释放硬件资源
     *          2. 清理缓存数据
     *          3. 注销协议代理（如 MQTT、Modbus 等）
     *          注意：无需手动停止轮询，基类会自动停止调度器
     * @param deviceId 设备ID
     * @return int32_t 0成功,其他失败
     * 
     * @example
     * int32_t OnRelease(const std::string &deviceId) override {
     *     LOGI(SERVICE, "MockHandler release, deviceId: %s", deviceId.c_str());
     *     // 清理资源...
     *     return EM_ERR_OK;
     * }
     */
    virtual int32_t OnRelease(const std::string &deviceId) { return EM_ERR_OK; }
    
    /**
     * @brief 获取插件配置(由子类可选重写)
     * @details 子类可以根据自身业务需求重写此方法，自定义线程数量和采集周期
     * @param shortTaskThreads 短期任务线程数（输出参数）
     * @param longTaskThreads 长期任务线程数（输出参数）
     * @param pollingIntervalMs 采集周期，单位毫秒（输出参数）
     * 
     * @example
     * // 示例1: 轻量级插件（少量设备）
     * void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
     *                     int32_t& pollingIntervalMs) override {
     *     shortTaskThreads = 1;     // 1个短任务线程
     *     longTaskThreads = 1;      // 1个长任务线程
     *     pollingIntervalMs = 5000; // 5秒采集一次
     * }
     * 
     * // 示例2: 重量级插件（大量设备、高并发）
     * void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
     *                     int32_t& pollingIntervalMs) override {
     *     shortTaskThreads = 4;     // 4个短任务线程
     *     longTaskThreads = 4;      // 4个长任务线程
     *     pollingIntervalMs = 3000; // 3秒采集一次
     * }
     * 
     * // 示例3: 只修改采集周期，线程使用默认值
     * void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
     *                     int32_t& pollingIntervalMs) override {
     *     // shortTaskThreads 和 longTaskThreads 保持默认值
     *     pollingIntervalMs = 30000; // 30秒采集一次
     * }
     */
    virtual void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                                int32_t& pollingIntervalMs) {
        shortTaskThreads = 2;      // 默认2个短任务线程
        longTaskThreads = 2;       // 默认2个长任务线程
        pollingIntervalMs = 10000; // 默认10秒采集周期
    }

protected:
    // ========== 子类常用工具方法 ==========
    /**
     * @brief 上报属性
     * @param deviceId 设备ID
     * @param properties 属性列表
     * @return int32_t 0成功,其他失败
     */
    int32_t ReportProperty(const std::string& deviceId, const std::vector<PropertyValue>& properties);
    
    /**
     * @brief 上报事件
     * @param deviceId 设备ID
     * @param eventId 事件ID
     * @param eventData 事件数据(JSON字符串)
     * @param capability 能力名称
     * @return bool true成功, false失败
     */
    bool SendEvent(const std::string &deviceId, const std::string &eventId, 
                  const std::string &eventData, const std::string &capability = "default");
    
    /**
     * @brief 设置设备在线（子类可主动调用）
     * @param deviceId 设备ID
     */
    void SetDeviceOnline(const std::string &deviceId);
    
    /**
     * @brief 设置设备离线（子类可主动调用）
     * @param deviceId 设备ID
     */
    void SetDeviceOffline(const std::string &deviceId);
    
    /**
     * @brief 设置轮询任务函数（子类在 OnInit 中调用一次）
     * @details 设置所有设备共用的轮询任务函数，带设备ID参数
     *          注意：只需设置一次轮询函数，设备ID会在Init成功后自动添加到轮询列表
     * @param pollingFunc 轮询任务函数，参数为deviceId，返回0表示成功，其他表示失败
     * 
     * @example
     * int32_t OnInit(const std::string &deviceId) override {
     *     // 设置轮询任务函数（只需调用一次，设备会自动添加到轮询列表）
     *     SetPollTask(std::bind(&YourHandler::PollingTask, this, std::placeholders::_1));
     *     return EM_ERR_OK;
     * }
     */
    void SetPollTask(std::function<int32_t(const std::string&)> pollingFunc);
    
    /**
     * @brief 设置轮询任务函数（所有设备统一逻辑版本）
     * @details 设置所有设备共用的轮询任务函数，不带参数，适用于所有设备执行相同逻辑的场景
     * @param pollingFunc 轮询任务函数，无参数，返回0表示成功，其他表示失败
     * 
     * @example
     * int32_t OnInit(const std::string &deviceId) override {
     *     // 设置轮询任务函数（只需调用一次，设备会自动添加到轮询列表）
     *     SetPollTaskForAlldevices(std::bind(&YourHandler::PollingTask, this));
     *     return EM_ERR_OK;
     * }
     */
    void SetPollTaskForAlldevices(std::function<int32_t()> pollingFunc);

    /**
     * @brief 动态设置轮询周期 (全局)
     * @details 允许子类在运行时动态修改轮询周期，修改将在下一次轮询等待时生效
     * @param intervalSec 轮询周期(秒)
     */
    void SetPollingInterval(int32_t intervalSec);

    /**
     * @brief 动态设置特定设备的轮询周期
     * @details 允许为不同设备设置不同的采集周期
     * @param deviceId 设备ID
     * @param intervalSec 轮询周期(秒)
     */
    void SetPollingInterval(const std::string& deviceId, int32_t intervalSec);

    // ========== 共享成员变量 ==========
    // 命令映射表: 命令字符串 -> 处理函数（只在初始化时写入，运行时只读，无需加锁）
    std::map<std::string, CommandHandler> commandHandlerMap_;
    
    // 设备特定命令映射表: deviceId -> (命令字符串 -> 处理函数)
    // 优先级高于 commandHandlerMap_
    std::map<std::string, std::map<std::string, CommandHandler>> deviceCommandHandlerMap_;
    std::mutex deviceCmdMutex_; // 保护 deviceCommandHandlerMap_
    
    // 插件独立的线程池（每个插件可自定义线程数量）
    std::unique_ptr<ThreadPoolManager> threadPool_;
    
    // 默认采集周期（在 GetPluginConfig 中配置，单位：毫秒）
    std::atomic<int32_t> defaultPollingInterval_{10000};
    
    // 轮询任务相关
    std::function<int32_t(const std::string&)> pollTask_;  // 轮询任务函数
    // deviceList_ 仅用于管理设备列表，不直接用于调度
    std::vector<std::string> deviceList_;  
    std::mutex deviceListMutex_;  
    
    // 动态调度器相关
    struct DeviceSchedule {
        int32_t intervalMs;
        std::chrono::steady_clock::time_point nextRunTime;
    };
    std::map<std::string, DeviceSchedule> deviceSchedules_; // 调度表: deviceId -> Schedule
    std::mutex scheduleMutex_; // 保护 deviceSchedules_
    std::condition_variable schedulerCv_; // 调度器唤醒CV

    bool isGlobalPollTask_ = false;  // 是否是全局轮询任务（不带deviceId参数）
    
    // 主调度器控制
    std::atomic<bool> isSchedulerRunning_{false};  // 调度器运行状态
    std::thread schedulerThread_;  // 调度器线程

    // 设备在线状态映射表: deviceId -> isOnline
    std::map<std::string, bool> deviceOnlineMap_;
    std::mutex deviceOnlineMutex_; // 保护 deviceOnlineMap_

private:
    // ========== 内部方法（子类无需关心） ==========
    /**
     * @brief 初始化上报处理器
     * @param deviceId 设备ID
     * @return int32_t 0成功,其他失败
     */
    int32_t InitReportHandler(const std::string& deviceId);
    
    /**
     * @brief 执行轮询任务调度器（主调度器）
     * @details 定时循环，将所有设备的轮询任务提交到线程池执行
     */
    void ExecutePollTask();
    
    /**
     * @brief 停止轮询调度器
     */
    void StopScheduler();
};

} // ThingAccessManager
} // OHOS

#endif // BASE_DEVICE_HANDLER_H

