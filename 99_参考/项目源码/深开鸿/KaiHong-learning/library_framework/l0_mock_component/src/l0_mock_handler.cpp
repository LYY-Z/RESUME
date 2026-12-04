/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include <iostream>
#include "nlohmann/json.hpp"
#include "l0_mock_handler.h"
#include "property_value.h"
#include "report_manager.h"
#include "thing_accessmanager_logs.h"
#include "thingmodel_service_client.h"
#include "device_accessinfo.h"

namespace OHOS {
namespace ThingAccessManager {

using json = nlohmann::json;
using namespace ThingModelFwk;

IMPLEMENT_PLUGIN_INSTANCE(L0MockHandler);

/**
 * 回调处理方法
 */
void L0PortCallback::OnBytesReceived(const PortManager::PortInfo &portInfo)
{
    if (handler_ != nullptr) {
        handler_->HandlePortCallback(portInfo);
    }
}

/**
 * 处理端口回调数据
 */
void L0MockHandler::HandlePortCallback(const PortManager::PortInfo &portInfo)
{
    myPortInfo_ = portInfo;
    LOGI(SERVICE, "L0MockHandler::HandlePortCallback bundleName = %{public}s", myPortInfo_.bundleName.c_str());
    LOGI(SERVICE, "L0MockHandler::HandlePortCallback data = %{public}s", myPortInfo_.data.c_str());
    LOGI(SERVICE, "L0MockHandler::HandlePortCallback type = %{public}d", myPortInfo_.type);
    LOGI(SERVICE, "L0MockHandler::HandlePortCallback port = %{public}d", myPortInfo_.port);
    LOGI(SERVICE, "L0MockHandler::HandlePortCallback SN = %{public}s", myPortInfo_.SN.c_str());
    
    if (!myPortInfo_.data.empty()) {
        try {
            json jsonObj = json::parse(myPortInfo_.data);
        std::string deviceId = jsonObj["deviceId"];
        std::string data = jsonObj["data"];
        int code = jsonObj["code"];
            LOGI(SERVICE, "L0MockHandler::HandlePortCallback response deviceId = %{public}s", deviceId.c_str());
            LOGI(SERVICE, "L0MockHandler::HandlePortCallback response data = %{public}s", data.c_str());
            LOGI(SERVICE, "L0MockHandler::HandlePortCallback response code = %{public}d", code);
            
            if (code == 0) {
                // 使用基类的 ReportProperty 方法上报属性
                std::vector<PropertyValue> properties;
                PropertyValue statusProperty(L0_REPORT_PROPERTY_STATUS, data, L0_CAPABILITY_STATUS, true);
                properties.push_back(statusProperty);
                
                int32_t ret = ReportProperty(deviceId, properties);
            if (ret != EM_ERR_OK) {
                    LOGE(SERVICE, "L0MockHandler::HandlePortCallback ReportProperty failed, deviceId = %{public}s", deviceId.c_str());
            } else {
                    LOGI(SERVICE, "L0MockHandler::HandlePortCallback ReportProperty success, deviceId = %{public}s, status = %{public}s", 
                    deviceId.c_str(), data.c_str());
            }
            
            // 发送事件
                SendEvent(deviceId, L0_EVENT_RESULT, myPortInfo_.data, L0_CAPABILITY_STATUS);
            }
        } catch (const json::exception& e) {
            LOGE(SERVICE, "L0MockHandler::HandlePortCallback JSON parse error: %{public}s", e.what());
        }
    }
}

/**
 * 插件初始化：注册命令、获取配置、启动轮询
 */
int32_t L0MockHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "L0MockHandler::OnInit enter, deviceId: %{public}s", deviceId.c_str());
    
    // 1. 注册命令映射（根据物模型 Action 定义）
    RegisterCommand(deviceId, L0_CMD_ID_TURN_ON, std::bind(&L0MockHandler::TurnOn, this,
                    std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    RegisterCommand(deviceId, L0_CMD_ID_TURN_OFF, std::bind(&L0MockHandler::TurnOff, this,
                    std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    
    // 2. 初始化 PortManager 客户端
    client_ = PortManager::PortManagerClient::GetInstance();
    if (client_ == nullptr) {
        LOGE(SERVICE, "L0MockHandler::OnInit PortManagerClient failed");
        return EM_ERR_FAILED;
    }

    // 注册回调
    sptr<L0PortCallback> callback = new L0PortCallback(this);
    int32_t ret = client_->RegisterCallback("L0MockHandler", callback);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "L0MockHandler::OnInit RegisterCallback err %{public}d", ret);
        return ret;
    }

    // 3. 获取通道信息
    ret = GetChannelInfo(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "L0MockHandler::OnInit get channel info failed, deviceId: %{public}s", deviceId.c_str());
        return ret;
    }
    
    // 4. 设置轮询任务函数（设备会在Init成功后自动添加到轮询列表）
    SetPollTask(std::bind(&L0MockHandler::ListeningTask, this, std::placeholders::_1));
    
    LOGI(SERVICE, "L0MockHandler::OnInit success");
    return EM_ERR_OK;
}

/**
 * 插件清理：释放资源
 */
int32_t L0MockHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "L0MockHandler::OnRelease, deviceId: %{public}s", deviceId.c_str());
    
    // 清理设备的通道信息
    deviceChannelMap_.erase(deviceId);
    LOGI(SERVICE, "L0MockHandler::OnRelease cleared channel info for deviceId: %{public}s", deviceId.c_str());
    
    return EM_ERR_OK;
}

