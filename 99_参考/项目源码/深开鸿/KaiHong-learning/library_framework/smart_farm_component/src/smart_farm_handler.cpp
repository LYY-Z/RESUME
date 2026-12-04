/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "smart_farm_handler.h"
#include "snap7_adapter.h"
#include "property_value.h"
#include "device_accessinfo.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"
#include "nlohmann/json.hpp"
#include <iomanip>
#include <sstream>
#include <cmath>

namespace OHOS {
namespace ThingAccessManager {

using namespace ThingModelFwk;
using json = nlohmann::json;

IMPLEMENT_PLUGIN_INSTANCE(SmartFarmHandler);

int32_t SmartFarmHandler::EnsureConnectionForKey(const std::string &connKey)
{
    SmartFarmChannel channel;
    std::shared_ptr<Snap7Adapter> adapter;
    std::shared_ptr<std::mutex> connMutex;
    {
        std::lock_guard<std::mutex> lock(channelMutex_);
        auto itCh = connKeyChannelMap_.find(connKey);
        if (itCh == connKeyChannelMap_.end()) return EM_ERR_INVALID_PARAM;
        channel = itCh->second;

        auto itAdapter = plcAdapters_.find(connKey);
        if (itAdapter == plcAdapters_.end()) {
            adapter = std::make_shared<Snap7Adapter>();
            plcAdapters_[connKey] = adapter;
        } else {
            adapter = itAdapter->second;
        }
        auto itMutex = connKeyMutexes_.find(connKey);
        if (itMutex == connKeyMutexes_.end()) {
            connKeyMutexes_[connKey] = std::make_shared<std::mutex>();
        }
        connMutex = connKeyMutexes_[connKey];
    }

    if (!connMutex) return EM_ERR_FAILED;
    std::unique_lock<std::mutex> lock(*connMutex);

    if (!adapter) return EM_ERR_FAILED;
    if (adapter->IsConnected()) {
        std::lock_guard<std::mutex> g(channelMutex_);
        connKeyState_[connKey] = true;
        LOGI(SERVICE, "SmartFarmHandler: connKey=%{public}s already connected, state=1", connKey.c_str());
        return EM_ERR_OK;
    }

    LOGI(SERVICE, "SmartFarmHandler: Monitor connecting to %{public}s (Rack=%{public}d, Slot=%{public}d)...",
         channel.ipAddress.c_str(), channel.rack, channel.slot);
    int32_t ret = adapter->Connect(channel.ipAddress, channel.rack, channel.slot);
    {
        std::lock_guard<std::mutex> g(channelMutex_);
        connKeyState_[connKey] = (ret == EM_ERR_OK);
        LOGI(SERVICE, "SmartFarmHandler: connKey=%{public}s set state=%{public}d after connect (ret=%{public}d)",
             connKey.c_str(), connKeyState_[connKey] ? 1 : 0, ret);
    }
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "SmartFarmHandler: Monitor connect failed, key=%{public}s, ret=%{public}d",
             connKey.c_str(), ret);
    }
    return ret;
}

void SmartFarmHandler::StartConnectionMonitor()
{
    bool expected = false;
    if (!monitorRunning_.compare_exchange_strong(expected, true)) return;
    monitorStop_ = false;
    connMonitorThread_ = std::thread([this]() { ConnectionMonitorLoop(); });
}

void SmartFarmHandler::StopConnectionMonitorIfIdle()
{
    if (!monitorRunning_) return;
    {
        std::lock_guard<std::mutex> lock(channelMutex_);
        if (!deviceChannelMap_.empty()) return;
    }
    monitorStop_ = true;
    monitorCv_.notify_all();
    if (connMonitorThread_.joinable()) connMonitorThread_.join();
    monitorRunning_ = false;
}

