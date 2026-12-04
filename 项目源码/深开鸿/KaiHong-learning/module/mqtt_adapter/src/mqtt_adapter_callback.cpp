#include <iostream>
#include <thread>
#include "mqtt_adapter.h"
#include "mqtt_adapter_callback.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"

namespace OHOS {
namespace ThingAccessManager{

void MQTTAdapterCallback::OnConnectSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_CONNECT_SUCCESS, rsp);
}

void MQTTAdapterCallback::OnConnectFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_CONNECT_FAILURE, rsp);
}

void MQTTAdapterCallback::OnDisconnectSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_DISCONNECT_SUCCESS, rsp);
}

void MQTTAdapterCallback::OnDisconnectFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_DISCONNECT_FAILURE, rsp);
}

void MQTTAdapterCallback::OnConnectionLost(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_CONNECTION_LOST, rsp);
}

void MQTTAdapterCallback::OnSubscribeSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_PUBLISH_SUCCESS, rsp);
}

void MQTTAdapterCallback::OnSubscribeFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_PUBLISH_FAILURE, rsp);
}

void MQTTAdapterCallback::OnPublishSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_SUBSCRIBE_SUCCESS, rsp);
}

void MQTTAdapterCallback::OnPublishFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp)
{
    MQTTAdapter::GetInstance()->HandleSettingCallback(EN_IOTA_CALLBACK_SUBSCRIBE_FAILURE, rsp);
}

void MQTTAdapterCallback::OnDeviceMessage(char *topic, char *msg)
{
    if(topic == nullptr || msg == nullptr) {
        return;
    }
    std::string recvTopic = std::string(topic);
    std::string recvMsg = std::string(msg);
    LOGD(SERVICE, "receive message, topic:%{public}s, msg:%{public}s", recvTopic.c_str(), recvMsg.c_str());
    std::thread msgThread(
        [recvTopic, recvMsg] { MQTTAdapter::GetInstance()->HandleMsg(recvTopic, recvMsg); });
    msgThread.detach();
    return;
}

}
}