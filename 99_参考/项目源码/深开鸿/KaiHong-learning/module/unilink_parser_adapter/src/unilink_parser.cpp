#include <iostream>
#include "unilink_parser.h"
#include "common_tools.h"
#include "json_parser.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

int32_t UnilinkParser::Parse(const std::string& topic, const std::string& msg, std::map<std::string, std::map<std::string, std::string>>& params)
{
    LOGD(SERVICE, "enter");
    std::vector<std::string> res;
    int32_t ret = CommonTool::StringSplit(topic, "/", res);
    if(ret != EM_ERR_OK || res.size() != 5) {
        LOGE(SERVICE, "split topic failed");
        return EM_ERR_INVALID_PARAM;
    }
    std::string topicUniEsn = res[4];
    
    json msgJson = JsonParser::ParseJsonWithoutException(msg);
    if(msgJson.is_null()) {
        LOGE(SERVICE, "parse msg failed");
        return EM_ERR_INVALID_PARAM;
    }
    std::string msgUniEsn = msgJson[MSG_ESN];
    if(topicUniEsn != msgUniEsn) {
        LOGE(SERVICE, "uni esn not match");
        return EM_ERR_INVALID_PARAM;
    }
    
    std::string msgType = msgJson[MSG_TYPE].get<std::string>();
    std::string unilinkEsn = msgJson[MSG_ESN].get<std::string>();
    std::string msgId = msgJson[MSG_ID].get<std::string>();
    std::string timestamp = msgJson[MSG_TIMESTAMP].get<std::string>();
    json paramJson;
    if(msgJson.contains(MSG_PARAM)) {
        paramJson = msgJson[MSG_PARAM];
    }
    if(msgType == TYPE_SUB_DEVICE || msgType == TYPE_QUERY) {
        ret = ParseSubDevice(paramJson, params);
    } else if(msgType == TYPE_SUB_DEVICE_STATE) {
        ret = ParseSubDeviceState(paramJson, params);
    }
    return ret;
}

int32_t UnilinkParser::ParseSubDevice(const json& msgJson, std::map<std::string, std::map<std::string, std::string>>& params)
{
    LOGD(SERVICE, "enter");
    if(msgJson.is_null() || !msgJson.is_object()) {
        LOGE(SERVICE, "parse param failed");
        return EM_ERR_INVALID_PARAM;
    }
    json subDeviceJson = msgJson[MSE_SUBDEVICES];
    if(subDeviceJson.is_null() || !subDeviceJson.is_array()) {
        LOGE(SERVICE, "parse subDevice failed");
        return EM_ERR_INVALID_PARAM;
    }
    for(auto& subDevice : subDeviceJson) {
        LOGD(SERVICE, "subDevice: %{public}s", subDevice.dump().c_str());
        std::string subDeviceEsn = subDevice[MSG_ESN];
        std::string subDeviceType = subDevice[MSG_TYPE_CODE];
        params[subDeviceEsn][SUB_TYPE] = subDeviceType;
        std::string stateStr = subDevice[MSG_STATES].get<std::string>();
        json statesJson = JsonParser::ParseJsonWithoutException(stateStr);
        if(statesJson.is_null() || !statesJson.is_object()) {
            LOGE(SERVICE, "parse states failed");
            return EM_ERR_INVALID_PARAM;
        }
        for(auto& [key, value] : statesJson.items()) {
            if(value.is_string()) {
                params[subDeviceEsn][key] = value.get<std::string>();
            } else if(value.is_boolean()) {
                params[subDeviceEsn][key] = std::to_string(value.get<bool>());
            } else if(value.is_number_integer()) {
                params[subDeviceEsn][key] = std::to_string(value.get<int32_t>());
            } else if (value.is_number_float()) {
                params[subDeviceEsn][key] = std::to_string(value.get<double>());
            } else {
                params[subDeviceEsn][key] = value.dump();
            }
        }
    }
    return EM_ERR_OK;
}

int32_t UnilinkParser::ParseSubDeviceState(const json& msgJson, std::map<std::string, std::map<std::string, std::string>>& params)
{
    LOGD(SERVICE, "enter");
    if(msgJson.is_null() || !msgJson.is_object()) {
        LOGE(SERVICE, "parse param failed");
        return EM_ERR_INVALID_PARAM;
    }
    std::string subDeviceEsn = msgJson[MSG_ESN];
    // std::string subDeviceType = msgJson[MSG_TYPE];
    // params[subDeviceEsn][SUB_TYPE] = subDeviceType;
    // std::string stateStr {""};
    // if(msgJson.contains(MSG_STATES) && msgJson[MSG_STATES].is_string()) {
    //     stateStr = msgJson[MSG_STATES].get<std::string>();
    // } else if(msgJson.contains(MSG_STATE) && msgJson[MSG_STATE].is_string()) {
    //     stateStr = msgJson[MSG_STATE].get<std::string>();
    // }
    // json statesJson = JsonParser::ParseJsonWithoutException(stateStr);
    json statesJson = msgJson[MSG_STATE];
    if(statesJson.is_null() || !statesJson.is_object()) {
        LOGE(SERVICE, "parse states failed");
        return EM_ERR_INVALID_PARAM;
    }
    for(auto& [key, value] : statesJson.items()) {
        if(value.is_string()) {
            params[subDeviceEsn][key] = value.get<std::string>();
        } else if(value.is_boolean()) {
            params[subDeviceEsn][key] = std::to_string(value.get<bool>());
        } else if(value.is_number_integer()) {
            params[subDeviceEsn][key] = std::to_string(value.get<int32_t>());
        } else if (value.is_number_float()) {
            params[subDeviceEsn][key] = std::to_string(value.get<double>());
        } else {
            params[subDeviceEsn][key] = value.dump();   
        }
    }
    if(params[subDeviceEsn].find("online") == params[subDeviceEsn].end() && 
        params[subDeviceEsn].size() != 0) {
        params[subDeviceEsn]["online"] = "1";
    }
    return EM_ERR_OK;
}
}
}