void SmartFarmHandler::ConnectionMonitorLoop()
{
    using namespace std::chrono_literals;
    while (!monitorStop_) {
        std::vector<std::string> keys;
        {
            std::lock_guard<std::mutex> lock(channelMutex_);
            for (const auto& pair : connKeyChannelMap_) {
                keys.push_back(pair.first);
            }
        }
        for (const auto& key : keys) {
            EnsureConnectionForKey(key);
            if (monitorStop_) break;
        }
        std::unique_lock<std::mutex> lk(monitorMutex_);
        monitorCv_.wait_for(lk, 60s, [this]() { return monitorStop_.load(); });
    }
}

int32_t SmartFarmHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "SmartFarmHandler::OnInit deviceId=%{public}s", deviceId.c_str());
    
    // 注册设置采集周期的方法
    RegisterCommand(deviceId, "set_polling_interval", std::bind(&SmartFarmHandler::set_polling_interval, this, 
        std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

    int32_t ret = GetChannelInfo(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "SmartFarmHandler: GetChannelInfo failed, ret=%{public}d", ret);
        return ret;
    }
    
    // 动态注册写命令
    {
        std::lock_guard<std::mutex> lock(channelMutex_);
        if (deviceChannelMap_.count(deviceId)) {
            const auto& channel = deviceChannelMap_[deviceId];
            for (const auto& pair : channel.points) {
                if (pair.second.writable) {
                    const std::string& propName = pair.first;
                    RegisterCommand(deviceId, propName, std::bind(&SmartFarmHandler::HandleWriteCommand, this, 
                        deviceId, propName, std::placeholders::_2, std::placeholders::_3));
                    LOGI(SERVICE, "Registered command for property: %{public}s", propName.c_str());
                }
            }
        }
    }

    // 启动后台连接监控线程（仅启动一次）
    StartConnectionMonitor();

    SetPollTask(std::bind(&SmartFarmHandler::PollingTask, this, std::placeholders::_1));
    return EM_ERR_OK;
}

int32_t SmartFarmHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "SmartFarmHandler::OnRelease deviceId=%{public}s", deviceId.c_str());
    std::lock_guard<std::mutex> lock(channelMutex_);
    auto itChannel = deviceChannelMap_.find(deviceId);
    if (itChannel != deviceChannelMap_.end()) {
        std::string targetKey = GetConnectionKey(itChannel->second);
        deviceChannelMap_.erase(itChannel);
        
        bool stillUsed = false;
        for (const auto& pair : deviceChannelMap_) {
            if (GetConnectionKey(pair.second) == targetKey) {
                stillUsed = true;
                break;
            }
        }
        
        if (!stillUsed) {
            auto itAdapter = plcAdapters_.find(targetKey);
            if (itAdapter != plcAdapters_.end()) {
                LOGI(SERVICE, "Disconnecting adapter for %{public}s", targetKey.c_str());
                if (itAdapter->second) itAdapter->second->Disconnect();
                plcAdapters_.erase(itAdapter);
            }
        }
    } else {
        deviceChannelMap_.erase(deviceId);
    }

    // 如果没有任何设备了，停止连接监控线程
    if (deviceChannelMap_.empty()) {
        StopConnectionMonitorIfIdle();
    }
    return EM_ERR_OK;
}

