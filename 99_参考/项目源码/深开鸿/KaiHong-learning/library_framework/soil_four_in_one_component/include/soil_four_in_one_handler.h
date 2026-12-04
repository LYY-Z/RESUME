#ifndef SOIL_FOUR_IN_ONE_HANDLER_H
#define SOIL_FOUR_IN_ONE_HANDLER_H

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
const std::string CAPABILITY_SOIL_FOUR_IN_ONE = "soil-four-in-one-sensor";

// 属性 ID (与物模型 properties id 保持一致)
const std::string PROP_SOIL_MOISTURE    = "SOIL_MOISTURE";
const std::string PROP_SOIL_TEMPERATURE = "SOIL_TEMPERATURE";
const std::string PROP_SOIL_EC          = "SOIL_EC";
const std::string PROP_SOIL_PH          = "SOIL_PH";
const std::string PROP_SOIL_SALINITY    = "SOIL_SALINITY";
const std::string PROP_SOIL_TDS         = "SOIL_TDS";

// Modbus 寄存器与功能码
const uint16_t MODBUS_FUNC_READ_HOLDING = 0x03;

// 寄存器地址定义 (参考说明书 6.3 节)
// 起始地址 0000 H
const uint16_t REG_START_SOIL_4IN1      = 0x0000;
// 读取长度 6 (0000~0005)
const uint16_t REG_COUNT_SOIL_4IN1      = 0x0006;

// 默认波特率 (说明书默认 4800)
const uint32_t DEFAULT_BAUD_SOIL_4IN1   = 4800;

class SoilFourInOneHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(SoilFourInOneHandler)

protected:
    int32_t OnInit(const std::string &deviceId) override;
    int32_t OnRelease(const std::string &deviceId) override;

    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override
    {
        shortTaskThreads = 1;
        longTaskThreads = 1;
        pollingIntervalMs = 30000; // 30s 轮询一次
    }

private:
    struct DeviceContext {
        std::string portStr; // 形如 "serialPort_subAddr"
        uint32_t baud{DEFAULT_BAUD_SOIL_4IN1};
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
    int32_t ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress);

    // 辅助解析
    double DecodeScale10(uint16_t raw, bool isSigned = false) const;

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

#endif // SOIL_FOUR_IN_ONE_HANDLER_H
