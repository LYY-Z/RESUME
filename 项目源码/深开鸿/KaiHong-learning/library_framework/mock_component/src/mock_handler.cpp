#include <iostream>
#include "mock_handler.h"
#include "property_value.h"
#include "report_manager.h"
#include "nlohmann/json.hpp"
#include "device_accessinfo.h"
#include "access_info_manager.h"
#include "thing_accessmanager_logs.h"

namespace OHOS {
namespace ThingAccessManager {

using json = nlohmann::json;
using namespace ThingModelFwk;

IMPLEMENT_PLUGIN_INSTANCE(MockHandler);

/**
 * 插件初始化：注册命令、获取配置、启动轮询
 */
int32_t MockHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "MockHandler::OnInit enter, deviceId: %{public}s", deviceId.c_str());
    
    // 1. 注册命令映射（根据物模型 Action 定义）
    RegisterCommand(deviceId, CMD_ID_CONTROL, std::bind(&MockHandler::Control, this,
                    std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    
    // 2. 获取通道信息
    std::string portStr;
    ChannelType channelType = ChannelType::UNKNOW_CHANNEL;
    ProtocolType protocolType = ProtocolType::UNKNOW_PROTOCOL;
    int32_t ret = GetChannelInfo(deviceId, portStr, channelType, protocolType);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "get channel info failed, deviceId: %{public}s", deviceId.c_str());
    }
    
    // 保存通道信息到成员变量
    portStr_ = portStr;
    
    // 根据 ChannelType 枚举值转换为字符串
    if (channelType == ChannelType::GPIO) {
        channelType_ = "GPIO";
    } else if (channelType == ChannelType::UART) {
        channelType_ = "UART";
    } else if (channelType == ChannelType::ETHERNET) {
        channelType_ = "ETHERNET";
    } else if (channelType == ChannelType::ADC) {
        channelType_ = "ADC";
    } else {
        channelType_ = "UNKNOWN";
    }
    
    LOGI(SERVICE, "Channel info: port=%{public}s, type=%{public}s, protocol=%{public}d", 
         portStr_.c_str(), channelType_.c_str(), static_cast<int>(protocolType));
    
    // 3. 设置轮询任务函数（设备会在Init成功后自动添加到轮询列表）
    SetPollTask(std::bind(&MockHandler::ListeningTask, this, std::placeholders::_1));
    
    LOGI(SERVICE, "MockHandler::OnInit success");
    return EM_ERR_OK;
}

/**
 * 插件清理：释放资源
 */
int32_t MockHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "MockHandler::OnRelease, deviceId: %{public}s", deviceId.c_str());
    // 这里可以添加插件特定的清理逻辑
    // 例如：关闭硬件端口、释放缓存等
    // 注意：基类会自动停止调度器，无需手动停止轮询
    return EM_ERR_OK;
}

/**
 * 获取通道信息（直接使用地锁插件实现）
 */
int32_t MockHandler::GetChannelInfo(const std::string &deviceId, std::string& portStr, ChannelType& channelType, 
        ProtocolType& protocolType)
{
    LOGD(SERVICE, "enter, deviceId: %{public}s", deviceId.c_str());
    ThingModelFwk::DeviceAccessInfo deviceAccessInfo;
    int32_t ret = AccessInfoManager::GetInstance()->GetAccessInfo(deviceId, deviceAccessInfo);

    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "get access info failed, deviceId: %{public}s, ret: %{public}d", deviceId.c_str(), ret);
        return ret;
    }

    std::string subAddrStr{""};
    std::string serialPortStr{""};

    auto channelIter = deviceAccessInfo.channelExtensions_.find("serialPort");
    if (channelIter != deviceAccessInfo.channelExtensions_.end()) {
        serialPortStr = std::get<std::string>(channelIter->second.GetValue());
    }

    auto subIter = deviceAccessInfo.extensions_.find("subAddr");
    if (subIter != deviceAccessInfo.extensions_.end()) {
        subAddrStr = std::get<std::string>(subIter->second.GetValue());
    }

    if (serialPortStr == "" || subAddrStr == "") {
        LOGE(SERVICE, "invalid channel data. serialPortStr: %{public}s, subAddrStr: %{public}s",
                serialPortStr.c_str(), subAddrStr.c_str());
        return EM_ERR_QUERY_THINGMODEL_FAILED;
    }
    
    // 组合端口信息：串口号_子站地址
    portStr = serialPortStr + "_" + subAddrStr;

    LOGE(SERVICE, "subAddrStr: %{public}s, port: %{public}s, combined portStr: %{public}s", 
         subAddrStr.c_str(), serialPortStr.c_str(), portStr.c_str());
    return EM_ERR_OK;
}

/**
 * 轮询任务（基类会自动处理循环、定时等待、设备状态）
 * 此方法在线程池中串行执行，无需担心并发问题
 */
