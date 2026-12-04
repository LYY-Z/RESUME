#include "encode.h"

namespace OHOS {
namespace ThingAccessManager {

std::string EncodeTool::EncodeToBase64(const std::vector<uint8_t>& data) 
{
    BIO *bio, *b64;
    BUF_MEM *bufferPtr;

    b64 = BIO_new(BIO_f_base64());
    bio = BIO_new(BIO_s_mem());
    bio = BIO_push(b64, bio);

    BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL); // Do not use newlines to flush buffer
    BIO_write(bio, data.data(), data.size());
    BIO_flush(bio);
    BIO_get_mem_ptr(bio, &bufferPtr);

    std::string output(bufferPtr->data, bufferPtr->length);
    BIO_free_all(bio);

    return output;
}

std::vector<uint8_t> EncodeTool::DecodeFromBase64(const std::string& base64Data)
{
    BIO *bio, *b64;
    int decodeLen = CalcDeCodeLength(base64Data.c_str());
    std::vector<uint8_t> decodedData(decodeLen);

    bio = BIO_new_mem_buf(base64Data.c_str(), -1);
    b64 = BIO_new(BIO_f_base64());
    BIO_set_flags(b64, BIO_FLAGS_BASE64_NO_NL); // 不使用换行符

    bio = BIO_push(b64, bio);

    // 解码
    int len = BIO_read(bio, decodedData.data(), base64Data.size());
    if (len <= 0) {
        throw std::runtime_error("Base64 decoding failed");
    }

    BIO_free_all(bio);
    return decodedData;
}

int32_t EncodeTool::CalcDeCodeLength(const char* b64input)
{
    int len = strlen(b64input);
    int padding = 0;

    if (b64input[len-1] == '=' && b64input[len-2] == '=') padding = 2;
    else if (b64input[len-1] == '=') padding = 1;

    return (int)len * 0.75 - padding;
}

}
}