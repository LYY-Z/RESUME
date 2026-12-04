#ifndef TAM_DIDO_ADAPTER_H
#define TAM_DIDO_ADAPTER_H

#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

class DidoAdapter {
public:
    static int32_t Read(uint32_t pinNo, uint32_t& data);
    static int32_t Write(uint32_t pinNo, uint32_t data);
};

} // namespace ThingAccessManager
} // namespace OHOS
#endif