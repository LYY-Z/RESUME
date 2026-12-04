#include <cstring>
#include <cmath>
#include <variant>
#include <sstream>
#include <iomanip>
#include "soil_four_in_one_handler.h"
#include "property_value.h"
#include "device_accessinfo.h"
#include "thing_accessmanager_logs.h"
#include "modbus_adapter.h"

namespace OHOS {
namespace ThingAccessManager {

using namespace ThingModelFwk;

IMPLEMENT_PLUGIN_INSTANCE(SoilFourInOneHandler);

int32_t SoilFourInOneHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "SoilFourInOneHandler::OnInit deviceId=%{public}s", deviceId.c_str());

    DeviceContext ctx;
    int32_t ret = GetChannelInfo(deviceId, ctx);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "GetChannelInfo failed, ret=%{public}d", ret);
        return ret;
    }

    // 注册设置采集周期的方法
    RegisterCommand(deviceId, "set_polling_interval", std::bind(&SoilFourInOneHandler::set_polling_interval, this, 
        std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        deviceMap_[deviceId] = ctx;
    }

    SetPollTask(std::bind(&SoilFourInOneHandler::PollingTask, this, std::placeholders::_1));
    return EM_ERR_OK;
}

int32_t SoilFourInOneHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "SoilFourInOneHandler::OnRelease deviceId=%{public}s", deviceId.c_str());
    std::lock_guard<std::mutex> lock(deviceMapMutex_);
    deviceMap_.erase(deviceId);
    return EM_ERR_OK;
}

int32_t SoilFourInOneHandler::GetChannelInfo(const std::string &deviceId, DeviceContext& ctx)
{
    DeviceAccessInfo deviceAccessInfo;
    int32_t ret = AccessInfoManager::GetInstance()->GetAccessInfo(deviceId, deviceAccessInfo);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "GetAccessInfo failed, ret=%{public}d", ret);
        return ret;
    }

    std::string serialPortStr;
    std::string subAddrStr;
    std::string baudRateStr;
    
    auto channelIter = deviceAccessInfo.channelExtensions_.find("serialPort");
    if (channelIter != deviceAccessInfo.channelExtensions_.end()) {
        serialPortStr = std::get<std::string>(channelIter->second.GetValue());
    }
    auto baudRateChIter = deviceAccessInfo.channelExtensions_.find("baudRate");
    if (baudRateChIter != deviceAccessInfo.channelExtensions_.end()) {
        baudRateStr = std::get<std::string>(baudRateChIter->second.GetValue());
    }
    
    auto subIter = deviceAccessInfo.extensions_.find("subAddr");
    if (subIter != deviceAccessInfo.extensions_.end()) {
        subAddrStr = std::get<std::string>(subIter->second.GetValue());
    }

    if (serialPortStr.empty() || subAddrStr.empty()) {
        LOGE(SERVICE, "invalid access info: serialPort=%{public}s subAddr=%{public}s",
             serialPortStr.c_str(), subAddrStr.c_str());
        return EM_ERR_INVALID_PARAM;
    }

    ctx.portStr = serialPortStr + "_" + subAddrStr;
    ctx.baud = DEFAULT_BAUD_SOIL_4IN1;

    // 尝试读取自定义波特率
    auto baudRateIter = deviceAccessInfo.extensions_.find("baudRate");
    if (baudRateStr.empty() && baudRateIter != deviceAccessInfo.extensions_.end()) {
        baudRateStr = baudRateIter->second.GetValueString();
    }

    if (!baudRateStr.empty()) {
        try {
            ctx.baud = static_cast<uint32_t>(std::stoul(baudRateStr));
        } catch (const std::exception& e) {
            LOGW(SERVICE, "parse baudRate failed, use default 4800. err=%{public}s", e.what());
            ctx.baud = DEFAULT_BAUD_SOIL_4IN1;
        }
    }

    LOGI(SERVICE, "channel parsed, port=%{public}s baud=%{public}u",
         ctx.portStr.c_str(), ctx.baud);
    return EM_ERR_OK;
}

int32_t SoilFourInOneHandler::ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress)
{
    size_t pos = port.find('_');
    if (pos == std::string::npos) {
        return EM_ERR_INVALID_PARAM;
    }
    try {
        serialPort = static_cast<uint32_t>(std::stoul(port.substr(0, pos)));
        subAddress = static_cast<uint32_t>(std::stoul(port.substr(pos + 1)));
    } catch (...) {
        return EM_ERR_INVALID_PARAM;
    }
    return EM_ERR_OK;
}

int32_t SoilFourInOneHandler::PollingTask(const std::string &deviceId)
{
    DeviceContext ctx;
    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        auto it = deviceMap_.find(deviceId);
        if (it == deviceMap_.end()) {
            LOGE(SERVICE, "device context not found");
            return EM_ERR_INVALID_PARAM;
        }
        ctx = it->second;
    }

    return CollectAndReport(deviceId, ctx);
}

