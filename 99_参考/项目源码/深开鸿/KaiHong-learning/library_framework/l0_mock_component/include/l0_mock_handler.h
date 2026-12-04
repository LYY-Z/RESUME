/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef L0_MOCK_HANDLER_H
#define L0_MOCK_HANDLER_H

#include <map>
#include <thread>
#include <vector>
#include <unistd.h>
#include <condition_variable>
#include "plugin_singleton.h"
#include "base_device_handler.h"
#include "access_info_manager.h"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_constant.h"
#include "port_info.h"
#include "port_manager_client.h"
#include "port_manager_callback.h"
#include "iremote_object.h"

namespace OHOS {
namespace ThingAccessManager {

// 设备通道信息（每个设备只有一个 DI 和一个 DO）
struct L0DeviceChannel {
    int diPortNumber = -1;    // DI 端口号（-1 表示无效）
    int doPortNumber = -1;    // DO 端口号（-1 表示无效）
    std::string sn;           // 设备 SN
};

// 对外接口命令，根据物模型定义
const std::string L0_CMD_ID_TURN_ON         = "INTERFACE_TURN_ON";      // 开灯
const std::string L0_CMD_ID_TURN_OFF        = "INTERFACE_TURN_OFF";     // 关灯

// 上报属性名称，根据物模型进行修改
const std::string L0_REPORT_PROPERTY_STATUS = "status";                 // 运行状态
const std::string L0_REPORT_PROPERTY_ERROR  = "error";                  // 错误信息

// 上报事件名称，根据物模型进行修改
const std::string L0_EVENT_RESULT           = "INTERFACE_RESULT";       // 操作结果事件

// 能力名称，根据物模型进行修改
const std::string L0_CAPABILITY_DEFAULT     = "default";
const std::string L0_CAPABILITY_STATUS      = "l0_status";

// 前置声明
class L0MockHandler;

class L0PortCallback : public PortManager::PortManagerCallback {
public:
    L0PortCallback(L0MockHandler* handler) : handler_(handler) {}
    void OnBytesReceived(const PortManager::PortInfo& portInfo) override;
private:
    L0MockHandler* handler_;
};

class L0MockHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(L0MockHandler)
protected:
    // 实现 BaseDeviceHandler 的钩子方法
    int32_t OnInit(const std::string &deviceId) override;     // 初始化：注册命令、启动轮询
    int32_t OnRelease(const std::string &deviceId) override;  // 清理：释放资源
    
    // 【可选】自定义插件配置
    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override {
        shortTaskThreads = 1;      // 1个短任务线程
        longTaskThreads = 100;       // 100个长任务线程
        pollingIntervalMs = 20000; // 20秒采集一次
    }
    
private:
    // 命令处理方法（根据物模型 Action 定义）
    int32_t TurnOn(const std::string& deviceId, const std::string& input, std::string& output);
    int32_t TurnOff(const std::string& deviceId, const std::string& input, std::string& output);
    
    // 轮询任务（基类会在线程池中串行执行，无需担心并发）
    int32_t ListeningTask(const std::string &deviceId);
    
    // 读取 DI 通道状态
    int32_t PollDIChannel(const std::string &deviceId);
    
    // 获取/解析通道信息
    int32_t GetChannelInfo(const std::string &deviceId);
    
    // GPIO 操作方法
    int32_t GpioWrite(const std::string &deviceId, int value, std::string& output);
    int32_t GpioReadStatus(const std::string &deviceId);

public:
    // 供回调使用的公开方法
    void HandlePortCallback(const PortManager::PortInfo& portInfo);

private:
    // PortManager 客户端
    std::shared_ptr<PortManager::PortManagerClient> client_;
    
    // 存储每个设备的通道信息（每个设备一个 DI 和一个 DO）
    std::map<std::string, L0DeviceChannel> deviceChannelMap_;
    
    // 端口信息（用于回调）
    PortManager::PortInfo myPortInfo_;
};

#ifdef __cplusplus
extern "C" {
#endif
__attribute__((visibility("default"))) IDeviceHandler *GetDeviceHandler();
#ifdef __cplusplus
}
#endif

} // ThingAccessManager
} // OHOS

#endif // L0_MOCK_HANDLER_H