int32_t MockHandler::ListeningTask(const std::string &deviceId)
{
    LOGD(SERVICE, "ListeningTask enter, deviceId: %{public}s", deviceId.c_str());
    
    // 1. 模拟数据采集（实际插件这里是读取硬件数据）
    // 使用 atomic，无需锁
    int32_t newValue = currentValue_.fetch_add(1);
    if (newValue > 100) {
        currentValue_.store(0);
        newValue = 0;
    }
    
    LOGD(SERVICE, "collected value: %d", newValue);
    
    // 2. 上报状态变更事件（只在状态改变时上报）
    ReportStatusChangeEvent(deviceId);
    
    // 3. 上报属性
    int32_t ret = ReportPropertyImpl(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "report property failed, ret: %d", ret);
        return ret;  // 返回错误，基类会自动设置设备离线
    }
    
    return EM_ERR_OK;  // 返回成功，基类会自动设置设备在线
}



/**
 * 执行控制方法，根据物模型 Action 实现
 * 物模型定义: Control (模拟控制)
 * @param input  输入参数: {"value": int_value}
 * @param output 返回执行结果: {"result": "success", "status": current_value}
 * 
 * 注意：使用 atomic 操作，无需锁（Control 在高优先级线程，ListeningTask 在低优先级线程）
 */
int32_t MockHandler::Control(const std::string& deviceId, const std::string& input, 
        std::string& output)
{
    LOGI(SERVICE, "Control enter, deviceId: %{public}s, input: %{public}s", 
         deviceId.c_str(), input.c_str());
    
    // 打印当前通道信息
    LOGI(SERVICE, "Current channel info - port: %{public}s, type: %{public}s", 
         portStr_.c_str(), channelType_.c_str());
    
    try {
        // 解析输入参数（根据物模型，参数名为 "value"）
        json inputJson = json::parse(input);
        
        int32_t controlValue = 0;
        bool valueFound = false;
        
        // 判断输入格式：数组格式 [{"name":"value","value":5}] 或对象格式 {"value":5}
        if (inputJson.is_array()) {
            // 数组格式：遍历查找 name="value" 的项
            for (const auto& item : inputJson) {
                if (item.contains("name") && item["name"] == "value" && item.contains("value")) {
                    controlValue = item["value"].get<int32_t>();
                    valueFound = true;
                    break;
                }
            }
        } else if (inputJson.is_object() && inputJson.contains("value")) {
            // 对象格式：直接获取 value 字段
            controlValue = inputJson["value"].get<int32_t>();
            valueFound = true;
        }
        
        if (!valueFound) {
            LOGE(SERVICE, "input parameter 'value' not found");
            return EM_ERR_INVALID_PARAM;
        }
        
        LOGI(SERVICE, "Control value: %{public}d", controlValue);
        
        // ✅ 使用 atomic 更新属性（无需锁）
        lastValue_.store(currentValue_.load());
        currentValue_.store(controlValue);
        
        // 构造返回结果
        json outputJson;
        outputJson["result"] = "success";
        outputJson["status"] = controlValue;
        outputJson["port"] = portStr_;         // 包含通道信息
        outputJson["channelType"] = channelType_;  // 包含通道类型
        output = outputJson.dump();
        
        LOGI(SERVICE, "Control success, new status: %{public}d", controlValue);
        return EM_ERR_OK;
        
    } catch (const json::exception& e) {
        LOGE(SERVICE, "JSON parse error: %{public}s", e.what());
        return EM_ERR_INVALID_PARAM;
    } catch (...) {
        LOGE(SERVICE, "Unknown error in Control");
        return EM_ERR_FAILED;
    }
}

/**
 * 上报状态变更事件，根据物模型实现
 * 当 status 值发生变化时上报 MOCK_STATUS_CHANGE_EVENT
 */
int32_t MockHandler::ReportStatusChangeEvent(const std::string& deviceId)
{
    // ✅ 使用 atomic 读取值，无需锁
    int32_t current = currentValue_.load();
    int32_t last = lastValue_.load();
    
    // 判断状态是否发生变更
    if (current != last) {
        // 构造事件数据（根据物模型，包含 status 字段）
        json eventData;
        eventData[REPORT_PROPERTY_STATUS] = current;
        
        // 上报状态变更事件
        LOGI(SERVICE, "Report status change event, deviceId: %{public}s, status: %{public}d -> %{public}d",
             deviceId.c_str(), last, current);
        SendEvent(deviceId, EVENT_MOCK_STATUS_CHANGE, 
                  eventData.dump(), CAPABILITY_MOCK);
        
        // ✅ 更新 lastValue（已发送事件）
        lastValue_.store(current);
    }
    
    return EM_ERR_OK;
}

/**
 * 上报属性方法，根据物模型实现
 * 上报 status 属性
 */
int32_t MockHandler::ReportPropertyImpl(const std::string& deviceId)
{
    LOGD(SERVICE, "enter, deviceId: %{public}s", deviceId.c_str());
    
    // ✅ 使用 atomic 读取值，无需锁
    int32_t current = currentValue_.load();
    
    // 构造属性列表（根据物模型，上报 status 属性）
    std::vector<PropertyValue> properties;
    PropertyValue statusProperty(REPORT_PROPERTY_STATUS, current, 
                                 CAPABILITY_MOCK, true);
    properties.push_back(statusProperty);
    
    LOGD(SERVICE, "Report property, status: %{public}d", current);
    return ReportProperty(deviceId, properties);  // 使用基类方法
}

} // ThingAccessManager
} // OHOS
