#include <iostream>
#include <thread>
#include <chrono>
#include "ground_lock_handler.h"
#include "property_value.h"
#include "report_manager.h"
#include "nlohmann/json.hpp"
#include "device_accessinfo.h"
#include "access_info_manager.h"
#include "thing_accessmanager_logs.h"
#include "modbus_adapter.h"

namespace OHOS {
namespace ThingAccessManager {

using json = nlohmann::json;
using namespace ThingModelFwk;

IMPLEMENT_PLUGIN_INSTANCE(GroundLockHandler);

/**
 * 插件初始化：注册命令、获取配置、启动轮询
 */
int32_t GroundLockHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "GroundLockHandler::OnInit enter, deviceId: %{public}s", deviceId.c_str());
    
    // 1. 注册命令映射（根据物模型 Action 定义）
    RegisterCommand(deviceId, CMD_ID_UP, std::bind(&GroundLockHandler::Up, this,
                    std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    RegisterCommand(deviceId, CMD_ID_DOWN, std::bind(&GroundLockHandler::Down, this,
                    std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    
    // 2. 获取通道信息
    std::string portStr;
    ChannelType channelType = ChannelType::UNKNOW_CHANNEL;
    ProtocolType protocolType = ProtocolType::UNKNOW_PROTOCOL;
    int32_t ret = GetChannelInfo(deviceId, portStr, channelType, protocolType);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "get channel info failed, deviceId: %{public}s", deviceId.c_str());
        return ret;
    }
    
    // ✅ 将端口信息存储到设备级别（支持多设备）
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        devicePropertyMap_[deviceId].portStr = portStr;
        devicePropertyMap_[deviceId].currentStatus = 0;
        devicePropertyMap_[deviceId].lastStatus = 0;
    }
    
    LOGI(SERVICE, "Channel info: port=%{public}s, type=%{public}d, protocol=%{public}d", 
         portStr.c_str(), static_cast<int>(channelType), static_cast<int>(protocolType));
    
    // 3. 设置轮询任务函数（设备会在Init成功后自动添加到轮询列表）
    SetPollTask(std::bind(&GroundLockHandler::ListeningTask, this, std::placeholders::_1));
    
    LOGI(SERVICE, "GroundLockHandler::OnInit success");
    return EM_ERR_OK;
}

/**
 * 插件清理：释放资源
 */
int32_t GroundLockHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "GroundLockHandler::OnRelease, deviceId: %{public}s", deviceId.c_str());
    
    // ✅ 清理设备信息
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        devicePropertyMap_.erase(deviceId);
    }
    
    // 这里可以添加插件特定的清理逻辑
    // 例如：关闭硬件端口、释放缓存等
    // 注意：基类会自动停止调度器，无需手动停止轮询
    return EM_ERR_OK;
}

/**
 * 获取通道信息
 */
int32_t GroundLockHandler::GetChannelInfo(const std::string &deviceId, std::string& portStr, 
        ChannelType& channelType, ProtocolType& protocolType)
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

    LOGI(SERVICE, "subAddrStr: %{public}s, port: %{public}s, combined portStr: %{public}s", 
         subAddrStr.c_str(), serialPortStr.c_str(), portStr.c_str());
    return EM_ERR_OK;
}

/**
 * 获取设备端口信息
 */
std::string GroundLockHandler::GetDevicePort(const std::string& deviceId)
{
    std::lock_guard<std::mutex> lock(deviceMapMutex_);
    auto it = devicePropertyMap_.find(deviceId);
    if (it != devicePropertyMap_.end()) {
        return it->second.portStr;
    }
    return "";
}

/**
 * 轮询任务（基类会自动处理循环、定时等待、设备状态）
 * 此方法在线程池中串行执行，无需担心并发问题
 */
