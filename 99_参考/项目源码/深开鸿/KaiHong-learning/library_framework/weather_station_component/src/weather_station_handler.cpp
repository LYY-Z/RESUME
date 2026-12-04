#include <cstring>
#include <cmath>
#include <variant>
#include <sstream>
#include <iomanip>
#include "weather_station_handler.h"
#include "property_value.h"
#include "device_accessinfo.h"
#include "thing_accessmanager_logs.h"
#include "modbus_adapter.h"

namespace OHOS {
namespace ThingAccessManager {

using namespace ThingModelFwk;

IMPLEMENT_PLUGIN_INSTANCE(WeatherStationHandler);

int32_t WeatherStationHandler::OnInit(const std::string &deviceId)
{
    LOGI(SERVICE, "WeatherStationHandler::OnInit deviceId=%{public}s", deviceId.c_str());

    DeviceContext ctx;
    int32_t ret = GetChannelInfo(deviceId, ctx);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "GetChannelInfo failed, ret=%{public}d", ret);
        return ret;
    }

    // 注册设置采集周期的方法
    RegisterCommand(deviceId, "set_polling_interval", std::bind(&WeatherStationHandler::set_polling_interval, this, 
        std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

    {
        std::lock_guard<std::mutex> lock(deviceMapMutex_);
        deviceMap_[deviceId] = ctx;
    }

    SetPollTask(std::bind(&WeatherStationHandler::PollingTask, this, std::placeholders::_1));
    return EM_ERR_OK;
}

int32_t WeatherStationHandler::OnRelease(const std::string &deviceId)
{
    LOGI(SERVICE, "WeatherStationHandler::OnRelease deviceId=%{public}s", deviceId.c_str());
    std::lock_guard<std::mutex> lock(deviceMapMutex_);
    deviceMap_.erase(deviceId);
    return EM_ERR_OK;
}

int32_t WeatherStationHandler::GetChannelInfo(const std::string &deviceId, DeviceContext& ctx)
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
            ctx.baud = DEFAULT_BAUD;
        }
    }

    LOGI(SERVICE, "channel parsed, port=%{public}s baud=%{public}u",
         ctx.portStr.c_str(), ctx.baud);
    return EM_ERR_OK;
}

int32_t WeatherStationHandler::ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress)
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

int32_t WeatherStationHandler::PollingTask(const std::string &deviceId)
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

int32_t WeatherStationHandler::CollectAndReport(const std::string &deviceId, const DeviceContext& ctx)
{
    std::vector<uint16_t> dataBlock;

    // 一次性读取 16 个寄存器 (500~515)
    int32_t ret = ReadBlock(deviceId, ctx, REG_START_WEATHER, REG_COUNT_WEATHER, dataBlock);
    if (ret != EM_ERR_OK) {
        LOGE(SERVICE, "read weather block failed, ret=%{public}d", ret);
        return ret;
    }

    auto props = BuildProperties(dataBlock);
    if (props.empty()) {
        LOGE(SERVICE, "BuildProperties returned empty");
        return EM_ERR_FAILED;
    }

    return ReportProperty(deviceId, props);
}

int32_t WeatherStationHandler::ReadBlock(const std::string& deviceId, const DeviceContext& ctx,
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

std::vector<PropertyValue> WeatherStationHandler::BuildProperties(const std::vector<uint16_t>& data)
{
    std::vector<PropertyValue> props;
    if (data.size() < REG_COUNT_WEATHER) {
        return props;
    }

    // 寄存器索引对应说明书地址 (起始 500)
    // 0: 500 风速 (x10)
    // 1: 501 风力
    // 2: 502 风向 (0-7档)
    // 3: 503 风向 (0-360°)
    // 4: 504 湿度 (x10)
    // 5: 505 温度 (x10, signed)
    // 6: 506 噪声 (x10)
    // 7: 507 PM2.5
    // 8: 508 PM10
    // 9: 509 大气压 (x10)
    // 10: 510 光照高16位
    // 11: 511 光照低16位
    // 12: 512 光照 (百Lux) - 忽略，使用 510+511
    // 13: 513 雨量 (x10)
    // 14: 514 电子指南针 (x100)
    // 15: 515 太阳总辐射

    props.emplace_back(PROP_WIND_SPEED,      DecodeScale10(data[0]),      CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_WIND_LEVEL,      static_cast<int32_t>(data[1]), CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_WIND_DIRECTION,  static_cast<double>(data[3]),  CAPABILITY_WEATHER_STATION, true); // 使用 0-360°
    props.emplace_back(PROP_AIR_HUMIDITY,    DecodeScale10(data[4]),      CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_AIR_TEMPERATURE, DecodeScale10(data[5], true),CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_NOISE,           DecodeScale10(data[6]),      CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_PM25,            static_cast<double>(data[7]),  CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_PM10,            static_cast<double>(data[8]),  CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_ATM_PRESSURE,    DecodeScale10(data[9]),      CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_ILLUMINANCE,     DecodeLux(data[10], data[11]), CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_RAINFALL,        DecodeScale10(data[13]),     CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_COMPASS_ANGLE,   DecodeScale100(data[14]),    CAPABILITY_WEATHER_STATION, true);
    props.emplace_back(PROP_SOLAR_RADIATION, static_cast<double>(data[15]), CAPABILITY_WEATHER_STATION, true);

    // 调试日志
    for (const auto& p : props) {
        // 简单打印 double/int 类型
        if (std::holds_alternative<double>(p.GetValue())) {
             LOGI(SERVICE, "Weather prop: %{public}s = %{public}.2f", p.GetName().c_str(), std::get<double>(p.GetValue()));
        } else if (std::holds_alternative<int32_t>(p.GetValue())) {
             LOGI(SERVICE, "Weather prop: %{public}s = %{public}d", p.GetName().c_str(), std::get<int32_t>(p.GetValue()));
        }
    }

    return props;
}

double WeatherStationHandler::DecodeScale10(uint16_t raw, bool isSigned) const
{
    if (isSigned) {
        return static_cast<double>(static_cast<int16_t>(raw)) * 0.1;
    }
    return static_cast<double>(raw) * 0.1;
}

double WeatherStationHandler::DecodeScale100(uint16_t raw) const
{
    return static_cast<double>(raw) * 0.01;
}

double WeatherStationHandler::DecodeLux(uint16_t high, uint16_t low) const
{
    uint32_t val = (static_cast<uint32_t>(high) << 16) | static_cast<uint32_t>(low);
    return static_cast<double>(val);
}

int32_t WeatherStationHandler::set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output)
{
    LOGI(SERVICE, "WeatherStationHandler::set_polling_interval deviceId=%{public}s, input=%{public}s", deviceId.c_str(), input.c_str());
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
