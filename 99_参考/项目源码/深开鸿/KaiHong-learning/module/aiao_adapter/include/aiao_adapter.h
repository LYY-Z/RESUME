#ifndef TAM_AIAO_ADAPTER_H
#define TAM_AIAO_ADAPTER_H

#include <mutex>
#include "aiao_client.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

using namespace OHOS::Aiao;

class AiaoAdapter {
public:
    static int32_t AiRead(int32_t port, uint32_t& data, SignalType signalType = SignalType::CURRENT);
    static int32_t AoWrite(int32_t port, uint32_t data, SignalType signalType = SignalType::CURRENT);
private:
    static std::array<std::mutex, 20> aiaoMutexArray_;
};
}
}
#endif // TAM_AIAO_ADAPTER_H