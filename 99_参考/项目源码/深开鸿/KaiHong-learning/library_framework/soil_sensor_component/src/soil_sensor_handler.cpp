#include <cstring>
#include <cmath>
#include <variant>
#include <sstream>
#include "soil_sensor_handler.h"
#include "property_value.h"
#include "device_accessinfo.h"
#include "thing_accessmanager_logs.h"
#include "modbus_adapter.h"

namespace OHOS {
namespace ThingAccessManager {

using namespace ThingModelFwk;

IMPLEMENT_PLUGIN_INSTANCE(SoilSensorHandler);

int32_t SoilSensorHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "SoilSensorHandler::OnInit deviceId=%{public}s", deviceId.c_str());

    DeviceContext ctx;
    int32_t ret = GetChannelInfo(deviceId, ctx);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "GetChannelInfo failed, ret=%{public}d", ret);
        return ret;
    }

    // 注册设置采集周期的方法
    RegisterCommand(deviceId, "set_polling_interval", std::bind(&SoilSensorHandler::set_polling_interval, this, 
        std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        deviceMap_[deviceId] = ctx;
    }

    SetPollTask(std::bind(&SoilSensorHandler::PollingTask, this, std::placeholders::_1));
    return EM_ERR_OK;
}

int32_t SoilSensorHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "SoilSensorHandler::OnRelease deviceId=%{public}s", deviceId.c_str());
    std::lock_guard<std::mutex> lock(deviceMapMutex_);
    deviceMap_.erase(deviceId);
    return EM_ERR_OK;
}

int32_t SoilSensorHandler::GetChannelInfo(const std::string &deviceId, DeviceContext& ctx)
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
    std::string stopBitStr{"1"};
    std::string dataBitsStr{"8"};
    std::string checkBitStr{"None"};

    auto channelIter = deviceAccessInfo.channelExtensions_.find("serialPort");
    if (channelIter != deviceAccessInfo.channelExtensions_.end()) {
        serialPortStr = std::get<std::string>(channelIter->second.GetValue());
    }
    auto baudRateChIter = deviceAccessInfo.channelExtensions_.find("baudRate");
    if (baudRateChIter != deviceAccessInfo.channelExtensions_.end()) {
        baudRateStr = std::get<std::string>(baudRateChIter->second.GetValue());
    }
    auto stopIter = deviceAccessInfo.channelExtensions_.find("stopBit");
    if (stopIter != deviceAccessInfo.channelExtensions_.end()) {
        stopBitStr = std::get<std::string>(stopIter->second.GetValue());
    }
    auto dataBitsIter = deviceAccessInfo.channelExtensions_.find("dataBits");
    if (dataBitsIter != deviceAccessInfo.channelExtensions_.end()) {
        dataBitsStr = std::get<std::string>(dataBitsIter->second.GetValue());
    }
    auto checkBitIter = deviceAccessInfo.channelExtensions_.find("checkBit");
    if (checkBitIter != deviceAccessInfo.channelExtensions_.end()) {
        checkBitStr = std::get<std::string>(checkBitIter->second.GetValue());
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
    ctx.baud = DEFAULT_BAUD;

    // 尝试读取自定义波特率（优先 channelExtensions，其次 extensions: baud/baudRate）
    auto baudRateIter = deviceAccessInfo.extensions_.find("baudRate");
    if (baudRateStr.empty() && baudRateIter != deviceAccessInfo.extensions_.end()) {
        baudRateStr = baudRateIter->second.GetValueString();
    }

    if (!baudRateStr.empty()) {
        try {
            ctx.baud = static_cast<uint32_t>(std::stoul(baudRateStr));
        } catch (const std::exception& e) {
            LOGW(SERVICE, "parse baudRate failed, use default 4800. err=%{public}s", e.what());
            ctx.baud = DEFAULT_BAUD;
        }
    }

    // 记录串口参数（当前 ModbusAdapter 仅接受波特率，以下参数仅保留、日志）
    ctx.stopBit = stopBitStr;
    ctx.dataBits = dataBitsStr;
    ctx.checkBit = checkBitStr;

    LOGI(SERVICE, "channel parsed, port=%{public}s baud=%{public}u stopBit=%{public}s dataBits=%{public}s checkBit=%{public}s",
         ctx.portStr.c_str(), ctx.baud, ctx.stopBit.c_str(), ctx.dataBits.c_str(), ctx.checkBit.c_str());
    return EM_ERR_OK;
}

