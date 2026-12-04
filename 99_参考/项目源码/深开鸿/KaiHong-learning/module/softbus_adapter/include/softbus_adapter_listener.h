#ifndef THING_ACCESS_SOFTBUS_ADAPTER_LISTENER_H
#define THING_ACCESS_SOFTBUS_ADAPTER_LISTENER_H

#include <cstring>
#include <memory>

namespace OHOS{
namespace ThingAccessManager{

class SoftbusAdapterListener {
public: 
    virtual ~SoftbusAdapterListener() = default;

    virtual void OnSoftbusSessionOpened(int32_t sessionId) = 0;

    virtual void OnSoftbusSessionClosed(int32_t sessionId) = 0;

    virtual void OnSoftbusDataReceived(int32_t sessionId, const std::string data, const std::string requestId) = 0;
};

} // ThingAccessManager
} // OHOS

#endif // THING_ACCESS_SOFTBUS_ADAPTER_LISTENER_H