#ifndef WEATHER_STATION_HANDLER_H
#define WEATHER_STATION_HANDLER_H

#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "plugin_singleton.h"
#include "base_device_handler.h"
#include "access_info_manager.h"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

// 能力名称 (与物模型 code 保持一致)
const std::string CAPABILITY_WEATHER_STATION = "ultrasonic-weather-station";

// 属性 ID (与物模型 properties id 保持一致)
const std::string PROP_WIND_SPEED       = "WIND_SPEED";
const std::string PROP_WIND_LEVEL       = "WIND_LEVEL";
const std::string PROP_WIND_DIRECTION   = "WIND_DIRECTION";
const std::string PROP_AIR_HUMIDITY     = "AIR_HUMIDITY";
const std::string PROP_AIR_TEMPERATURE  = "AIR_TEMPERATURE";
const std::string PROP_NOISE            = "NOISE";
const std::string PROP_PM25             = "PM25";
const std::string PROP_PM10             = "PM10";
const std::string PROP_ATM_PRESSURE     = "ATM_PRESSURE";
const std::string PROP_ILLUMINANCE      = "ILLUMINANCE";
const std::string PROP_RAINFALL         = "RAINFALL";
const std::string PROP_COMPASS_ANGLE    = "COMPASS_ANGLE";
const std::string PROP_SOLAR_RADIATION  = "SOLAR_RADIATION";
// const std::string PROP_CO2_PPM       = "CO2_PPM"; // 根据需要开启

// Modbus 寄存器与功能码
const uint16_t MODBUS_FUNC_READ_HOLDING = 0x03;

// 寄存器地址定义 (参考说明书 5.3 节)
// 起始地址 500 (0x01F4)
const uint16_t REG_START_WEATHER        = 0x01F4;
// 读取长度 16 (500~515)
const uint16_t REG_COUNT_WEATHER        = 0x0010;

// 默认波特率 (说明书默认 4800)
const uint32_t DEFAULT_BAUD             = 4800;

class WeatherStationHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(WeatherStationHandler)

protected:
    int32_t OnInit(const std::string &deviceId) override;
    int32_t OnRelease(const std::string &deviceId) override;

    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override
    {
        shortTaskThreads = 1;
        longTaskThreads = 1;
        pollingIntervalMs = 10000; // 10s 轮询一次，气象数据变化较快
    }

private:
    struct DeviceContext {
        std::string portStr; // 形如 "serialPort_subAddr"
        uint32_t baud{DEFAULT_BAUD};
        std::string stopBit{"1"};
        std::string dataBits{"8"};
        std::string checkBit{"None"};
    };

    // 轮询、读写与解析
    int32_t PollingTask(const std::string &deviceId);
    int32_t CollectAndReport(const std::string &deviceId, const DeviceContext& ctx);
    int32_t ReadBlock(const std::string& deviceId, const DeviceContext& ctx,
                      uint16_t startAddr, uint16_t count, std::vector<uint16_t>& outData);
    std::vector<PropertyValue> BuildProperties(const std::vector<uint16_t>& dataBlock);

    // 设置采集周期
    int32_t set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output);

    // 通道信息
    int32_t GetChannelInfo(const std::string &deviceId, DeviceContext& ctx);
    std::string GetDevicePort(const std::string &deviceId);
    uint32_t GetDeviceBaud(const std::string &deviceId);
    int32_t ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress);

    // 辅助解析
    double DecodeScale10(uint16_t raw, bool isSigned = false) const;
    double DecodeScale100(uint16_t raw) const;
    double DecodeLux(uint16_t high, uint16_t low) const;

private:
    std::map<std::string, DeviceContext> deviceMap_;
    std::mutex deviceMapMutex_;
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

#endif // WEATHER_STATION_HANDLER_H
