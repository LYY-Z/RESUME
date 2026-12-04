#ifndef TAM_MODBUS_ADAPTER_H
#define TAM_MODBUS_ADAPTER_H

#include "modbus_service.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {
namespace ModbusAdapterConstant {
    const uint32_t MAX_MUTEX_SIZE = 20;
    const uint32_t DEFAULT_TIMEOUT = 2000;
}

using NetStack::ModbusProtocol;
using NetStack::DataOption;

class ModbusAdapter {
public:
    static int32_t RtuRead(const uint32_t portNum, const uint32_t baud, const uint32_t subId, const std::vector<uint32_t>& cmd,
           std::vector<uint16_t>& data, const uint32_t timeout = ModbusAdapterConstant::DEFAULT_TIMEOUT);

    static int32_t RtuWrite(const uint32_t portNum, const uint32_t baud, const uint32_t subId, const std::vector<uint32_t>& cmd,
           const std::vector<uint16_t>& data, const uint32_t timeout = ModbusAdapterConstant::DEFAULT_TIMEOUT);

    static int32_t TcpRead(const std::string& ip, const uint32_t port, const uint32_t subId, const std::vector<uint32_t>& cmd,
           std::vector<uint16_t>& data, const uint32_t timeout = ModbusAdapterConstant::DEFAULT_TIMEOUT);

    static int32_t TcpWrite(const std::string& ip, const uint32_t port, const uint32_t subId, const std::vector<uint32_t>& cmd,
           const std::vector<uint16_t>& data, const uint32_t timeout = ModbusAdapterConstant::DEFAULT_TIMEOUT);

private:
    static int32_t ParseCmd(const uint32_t subId, const std::vector<uint32_t> &cmd, ModbusProtocol protocol, 
           int32_t descriptor, DataOption& dataOption, const uint32_t timeout);

    static uint32_t GetIpIndex(const std::string& ip);

    static uint32_t GetPortIndex(const uint32_t& port);
    
private:
    static std::array<std::mutex, ModbusAdapterConstant::MAX_MUTEX_SIZE> rtuMutexArray_;
    static std::array<std::mutex, ModbusAdapterConstant::MAX_MUTEX_SIZE> tcpMutexArray_;
};
}
}
#endif