int32_t SmartFarmHandler::GetChannelInfo(const std::string &deviceId)
{
    LOGI(SERVICE, "SmartFarmHandler::GetChannelInfo enter");
    DeviceAccessInfo deviceAccessInfo;
    int32_t ret = AccessInfoManager::GetInstance()->GetAccessInfo(deviceId, deviceAccessInfo);
    if (ret != EM_ERR_OK) return ret;

    SmartFarmChannel channel;
    
    auto descIter = deviceAccessInfo.channelExtensions_.find("description");
    if (descIter != deviceAccessInfo.channelExtensions_.end()) {
        try {
            json descJson = json::parse(descIter->second.GetValueString());
            
            if (descJson.contains("extensions")) {
                auto& ext = descJson["extensions"];
                if (ext.contains("ipAddress")) channel.ipAddress = ext["ipAddress"].get<std::string>();
                if (ext.contains("rack")) channel.rack = std::stoi(ext["rack"].get<std::string>());
                if (ext.contains("slot")) channel.slot = std::stoi(ext["slot"].get<std::string>());
            }
            
            if (descJson.contains("channelExtensions")) {
                auto& chExt = descJson["channelExtensions"];
                if (chExt.contains("dbNumber")) channel.dbNumber = std::stoi(chExt["dbNumber"].get<std::string>());
                
                // 尝试获取默认 capability
                std::string defaultCapability = SMART_FARM_CAPABILITY;
                if (chExt.contains("defaultCapability")) {
                    defaultCapability = chExt["defaultCapability"].get<std::string>();
                }

                if (chExt.contains("points") && chExt["points"].is_object()) {
                    for (auto& item : chExt["points"].items()) {
                        std::string key = item.key();
                        auto& val = item.value();
                        
                        if (val.is_object()) {
                            PointConfig config;
                            config.capability = defaultCapability; // 默认值

                            if (val.contains("offset")) {
                                std::string s = val["offset"].get<std::string>();
                                if (s.find("0x") == 0 || s.find("0X") == 0) config.offset = std::stoi(s, nullptr, 16);
                                else config.offset = std::stoi(s);
                            }
                            
                            if (val.contains("type")) config.type = val["type"].get<std::string>();
                            if (val.contains("scale")) config.scale = val["scale"].get<double>();
                            if (val.contains("bit")) config.bitOffset = val["bit"].get<int>();
                            if (val.contains("capability")) config.capability = val["capability"].get<std::string>();
                            
                            if (val.contains("access")) {
                                std::string access = val["access"].get<std::string>();
                                if (access.find("w") != std::string::npos) config.writable = true;
                                if (access.find("r") == std::string::npos) config.readable = false; // 如果不包含r，则设为不可读
                            }
                            
                            channel.points[key] = config;
                            LOGI(SERVICE, "Loaded point: deviceId=%{public}s, point=%{public}s (off=%{public}d, type=%{public}s, r=%{public}d, w=%{public}d, cap=%{public}s)", 
                                 deviceId.c_str(), key.c_str(), config.offset, config.type.c_str(), config.readable, config.writable, config.capability.c_str());
                        }
                    }
                }
            }
        } catch (const json::exception& e) {
            LOGE(SERVICE, "JSON parse failed: %{public}s", e.what());
        }
    }

    if (channel.ipAddress.empty()) {
        auto iter = deviceAccessInfo.extensions_.find("ipAddress");
        if (iter != deviceAccessInfo.extensions_.end()) channel.ipAddress = iter->second.GetValueString();
    }
    if (channel.ipAddress.empty()) return EM_ERR_INVALID_PARAM;

    std::lock_guard<std::mutex> lock(channelMutex_);
    deviceChannelMap_[deviceId] = channel;
    connKeyChannelMap_[GetConnectionKey(channel)] = channel;
    connKeyState_[GetConnectionKey(channel)] = false;
    return EM_ERR_OK;
}

int32_t SmartFarmHandler::ConnectToPlc(const std::string &deviceId)
{
    // 保持兼容：ConnectToPlc 直接走按 key 的统一逻辑
    std::string connKey;
    {
        std::lock_guard<std::mutex> lock(channelMutex_);
        auto it = deviceChannelMap_.find(deviceId);
        if (it == deviceChannelMap_.end()) return EM_ERR_INVALID_PARAM;
        connKey = GetConnectionKey(it->second);
    }
    return EnsureConnectionForKey(connKey);
}

