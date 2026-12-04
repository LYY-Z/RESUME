#ifndef TAM_MQTT_ADAPTER_CALLBACK_H
#define TAM_MQTT_ADAPTER_CALLBACK_H

#include <iostream>
#include "iota_init.h"

namespace OHOS {
namespace ThingAccessManager {

class MQTTAdapterCallback final {
public:
    static void OnConnectSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnConnectFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnDisconnectSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnDisconnectFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnConnectionLost(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnSubscribeSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnSubscribeFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnPublishSuccess(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnPublishFailure(EN_IOTA_MQTT_PROTOCOL_RSP *rsp);
    static void OnDeviceMessage(char *topic, char *msg);
};

}
}



#endif