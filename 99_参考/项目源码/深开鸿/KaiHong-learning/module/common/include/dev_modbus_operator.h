#ifndef DEV_MODBUS_OPERATOR_H
#define DEV_MODBUS_OPERATOR_H

#include <map>
#include <vector>
#include "modbus_service.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_constant.h"

using OHOS::NetStack::ModbusProtocol;
using OHOS::NetStack::DataOption;

namespace OHOS {
namespace ThingAccessManager {


class DevModbusOperator {
public:
    static int32_t StringSplit(const std::string &str, const std::string &splits, std::vector<std::string> &res);
    static int32_t ModbusOpenChannel(const uint32_t &baud, const uint32_t &portnum, const std::string &ip, const ModbusProtocol &protocolType, int32_t &descriptor);
    static int32_t ModbusCloseChannel(const ModbusProtocol &protocolType, const int32_t &descriptor);
    static int32_t ModbusGeneralOpration(DataOption &dataoption, const ModbusProtocol &protocolType, std::vector<uint16_t> &retdata);
    static std::string ModbusGetErrorMsg(const int32_t &errcode);
    static bool Str2Int(const std::string &str_input, int32_t &out);
};

} // ThingAccessManager
} // OHOS

#endif // DEV_MODBUS_OPERATOR_H