/**
 * 获取/解析通道信息
 */
int32_t L0MockHandler::GetChannelInfo(const std::string &deviceId)
{
    LOGI(SERVICE, "L0MockHandler::GetChannelInfo enter, deviceId: %{public}s", deviceId.c_str());

    ThingModelFwk::DeviceAccessInfo deviceAccessInfo;
    int32_t ret = AccessInfoManager::GetInstance()->GetAccessInfo(deviceId, deviceAccessInfo);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "L0MockHandler::GetChannelInfo query access info failed");
        return ret;
    }
    
    // 获取 SN 信息
    L0DeviceChannel channel;
    auto snIter = deviceAccessInfo.extensions_.find("adapterSN");
    if (snIter != deviceAccessInfo.extensions_.end()) {
        channel.sn = snIter->second.GetValueString();
    }
    
    if (channel.sn.empty()) {
        LOGE(SERVICE, "L0MockHandler::GetChannelInfo SN is empty");
        return EM_ERR_QUERY_THINGMODEL_FAILED;
    }
    
    std::string protocolTypeStr = deviceAccessInfo.protocolType_;
    
    // 检查是否为 mixed 协议
    if (protocolTypeStr == "mixed") {
        LOGI(SERVICE, "L0MockHandler::GetChannelInfo detected mixed protocol");
        
        // 从 channelExtensions 中获取 subChannels
        auto subChannelsIter = deviceAccessInfo.channelExtensions_.find("subChannels");
        if (subChannelsIter == deviceAccessInfo.channelExtensions_.end()) {
            LOGE(SERVICE, "L0MockHandler::GetChannelInfo mixed protocol but no subChannels found");
            return EM_ERR_QUERY_THINGMODEL_FAILED;
        }
        
        try {
            std::string subChannelsStr = subChannelsIter->second.GetValueString();
            json subChannelsJson = json::parse(subChannelsStr);
            
            if (!subChannelsJson.is_array()) {
                LOGE(SERVICE, "L0MockHandler::GetChannelInfo subChannels is not array");
                return EM_ERR_QUERY_THINGMODEL_FAILED;
            }
            
            // 解析子通道（只取第一个 DI 和第一个 DO）
            for (const auto& subChannel : subChannelsJson) {
                std::string pin = subChannel.value("pin", "");
                std::string channelType = subChannel.value("channelType", "");
                
                // 提取引脚号数字部分
                size_t underscorePos = pin.find('_');
                if (underscorePos == std::string::npos) {
                    LOGW(SERVICE, "L0MockHandler::GetChannelInfo invalid pin format: %{public}s", pin.c_str());
                    continue;
                }
                
                int pinNum = atoi(pin.substr(underscorePos + 1).c_str());
                
                if (channelType == "DI" && channel.diPortNumber < 0) {
                    channel.diPortNumber = pinNum;
                    LOGI(SERVICE, "L0MockHandler::GetChannelInfo DI port: %{public}d", channel.diPortNumber);
                } else if (channelType == "DO" && channel.doPortNumber < 0) {
                    channel.doPortNumber = pinNum + 6;  // DO 需要 +6
                    LOGI(SERVICE, "L0MockHandler::GetChannelInfo DO port: %{public}d", channel.doPortNumber);
                }
                
                // 已经找到 DI 和 DO，可以退出
                if (channel.diPortNumber >= 0 && channel.doPortNumber >= 0) {
                    break;
                }
            }
            
        } catch (const json::exception& e) {
            LOGE(SERVICE, "L0MockHandler::GetChannelInfo parse subChannels failed: %{public}s", e.what());
            return EM_ERR_QUERY_THINGMODEL_FAILED;
        }
    } else {
        // 非 mixed 协议，从 pin 字段获取端口号
        auto channelIter = deviceAccessInfo.channelExtensions_.find("pin");
        if (channelIter != deviceAccessInfo.channelExtensions_.end()) {
            std::string pinStr = channelIter->second.GetValueString();
            int pinNum = atoi(pinStr.c_str());
            
            std::string channelTypeStr = deviceAccessInfo.channelType_;
            if (channelTypeStr == "DI" || channelTypeStr == "di") {
                channel.diPortNumber = pinNum;
            } else if (channelTypeStr == "DO" || channelTypeStr == "do") {
                channel.doPortNumber = pinNum + 6;
            }
        }
    }
    
    // 保存通道信息
    deviceChannelMap_[deviceId] = channel;
    
    LOGI(SERVICE, "L0MockHandler::GetChannelInfo success, sn=%{public}s, diPort=%{public}d, doPort=%{public}d",
         channel.sn.c_str(), channel.diPortNumber, channel.doPortNumber);
    
    return EM_ERR_OK;
}