int32_t SmartFarmHandler::PollingTask(const std::string &deviceId)
{
    SmartFarmChannel channel;
    std::string connKey;
    bool connected = false;
    
    {
        std::lock_guard<std::mutex> lock(channelMutex_);
        auto it = deviceChannelMap_.find(deviceId);
        if (it == deviceChannelMap_.end()) return EM_ERR_FAILED;
        channel = it->second;
        connKey = GetConnectionKey(channel);
        auto itState = connKeyState_.find(connKey);
        if (itState != connKeyState_.end()) connected = itState->second;
    }

    // 如果监控线程尚未建立连接，则暂时返回失败，等待下一轮
    if (!connected) return EM_ERR_FAILED;

    // 限流：防止大量设备同时读取导致 PLC 压力过高
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    
    return ReportAllProperties(deviceId);
}

int32_t SmartFarmHandler::ReportAllProperties(const std::string &deviceId)
{
    SmartFarmChannel channel;
    std::shared_ptr<Snap7Adapter> adapter;
    {
        std::lock_guard<std::mutex> lock(channelMutex_);
        channel = deviceChannelMap_[deviceId];
        adapter = plcAdapters_[GetConnectionKey(channel)];
    }
    
    if (!adapter) return EM_ERR_FAILED;

    std::vector<PropertyValue> reportProps;
    
    for (const auto& pair : channel.points) {
        const std::string& propName = pair.first;
        const PointConfig& config = pair.second;
        
        if (!config.readable) continue;

        std::string valStr;
        if (ReadPoint(adapter, channel.dbNumber, config, valStr, propName) == EM_ERR_OK) {
            // 补充点位地址日志，便于定位
            char addrBuf[64];
            if (config.type == "bool") {
                snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X.%d", channel.dbNumber, config.offset, config.bitOffset);
            } else {
                snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X", channel.dbNumber, config.offset);
            }
            LOGD(SERVICE, "ReportAllProperties: deviceId=%{public}s, point=%{public}s (%{public}s) val=%{public}s",
                 deviceId.c_str(), propName.c_str(), addrBuf, valStr.c_str());
            // 使用配置中的 capability 进行上报
            reportProps.emplace_back(propName, valStr, config.capability, true);
        }
    }
    
    if (!reportProps.empty()) {
        LOGI(SERVICE, "ReportAllProperties: deviceId=%{public}s, count=%{public}zu", deviceId.c_str(), reportProps.size());
        for(const auto& p : reportProps) {
            std::string valStr;
            auto valVar = p.GetValue();
            if (std::holds_alternative<std::string>(valVar)) {
                valStr = std::get<std::string>(valVar);
            }
            LOGD(SERVICE, "  -> %{public}s = %{public}s (cap=%{public}s)", p.GetName().c_str(), valStr.c_str(), p.GetAbilityCode().c_str());
        }
        ReportProperty(deviceId, reportProps);
    }
    return EM_ERR_OK;
}