std::string SoilSensorHandler::GetDevicePort(const std::string &deviceId)
{
    std::lock_guard<std::mutex> lock(deviceMapMutex_);
    auto it = deviceMap_.find(deviceId);
    if (it != deviceMap_.end()) {
        return it->second.portStr;
    }
    return "";
}

uint32_t SoilSensorHandler::GetDeviceBaud(const std::string &deviceId)
{
    std::lock_guard<std::mutex> lock(deviceMapMutex_);
    auto it = deviceMap_.find(deviceId);
    if (it != deviceMap_.end()) {
        return it->second.baud;
    }
    return DEFAULT_BAUD;
}

int32_t SoilSensorHandler::ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress)
{
    size_t pos = port.find('_');
    if (pos == std::string::npos) {
        LOGE(SERVICE, "invalid port format: %{public}s", port.c_str());
        return EM_ERR_INVALID_PARAM;
    }

    std::string serialPortStr = port.substr(0, pos);
    std::string subAddressStr = port.substr(pos + 1);

    if (serialPortStr.empty() || subAddressStr.empty()) {
        LOGE(SERVICE, "empty serial port or sub address, port=%{public}s", port.c_str());
        return EM_ERR_INVALID_PARAM;
    }

    try {
        serialPort = static_cast<uint32_t>(std::stoul(serialPortStr));
        subAddress = static_cast<uint32_t>(std::stoul(subAddressStr));
    } catch (const std::exception& e) {
        LOGE(SERVICE, "ParsePortInfo exception: %{public}s", e.what());
        return EM_ERR_INVALID_PARAM;
    }
    return EM_ERR_OK;
}

int32_t SoilSensorHandler::PollingTask(const std::string &deviceId)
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

int32_t SoilSensorHandler::CollectAndReport(const std::string &deviceId, const DeviceContext& ctx)
{
    std::vector<uint16_t> soilBlock;
    std::vector<uint16_t> vectorBlock;

    int32_t ret = ReadBlock(deviceId, ctx, REG_START_SOIL, REG_COUNT_SOIL, soilBlock);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "read soil block failed, ret=%{public}d", ret);
        return ret;
    }

    ret = ReadBlock(deviceId, ctx, REG_START_VECTOR, REG_COUNT_VECTOR, vectorBlock);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "read vector block failed, ret=%{public}d", ret);
        return ret;
    }

    auto props = BuildProperties(soilBlock, vectorBlock);
    if (props.empty()) {
        LOGE(SERVICE, "BuildProperties returned empty");
        return EM_ERR_FAILED;
    }

    return ReportProperty(deviceId, props);
}

