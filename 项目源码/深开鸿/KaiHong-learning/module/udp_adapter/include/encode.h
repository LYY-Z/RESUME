#ifndef THING_ACCESS_ENCODE_H
#define THING_ACCESS_ENCODE_H

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/buffer.h>
#include <condition_variable>
#include <vector>

namespace OHOS {
namespace ThingAccessManager{

class EncodeTool {
public:
    static std::string EncodeToBase64(const std::vector<uint8_t>& data);
    static std::vector<uint8_t> DecodeFromBase64(const std::string& base64Data);
    static int32_t CalcDeCodeLength(const char* b64input);

};

} // namespace ThingAccessManager
} // namespace OHOS

#endif //THING_ACCESS_ENCODE_H