int32_t SmartFarmHandler::ReadPoint(std::shared_ptr<Snap7Adapter> adapter, int dbNumber, 
                                    const PointConfig& config, std::string& outValue, const std::string& propName)
{
    // 用于日志的原始值
    std::string rawStr;
    bool success = false;
    double dVal = 0.0;

    // 统一处理类型 (大小写不敏感)
    std::string type = config.type;
    std::transform(type.begin(), type.end(), type.begin(), ::tolower);

    if (type == "int16" || type == "short") {
        int16_t val = 0;
        if (adapter->ReadInt16(dbNumber, config.offset, val) == EM_ERR_OK) {
            rawStr = std::to_string(val);
            dVal = static_cast<double>(val) * config.scale;
            success = true;
        }
    } else if (type == "uint16" || type == "word") {
        int16_t val = 0; // Snap7Adapter只有ReadInt16，但读取的是2字节
        if (adapter->ReadInt16(dbNumber, config.offset, val) == EM_ERR_OK) {
            uint16_t uVal = static_cast<uint16_t>(val);
            rawStr = std::to_string(uVal);
            dVal = static_cast<double>(uVal) * config.scale;
            success = true;
        }
    } else if (type == "int32" || type == "int" || type == "dword") {
        int32_t val = 0;
        if (adapter->ReadInt32(dbNumber, config.offset, val) == EM_ERR_OK) {
            rawStr = std::to_string(val);
            dVal = static_cast<double>(val) * config.scale;
            success = true;
        }
    } else if (type == "int8" || type == "byte") {
        uint8_t val = 0;
        if (adapter->ReadByte(dbNumber, config.offset, val) == EM_ERR_OK) {
            rawStr = std::to_string(static_cast<int>(val));
            dVal = static_cast<double>(static_cast<int8_t>(val)) * config.scale; // 视为有符号
            success = true;
        }
    } else if (type == "uint8") {
        uint8_t val = 0;
        if (adapter->ReadByte(dbNumber, config.offset, val) == EM_ERR_OK) {
            rawStr = std::to_string(static_cast<int>(val));
            dVal = static_cast<double>(val) * config.scale;
            success = true;
        }
    } else if (type == "float" || type == "real") {
        float val = 0.0f;
        if (adapter->ReadReal(dbNumber, config.offset, val) == EM_ERR_OK) {
            rawStr = std::to_string(val);
            dVal = static_cast<double>(val) * config.scale;
            success = true;
        }
    } else if (type == "bool") {
        bool val = false;
        if (adapter->ReadBool(dbNumber, config.offset, config.bitOffset, val) == EM_ERR_OK) {
            rawStr = val ? "true" : "false";
            outValue = val ? "1" : "0";
            char addrBuf[64];
            snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X.%d", dbNumber, config.offset, config.bitOffset);
            LOGD(SERVICE, "ReadPoint: %{public}s (%{public}s) type=%{public}s raw=%{public}s val=%{public}s", 
                 propName.c_str(), addrBuf, config.type.c_str(), rawStr.c_str(), outValue.c_str());
            return EM_ERR_OK;
        }
        return EM_ERR_FAILED;
    }

    if (success) {
        if (std::abs(config.scale - 1.0) < 1e-6 && type.find("float") == std::string::npos && type.find("real") == std::string::npos) {
            outValue = std::to_string(static_cast<long long>(dVal)); // 整数类型且无缩放，转为整数字符串
        } else {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2) << dVal; // 浮点或有缩放，保留2位小数
            outValue = oss.str();
        }
        
        char addrBuf[64];
        snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X", dbNumber, config.offset);
        
        LOGD(SERVICE, "ReadPoint: %{public}s (%{public}s) type=%{public}s raw=%{public}s val=%{public}s", 
             propName.c_str(), addrBuf, config.type.c_str(), rawStr.c_str(), outValue.c_str());
        return EM_ERR_OK;
    }

    char addrBuf[64];
    snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X", dbNumber, config.offset);
    LOGW(SERVICE, "ReadPoint failed or unknown type: %{public}s (%{public}s type=%{public}s)", 
         propName.c_str(), addrBuf, config.type.c_str());
    return EM_ERR_FAILED;
}