int32_t SoilFourInOneHandler::CollectAndReport(const std::string &deviceId, const DeviceContext& ctx)
{
    std::vector<uint16_t> dataBlock;

    // 一次性读取 6 个寄存器 (0000~0005)
    int32_t ret = ReadBlock(deviceId, ctx, REG_START_SOIL_4IN1, REG_COUNT_SOIL_4IN1, dataBlock);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "read soil 4in1 block failed, ret=%{public}d", ret);
        return ret;
        // LOGW(SERVICE, "read soil 4in1 block failed, ret=%{public}d. Using MOCK data for debugging.", ret);
        // // 模拟数据填充，确保设备能上线调试
        // dataBlock.clear();
        // dataBlock.push_back(255); // 含水率 25.5%
        // dataBlock.push_back(283); // 温度 28.3°C
        // dataBlock.push_back(500); // 电导率 500
        // dataBlock.push_back(72);  // PH 7.2
        // dataBlock.push_back(100); // 盐度 100
        // dataBlock.push_back(150); // TDS 150
    }

    auto props = BuildProperties(dataBlock);
    if (props.empty()) {
        LOGE(SERVICE, "BuildProperties returned empty");
        return EM_ERR_FAILED;
    }

    return ReportProperty(deviceId, props);
}

int32_t SoilFourInOneHandler::ReadBlock(const std::string& deviceId, const DeviceContext& ctx,
                      uint16_t startAddr, uint16_t count, std::vector<uint16_t>& outData)
{
    uint32_t serialPort = 0;
    uint32_t subAddress = 0;
    int32_t ret = ParsePortInfo(ctx.portStr, serialPort, subAddress);
    if (ret != EM_ERR_OK) {
        return ret;
    }

    std::vector<uint32_t> cmd = {
        subAddress,
        MODBUS_FUNC_READ_HOLDING,
        static_cast<uint32_t>((startAddr >> 8) & 0xFF),
        static_cast<uint32_t>(startAddr & 0xFF),
        static_cast<uint32_t>((count >> 8) & 0xFF),
        static_cast<uint32_t>(count & 0xFF)
    };

    outData.clear();
    ret = ModbusAdapter::RtuRead(serialPort, ctx.baud, subAddress, cmd, outData);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "Modbus read failed, deviceId=%{public}s start=0x%{public}04X count=%{public}u",
             deviceId.c_str(), startAddr, count);
        return ret;
    }

    if (outData.size() != count) {
        LOGE(SERVICE, "unexpected register size: expect %{public}u, got %{public}zu",
             count, outData.size());
        return EM_ERR_FAILED;
    }
    return EM_ERR_OK;
}

std::vector<PropertyValue> SoilFourInOneHandler::BuildProperties(const std::vector<uint16_t>& data)
{
    std::vector<PropertyValue> props;
    if (data.size() < REG_COUNT_SOIL_4IN1) {
        return props;
    }

    // 寄存器索引对应说明书地址 (起始 0000)
    // 0: 0000 含水率 (x10)
    // 1: 0001 温度 (x10, signed)
    // 2: 0002 电导率
    // 3: 0003 PH值 (x10)
    // 4: 0004 盐度
    // 5: 0005 TDS

    props.emplace_back(PROP_SOIL_MOISTURE,    DecodeScale10(data[0]),      CAPABILITY_SOIL_FOUR_IN_ONE, true);
    props.emplace_back(PROP_SOIL_TEMPERATURE, DecodeScale10(data[1], true),CAPABILITY_SOIL_FOUR_IN_ONE, true);
    props.emplace_back(PROP_SOIL_EC,          static_cast<double>(data[2]),  CAPABILITY_SOIL_FOUR_IN_ONE, true);
    props.emplace_back(PROP_SOIL_PH,          DecodeScale10(data[3]),      CAPABILITY_SOIL_FOUR_IN_ONE, true);
    props.emplace_back(PROP_SOIL_SALINITY,    static_cast<double>(data[4]),  CAPABILITY_SOIL_FOUR_IN_ONE, true);
    props.emplace_back(PROP_SOIL_TDS,         static_cast<double>(data[5]),  CAPABILITY_SOIL_FOUR_IN_ONE, true);

    // 调试日志
    for (const auto& p : props) {
        if (std::holds_alternative<double>(p.GetValue())) {
             LOGI(SERVICE, "Soil4in1 prop: %{public}s = %{public}.2f", p.GetName().c_str(), std::get<double>(p.GetValue()));
        }
    }

    return props;
}

double SoilFourInOneHandler::DecodeScale10(uint16_t raw, bool isSigned) const
{
    if (isSigned) {
        return static_cast<double>(static_cast<int16_t>(raw)) * 0.1;
    }
    return static_cast<double>(raw) * 0.1;
}

int32_t SoilFourInOneHandler::set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output)
{
    LOGI(SERVICE, "SoilFourInOneHandler::set_polling_interval deviceId=%{public}s, input=%{public}s", deviceId.c_str(), input.c_str());
    nlohmann::json outputJson;
    try {
        nlohmann::json inputJson = nlohmann::json::parse(input);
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

} // namespace ThingAccessManager
} // namespace OHOS
