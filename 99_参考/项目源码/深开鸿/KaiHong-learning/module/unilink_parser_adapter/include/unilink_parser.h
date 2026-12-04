#ifndef UNILINK_PARSER_H
#define UNILINK_PARSER_H

#include <iostream>
#include <string>
#include <map>
#include "imqtt_message_parser.h"
#include "unilink_contant.h"
#include "nlohmann/json.hpp"

namespace OHOS{
namespace ThingAccessManager{

using json = nlohmann::json;

class UnilinkParser : public IMQTTMessageParser {
public:
    UnilinkParser() = default;
    int32_t Parse(const std::string& topic, const std::string& msg, 
            std::map<std::string, std::map<std::string, std::string>>& params) override;
private:
    int32_t ParseSubDevice(const json& msgJson, std::map<std::string, std::map<std::string, std::string>>& params);
    int32_t ParseSubDeviceState(const json& msgJson, std::map<std::string, std::map<std::string, std::string>>& params);
};
} // ThingAccessManager
} // OHOS


#endif