/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef SMART_FARM_HANDLER_H
#define SMART_FARM_HANDLER_H

#include <map>
#include <vector>
#include <string>
#include <mutex>
#include <memory>
#include <thread>
#include <atomic>
#include <condition_variable>
#include "snap7_adapter.h"
#include "plugin_singleton.h"
#include "base_device_handler.h"
#include "access_info_manager.h"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

/**
 * @brief 通用点位配置
 */
struct PointConfig {
    int offset = 0;             // 内存偏移地址
    std::string type = "int16"; // 数据类型: int16, int8, float, bool
    double scale = 1.0;         // 缩放因子
    int bitOffset = 0;          // 位偏移 (仅bool类型有效)
    bool writable = false;      // 是否可写
    bool readable = true;       // 是否可读
    std::string capability = "default"; // 能力标识
};

/**
 * @brief 智慧农业设备通道配置
 */
struct SmartFarmChannel {
    std::string ipAddress;
    int rack = 0;
    int slot = 1;
    int dbNumber = 1;
    
    // 动态点位映射表: 属性名 -> 点位配置
    // key: 物模型中的属性ID (如 "EC", "MANUAL_AUTO")
    std::map<std::string, PointConfig> points;
};

// 默认能力名称
const std::string SMART_FARM_CAPABILITY = "smart_farm";

class SmartFarmHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(SmartFarmHandler)

protected:
    int32_t OnInit(const std::string &deviceId) override;
    int32_t OnRelease(const std::string &deviceId) override;
    
    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override {
        shortTaskThreads = 1;
        longTaskThreads = 10;
        pollingIntervalMs = 30000;
    }

private:
    // 任务与连接
    int32_t PollingTask(const std::string &deviceId);
    int32_t GetChannelInfo(const std::string &deviceId);
    int32_t ConnectToPlc(const std::string &deviceId);
    int32_t EnsureConnectionForKey(const std::string &connKey);
    void StartConnectionMonitor();
    void StopConnectionMonitorIfIdle();
    void ConnectionMonitorLoop();
    int32_t ReportAllProperties(const std::string &deviceId);

    // 通用写命令处理
    int32_t HandleWriteCommand(const std::string& deviceId, const std::string& propName, 
                               const std::string& input, std::string& output);

    // 设置采集周期
    int32_t set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output);

    // 辅助方法
    std::string GetConnectionKey(const SmartFarmChannel& channel);
    
    // 核心读写逻辑 (适配 Snap7Adapter)
    int32_t ReadPoint(std::shared_ptr<Snap7Adapter> adapter, int dbNumber, 
                      const PointConfig& config, std::string& outValue, const std::string& propName = "");
    int32_t WritePoint(std::shared_ptr<Snap7Adapter> adapter, int dbNumber, 
                       const PointConfig& config, const std::string& valueStr);

private:
    std::map<std::string, SmartFarmChannel> deviceChannelMap_;
    std::map<std::string, SmartFarmChannel> connKeyChannelMap_;
    std::map<std::string, bool> connKeyState_;
    std::map<std::string, std::shared_ptr<Snap7Adapter>> plcAdapters_;
    // 针对相同 connKey (ip:rack:slot) 进行串行化，避免成百上千 deviceId 重复拨号
    std::map<std::string, std::shared_ptr<std::mutex>> connKeyMutexes_;
    // 后台连接监控
    std::thread connMonitorThread_;
    std::atomic<bool> monitorRunning_ {false};
    std::atomic<bool> monitorStop_ {false};
    std::condition_variable monitorCv_;
    std::mutex monitorMutex_;
    std::mutex channelMutex_;
};

#ifdef __cplusplus
extern "C" {
#endif
__attribute__((visibility("default"))) IDeviceHandler *GetDeviceHandler();
#ifdef __cplusplus
}
#endif

} // namespace ThingAccessManager
} // namespace OHOS

#endif // SMART_FARM_HANDLER_H

