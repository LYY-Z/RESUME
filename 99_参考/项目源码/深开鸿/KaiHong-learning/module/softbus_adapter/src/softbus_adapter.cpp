#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"
#include "softbus_adapter.h"
#include "nlohmann/json.hpp"

#include <map>
#include <mutex>
#include <ctime>
#include <memory>
#include <random>
#include <iostream>

namespace OHOS{
namespace ThingAccessManager{

using DeviceManager = DistributedHardware::DeviceManager;
using json = nlohmann::json;

std::shared_ptr<SoftbusAdapter> SoftbusAdapter::instance_ = nullptr;
std::mutex SoftbusAdapter::softbusAdapterMutex_;

const std::string SOFTBUS_PKG_NAME = "khos.thingaccessmanager.softbusadapter";
const std::string SOFTBUS_SESSION_NAME = "khos.thingaccessmanager.softbusadapter";


void AccessDeviceStateCallback::OnDeviceOnline(const DmDeviceInfo& deviceInfo)
{
    SoftbusAdapter::GetInstance()->OnDeviceOnline(deviceInfo);
}

void AccessDeviceStateCallback::OnDeviceOffline(const DmDeviceInfo& deviceInfo)
{
    SoftbusAdapter::GetInstance()->OnDeviceOffline(deviceInfo);
}

void AccessDeviceStateCallback::OnDeviceChanged(const DmDeviceInfo& deviceInfo)
{
    SoftbusAdapter::GetInstance()->OnDeviceChanged(deviceInfo);
}

void AccessDeviceStateCallback::OnDeviceReady(const DmDeviceInfo& deviceInfo)
{
    SoftbusAdapter::GetInstance()->OnDeviceReady(deviceInfo);
}


int32_t AccessSessionListener::OnSessionOpenedStatic(int sessionId, int result)
{
    return SoftbusAdapter::GetInstance()->OnSessionOpened(sessionId,result);
}

void AccessSessionListener::OnSessionClosedStatic(int sessionId)
{
    SoftbusAdapter::GetInstance()->OnSessionClosed(sessionId);
}

void AccessSessionListener::OnBytesReceivedStatic(int sessionId, const void* data, unsigned int dataLen)
{
    SoftbusAdapter::GetInstance()->OnBytesReceived(sessionId,data,dataLen);
}

void AccessSessionListener::OnStreamReceivedStatic(int sessionId, const StreamData* data, const StreamData* ext,
                                                   const StreamFrameInfo* param)
{
    SoftbusAdapter::GetInstance()->OnStreamReceived(sessionId,data,ext,param);
}

void AccessSessionListener::OnMessageReceivedStatic(int sessionId, const void* data, unsigned int dataLen)
{
    SoftbusAdapter::GetInstance()->OnMessageReceived(sessionId,data,dataLen);
}

void AccessSessionListener::OnQosEventStatic(int sessionId, int eventId, int tvCount, const QosTv* tvList)
{
    SoftbusAdapter::GetInstance()->OnQosEvent(sessionId,eventId,tvCount,tvList);
}


SoftbusAdapter::SoftbusAdapter()
{
    accessSessionListener_.OnSessionOpened = AccessSessionListener::OnSessionOpenedStatic;
    accessSessionListener_.OnSessionClosed = AccessSessionListener::OnSessionClosedStatic;
    accessSessionListener_.OnBytesReceived = AccessSessionListener::OnBytesReceivedStatic;
    accessSessionListener_.OnMessageReceived = AccessSessionListener::OnMessageReceivedStatic;
    accessSessionListener_.OnQosEvent = AccessSessionListener::OnQosEventStatic;
}

SoftbusAdapter::~SoftbusAdapter()
{

}

std::shared_ptr<SoftbusAdapter> SoftbusAdapter::GetInstance()
{    
    if(instance_ == nullptr){
        std::unique_lock<std::mutex> lk(SoftbusAdapter::softbusAdapterMutex_);
        if(instance_ == nullptr)
            instance_.reset(new SoftbusAdapter());
    }
    return instance_;
}

int32_t SoftbusAdapter::EnableSoftbus()
{
    LOGI(SERVICE,"SoftbusAdapter::EnableSoftbus in");

    if(enable_){
        return EM_ERR_OK;
    }

    //初始化DeviceManager
    int32_t ret = EM_ERR_FAILED;
    int32_t count = 10;
    do{
        ret = DeviceManager::GetInstance().InitDeviceManager(SOFTBUS_PKG_NAME,std::make_shared<AccessDmInitCallback>());
        if(ret == EM_ERR_OK){
            break;
        }
        count--;
    }while(ret != EM_ERR_OK && count > 0);

    if(ret != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::EnableSoftbus init device manager failed");
        enable_ = false;
        return EM_ERR_FAILED;
    }

    //注册回调
    std::shared_ptr<AccessDeviceStateCallback> cb = std::make_shared<AccessDeviceStateCallback>();
    DeviceManager::GetInstance().RegisterDevStateCallback(SOFTBUS_PKG_NAME,"",cb);

    //获取设备信息
    if(GetLocalDeviceId() != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::EnableSoftbus get local deviceId failed");
        return EM_ERR_FAILED;
    }

    enable_ = true;
    return EM_ERR_OK;
}

int32_t SoftbusAdapter::CreateSoftbusSessionServer()
{
    LOGI(SERVICE,"SoftbusAdapter::CreateSoftbusSessionServer in");
    
    int32_t ret = EM_ERR_OK;
    if(!enable_){
        LOGE(SERVICE,"SoftbusAdapter::CreateSoftbusSessionServer softbus is not enabled");
        return EM_ERR_FAILED;
    }

    ret = CreateSessionServer(SOFTBUS_PKG_NAME.c_str(),SOFTBUS_SESSION_NAME.c_str(),&accessSessionListener_);
    if(ret != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::CreateSoftbusSessionServer CreateSessionServer failed, ret = %{public}d",ret);
        return EM_ERR_FAILED;
    }

    //获取在线节点基本信息
    std::vector<DmDeviceInfo> deviceList;
    ret =  DeviceManager::GetInstance().GetTrustedDeviceList(SOFTBUS_PKG_NAME,"",deviceList);
    if(ret != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::CreateSoftbusSessionServer GetTrustedDeviceList failed, ret = %{public}d",ret);
        return EM_ERR_FAILED;
    }
    LOGI(SERVICE,"SoftbusAdapter::CreateSoftbusSessionServer onlineNum = %{public}zu",deviceList.size());

    for(DmDeviceInfo& info : deviceList){
        LOGD(SERVICE,"SoftbusAdapter::CreateSoftbusSessionServer deviceId = %{public}s, networkId = %{public}s",
             info.deviceId, info.networkId);
        HandleSoftbusDeviceOnline(info.deviceId,info.networkId);
    }
    return 0;
}

int32_t SoftbusAdapter::RemoveSoftbusSessionServer()
{
    LOGI(SERVICE,"SoftbusAdapter::RemoveSoftbusSessionServer in");
    int32_t ret = RemoveSessionServer(SOFTBUS_PKG_NAME.c_str(),SOFTBUS_SESSION_NAME.c_str());
    if(ret != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::RemoveSoftbusSessionServer remove session server failed, ret = %{public}d",ret);
        return EM_ERR_FAILED;
    }
    return EM_ERR_OK;
}

int32_t SoftbusAdapter::OpenSoftbusSession(const std::string &remoteDeviceId, int32_t &sessionId)
{
    LOGI(SERVICE,"SoftbusAdapter::OpenSoftbusSession in");
    int32_t ret = EM_ERR_OK;

    auto iter = onlineDeviceMap_.find(remoteDeviceId);
    if(iter == onlineDeviceMap_.end()){
        LOGE(SERVICE,"SoftbusAdapter::OpenSoftbusSession cannot find networkId");
        return EM_ERR_FAILED;
    }
    std::string remoteNetworkId = onlineDeviceMap_[remoteDeviceId];

    LOGD(SERVICE,"SoftbusAdapter::OpenSoftbusSession remoteDeviceId = %{public}s, remoteNetworkId = %{public}s",
         remoteDeviceId.c_str(), remoteNetworkId.c_str());

    std::unique_lock<std::mutex> sessionOpenLock(sessionOpenMutex_);
    SessionAttribute attr = {0};
    attr.dataType = TYPE_BYTES;
    int32_t sId = OpenSession(SOFTBUS_PKG_NAME.c_str(),SOFTBUS_SESSION_NAME.c_str(),remoteNetworkId.c_str(),"",&attr);
    if(sId < 0){
        LOGE(SERVICE,"SoftbusAdapter::OpenSoftbusSession open session failed, sId = %{public}d", sId);
        return EM_ERR_FAILED;
    }
    
    if(IsSessionExisted(sId)){
        sessionId = sId;
        LOGD(SERVICE,"SoftbusAdapter::OpenSoftbusSession sessionId has already existed, sessionId = %{public}d", sessionId);
        return ret;
    }

    std::cv_status status = sessionCondition_.wait_for(sessionOpenLock,std::chrono::milliseconds(SOFTBUS_TIMEOUT));
    if(status == std::cv_status::timeout){
        LOGE(SERVICE,"SoftbusAdapter::OpenSoftbusSession open session failed, check OnSessionOpened");
        return EM_ERR_FAILED;
    }

    sessionId = sId;
    return ret;
}

int32_t SoftbusAdapter::CloseSoftbusSession(int32_t sessionId)
{
    LOGI(SERVICE,"SoftbusAdapter::CloseSoftbusSession in");
    CloseSession(sessionId);

    std::unique_lock<std::mutex> lk(sessionIdMutex_);

    return EM_ERR_OK;
}

int32_t SoftbusAdapter::SendData(int32_t sessionId, const std::string& data, std::string& requestId)
{
    LOGI(SERVICE,"SoftbusAdapter::SendData in");

    //requestId为空则生成，否则沿用之前的
    if(requestId.size() == 0){
        requestId = GenerateMessageId();
    }

    json dataJson;
    std::string dataStr;
    dataJson["data"] = data; 
    dataJson["requestId"] = requestId;
    dataStr = dataJson.dump();
    size_t length = dataStr.size();
    void* sendDataPtr = (void*)dataStr.c_str();

    return SendBytes(sessionId,sendDataPtr,length);
}

int32_t SoftbusAdapter::RegisterAdapterListener(const std::string& pluginName, const std::shared_ptr<SoftbusAdapterListener>& listener)
{
    LOGD(SERVICE,"SoftbusAdapter::RegisterAdapterListener in");
    auto iter = adapterListenerMap_.find(pluginName);
    if(iter != adapterListenerMap_.end()){
        LOGW(SERVICE,"SoftbusAdapter::RegisterAdapterListener listener has already registered,pluginName = %{public}s",pluginName.c_str());
        return EM_ERR_OK;
    }

    adapterListenerMap_[pluginName] = listener;
    return EM_ERR_OK;
}

int32_t SoftbusAdapter::UnRegisterAdapterListener(const std::string& pluginName)
{
    adapterListenerMap_.erase(pluginName);
    return EM_ERR_OK;
}

int32_t SoftbusAdapter::GetSessionIdByDeviceId(const std::string& deviceId, int32_t& sessionId)
{
    LOGD(SERVICE,"SoftbusAdapter::GetSessionIdFromDeviceId in");
    auto networkIter = onlineDeviceMap_.find(deviceId);
    if(networkIter == onlineDeviceMap_.end()){
        LOGE(SERVICE,"SoftbusAdapter::GetSessionIdFromDeviceId can not find networkId, deviceId = %{public}s", deviceId.c_str());
        return EM_ERR_FAILED;
    }

    std::string networkId = networkIter->second;
    auto sessionIter = sessionIdMap_.find(networkId);
    if(sessionIter == sessionIdMap_.end() || sessionIter->second.size() == 0){
        LOGE(SERVICE,"SoftbusAdapter::GetSessionIdFromDeviceId can not find sessionId, deviceId = %{public}s, networkId = %{public}s",
             deviceId.c_str(), networkId.c_str());
        return EM_ERR_FAILED;
    }
    
    sessionId = *(sessionIter->second.begin());
    return EM_ERR_OK;
}

bool SoftbusAdapter::IsSessionExisted(int32_t sessionId)
{
    LOGI(SERVICE,"SoftbusAdapter::IsSessionExisted in");
    for(auto& iter : sessionIdMap_) {
        if(iter.second.find(sessionId) != iter.second.end()){
            return true;
        }
    }

    return false;
}

void SoftbusAdapter::GetLocalDeviceInfo(DeviceInfo& deviceInfo)
{
    deviceInfo.deviceId = localDeviceId_;
    deviceInfo.networkId = localNetworkId_;
}

void SoftbusAdapter::OnDeviceOnline(const DmDeviceInfo& deviceInfo)
{
    LOGD(SERVICE,"SoftbusAdapter::OnDeviceOnline in");
    LOGD(SERVICE,"SoftbusAdapter::OnDeviceOnline deviceId = %{public}s,deviceName = %{public}s,networkId = %{public}s",
         deviceInfo.deviceId,deviceInfo.deviceName,deviceInfo.networkId);
    HandleSoftbusDeviceOnline(deviceInfo.deviceId, deviceInfo.networkId);
}

void SoftbusAdapter::OnDeviceOffline(const DmDeviceInfo& deviceInfo)
{
    LOGD(SERVICE,"SoftbusAdapter::OnDeviceOffline in");
    HandleSoftbusDeviceOffline(deviceInfo.deviceId,deviceInfo.networkId);
}

void SoftbusAdapter::OnDeviceChanged(const DmDeviceInfo& deviceInfo)
{
    LOGD(SERVICE,"SoftbusAdapter::OnDeviceReady in");
}

void SoftbusAdapter::OnDeviceReady(const DmDeviceInfo& deviceInfo)
{
    LOGD(SERVICE,"SoftbusAdapter::OnDeviceReady in");
}

int32_t SoftbusAdapter::OnSessionOpened(int sessionId, int result)
{
    LOGD(SERVICE,"SoftbusAdapter::OnSessionOpened in");

    int32_t ret = EM_ERR_OK;
    if(result != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::OnSessionOpened open session failed, result = %{public}d", result);
        return EM_ERR_FAILED;
    }

    //get networkId by sessionId
    char networkId[65] = {0};
    ret = GetPeerDeviceId(sessionId, networkId, sizeof(networkId));
    if (ret != 0) {
        LOGE(SERVICE,"SoftbusAdapter::OnSessionOpened get networkId failed, sessionId = %{public}d, ret = %{public}d", 
             sessionId, ret);
        return -1;
    }

    std::unique_lock<std::mutex> lk(sessionIdMutex_);
    std::string networkIdStr(networkId,64);
    sessionIdMap_[networkIdStr].insert(sessionId);
    LOGI(SERVICE,"SoftbusAdapter::OnSessionOpened sessionId = %{public}d, networkId = %{public}s", sessionId, networkIdStr.c_str());
    sessionCondition_.notify_all();
    
    return EM_ERR_OK;
}

void SoftbusAdapter::OnSessionClosed(int sessionId)
{
    LOGD(SERVICE,"SoftbusAdapter::OnSessionClosed in");
    
    std::unique_lock<std::mutex> lk(sessionIdMutex_);
    for(auto& iter : sessionIdMap_){
        if(iter.second.find(sessionId) != iter.second.end()){
            iter.second.erase(sessionId);
        }
    }
}

void SoftbusAdapter::OnBytesReceived(int sessionId, const void* data, unsigned int dataLen)
{
    LOGD(SERVICE,"SoftbusAdapter::OnBytesReceived in");

    std::string dataStr = std::string(static_cast<const char*>(data),dataLen);
    std::string requestId;
    std::string recvData;
    
    LOGD(SERVICE,"SoftbusAdapter::OnBytesReceived dataStr = %{public}s",dataStr.c_str());

    try {
        json dataJson = nlohmann::json::parse(dataStr);
        if(dataJson.contains("requestId"))
            requestId = dataJson["requestId"];
        if(dataJson.contains("requestId"))
            recvData = dataJson["data"];
    } catch (nlohmann::detail::exception& e) {
        LOGE(SERVICE, "PortProxyHandler::ModbusInstIssued errmsg = %{public}s.", e.what());
        return;
    }

    if(requestId == "" || recvData == ""){
        LOGD(SERVICE,"SoftbusAdapter::OnBytesReceived recvData or requestId is empty");
        return;
    }

    LOGD(SERVICE,"SoftbusAdapter::OnBytesReceived receive data = %{public}s, requestId = %{public}s",recvData.c_str(),requestId.c_str());

    for(auto& iter : adapterListenerMap_){
        if(iter.second == nullptr){
            LOGW(SERVICE,"SoftbusAdapter::OnBytesReceived adapterListener is nullptr");
            continue;
        }
        iter.second->OnSoftbusDataReceived(sessionId,recvData,requestId);
    }
}

void SoftbusAdapter::OnStreamReceived(int sessionId, const StreamData* data, const StreamData* ext,
     const StreamFrameInfo* param)
{
    LOGD(SERVICE,"SoftbusAdapter::OnStreamReceived sessionId: %{public}d.",sessionId);
}

void SoftbusAdapter::OnMessageReceived(int sessionId, const void* data, unsigned int dataLen)
{
    LOGD(SERVICE,"SoftbusAdapter::OnMessageReceived sessionId: %{public}d.",sessionId);
}

void SoftbusAdapter::OnQosEvent(int sessionId, int eventId, int tvCount, const QosTv* tvList)
{
    LOGD(SERVICE,"SoftbusAdapter::OnQosEvent sessionId: %{public}d.",sessionId);
}

int32_t SoftbusAdapter::GetLocalDeviceId()
{
    LOGI(SERVICE,"SoftbusAdapter::GetLocalDeviceId in");
    int32_t ret = EM_ERR_OK;

    DmDeviceInfo deviceInfo;
    ret = DeviceManager::GetInstance().GetLocalDeviceInfo(SOFTBUS_PKG_NAME,deviceInfo);
    if(ret != EM_ERR_OK){
        LOGE(SERVICE,"SoftbusAdapter::GetLocalDeviceId get local device info failed");
        return EM_ERR_FAILED;
    }
    
    localDeviceId_ = std::string(deviceInfo.deviceId);
    localNetworkId_ = std::string(deviceInfo.networkId);
    LOGD(SERVICE,"SoftbusAdapter::GetLocalDeviceId localNetworkId = %{public}s, localDeviceId = %{public}s",
         localNetworkId_.c_str(), localDeviceId_.c_str());
    return ret;
}

void SoftbusAdapter::HandleSoftbusDeviceOnline(const std::string& deviceId,const std::string& networkId)
{
    LOGI(SERVICE,"SoftbusAdapter::HandleSoftbusDeviceOnline in");

    if(networkId.size() == 0){
        LOGE(SERVICE,"SoftbusAdapter::HandleSoftbusDeviceOnline networkId is empty");
        return;
    }

    std::unique_lock<std::mutex> lk(onlineDeviceMutex_);
    onlineDeviceMap_[deviceId] = networkId;
}

void SoftbusAdapter::HandleSoftbusDeviceOffline(const std::string& deviceId, const std::string& networkId)
{
    LOGI(SERVICE,"SoftbusAdapter::HandleSoftbusDeviceOffline in");

    std::unique_lock<std::mutex> lk(onlineDeviceMutex_);
    std::unique_lock<std::mutex> slk(sessionIdMutex_);

    if(networkId != onlineDeviceMap_[deviceId])
            LOGW(SERVICE,"SoftbusAdapter::HandleSoftbusDeviceOffline deviceId = %{public}s, networkIdInMap = %{public}s, networkId = %{public}s",
                 deviceId.c_str(), onlineDeviceMap_[deviceId].c_str(), networkId.c_str());
    onlineDeviceMap_.erase(deviceId);
    sessionIdMap_.erase(networkId);
}

std::string SoftbusAdapter::GenerateMessageId()
{
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
    std::string timestampStr = std::to_string(ms);
    timestampStr = std::string(13 - timestampStr.length(), '0') + timestampStr;
    thread_local std::random_device rd;
    thread_local std::mt19937 gen(rd());
    thread_local std::uniform_int_distribution<> dis(0, 999999);
    std::string randomStr = std::to_string(dis(gen));
    randomStr = std::string(6 - randomStr.length(), '0') + randomStr;
    return timestampStr + randomStr;
}

} // namespace ThingAccessManager
} // namespace OHOS