int32_t SmartFarmHandler::HandleWriteCommand(const std::string& deviceId, const std::string& propName, 
                                             const std::string& input, std::string& output)
{
    LOGI(SERVICE, "HandleWriteCommand: deviceId=%{public}s, prop=%{public}s, input=%{public}s", 
         deviceId.c_str(), propName.c_str(), input.c_str());
    json outputJson;
    try {
        json inputJson = json::parse(input);
        std::string valueStr;
        
        json validObj; // 提取包含 value 的有效对象

        if (inputJson.is_array()) {
            if (!inputJson.empty()) {
                // 暂时只处理第一个参数，或者查找名为 "value" 的字段（如果参数名不是 value，可能需要根据 index 0 取）
                // 观察日志 input=[{"name":"state","value":88}]，第一个元素就是我们要的对象
                validObj = inputJson[0];
            }
        } else if (inputJson.is_object()) {
            validObj = inputJson;
        }

        if (validObj.contains("value")) {
            auto& v = validObj["value"];
            if (v.is_string()) valueStr = v.get<std::string>();
            else if (v.is_number()) {
                // 处理浮点数和整数
                if (v.is_number_float()) valueStr = std::to_string(v.get<double>());
                else valueStr = std::to_string(v.get<int64_t>());
            }
            else if (v.is_boolean()) valueStr = v.get<bool>() ? "1" : "0";
        } else {
            // 如果没找到 value 字段，尝试直接把整个对象当做值（针对简单类型），或者默认处理
             LOGW(SERVICE, "No 'value' field found in input, using default '1'. Input: %{public}s", input.c_str());
             valueStr = "1";
        }
        
        LOGI(SERVICE, "Writing value: %{public}s", valueStr.c_str());

        SmartFarmChannel channel;
        std::shared_ptr<Snap7Adapter> adapter;
        {
            std::lock_guard<std::mutex> lock(channelMutex_);
            channel = deviceChannelMap_[deviceId];
            adapter = plcAdapters_[GetConnectionKey(channel)];
        }
        
        if (!adapter) throw std::runtime_error("Adapter not found");
        
        auto itPoint = channel.points.find(propName);
        if (itPoint == channel.points.end()) throw std::runtime_error("Point config not found");
        
        if (!itPoint->second.writable) throw std::runtime_error("Point is not writable");
        
        if (WritePoint(adapter, channel.dbNumber, itPoint->second, valueStr) != EM_ERR_OK) {
            throw std::runtime_error("PLC Write failed");
        }
        {
            const auto& cfg = itPoint->second;
            char addrBuf[64];
            // 对齐读日志风格，打印 DB 与偏移（以及 bool bit）
            if (cfg.type == "bool") {
                snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X.%d", channel.dbNumber, cfg.offset, cfg.bitOffset);
            } else {
                snprintf(addrBuf, sizeof(addrBuf), "DB%d.0x%X", channel.dbNumber, cfg.offset);
            }
            LOGI(SERVICE, "WritePoint: deviceId=%{public}s, point=%{public}s (%{public}s) type=%{public}s val=%{public}s",
                 deviceId.c_str(), propName.c_str(), addrBuf, cfg.type.c_str(), valueStr.c_str());
        }
        
        LOGI(SERVICE, "Write success, verify reading...");
        std::string confirmVal;
        if (ReadPoint(adapter, channel.dbNumber, itPoint->second, confirmVal, propName) == EM_ERR_OK) {
             std::vector<PropertyValue> props;
             // 使用配置中的 capability 进行回显上报
             props.emplace_back(propName, confirmVal, itPoint->second.capability, true);
             ReportProperty(deviceId, props);
        }

        outputJson = {{"result", "success"}, {"message", "Write success"}};
        output = outputJson.dump();
        return EM_ERR_OK;
    } catch (const std::exception& e) {
        LOGE(SERVICE, "Write failed: %{public}s", e.what());
        outputJson = {{"result", "failed"}, {"message", e.what()}};
        output = outputJson.dump();
        return EM_ERR_FAILED;
    }
}

