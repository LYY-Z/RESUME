#include <iostream>
#include <mutex>
#include "modbus_adapter.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"

namespace OHOS {
namespace ThingAccessManager {

using namespace ModbusAdapterConstant;
using namespace NetStack;

std::array<std::mutex, MAX_MUTEX_SIZE> ModbusAdapter::tcpMutexArray_;
std::array<std::mutex, MAX_MUTEX_SIZE> ModbusAdapter::rtuMutexArray_;

int32_t ModbusAdapter::RtuRead(const uint32_t portNum, const uint32_t baud, const uint32_t subId, 
        const std::vector<uint32_t>& cmd, std::vector<uint16_t>& data, const uint32_t timeout)
{
    LOGD(SERVICE, "enter");
    uint32_t index = GetPortIndex(portNum);
    std::unique_lock<std::mutex> lk(rtuMutexArray_[index]);
    ModbusProtocol protocol = ModbusProtocol::PROTOCOL_RTU;
    int32_t descriptor = 0;
    DataOption dataOption;
    int32_t ret = EM_ERR_OK;
    ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->OpenModbusRtu(portNum, baud, descriptor);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "open rtu channel failed");
        return EM_ERR_FAILED;
    }
    LOGD(SERVICE, "descriptor: %{public}d", descriptor);
    auto readTask = [&](){
        ret = ParseCmd(subId, cmd, protocol, descriptor, dataOption, timeout);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "parse cmd failed");
            return;
        }
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->ReadOrWriteModbusRtu(dataOption, data);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "operate failed");
            return;
        }
    };
    readTask();
    (void)DelayedSingleton<ModbusServiceImpl>::GetInstance()->CloseModbusRtu(descriptor);
    return ret;
}

int32_t ModbusAdapter::RtuWrite(const uint32_t portNum, const uint32_t baud, const uint32_t subId,
        const std::vector<uint32_t>& cmd, const std::vector<uint16_t>& data, const uint32_t timeout)
{
    LOGD(SERVICE, "enter");
    uint32_t index = GetPortIndex(portNum);
    std::unique_lock<std::mutex> lk(rtuMutexArray_[index]);
    ModbusProtocol protocol = ModbusProtocol::PROTOCOL_RTU;
    std::vector<uint16_t> res;
    int32_t descriptor = 0;
    DataOption dataOption;
    int32_t ret = EM_ERR_OK;
    ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->OpenModbusRtu(portNum, baud, descriptor);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "open rtu channel failed");
        return EM_ERR_FAILED;
    }
    LOGD(SERVICE, "descriptor: %{public}d", descriptor);
    auto writeTask = [&](){
        ret = ParseCmd(subId, cmd, protocol, descriptor, dataOption, timeout);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "parse cmd failed");
            return;
        }
        dataOption.data = data;
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->ReadOrWriteModbusRtu(dataOption, res);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "operate failed");
            return;
        }
    };
    writeTask();
    (void)DelayedSingleton<ModbusServiceImpl>::GetInstance()->CloseModbusRtu(descriptor);
    return ret;
}

int32_t ModbusAdapter::TcpRead(const std::string& ip, const uint32_t port, const uint32_t subId, 
        const std::vector<uint32_t>& cmd, std::vector<uint16_t>& data, const uint32_t timeout)
{
    LOGD(SERVICE, "enter");
    if(ip.empty()) {
        LOGE(SERVICE, "invalid ip");
        return EM_ERR_INVALID_PARAM;
    }
    uint32_t index = GetIpIndex(ip);
    std::unique_lock<std::mutex> lk(tcpMutexArray_[index]);
    ModbusProtocol protocol = ModbusProtocol::PROTOCOL_TCP;
    int32_t descriptor = 0;
    DataOption dataOption;
    int32_t ret = EM_ERR_OK;
    ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->OpenModbusTcp(ip, port, descriptor);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "open tcp channel failed");
        return EM_ERR_FAILED;
    }
    auto readTask = [&]() {
        ret = ParseCmd(subId, cmd, protocol, descriptor, dataOption, timeout);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "parse cmd failed");
            return;
        }
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->ReadOrWriteModbusTcp(dataOption, data);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "operate failed");
            return;
        }
    };
    readTask();
    (void)DelayedSingleton<ModbusServiceImpl>::GetInstance()->CloseModbusTcp(descriptor);
    return ret;
}

int32_t ModbusAdapter::TcpWrite(const std::string& ip, const uint32_t port, const uint32_t subId, 
        const std::vector<uint32_t>& cmd, const std::vector<uint16_t>& data, const uint32_t timeout)
{
    LOGD(SERVICE, "enter");
    if(ip.empty()) {
        LOGE(SERVICE, "invalid ip");
        return EM_ERR_INVALID_PARAM;
    }
    uint32_t index = GetIpIndex(ip);
    std::unique_lock<std::mutex> lk(tcpMutexArray_[index]);
    ModbusProtocol protocol = ModbusProtocol::PROTOCOL_TCP;
    int32_t descriptor = 0;
    DataOption dataOption;
    std::vector<uint16_t> res;
    int32_t ret = EM_ERR_OK;
    ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->OpenModbusTcp(ip, port, descriptor);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "open tcp channel failed");
        return EM_ERR_FAILED;
    }
    auto writeTask = [&](){
        ret = ParseCmd(subId, cmd, protocol, descriptor, dataOption, timeout);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "parse cmd failed");
            return;
        }
        dataOption.data = data;
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->ReadOrWriteModbusTcp(dataOption, res);
        if(ret != EM_ERR_OK) {
            LOGE(SERVICE, "operate failed");
            return;
        }
    };
    writeTask();
    (void)DelayedSingleton<ModbusServiceImpl>::GetInstance()->CloseModbusTcp(descriptor);
    return ret;
}

int32_t ModbusAdapter::ParseCmd(const uint32_t subId, const std::vector<uint32_t> &cmd, ModbusProtocol protocol,
        int32_t descriptor, DataOption& dataOption, const uint32_t timeout)
{
    LOGD(SERVICE, "enter");
    if(cmd.size() < 6) {
        LOGD(SERVICE, "invalid cmd");
        return EM_ERR_INVALID_PARAM;
    }
    dataOption.protocol = protocol;
    dataOption.slaveId = subId;
    dataOption.descriptor = descriptor;
    dataOption.funcCode = (ModbusFuncCode)cmd[1];
    dataOption.addr = cmd[2] * 256 + cmd[3];
    if (dataOption.funcCode == ModbusFuncCode::FC_READ_HOLDING_REGISTERS ||     // if read registers
        dataOption.funcCode == ModbusFuncCode::FC_READ_INPUT_REGISTERS) {
        dataOption.num = cmd[4] * 256 + cmd[5];
        dataOption.data.clear();
    } else {    // if write single register
        dataOption.num = 1;
        dataOption.data.clear();
        dataOption.data.push_back(cmd[4] * 256 + cmd[5]);
    }
    dataOption.timeout = timeout;
    LOGD(SERVICE, "timeout: %{public}d", timeout);
    return EM_ERR_OK;
}

uint32_t ModbusAdapter::GetIpIndex(const std::string& ip)
{
    std::hash<std::string> hasher;
    return static_cast<uint32_t>(hasher(ip) % MAX_MUTEX_SIZE);
}

uint32_t ModbusAdapter::GetPortIndex(const uint32_t& port)
{
    return port % MAX_MUTEX_SIZE;
}

}
}