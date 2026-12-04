#ifndef TAM_MQTT_ADAPTER_H
#define TAM_MQTT_ADAPTER_H

#include <algorithm>
#include <iostream>
#include <chrono>
#include <mutex>
#include <shared_mutex>
#include <set>
#include <atomic>
#include <ranges>
#include "iota_init.h"
#include "nlohmann/json.hpp"
#include "event_runner.h"
#include "event_handler.h"
#include "mqtt_adapter_callback.h"

namespace OHOS {
namespace ThingAccessManager {
using json = nlohmann::json;
using MsgHandlerCallback = std::function<void(const std::string&, const std::string&)>;
using TimeStamp = std::chrono::system_clock::time_point;

class MQTTAdapter {
public:
    ~MQTTAdapter() = default;

    static std::shared_ptr<MQTTAdapter> GetInstance();

    int32_t Init();

    int32_t Register(const std::string& bundleName, const MsgHandlerCallback& cb);

    int32_t UnRegister(const std::string& bundleName);

    int32_t SubscribeTopics(const std::string& bundleName, const std::vector<std::string>& topics);

    int32_t UnSubscribeTopics(const std::string& bundleName, const std::vector<std::string>& topics);

    int32_t ReportMsg(const std::string& bundleName, const std::string& topic, const std::string& msg);

    void HandleSettingCallback(EN_IOTA_CALLBACK_SETTING code, const EN_IOTA_MQTT_PROTOCOL_RSP *rsp);

    void HandleMsg(const std::string& topic, const std::string& msg);

    bool IsConnected();

private:
    MQTTAdapter() = default;

    MQTTAdapter(const MQTTAdapter&) = delete;

    MQTTAdapter& operator=(const MQTTAdapter&) = delete;

    int32_t Connect();

    int32_t DisConnect();
    
    void StartReconnect();

    void StopReconnect();

    void RegisterMQTTCallback();

    void SubscribeMQTTTopics(const std::vector<std::string>& topics);

private:
    using SettingCallbackFunc = void (*)(EN_IOTA_MQTT_PROTOCOL_RSP *);
    std::map<EN_IOTA_CALLBACK_SETTING, SettingCallbackFunc> IotConnetCallbackMap_{
        {EN_IOTA_CALLBACK_CONNECT_SUCCESS, &MQTTAdapterCallback::OnConnectSuccess},
        {EN_IOTA_CALLBACK_CONNECT_FAILURE, &MQTTAdapterCallback::OnConnectFailure},
        {EN_IOTA_CALLBACK_DISCONNECT_SUCCESS, &MQTTAdapterCallback::OnDisconnectSuccess},
        {EN_IOTA_CALLBACK_DISCONNECT_FAILURE, &MQTTAdapterCallback::OnDisconnectFailure},
        {EN_IOTA_CALLBACK_CONNECTION_LOST, &MQTTAdapterCallback::OnConnectionLost},
        {EN_IOTA_CALLBACK_PUBLISH_SUCCESS, &MQTTAdapterCallback::OnSubscribeSuccess},
        {EN_IOTA_CALLBACK_PUBLISH_FAILURE, &MQTTAdapterCallback::OnSubscribeFailure},
        {EN_IOTA_CALLBACK_SUBSCRIBE_SUCCESS, &MQTTAdapterCallback::OnPublishSuccess},
        {EN_IOTA_CALLBACK_SUBSCRIBE_FAILURE, &MQTTAdapterCallback::OnPublishFailure},
    };

    std::map<EN_IOTA_CALLBACK_SETTING, std::string> IotaCallbackErrorMap_{
        {EN_IOTA_CALLBACK_CONNECT_SUCCESS, "connect success"},
        {EN_IOTA_CALLBACK_CONNECT_FAILURE, "connect failure"},
        {EN_IOTA_CALLBACK_DISCONNECT_SUCCESS, "disconnect success"},
        {EN_IOTA_CALLBACK_DISCONNECT_FAILURE, "disconnect failure"},
        {EN_IOTA_CALLBACK_CONNECTION_LOST, "connection lost"},
        {EN_IOTA_CALLBACK_PUBLISH_SUCCESS, "publish success"},
        {EN_IOTA_CALLBACK_PUBLISH_FAILURE, "publish failure"},
        {EN_IOTA_CALLBACK_SUBSCRIBE_SUCCESS, "subscribe success"},
        {EN_IOTA_CALLBACK_SUBSCRIBE_FAILURE, "subscribe failure"},
    };

private:
    static std::mutex instanceMutex_;
    static std::shared_ptr<MQTTAdapter> instance_;

    std::shared_mutex adapterMutex_;
    std::map<std::string, MsgHandlerCallback> subscribers_; // <bundleName, MsgHandlerCallback>
    std::map<std::string, std::set<std::string>> subscribeTopics_; // <topic, bundleName>
    std::shared_ptr<AppExecFwk::EventHandler> reconnHandler_ {nullptr};
    std::shared_ptr<AppExecFwk::EventHandler> msgHandler_ {nullptr};
    std::atomic_bool isConnected_ {false};
    std::atomic_bool isDisConnected_ {false};
    std::atomic_bool isParamInit_ {false};
};

}
}
#endif