int32_t SmartFarmHandler::set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output)
{
    LOGI(SERVICE, "SmartFarmHandler::set_polling_interval deviceId=%{public}s, input=%{public}s", deviceId.c_str(), input.c_str());
    json outputJson;
    try {
        json inputJson = json::parse(input);
        int32_t intervalSec = 0;
        
        // Case 1: {"pollingInterval": 10}
        if (inputJson.is_object() && inputJson.contains("pollingInterval")) {
            auto& v = inputJson["pollingInterval"];
            if (v.is_number()) {
                intervalSec = v.get<int32_t>();
            } else if (v.is_string()) {
                intervalSec = std::stoi(v.get<std::string>());
            }
        } 
        // Case 2: [{"pollingInterval": 10}]
        else if (inputJson.is_array() && !inputJson.empty() && inputJson[0].contains("pollingInterval")) {
             auto& item = inputJson[0];
             auto& v = item["pollingInterval"];
             if (v.is_number()) {
                 intervalSec = v.get<int32_t>();
             } else if (v.is_string()) {
                 intervalSec = std::stoi(v.get<std::string>());
             }
        }
        // Case 3: [{"name": "pollingInterval", "value": 10}] (Standard ThingModel inputs)
        else if (inputJson.is_array()) {
            for (const auto& item : inputJson) {
                if (item.is_object() && item.contains("name") && item["name"] == "pollingInterval" && item.contains("value")) {
                    auto& v = item["value"];
                    if (v.is_number()) {
                        intervalSec = v.get<int32_t>();
                    } else if (v.is_string()) {
                        intervalSec = std::stoi(v.get<std::string>());
                    }
                    break;
                }
            }
        }

        if (intervalSec <= 0) {
            LOGE(SERVICE, "Invalid pollingInterval value: %{public}d. Input: %{public}s", intervalSec, input.c_str());
            throw std::runtime_error("Invalid pollingInterval or format error");
        }
        
        // 更新设备特定的采集周期
        BaseDeviceHandler::SetPollingInterval(deviceId, intervalSec);
        
        LOGI(SERVICE, "Set polling interval for device %{public}s to %{public}d seconds", 
             deviceId.c_str(), intervalSec);

        outputJson = {{"result", "success"}, {"message", "Set polling interval success"}};
        output = outputJson.dump();
        return EM_ERR_OK;
    } catch (const std::exception& e) {
        LOGE(SERVICE, "Set polling interval failed: %{public}s", e.what());
        outputJson = {{"result", "failed"}, {"message", e.what()}};
        output = outputJson.dump();
        return EM_ERR_FAILED;
    }
}

int32_t SmartFarmHandler::WritePoint(std::shared_ptr<Snap7Adapter> adapter, int dbNumber, 
                                     const PointConfig& config, const std::string& valueStr)
{
    std::string type = config.type;
    std::transform(type.begin(), type.end(), type.begin(), ::tolower);

    if (type == "int16" || type == "short") {
        double dVal = std::stod(valueStr);
        int16_t val = static_cast<int16_t>(dVal / config.scale);
        return adapter->WriteInt16(dbNumber, config.offset, val);
    } else if (type == "uint16" || type == "word") {
        double dVal = std::stod(valueStr);
        int16_t val = static_cast<int16_t>(static_cast<uint16_t>(dVal / config.scale)); // WriteInt16接受int16，bit pattern一致
        return adapter->WriteInt16(dbNumber, config.offset, val);
    } else if (type == "int32" || type == "int" || type == "dword") {
        double dVal = std::stod(valueStr);
        int32_t val = static_cast<int32_t>(dVal / config.scale);
        return adapter->WriteInt32(dbNumber, config.offset, val);
    } else if (type == "int8" || type == "byte" || type == "uint8") {
        int val = std::stoi(valueStr);
        return adapter->WriteByte(dbNumber, config.offset, static_cast<uint8_t>(val));
    } else if (type == "float" || type == "real") {
        float val = std::stof(valueStr) / config.scale;
        return adapter->WriteReal(dbNumber, config.offset, val);
    } else if (type == "bool") {
        bool val = (valueStr == "1" || valueStr == "true");
        return adapter->WriteBool(dbNumber, config.offset, config.bitOffset, val);
    }
    return EM_ERR_FAILED;
}

std::string SmartFarmHandler::GetConnectionKey(const SmartFarmChannel& channel) {
    return channel.ipAddress + ":" + std::to_string(channel.rack) + ":" + std::to_string(channel.slot);
}

} // namespace ThingAccessManager
} // namespace OHOS