/**
 * 轮询任务
 */
int32_t L0MockHandler::ListeningTask(const std::string &deviceId)
{
    LOGD(SERVICE, "L0MockHandler::ListeningTask enter, deviceId: %{public}s", deviceId.c_str());
    return PollDIChannel(deviceId);
}

/**
 * 读取 DI 通道状态
 */
int32_t L0MockHandler::PollDIChannel(const std::string &deviceId)
{
    auto iter = deviceChannelMap_.find(deviceId);
    if (iter == deviceChannelMap_.end()) {
        LOGE(SERVICE, "L0MockHandler::PollDIChannel device not found: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    const L0DeviceChannel& channel = iter->second;
    if (channel.diPortNumber < 0) {
        LOGD(SERVICE, "L0MockHandler::PollDIChannel no DI channel for device: %{public}s", deviceId.c_str());
        return EM_ERR_OK;
    }
    
    return GpioReadStatus(deviceId);
}

/**
 * 开灯命令处理
 */
int32_t L0MockHandler::TurnOn(const std::string& deviceId, const std::string& input, std::string& output)
{
    LOGI(SERVICE, "L0MockHandler::TurnOn enter, deviceId: %{public}s", deviceId.c_str());
    return GpioWrite(deviceId, 1, output);
}

/**
 * 关灯命令处理
 */
int32_t L0MockHandler::TurnOff(const std::string& deviceId, const std::string& input, std::string& output)
{
    LOGI(SERVICE, "L0MockHandler::TurnOff enter, deviceId: %{public}s", deviceId.c_str());
    return GpioWrite(deviceId, 0, output);
}

/**
 * GPIO 写操作（开灯/关灯）
 */
int32_t L0MockHandler::GpioWrite(const std::string &deviceId, int value, std::string& output)
{
    auto iter = deviceChannelMap_.find(deviceId);
    if (iter == deviceChannelMap_.end()) {
        LOGE(SERVICE, "L0MockHandler::GpioWrite device not found: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    const L0DeviceChannel& channel = iter->second;
    if (channel.doPortNumber < 0) {
        LOGE(SERVICE, "L0MockHandler::GpioWrite no DO channel for device: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    json data;
    data["command"] = std::to_string(value);
    data["deviceId"] = deviceId;
    data["duration"] = 0;
    data["msgId"] = channel.sn + "_1";
    data["protocolType"] = 0;
    
    PortManager::PortInfo req{"L0MockHandler", channel.sn, 1, channel.doPortNumber, data.dump()};

    int32_t ret = client_->SendPortReq(req);
    LOGI(SERVICE, "L0MockHandler::GpioWrite SendPortReq ret=%{public}d, value=%{public}d, port=%{public}d", 
         ret, value, channel.doPortNumber);

    json outputJson;
    if (ret != EM_ERR_OK) {
        outputJson[L0_REPORT_PROPERTY_ERROR] = "send msg to portmanager failed";
        output = outputJson.dump();
        return EM_ERR_FAILED;
    }
    
    outputJson[L0_REPORT_PROPERTY_STATUS] = (value == 1) ? 1 : 2;
    output = outputJson.dump();
    return EM_ERR_OK;
}

/**
 * GPIO 读取状态
 */
int32_t L0MockHandler::GpioReadStatus(const std::string &deviceId)
{
    auto iter = deviceChannelMap_.find(deviceId);
    if (iter == deviceChannelMap_.end()) {
        LOGE(SERVICE, "L0MockHandler::GpioReadStatus device not found: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    const L0DeviceChannel& channel = iter->second;
    if (channel.diPortNumber < 0) {
        LOGE(SERVICE, "L0MockHandler::GpioReadStatus no DI channel for device: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }

    json data;
    data["command"] = "0";
    data["deviceId"] = deviceId;
    data["duration"] = 0;
    data["msgId"] = channel.sn + "_1";
    data["protocolType"] = 0;
    
    PortManager::PortInfo req{"L0MockHandler", channel.sn, 0, channel.diPortNumber, data.dump()};
    
    int32_t ret = client_->SendPortReq(req);
    LOGI(SERVICE, "L0MockHandler::GpioReadStatus SendPortReq ret=%{public}d, port=%{public}d", 
         ret, channel.diPortNumber);
    
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "L0MockHandler::GpioReadStatus send msg to portmanager failed");
        return EM_ERR_FAILED;
    }
    
    return EM_ERR_OK;
}

} // ThingAccessManager
} // OHOS
