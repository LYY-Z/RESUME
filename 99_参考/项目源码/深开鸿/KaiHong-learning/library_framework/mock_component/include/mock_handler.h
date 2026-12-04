#ifndef MOCK_HANDLER_H
#define MOCK_HANDLER_H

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
const std::string CMD_ID_CONTROL                        = "Control";                    //模拟控制（物模型 Action）

//上报属性名称，根据物模型进行修改
const std::string REPORT_PROPERTY_STATUS                = "status";                     //模拟状态

//上报事件名称，根据物模型进行修改
const std::string EVENT_MOCK_STATUS_CHANGE              = "MOCK_STATUS_CHANGE_EVENT";   //模拟状态变更事件

// 能力名称，根据物模型进行修改
const std::string CAPABILITY_MOCK                       = "mock";

class MockHandler : public BaseDeviceHandler {
DECLARE_PLUGIN_INSTANCE(MockHandler)
protected:
    // 实现 BaseDeviceHandler 的钩子方法
    int32_t OnInit(const std::string &deviceId) override;     // 初始化：注册命令、启动轮询
    int32_t OnRelease(const std::string &deviceId) override;  // 清理：释放资源
    
    //【可选】自定义插件配置（如果不重写，使用默认配置：2短+2长+10秒）
    void GetPluginConfig(size_t& shortTaskThreads, size_t& longTaskThreads,
                        int32_t& pollingIntervalMs) override {
        shortTaskThreads = 1;     // Mock插件是单设备，1个短任务线程足够
        longTaskThreads = 1;      // 1个长任务线程用于轮询
        pollingIntervalMs = 5000; // 5秒采集一次（Mock插件可以更频繁）
    }
    
private:
    // 命令处理方法（根据物模型 Action 定义）
    int32_t Control(const std::string& deviceId, const std::string& input, std::string& output);
    
    // 轮询任务（基类会在线程池中串行执行，无需担心并发）
    int32_t ListeningTask(const std::string &deviceId);
    
    // 获取通道信息
    int32_t GetChannelInfo(const std::string &deviceId, std::string& portStr, 
                           ChannelType& channelType, ProtocolType& protocolType);
    
    // 上报相关方法
    int32_t ReportStatusChangeEvent(const std::string& deviceId);
    int32_t ReportPropertyImpl(const std::string& deviceId);

private:
    // ✅ 业务数据（使用 atomic，无需锁 - 因为 Control 可能在另一线程执行）
    std::atomic<int32_t> currentValue_{0};
    std::atomic<int32_t> lastValue_{0};
    
    // 插件配置信息（只在初始化时设置，无需锁）
    std::string channelType_;
    std::string portStr_;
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

#endif // MOCK_HANDLER_H

