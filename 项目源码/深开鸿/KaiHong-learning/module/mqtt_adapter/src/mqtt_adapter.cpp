#include "mqtt_adapter.h"
#include "iota_cfg.h"
#include "iota_login.h"
#include "iota_datatrans.h"
#include "iota_error_type.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"

namespace OHOS {
namespace ThingAccessManager {

namespace {
    const std::string UA_IOT_SDK_WORKPATH = ".";
    const std::string MQTT_BROKER_HOST = "localhost";
    const int32_t MQTT_BROKER_PORT = 1883;
    const std::string MQTT_USER_NAME = "thingaccess";
    const std::string MQTT_PASSWORD = "thingaccess";
    const int32_t MQTT_ADAPTER_KEEP_ALIVE_SECOND = 10;
    const int32_t MQTT_ADAPTER_ALIVE_SECOND = 30;
    const std::string RECONNECT_MQTT_CONNECT_TASK_NAME = "ReConnectMQTTAdapterTask";
    const std::string SEND_MSG_TASK_NAME = "SendMQTTMsgTask";
    const std::string MQTT_DEVICE_ID = "tam_mqtt";
    const int32_t VALID_TOKEN = 0;
}

std::mutex MQTTAdapter::instanceMutex_;
std::shared_ptr<MQTTAdapter> MQTTAdapter::instance_ = nullptr;

std::shared_ptr<MQTTAdapter> MQTTAdapter::GetInstance()
{
    if(instance_ == nullptr) {
        std::unique_lock<std::mutex> lk(instanceMutex_);
        if (instance_ == nullptr) {
            instance_.reset(new MQTTAdapter());
        }
    }
    return instance_;
}

int32_t MQTTAdapter::Init()
{
    LOGD(SERVICE, "enter");
    int32_t ret = EM_ERR_OK;
    if(isConnected_.load()) {
        return EM_ERR_OK;
    }
    if(reconnHandler_ == nullptr) {
        auto runner = AppExecFwk::EventRunner::Create("MQTTAdapterReconnRunner");
        reconnHandler_ = std::make_shared<AppExecFwk::EventHandler>(runner);
    }
    if(msgHandler_ == nullptr) {
        auto runner = AppExecFwk::EventRunner::Create("MQTTAdapterMsgRunner");
        msgHandler_ = std::make_shared<AppExecFwk::EventHandler>(runner);
    }

    if(!isParamInit_.load(std::memory_order_acquire)) {
        ret = IOTA_Init(const_cast<char *>(UA_IOT_SDK_WORKPATH.data()));
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_Init failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }

        ret = IOTA_ConfigSetStr(EN_IOTA_CFG_MQTT_ADDR, const_cast<char *>(MQTT_BROKER_HOST.c_str()));
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr host failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }
        
        ret = IOTA_ConfigSetUint(EN_IOTA_CFG_MQTT_PORT, MQTT_BROKER_PORT);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr port failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }

        ret = IOTA_ConfigSetStr(EN_IOTA_CFG_DEVICEID, const_cast<char *>(MQTT_USER_NAME.c_str()));
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr username failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }

        ret = IOTA_ConfigSetStr(EN_IOTA_CFG_DEVICESECRET, const_cast<char *>(MQTT_PASSWORD.c_str()));
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr password failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }

        ret = IOTA_ConfigSetUint(EN_IOTA_CFG_AUTH_MODE, EN_IOTA_CFG_AUTH_MODE_SECRET);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr auth mode failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }

        ret = IOTA_ConfigSetStr(EN_IOTA_CFG_PROCUCT_DEVICEID, const_cast<char *>(MQTT_DEVICE_ID.c_str()));
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr device id failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }

        ret = IOTA_ConfigSetStr(EN_IOTA_CFG_KEEP_ALIVE_TIME, const_cast<char *>(std::to_string(MQTT_ADAPTER_ALIVE_SECOND).c_str()));
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "IOTA_ConfigSetStr alive time failed, ret:%{public}d", ret);
            return EM_ERR_CONNECT_FAILED;
        }
        isParamInit_.store(true, std::memory_order_release);
    }

    ret = Connect();
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "Connect failed, ret:%{public}d", ret);
        return ret;
    }

    RegisterMQTTCallback();
    return EM_ERR_OK;
}

int32_t MQTTAdapter::Connect()
{
    LOGD(SERVICE, "enter");
    isDisConnected_.store(false);
    int32_t ret = IOTA_Connect();
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "IOTA_Connect failed, ret:%{public}d", ret);
        return EM_ERR_CONNECT_FAILED;
    }
    return EM_ERR_OK;
}

