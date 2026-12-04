#include <iostream>
#include "aiao_adapter.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"

namespace OHOS {
namespace ThingAccessManager {

std::array<std::mutex, 20> AiaoAdapter::aiaoMutexArray_;

int32_t AiaoAdapter::AiRead(int32_t port, uint32_t& data, SignalType signalType)
{
    LOGD(SERVICE, "enter");
    if(port < 0 || port > 19) {
        LOGE(SERVICE, "invalid port:%{public}d", port);
        return EM_ERR_FAILED;
    }
    std::unique_lock<std::mutex> lk(aiaoMutexArray_[port]);
    int32_t channelId {-1};
    if(signalType == SignalType::CURRENT) {
        channelId = 0;
    } else if(signalType == SignalType::VOLTAGE) {
        channelId = 1;
    } else {
        LOGE(SERVICE, "invalid signal type");
        return EM_ERR_FAILED;
    }
    int32_t ret = AiaoClient::GetInstance()->AiaoClientAiClose(port);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "close ai port:%{public}d failed.", port);
        return EM_ERR_FAILED;
    }
    ret = AiaoClient::GetInstance()->AiaoClientAiOpen(port);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "open ai port:%{public}d failed.", port);
        return EM_ERR_FAILED;
    }
    uint32_t val {0};
    ret = AiaoClient::GetInstance()->AiaoClientAiRead(port, channelId, &val);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "read ai port:%{public}d failed.", port);
        return EM_ERR_FAILED;
    }
    data = val;
    ret = AiaoClient::GetInstance()->AiaoClientAiClose(port);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "close ai port:%{public}d failed.", port);
        return EM_ERR_FAILED;
    }
    return EM_ERR_OK;
}

int32_t AiaoAdapter::AoWrite(int32_t port, uint32_t data, SignalType signalType)
{
    LOGD(SERVICE, "enter");
    if(port < 0 || port > 19) {
        LOGE(SERVICE, "invalid port:%{public}d", port);
        return EM_ERR_FAILED;
    }
    std::unique_lock<std::mutex> lk(aiaoMutexArray_[port]);
    int32_t channelId {-1};
    if(signalType == SignalType::CURRENT) {
        channelId = 0;
    } else if(signalType == SignalType::VOLTAGE) {
        channelId = 1;
    } else {
        LOGE(SERVICE, "invalid signal type");
        return EM_ERR_FAILED;
    }
    int32_t ret = AiaoClient::GetInstance()->AiaoClientAoClose(port);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "close ao port:%{public}d failed.", port);
        return ret;
    }
    ret = AiaoClient::GetInstance()->AiaoClientAoOpen(port);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "open ao port:%{public}d failed.", port);
        return ret;
    }
    ret = AiaoClient::GetInstance()->AiaoClientAoWrite(port, channelId, data);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "write ao port:%{public}d failed.", port);
        return ret;
    }
    ret = AiaoClient::GetInstance()->AiaoClientAoClose(port);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "close ao port:%{public}d failed.", port);
        return ret;
    }
    return EM_ERR_OK;
}
}
}