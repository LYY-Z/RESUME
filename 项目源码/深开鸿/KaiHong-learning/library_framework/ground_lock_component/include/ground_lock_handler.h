#ifndef GROUND_LOCK_HANDLER_H
#define GROUND_LOCK_HANDLER_H

#include <map>
#include <thread>
#include <vector>
#include <unistd.h>
#include <condition_variable>
#include "plugin_singleton.h"
#include "base_device_handler.h"
#include "access_info_manager.h"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

//对外接口命令，根据物模型定义
const std::string CMD_ID_UP                             = "up";                         // 升起地锁（物模型 Action）
const std::string CMD_ID_DOWN                           = "down";                       // 降下地锁（物模型 Action）

//上报属性名称，根据物模型进行修改
const std::string REPORT_PROPERTY_LOCK_STATUS           = "lockStatus";                 // 地锁状态

//上报事件名称，根据物模型进行修改
const std::string EVENT_STATUS_CHANGE                   = "EVENT_STATUS_CHANGE";        // 状态变更事件

// 能力名称，根据物模型进行修改
const std::string CAPABILITY_GROUND_LOCK                = "groundLockControl";

// Modbus命令定义
const uint32_t MODBUS_CONTROL_REGISTER                  = 0x0006;                       // 控制寄存器地址
const uint32_t MODBUS_FUNC_READ_HOLDING                 = 0x03;                         // 读保持寄存器
const uint32_t MODBUS_FUNC_WRITE_SINGLE                 = 0x06;                         // 写单个寄存器
const uint32_t MODBUS_READ_ALL_REGISTERS                = 18;                           // 读取所有寄存器数量

// 地锁控制值
const uint16_t LOCK_CONTROL_DOWN                        = 0x0000;                       // 降锁控制值
const uint16_t LOCK_CONTROL_UP                          = 0x0001;                       // 升锁控制值

// 地锁状态值
const std::string LOCK_STATUS_UP                        = "up";                         // 升起状态
const std::string LOCK_STATUS_DOWN                      = "down";                       // 降下状态
const std::string LOCK_STATUS_UNKNOWN                   = "unknown";                    // 未知状态

class GroundLockHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(GroundLockHandler)
protected:
    // 实现 BaseDeviceHandler 的钩子方法
    int32_t OnInit(const std::string &deviceId) override;     // 初始化：注册命令、启动轮询
    int32_t OnRelease(const std::string &deviceId) override;  // 清理：释放资源

    //【可选】自定义插件配置（如果不重写，使用默认配置：2短+2长+10秒）
    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override {
        shortTaskThreads = 4;     // 4个短任务线程
        longTaskThreads = 2;      // 考虑到地锁modbus抢占资源多任务并行队列中的任务会阻塞短任务，长任务线程只保留2个
        pollingIntervalMs = 10000;
    }
    
private:
    // 命令处理方法（根据物模型 Action 定义）
    int32_t Up(const std::string& deviceId, const std::string& input, std::string& output);
    int32_t Down(const std::string& deviceId, const std::string& input, std::string& output);
    
    // 轮询任务（基类会在线程池中串行执行，无需担心并发）
    int32_t ListeningTask(const std::string &deviceId);
    
    // 获取通道信息
    int32_t GetChannelInfo(const std::string &deviceId, std::string& portStr, 
                           ChannelType& channelType, ProtocolType& protocolType);
    
    // Modbus相关方法
    int32_t ParsePortInfo(const std::string& port, uint32_t& serialPort, uint32_t& subAddress);
    int32_t ReadLockStatus(const std::string& deviceId, const std::string& port, int& status);
    int32_t WriteLockCommand(const std::string& deviceId, const std::string& port, uint16_t controlValue);
    int32_t ReadAllRegisters(const std::string& deviceId, const std::string& port, std::vector<uint16_t>& data);
    
    // 上报相关方法
    int32_t ReportStatusChangeEvent(const std::string& deviceId);
    int32_t ReportPropertyImpl(const std::string& deviceId);
    
    // 获取设备端口信息
    std::string GetDevicePort(const std::string& deviceId);

private:
    // 每个设备的属性信息
    struct DeviceProperty {
        std::string portStr{""};                // 端口信息：串口_子站地址
        int32_t currentStatus{0};               // 当前状态：0=down, 1=up
        int32_t lastStatus{0};                  // 上次状态：0=down, 1=up
    };
    
    // ✅ 设备映射表（每个设备有自己的端口和状态信息）
    std::map<std::string, DeviceProperty> devicePropertyMap_;
    std::mutex deviceMapMutex_;                 // 保护设备映射表的锁
    
    // 插件配置信息
    uint32_t baud_{9600};                       // 波特率
};

#ifdef __cplusplus
extern "C" {
#endif
__attribute__((visibility("default"))) IDeviceHandler *GetDeviceHandler();
#ifdef __cplusplus
}
#endif

} // ThingAccessManager
} // OHOS

#endif // GROUND_LOCK_HANDLER_H

