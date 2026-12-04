#include <iostream>
#include "gpio_client.h"
#include "dido_adapter.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"

namespace OHOS {
namespace ThingAccessManager {

int32_t DidoAdapter::Read(uint32_t pinNo, uint32_t& data)
{
    LOGD(SERVICE, "enter");
    const auto& instance = OHOS::Gpio::GpioClient::GetInstance();
    instance->Init();
    int32_t ret = instance->SetDir(pinNo, 0);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "set dir failed");
        return EM_ERR_FAILED;
    }
    ret = instance->Read(pinNo, data);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "read failed");
        return EM_ERR_FAILED;
    }
    return EM_ERR_OK;
}

int32_t DidoAdapter::Write(uint32_t pinNo, uint32_t data)
{
    LOGD(SERVICE, "enter");
    const auto& instance = OHOS::Gpio::GpioClient::GetInstance();
    instance->Init();
    int32_t ret = instance->SetDir(pinNo, 1);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "set dir failed");
        return EM_ERR_FAILED;
    }
    ret = instance->Write(pinNo, data);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "read failed");
        return EM_ERR_FAILED;
    }
    return EM_ERR_OK;
}
}
}