int32_t SoilSensorHandler::set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output)
{
    LOGI(SERVICE, "SoilSensorHandler::set_polling_interval deviceId=%{public}s, input=%{public}s", deviceId.c_str(), input.c_str());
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

int32_t SoilSensorHandler::ReadBlock(const std::string& deviceId, const DeviceContext& ctx,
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

std::vector<PropertyValue> SoilSensorHandler::BuildProperties(const std::vector<uint16_t>& soilBlock,
                                               const std::vector<uint16_t>& vectorBlock)
{
    std::vector<PropertyValue> props;
    if (soilBlock.size() < REG_COUNT_SOIL || vectorBlock.size() < REG_COUNT_VECTOR) {
        return props;
    }

    // 土壤湿度/温度（0.1 缩放，温度为有符号）
    props.emplace_back(PROP_SOIL_MOISTURE_L1, DecodeSoilHumidity(soilBlock[0]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_TEMP_L1,     DecodeSoilTemperature(soilBlock[1]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_MOISTURE_L2, DecodeSoilHumidity(soilBlock[2]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_TEMP_L2,     DecodeSoilTemperature(soilBlock[3]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_MOISTURE_L3, DecodeSoilHumidity(soilBlock[4]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_TEMP_L3,     DecodeSoilTemperature(soilBlock[5]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_MOISTURE_L4, DecodeSoilHumidity(soilBlock[6]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_TEMP_L4,     DecodeSoilTemperature(soilBlock[7]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_MOISTURE_L5, DecodeSoilHumidity(soilBlock[8]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_SOIL_TEMP_L5,     DecodeSoilTemperature(soilBlock[9]), CAPABILITY_SOIL_SENSOR, true);

    // 角度/电导率（0x003C）
    props.emplace_back(PROP_ANGLE_OR_EC, DecodeAngleOrEc(vectorBlock[0]), CAPABILITY_SOIL_SENSOR, true);

    // 三轴角度分量（float32 大端）
    props.emplace_back(PROP_ANGLE_X, CombineToFloat(vectorBlock[1], vectorBlock[2]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_ANGLE_Y, CombineToFloat(vectorBlock[3], vectorBlock[4]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_ANGLE_Z, CombineToFloat(vectorBlock[5], vectorBlock[6]), CAPABILITY_SOIL_SENSOR, true);

    // 三轴加速度分量（float32 大端）
    props.emplace_back(PROP_ACC_X, CombineToFloat(vectorBlock[7], vectorBlock[8]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_ACC_Y, CombineToFloat(vectorBlock[9], vectorBlock[10]), CAPABILITY_SOIL_SENSOR, true);
    props.emplace_back(PROP_ACC_Z, CombineToFloat(vectorBlock[11], vectorBlock[12]), CAPABILITY_SOIL_SENSOR, true);

    // 打印物模型属性值，便于调试观测
    auto valueToString = [](const PropertyValue& p) -> std::string {
        const auto& v = p.GetValue();
        if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
        if (std::holds_alternative<bool>(v)) return std::get<bool>(v) ? "true" : "false";
        if (std::holds_alternative<int32_t>(v)) return std::to_string(std::get<int32_t>(v));
        if (std::holds_alternative<float>(v)) {
            std::ostringstream oss; oss << std::fixed << std::setprecision(3) << std::get<float>(v); return oss.str();
        }
        if (std::holds_alternative<double>(v)) {
            std::ostringstream oss; oss << std::fixed << std::setprecision(3) << std::get<double>(v); return oss.str();
        }
        return "";
    };

    for (const auto& p : props) {
        LOGI(SERVICE, "SoilSensor property: %{public}s = %{public}s (cap=%{public}s)",
             p.GetName().c_str(), valueToString(p).c_str(), p.GetAbilityCode().c_str());
    }

    return props;
}

double SoilSensorHandler::DecodeSoilHumidity(uint16_t raw) const
{
    return static_cast<double>(raw) * 0.1; // 实际值的 10 倍
}

double SoilSensorHandler::DecodeSoilTemperature(uint16_t raw) const
{
    return static_cast<double>(static_cast<int16_t>(raw)) * 0.1; // 有符号，0.1 缩放
}

double SoilSensorHandler::DecodeAngleOrEc(uint16_t raw) const
{
    // 角度为实际值的 100 倍；如果为电导率则为原始值（仍返回 double）
    return static_cast<double>(raw) * 0.01;
}

float SoilSensorHandler::CombineToFloat(uint16_t hi, uint16_t lo) const
{
    uint32_t raw = (static_cast<uint32_t>(hi) << 16) | static_cast<uint32_t>(lo);
    float val = 0.0f;
    std::memcpy(&val, &raw, sizeof(val));
    return val;
}

} // namespace ThingAccessManager
} // namespace OHOS
