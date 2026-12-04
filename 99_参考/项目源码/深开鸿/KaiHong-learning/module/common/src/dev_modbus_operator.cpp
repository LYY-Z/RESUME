#include <iostream>
#include "dev_modbus_operator.h"

using namespace OHOS::NetStack;

namespace OHOS {
namespace ThingAccessManager {

int32_t DevModbusOperator::StringSplit(const std::string &str, const std::string &splits, std::vector<std::string> &res)
{
    int32_t ret = 0;

    if (str == "") {
        return -1;
    }

    std::string str_new = str + splits;    //末尾加上分隔符
    size_t pos = str_new.find(splits);
    int step = splits.size();

    while (pos != std::string::npos) {
        std::string temp = str_new.substr(0, pos);
        res.push_back(temp);
        //去掉查找过的分隔符连同之前的部分
        str_new = str_new.substr(pos+step);
        pos = str_new.find(splits);
    }

    return ret;
}

bool DevModbusOperator::Str2Int(const std::string &str_input, int32_t &out)
{
    char *ptemp = nullptr;
    out = (int32_t)strtol(str_input.c_str(), &ptemp, 10);
    if (*ptemp != 0) {
        return false;
    }
    return true;
}

int32_t DevModbusOperator::ModbusOpenChannel(const uint32_t &baud, const uint32_t &portnum, const std::string &ip, const ModbusProtocol &protocolType, int32_t &descriptor)
{
    LOGI(SERVICE, "DevModbusOperator::ModbusOpenChannel in.");
    int32_t ret = 0;

    //打开通道
    if (protocolType == 0) {
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->OpenModbusRtu(portnum, baud, descriptor);
    } else {
        if (ip == "") {
            LOGE(SERVICE,"DevModbusOperator::ModbusOpenChannel input ip is null, protocoltype = %{public}d. ", protocolType);
            return -1;
        }
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->OpenModbusTcp(ip, portnum, descriptor);
    }
    if (ret != 0) {
        LOGE(SERVICE,"DevModbusOperator::ModbusOpenChannel open modbus port failed, protocoltype = %{public}d. ", protocolType);
        return ret;
    }

    return ret;
}

int32_t DevModbusOperator::ModbusCloseChannel(const ModbusProtocol &protocolType, const int32_t &descriptor)
{
    LOGI(SERVICE, "DevModbusOperator::ModbusCloseChannel in.");
    int32_t ret = 0;

    if (protocolType == 0) {            // modbus_rtu
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->CloseModbusRtu(descriptor);
    } else {                            // modbus_tcp
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->CloseModbusTcp(descriptor);
    }
    if (ret != 0) {
        LOGE(SERVICE,"DevModbusOperator::ModbusCloseChannel close modbus port failed, protocoltype = %{public}d. ", protocolType);
        return ret;
    }

    return ret;
}

int32_t DevModbusOperator::ModbusGeneralOpration(DataOption &dataoption, const ModbusProtocol &protocolType, std::vector<uint16_t> &retdata)
{
    LOGI(SERVICE, "DevModbusOperator::ModbusGeneralOpration in.");
    int32_t ret = 0;

    //执行modbus通用操作
    if (protocolType == 0) {
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->ReadOrWriteModbusRtu(dataoption, retdata);
    } else {
        ret = DelayedSingleton<ModbusServiceImpl>::GetInstance()->ReadOrWriteModbusTcp(dataoption, retdata);
    }
    if (ret != 0) {
        LOGE(SERVICE,"DevModbusOperator::ModbusGeneralOpration exec modbus cmd failed. ");
        return ret;
    }
    return ret;
}

std::string DevModbusOperator::ModbusGetErrorMsg(const int32_t &errcode)
{
    LOGI(SERVICE, "DevModbusOperator::ModbusGetErrorMsg in.");
    return DelayedSingleton<ModbusServiceImpl>::GetInstance()->GetExceptionDesc(errcode);
}

} // ThingAccessManager
} // OHOS