#ifndef MQTT_MESSAGE_PARSER_H 
#define MQTT_MESSAGE_PARSER_H

#include <iostream>
#include <string>
#include <map>

namespace OHOS {
namespace ThingAccessManager {
class IMQTTMessageParser {
public:
    virtual ~IMQTTMessageParser() = default;
    virtual int32_t DealMessage(const std::string& topic, const std::string& msg) { return 0; }
    virtual int32_t Check(const std::string& topic, const std::string& msg, std::string& errmsg) { return 0; }
    virtual int32_t Parse(const std::string& topic, const std::string& msg, 
            std::map<std::string, std::map<std::string, std::string>>& params) { return 0; }
};  
} // ThingAccessManager
} // OHOS
#endif