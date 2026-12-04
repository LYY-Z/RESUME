#ifndef THING_ACCESS_SOFTBUS_ADAPTER_H
#define THING_ACCESS_SOFTBUS_ADAPTER_H

#include "bus_center/softbus_bus_center.h"
#include "thing_accessmanager_constant.h"
#include "discovery/discovery_service.h"
#include "softbus_adapter_listener.h"
#include "device_manager_callback.h"
#include "device_manager_impl.h"
#include "transport/session.h"
#include "device_manager.h"
#include "dm_device_info.h"
#include "dm_constants.h"

#include <set>
#include <mutex>
#include <memory>
#include <cstring>
#include <functional>
#include <condition_variable>

namespace OHOS {
namespace ThingAccessManager{

using DeviceStateCallback = DistributedHardware::DeviceStateCallback;
using DmInitCallback = DistributedHardware::DmInitCallback;
using DmDeviceInfo = DistributedHardware::DmDeviceInfo;

struct DeviceInfo {
    std::string deviceId;
    std::string networkId;
};

const int32_t SOFTBUS_TIMEOUT   = 5000;

class AccessDeviceStateCallback : public DeviceStateCallback {
public :
    void OnDeviceOnline(const DmDeviceInfo& deviceInfo) override;

    void OnDeviceOffline(const DmDeviceInfo& deviceInfo) override;

    void OnDeviceChanged(const DmDeviceInfo& deviceInfo) override;

    void OnDeviceReady(const DmDeviceInfo& deviceInfo) override;
};

class AccessSessionListener {
public:
    static int32_t OnSessionOpenedStatic(int sessionId, int result);
    
    static void OnSessionClosedStatic(int sessionId);
    
    static void OnBytesReceivedStatic(int sessionId, const void* data, unsigned int dataLen);

    static void OnStreamReceivedStatic(int sessionId, const StreamData* data, const StreamData* ext,
                                       const StreamFrameInfo* param);

    static void OnMessageReceivedStatic(int sessionId, const void* data, unsigned int dataLen);

    static void OnQosEventStatic(int sessionId, int eventId, int tvCount, const QosTv* tvList);
};

class AccessDmInitCallback : public DmInitCallback {
public:    
    virtual void OnRemoteDied() override {}
};

class SoftbusAdapter {
public:
    ~SoftbusAdapter();
    
    static std::shared_ptr<SoftbusAdapter> GetInstance();

    int32_t EnableSoftbus();

    int32_t CreateSoftbusSessionServer();

    int32_t RemoveSoftbusSessionServer();

    int32_t OpenSoftbusSession(const std::string &remoteDeviceId, int32_t& sessionId);

    int32_t CloseSoftbusSession(int32_t sessionId);

    int32_t SendData(int32_t sessionId, const std::string& data, std::string& requestId);

    int32_t RegisterAdapterListener(const std::string& pluginName, const std::shared_ptr<SoftbusAdapterListener>& listener);

    int32_t UnRegisterAdapterListener(const std::string& pluginName);    

    int32_t GetSessionIdByDeviceId(const std::string& deviceId, int32_t& sessionId);

    bool IsSessionExisted(int32_t sessionId);
    
    void GetLocalDeviceInfo(DeviceInfo& deviceInfo);
    

    void OnDeviceOnline(const DmDeviceInfo& deviceInfo);

    void OnDeviceOffline(const DmDeviceInfo& deviceInfo);

    void OnDeviceChanged(const DmDeviceInfo& deviceInfo);

    void OnDeviceReady(const DmDeviceInfo& deviceInfo);


    int32_t OnSessionOpened(int sessionId, int result);

    void OnSessionClosed(int sessionId);

    void OnBytesReceived(int sessionId, const void* data, unsigned int dataLen);

    void OnStreamReceived(int sessionId, const StreamData* data, const StreamData* ext,
         const StreamFrameInfo* param);

    void OnMessageReceived(int sessionId, const void* data, unsigned int dataLen);
    
    void OnQosEvent(int sessionId, int eventId, int tvCount, const QosTv* tvList);

private:
    SoftbusAdapter();

    SoftbusAdapter (const SoftbusAdapter&) = delete;//disallow copy
    
    SoftbusAdapter& operator=(const SoftbusAdapter&) = delete; //disallow assignment
    
    int32_t GetLocalDeviceId();

    std::string GenerateMessageId();

    void HandleSoftbusDeviceOnline(const std::string& deviceId,const std::string &networkId);
    
    void HandleSoftbusDeviceOffline(const std::string& deviceId,const std::string &networkId);

private:
    bool enable_ {false};
    std::string localDeviceId_;
    std::string localNetworkId_;
    std::mutex sessionIdMutex_;
    std::mutex sessionOpenMutex_;
    std::mutex onlineDeviceMutex_;
    std::condition_variable sessionCondition_;
    std::map<std::string,std::string> onlineDeviceMap_;                                  //key:shortdevId   value:networkId
    std::map<std::string,std::set<int32_t>> sessionIdMap_;                               //key:network      value:sessionIdSet 只存对端的
    std::map<std::string,std::shared_ptr<SoftbusAdapterListener>> adapterListenerMap_;   //key:pluginName   value:shared_ptr
    ISessionListener accessSessionListener_;

    static std::mutex softbusAdapterMutex_;
    static std::shared_ptr<SoftbusAdapter> instance_;

};  
}   // ThingAccessManager
}   // OHOS
#endif  // THING_ACCESS_SOFTBUS_ADAPTER_H