int32_t GroundLockHandler::ListeningTask(const std::string &deviceId)
{
    LOGD(SERVICE, "ListeningTask enter, deviceId: %{public}s", deviceId.c_str());
    
    // 1. 获取设备端口
    std::string portStr = GetDevicePort(deviceId);
    if (portStr.empty()) {
        LOGE(SERVICE, "device port not found, deviceId: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    // 2. 读取地锁状态
    int status = 0;
    int32_t ret = ReadLockStatus(deviceId, portStr, status);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "read lock status failed, ret: %d", ret);
        // return ret;  // ✅ 必须返回错误，基类会自动设置设备离线
    }
    
    // 3. 更新状态（一次性完成所有状态操作，避免嵌套加锁）
    int32_t oldStatus = 0;
    bool statusChanged = false;
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        auto it = devicePropertyMap_.find(deviceId);
        if (it == devicePropertyMap_.end()) {
            LOGE(SERVICE, "device not found in ListeningTask, deviceId: %{public}s", deviceId.c_str());
            return EM_ERR_FAILED;
        }
        oldStatus = it->second.currentStatus;
        it->second.currentStatus = status;
        
        // ✅ 如果状态改变，更新 lastStatus（避免后续再次加锁）
        if (oldStatus != status) {
            it->second.lastStatus = oldStatus;
            statusChanged = true;
        }
    }  // ✅ 锁释放后再调用可能加锁的函数
    
    LOGD(SERVICE, "current status: %d", status);
    
    // 4. 上报状态变更事件（在锁外调用，避免嵌套加锁）
    if (statusChanged) {
        ReportStatusChangeEvent(deviceId);
    }
    
    // 5. 上报属性（在锁外调用，避免嵌套加锁）
    ret = ReportPropertyImpl(deviceId);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "report property failed, ret: %d", ret);
        return ret;  // 返回错误，基类会自动设置设备离线
    }
    
    return EM_ERR_OK;  // 返回成功，基类会自动设置设备在线
}

/**
 * 解析端口信息：从 "串口_子站地址" 格式中提取信息
 */
int32_t GroundLockHandler::ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress)
{
    LOGD(SERVICE, "ParsePortInfo enter, port: %{public}s", port.c_str());
    
    // 查找分隔符 "_"
    size_t pos = port.find('_');
    if (pos == std::string::npos) {
        LOGE(SERVICE, "invalid port format, expected format: serialPort_subAddress");
        return EM_ERR_INVALID_PARAM;
    }
    
    std::string serialPortStr = port.substr(0, pos);
    std::string subAddressStr = port.substr(pos + 1);
    
    if (serialPortStr.empty() || subAddressStr.empty()) {
        LOGE(SERVICE, "empty serialPort or subAddress in port string");
        return EM_ERR_INVALID_PARAM;
    }
    
    try {
        serialPort = std::stoi(serialPortStr);
        subAddress = std::stoi(subAddressStr);
    } catch (const std::exception& e) {
        LOGE(SERVICE, "failed to parse port info: %{public}s", e.what());
        return EM_ERR_INVALID_PARAM;
    }
    
    LOGD(SERVICE, "parsed port info: serialPort=%{public}u, subAddress=%{public}u", serialPort, subAddress);
    return EM_ERR_OK;
}

/**
 * 读取所有寄存器
 */
