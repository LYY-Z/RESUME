#ifndef SOIL_SENSOR_HANDLER_H
#define SOIL_SENSOR_HANDLER_H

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

// 能力名称
const std::string CAPABILITY_SOIL_SENSOR = "soil-moisture-sensor";

// 属性 ID（与物模型保持一致）
const std::string PROP_SOIL_MOISTURE_L1 = "SOIL_MOISTURE_L1";
const std::string PROP_SOIL_TEMP_L1     = "SOIL_TEMP_L1";
const std::string PROP_SOIL_MOISTURE_L2 = "SOIL_MOISTURE_L2";
const std::string PROP_SOIL_TEMP_L2     = "SOIL_TEMP_L2";
const std::string PROP_SOIL_MOISTURE_L3 = "SOIL_MOISTURE_L3";
const std::string PROP_SOIL_TEMP_L3     = "SOIL_TEMP_L3";
const std::string PROP_SOIL_MOISTURE_L4 = "SOIL_MOISTURE_L4";
const std::string PROP_SOIL_TEMP_L4     = "SOIL_TEMP_L4";
const std::string PROP_SOIL_MOISTURE_L5 = "SOIL_MOISTURE_L5";
const std::string PROP_SOIL_TEMP_L5     = "SOIL_TEMP_L5";

const std::string PROP_ANGLE_OR_EC      = "ANGLE_OR_EC_RAW";
const std::string PROP_ANGLE_X          = "ANGLE_X";
const std::string PROP_ANGLE_Y          = "ANGLE_Y";
const std::string PROP_ANGLE_Z          = "ANGLE_Z";
const std::string PROP_ACC_X            = "ACC_X";
const std::string PROP_ACC_Y            = "ACC_Y";
const std::string PROP_ACC_Z            = "ACC_Z";

// Modbus 寄存器与功能码
const uint16_t MODBUS_FUNC_READ_HOLDING = 0x03;

const uint16_t REG_START_SOIL           = 0x0000;
const uint16_t REG_COUNT_SOIL           = 0x000A; // 10 个寄存器（0x0000~0x0009）

const uint16_t REG_START_VECTOR         = 0x003C; // 角度/电导率 + 三轴角度、加速度
const uint16_t REG_COUNT_VECTOR         = 0x000D; // 13 个寄存器（0x003C~0x0048）

// 默认波特率（协议说明默认为 4800）
const uint32_t DEFAULT_BAUD             = 4800;

class SoilSensorHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(SoilSensorHandler)

protected:
    int32_t OnInit(const std::string &deviceId) override;
    int32_t OnRelease(const std::string &deviceId) override;

    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override
    {
        shortTaskThreads = 1;
        longTaskThreads = 1;
        pollingIntervalMs = 30000; // 30s 轮询
    }

private:
    struct DeviceContext {
        std::string portStr; // 形如 "serialPort_subAddr"
        uint32_t baud{DEFAULT_BAUD};
        std::string stopBit{"1"}; // 其实用不上，ModbusServiceImpl::OpenModbusRtu里面已经设置为1
        std::string dataBits{"8"}; // 其实用不上，ModbusServiceImpl::OpenModbusRtu里面已经设置为8
        std::string checkBit{"None"}; // 其实用不上，ModbusServiceImpl::OpenModbusRtu里面已经设置为0
    };

    // 轮询、读写与解析
    int32_t PollingTask(const std::string &deviceId);
    int32_t CollectAndReport(const std::string &deviceId, const DeviceContext& ctx);
    int32_t ReadBlock(const std::string& deviceId, const DeviceContext& ctx,
                      uint16_t startAddr, uint16_t count, std::vector<uint16_t>& outData);
    std::vector<PropertyValue> BuildProperties(const std::vector<uint16_t>& soilBlock,
                                               const std::vector<uint16_t>& vectorBlock);

    // 设置采集周期
    int32_t set_polling_interval(const std::string &deviceId, const std::string &input, std::string &output);

    // 通道信息
    int32_t GetChannelInfo(const std::string &deviceId, DeviceContext& ctx);
    std::string GetDevicePort(const std::string &deviceId);
    uint32_t GetDeviceBaud(const std::string &deviceId);
    int32_t ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress);

    // 辅助解析
    double DecodeSoilHumidity(uint16_t raw) const;
    double DecodeSoilTemperature(uint16_t raw) const;
    double DecodeAngleOrEc(uint16_t raw) const;
    float   CombineToFloat(uint16_t hi, uint16_t lo) const;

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

#endif // SOIL_SENSOR_HANDLER_H