int32_t MQTTAdapter::DisConnect()
{
    if(isDisConnected_.load()) {
        LOGW(SERVICE, "already disconnected");
        return EM_ERR_OK;
    }
    isDisConnected_.store(true);
    int32_t ret = IOTA_DisConnect();
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "IOTA_DisConnect failed, ret:%{public}d", ret);
    }
    IOTA_UnRegisterDeviceMessageCallback();
    ret = IOTA_Destroy();
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "IOTA_Destroy failed, ret:%{public}d", ret);
    }
    return EM_ERR_OK;
}

void MQTTAdapter::StartReconnect()
{
    LOGD(SERVICE, "enter");
    if(!isConnected_.load() && reconnHandler_ != nullptr) {
        reconnHandler_->PostTask([this] {
            Connect();
        }, RECONNECT_MQTT_CONNECT_TASK_NAME, MQTT_ADAPTER_KEEP_ALIVE_SECOND * 1000);
    }
}

void MQTTAdapter::StopReconnect()
{
    LOGD(SERVICE, "enter");
    if (reconnHandler_ != nullptr) {
        reconnHandler_->RemoveTask(RECONNECT_MQTT_CONNECT_TASK_NAME);
        reconnHandler_ = nullptr;
    }
}

int32_t MQTTAdapter::Register(const std::string& bundleName, const MsgHandlerCallback& cb)
{
    LOGD(SERVICE, "enter");
    std::unique_lock<std::shared_mutex> lk(adapterMutex_);
    auto iter = subscribers_.find(bundleName);
    if(iter != subscribers_.end()) {
        LOGE(SERVICE, "bundleName:%{public}s already registered", bundleName.c_str());
        return EM_ERR_DUPLICATE_REGISTRATION;
    }
    if(cb == nullptr) {
        LOGE(SERVICE, "cb is nullptr");
        return EM_ERR_NULLPTR;
    }
    subscribers_.insert(std::make_pair(bundleName, cb));
    return EM_ERR_OK;
}

int32_t MQTTAdapter::UnRegister(const std::string& bundleName)
{
    LOGD(SERVICE, "enter");
    std::unique_lock<std::shared_mutex> lk(adapterMutex_);
    auto iter = subscribers_.find(bundleName);
    if(iter == subscribers_.end()) {
        LOGW(SERVICE, "bundleName:%{public}s not registered", bundleName.c_str());
        return EM_ERR_OK;
    }
    for(auto stIter = subscribeTopics_.begin(); stIter != subscribeTopics_.end();){
        stIter->second.erase(bundleName);
        if(stIter->second.empty()) {
            stIter = subscribeTopics_.erase(stIter);
        } else {
            stIter++;
        }
    } 
    subscribers_.erase(iter);
    if(subscribers_.empty()) {
        DisConnect();
        if(msgHandler_ != nullptr) {
            msgHandler_->RemoveAllEvents();
            msgHandler_ = nullptr;
        }
    }
    return EM_ERR_OK;
}

int32_t MQTTAdapter::SubscribeTopics(const std::string& bundleName, const std::vector<std::string>& topics)
{
    LOGD(SERVICE, "enter");
    std::unique_lock<std::shared_mutex> lk(adapterMutex_);
    if(bundleName.empty() || topics.empty()) {
        LOGE(SERVICE, "bundleName or topics is empty");
        return EM_ERR_FAILED;
    }
    auto iter = subscribers_.find(bundleName);
    if(iter == subscribers_.end()) {
        LOGE(SERVICE, "bundle not registered, bundleName:%{public}s", bundleName.c_str());
        return EM_ERR_REGISTERED_FAILED;
    }
    for(const std::string& topic : topics) {
        subscribeTopics_[topic].insert(bundleName);   
    }
    
    if(isConnected_.load()) {
        SubscribeMQTTTopics(topics);
    }
    LOGD(SERVICE, "end");
    return EM_ERR_OK;
}

int32_t MQTTAdapter::UnSubscribeTopics(const std::string& bundleName, const std::vector<std::string>& topics)
{
    LOGD(SERVICE, "enter");
    // int32_t ret = EM_ERR_OK;
    std::unique_lock<std::shared_mutex> lk(adapterMutex_);
    if(bundleName.empty() || topics.empty()) {
        LOGE(SERVICE, "bundleName or topics is empty");
        return EM_ERR_FAILED;
    }
    auto iter = subscribers_.find(bundleName);
    if(iter == subscribers_.end()) {
        LOGE(SERVICE, "bundle not registered, bundleName:%{public}s", bundleName.c_str());
        return EM_ERR_REGISTERED_FAILED;
    }
    for(const std::string& topic : topics) {
        // ret = IOTA_SubscribeTopic(topic.c_str(), 0);
        // if(ret != EM_ERR_OK){
        //     LOGE(SERVICE, "IOTA_SubscribeTopic failed, topic:%{public}s, ret:%{public}d", topic.c_str(), ret);
        //     continue;
        // }
        subscribeTopics_[topic].erase(bundleName);
        if(subscribeTopics_[topic].empty()) {
            subscribeTopics_.erase(topic);
        }
    }
    return EM_ERR_OK;
}