int32_t GroundLockHandler::ReadAllRegisters(const std::string& deviceId, const std::string& port, 
        std::vector<uint16_t>& data)
{
    LOGD(SERVICE, "ReadAllRegisters enter, deviceId: %{public}s", deviceId.c_str());
    
    // 解析端口信息
    uint32_t serialPort = 0;
    uint32_t subAddress = 0;
    int32_t ret = ParsePortInfo(port, serialPort, subAddress);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "parse port info failed, deviceId: %{public}s", deviceId.c_str());
        return ret;
    }
    
    // 构造 Modbus 读命令：功能码0x03，起始地址0x0000，寄存器数量0x0011（17个）
    std::vector<uint32_t> cmd = { subAddress, MODBUS_FUNC_READ_HOLDING, 0x00, 0x00, 0x00, 0x11 };
    data = { 0x11 };  // 期望读取17个寄存器

    ret = ModbusAdapter::RtuRead(serialPort, baud_, subAddress, cmd, data);
    
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "modbus read all registers failed, deviceId: %{public}s", deviceId.c_str());
        return ret;
    }
    
    if (data.size() != MODBUS_READ_ALL_REGISTERS) {
        LOGE(SERVICE, "unexpected register count: expected %{public}d, got %{public}zu, deviceId: %{public}s", 
             MODBUS_READ_ALL_REGISTERS, data.size(), deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    LOGI(SERVICE, "read all registers success, count: %{public}zu", data.size());
    return EM_ERR_OK;
}

/**
 * 读取地锁状态
 */
int32_t GroundLockHandler::ReadLockStatus(const std::string& deviceId, const std::string& port, int& status)
{
    LOGD(SERVICE, "ReadLockStatus enter, deviceId: %{public}s", deviceId.c_str());

    // 读取所有寄存器
    std::vector<uint16_t> allData;
    int32_t ret = ReadAllRegisters(deviceId, port, allData);
    
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "read all registers failed, deviceId: %{public}s", deviceId.c_str());
        // ✅ 加锁访问 devicePropertyMap_
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        auto it = devicePropertyMap_.find(deviceId);
        if (it != devicePropertyMap_.end()) {
            status = it->second.currentStatus;  // 返回上次已知状态
        } else {
            status = 0;  // 设备已删除，返回默认值
        }
        return ret;
    }

    // 地锁状态在寄存器索引7（寄存器地址0x0006）
    if (allData.size() < 8) {
        LOGE(SERVICE, "insufficient register data received, deviceId: %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }
    
    status = allData[7];  // 索引7对应寄存器地址0x0006

    LOGI(SERVICE, "read lock status from register 0x06: %{public}d", status);
    return EM_ERR_OK;
}

/**
 * 写入地锁控制命令
 */
int32_t GroundLockHandler::WriteLockCommand(const std::string& deviceId, const std::string& port, 
        uint16_t controlValue)
{
    LOGI(SERVICE, "WriteLockCommand enter, deviceId: %{public}s, controlValue: 0x%{public}04X", 
         deviceId.c_str(), controlValue);

    // 解析端口信息
    uint32_t serialPort = 0;
    uint32_t subAddress = 0;
    int32_t ret = ParsePortInfo(port, serialPort, subAddress);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "parse port info failed, deviceId: %{public}s", deviceId.c_str());
        return ret;
    }

    // 构造 Modbus 写命令：功能码0x06，寄存器地址0x0006
    std::vector<uint32_t> cmd = { subAddress, MODBUS_FUNC_WRITE_SINGLE, 0x00, 0x06, 0x00, 0x01 };
    std::vector<uint16_t> data = { controlValue };

    ret = ModbusAdapter::RtuWrite(serialPort, baud_, subAddress, cmd, data);

    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "modbus write failed, deviceId: %{public}s", deviceId.c_str());
        return ret;  // ✅ 必须返回错误
    }
    
    LOGI(SERVICE, "write lock command success, register: 0x%{public}04X, value: 0x%{public}04X", 
         MODBUS_CONTROL_REGISTER, controlValue);

    // ✅ 写命令成功后，直接更新状态（一次性完成所有状态操作，避免嵌套加锁）
    int32_t oldStatus = 0;
    bool statusChanged = false;
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        auto it = devicePropertyMap_.find(deviceId);
        if (it == devicePropertyMap_.end()) {
            LOGE(SERVICE, "device not found in WriteLockCommand, deviceId: %{public}s", deviceId.c_str());
            return EM_ERR_FAILED;
        }
        oldStatus = it->second.currentStatus;
        it->second.currentStatus = controlValue;  // 0=down, 1=up
        
        // ✅ 如果状态改变，更新 lastStatus（避免后续再次加锁）
        if (oldStatus != controlValue) {
            it->second.lastStatus = oldStatus;
            statusChanged = true;
        }
    }  // ✅ 锁释放后再调用可能加锁的函数
    
    // 上报状态变更事件（在锁外调用，避免嵌套加锁）
    if (statusChanged) {
        ReportStatusChangeEvent(deviceId);
    }
    
    // 立即上报属性（在锁外调用，避免嵌套加锁）
    ReportPropertyImpl(deviceId);
    
    LOGI(SERVICE, "Report property after write command, status: %{public}d -> %{public}d", 
         oldStatus, controlValue);

    return EM_ERR_OK;
}

/**
 * 执行升起地锁命令
 * 物模型定义: up (升起地锁)
 * @param input  输入参数: [] 或 [{"name": "xxx", "value": xxx}]
 * @param output 返回执行结果: {"result": "success"}
 */
int32_t GroundLockHandler::Up(const std::string& deviceId, const std::string& input, 
        std::string& output)
{
    LOGI(SERVICE, "Up enter, deviceId: %{public}s, input: %{public}s", 
         deviceId.c_str(), input.c_str());
    
    // 获取设备端口
    std::string portStr = GetDevicePort(deviceId);
    if (portStr.empty()) {
        LOGE(SERVICE, "device port not found, deviceId: %{public}s", deviceId.c_str());
        json outputJson;
        outputJson["result"] = "failed";
        outputJson["error"] = "device port not found";
        output = outputJson.dump();
        return EM_ERR_FAILED;
    }
    
    // 写入升锁命令
    int32_t ret = WriteLockCommand(deviceId, portStr, LOCK_CONTROL_UP);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "write lock up command failed, ret: %{public}d", ret);
        json outputJson;
        outputJson["result"] = "failed";
        outputJson["error"] = "modbus write failed";
        output = outputJson.dump();
        return ret;
    }
    
    // 构造返回结果
    json outputJson;
    outputJson["result"] = "success";
    output = outputJson.dump();
    
    LOGI(SERVICE, "Up success, deviceId: %{public}s", deviceId.c_str());
    return EM_ERR_OK;
}

