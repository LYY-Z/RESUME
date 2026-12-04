#ifndef TAM_UNILINK_CONTANT_H
#define TAM_UNILINK_CONTANT_H

#include <iostream>
#include <string>

namespace OHOS {
namespace ThingAccessManager {

const std::string MSG_TYPE              = "type";
const std::string MSG_TYPE_CODE         = "typeCode";
const std::string MSG_VALUE             = "value";
const std::string MSG_ESN               = "esn";
const std::string MSG_ID                = "msgId";
const std::string MSG_TIMESTAMP         = "timestamp";
const std::string MSG_PARAM             = "param";
const std::string MSE_SUBDEVICES        = "subDevices";
const std::string MSG_STATES            = "states";
const std::string MSG_STATE             = "state";
const std::string MSG_TYPECODE          = "typeCode";
const std::string MSG_COMMAND           = "command";
const std::string MSG_ACTION            = "action";
const std::string MSG_NAME              = "name";
const std::string MSG_CHANNEL           = "channel";

const std::string TYPE_QUERY            = "HSE_SUB_DEVICE_QUERY";
const std::string TYPE_SUB_DEVICE       = "HSE_SUB_DEVICE";
const std::string TYPE_SUB_DEVICE_STATE = "HSE_SUB_DEVICE_STATE";
const std::string TYPE_SEND_COMMAND     = "HSE_SUB_DEVICE_COMMAND";

const std::string UNILINK_ESN           = "unilinkEsn";

const std::string SUB_ESN               = "subDeviceEsn";
const std::string SUB_TYPE              = "subDeviceType";
}
}


#endif