int32_t MQTTAdapter::ReportMsg(const std::string& bundleName, const std::string& topic, const std::string& msg)
{
    LOGD(SERVICE, "enter");
    int32_t ret = EM_ERR_OK;
    std::unique_lock<std::shared_mutex> lk(adapterMutex_);
    if(bundleName.empty() || topic.empty() || msg.empty()) {
        LOGE(SERVICE, "bundleName or topics or msg is empty");
        return EM_ERR_FAILED;
    }
    auto iter = subscribers_.find(bundleName);
    if(iter == subscribers_.end()) {
        LOGE(SERVICE, "bundle not registered, bundleName:%{public}s", bundleName.c_str());
        return EM_ERR_REGISTERED_FAILED;
    }
    ret = IOTA_DeviceInfoReport(const_cast<char *>(topic.data()), const_cast<char *>(msg.data()));
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "IOTA_DeviceInfoReport failed, ret: %{public}d", ret);
        return EM_ERR_SEND_MSG_FAILED;
    }
    LOGD(SERVICE, "IOTA_DeviceInfoReport success, topic:%{public}s, msg:%{public}s", topic.c_str(), msg.c_str());
    return EM_ERR_OK;
}

void MQTTAdapter::HandleMsg(const std::string& topic, const std::string& msg)
{
    LOGD(SERVICE, "enter");
    auto iter = subscribeTopics_.find(topic);
    if(iter == subscribeTopics_.end()) {
        return;
    }
    auto& bundles = iter->second;
    for(const auto& bundleName : bundles) {
        auto msgTask = [this, bundleName, topic, msg]() {
            if(subscribers_[bundleName] != nullptr) {
                subscribers_[bundleName](topic, msg);
            }
        };
        msgHandler_->PostTask(msgTask, SEND_MSG_TASK_NAME);
    }
    return;
}

bool MQTTAdapter::IsConnected()
{
    return isConnected_.load();
}

void MQTTAdapter::HandleSettingCallback(EN_IOTA_CALLBACK_SETTING code, const EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    LOGD(SERVICE, "enter");
    if (rsp != nullptr) {
        LOGD(SERVICE, "code: %{public}d [%{public}s], msg: %{public}s", code, IotaCallbackErrorMap_[code].c_str(), rsp->message);
    } else {
        LOGD(SERVICE, "code: %{public}d [%{public}s]", code, IotaCallbackErrorMap_[code].c_str());
    }
    switch (code) {
        case EN_IOTA_CALLBACK_CONNECT_SUCCESS: {
            isConnected_.store(true);
            std::vector<std::string> topics;
            std::transform(subscribeTopics_.begin(), subscribeTopics_.end(), std::back_inserter(topics),
                [](const auto& pair) { return pair.first; }
            );
            SubscribeMQTTTopics(topics);
            LOGI(SERVICE, "connect success");
            break;
        }
        case EN_IOTA_CALLBACK_CONNECT_FAILURE: {
            isConnected_.store(false);
            LOGW(SERVICE, "connection lost, reconnect ......");
            StartReconnect();
            break;
        }
        case EN_IOTA_CALLBACK_CONNECTION_LOST: {
            isConnected_.store(false);
            LOGW(SERVICE, "connection lost, reconnect ......");
            StartReconnect();
            break;
        }
        case EN_IOTA_CALLBACK_DISCONNECT_SUCCESS: {
            isConnected_.store(false);
            StopReconnect();
            LOGI(SERVICE, "disconnect callback success");
            break;
        }
        case EN_IOTA_CALLBACK_SUBSCRIBE_SUCCESS:
            LOGI(SERVICE, "subscribe success");
            break;
        case EN_IOTA_CALLBACK_SUBSCRIBE_FAILURE:
            LOGW(SERVICE, "subscribe failure");
            break;
        default:
            break;
    }
    return;
}

void MQTTAdapter::RegisterMQTTCallback()
{
    LOGD(SERVICE, "enter");
    for (auto &[k, v] : IotConnetCallbackMap_) {
        IOTA_SetProtocolCallback(k, v);
    }
    IOTA_RegisterDeviceMessageCallback(&MQTTAdapterCallback::OnDeviceMessage);
    return;
}

void MQTTAdapter::SubscribeMQTTTopics(const std::vector<std::string>& topics)
{
    LOGD(SERVICE, "enter");
    for(const std::string& topic : topics) {
        LOGD(SERVICE, "subscribe topic: %{public}s", topic.c_str());
        char* topicBuffer = (char*)malloc(topic.size() + 1);
        std::strcpy(topicBuffer, topic.c_str());
        int32_t token = IOTA_SubscribeTopic(topicBuffer, 1);
        if(token < VALID_TOKEN){
            LOGE(SERVICE, "IOTA_SubscribeTopic failed, topic:%{public}s, token: %{public}d", topic.c_str(), token);
            continue;
        }
    }
    return;
}
}
}