/**
 * 执行降下地锁命令
 * 物模型定义: down (降下地锁)
 * @param input  输入参数: [] 或 [{"name": "xxx", "value": xxx}]
 * @param output 返回执行结果: {"result": "success"}
 */
int32_t GroundLockHandler::Down(const std::string& deviceId, const std::string& input, 
        std::string& output)
{
    LOGI(SERVICE, "Down enter, deviceId: %{public}s, input: %{public}s", 
         deviceId.c_str(), input.c_str());
    
    // 获取设备端口
    std::string portStr = GetDevicePort(deviceId);
    if (portStr.empty()) {
        LOGE(SERVICE, "device port not found, deviceId: %{public}s", deviceId.c_str());
        json outputJson;
        outputJson["result"] = "failed";
        outputJson["error"] = "device port not found";
        output = outputJson.dump();
        return EM_ERR_FAILED;
    }
    
    // 写入降锁命令
    int32_t ret = WriteLockCommand(deviceId, portStr, LOCK_CONTROL_DOWN);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "write lock down command failed, ret: %{public}d", ret);
        json outputJson;
        outputJson["result"] = "failed";
        outputJson["error"] = "modbus write failed";
        output = outputJson.dump();
        return ret;
    }
    
    // 构造返回结果
    json outputJson;
    outputJson["result"] = "success";
    output = outputJson.dump();
    
    LOGI(SERVICE, "Down success, deviceId: %{public}s", deviceId.c_str());
    return EM_ERR_OK;
}

/**
 * 上报状态变更事件
 * 当地锁状态发生变化时上报 EVENT_STATUS_CHANGE
 */
int32_t GroundLockHandler::ReportStatusChangeEvent(const std::string& deviceId)
{
    // ✅ 从设备映射表读取状态
    int32_t current = 0;
    int32_t last = 0;
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        auto it = devicePropertyMap_.find(deviceId);
        if (it != devicePropertyMap_.end()) {
            current = it->second.currentStatus;
            last = it->second.lastStatus;
        }
    }
    
    // 构造事件数据（根据物模型，包含变更时间和状态信息）
    json eventData;
    eventData["change_time"] = std::time(nullptr);
    eventData["oldStatus"] = (last == LOCK_CONTROL_UP) ? LOCK_STATUS_UP : LOCK_STATUS_DOWN;
    eventData["newStatus"] = (current == LOCK_CONTROL_UP) ? LOCK_STATUS_UP : LOCK_STATUS_DOWN;
    
    // 上报状态变更事件
    LOGI(SERVICE, "Report status change event, deviceId: %{public}s, %{public}s -> %{public}s",
         deviceId.c_str(), 
         eventData["oldStatus"].get<std::string>().c_str(),
         eventData["newStatus"].get<std::string>().c_str());
    SendEvent(deviceId, EVENT_STATUS_CHANGE, eventData.dump(), CAPABILITY_GROUND_LOCK);
    
    return EM_ERR_OK;
}

/**
 * 上报属性方法
 * 上报 lockStatus 属性
 */
int32_t GroundLockHandler::ReportPropertyImpl(const std::string& deviceId)
{
    LOGD(SERVICE, "enter, deviceId: %{public}s", deviceId.c_str());
    
    // ✅ 从设备映射表读取状态
    int32_t current = 0;
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        auto it = devicePropertyMap_.find(deviceId);
        if (it != devicePropertyMap_.end()) {
            current = it->second.currentStatus;
        }
    }
    
    // 将状态值转换为字符串
    std::string statusStr = (current == LOCK_CONTROL_UP) ? LOCK_STATUS_UP : LOCK_STATUS_DOWN;
    
    // 构造属性列表（根据物模型，上报 lockStatus 属性）
    std::vector<PropertyValue> properties;
    PropertyValue statusProperty(REPORT_PROPERTY_LOCK_STATUS, statusStr, 
                                 CAPABILITY_GROUND_LOCK, true);
    properties.push_back(statusProperty);
    
    LOGD(SERVICE, "Report property, lockStatus: %{public}s", statusStr.c_str());
    return ReportProperty(deviceId, properties);  // 使用基类方法
}

} // ThingAccessManager
} // OHOS

