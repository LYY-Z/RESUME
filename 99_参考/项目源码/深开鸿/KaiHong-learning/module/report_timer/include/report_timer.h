#ifndef REPORT_TIMER_H
#define REPORT_TIMER_H

#include <map>
#include <vector>
#include <string>
#include <typeinfo>
#include <variant>
#include <typeinfo>

#include "property_data.h"
#include "nlohmann/json.hpp"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager{

const std::string INPUT_NAME = "name";
const std::string INPUT_VALUE = "value";

const std::string COLLECTION_PERIOD = "collectionPeriod";
const std::string STORAGE_PERIOD = "storagePeriod";
const std::string SAVE_WITH_CHANGE = "saveWithChange";
const std::string SAVE_WITH_CHANGE_THRESHOLD = "saveWithChangeThreshold";

const std::string ABILITY_REPORT_CONFIG = "reportConfig";

class ReportTimer {
public:
    ReportTimer() = default;
    ~ReportTimer() = default;

    int32_t Init(const std::string& reportConfigStr);
    int32_t SetReportConfig(const std::string& reportConfigStr, std::string& output);
    bool IsCollect();   //是否采集
    bool IsStorage();   //是否上报(定期上报)
    std::string GetReportConfigParam();
    std::string GetReportConfig();

    template <typename T>
    bool IsSaveWithChange(const std::string& propertyName, const T& propertyValue)
    {
        LOGD(SERVICE, "ReportTimer::IsSaveWithChange in");
        if(!saveWithChange_) {
            LOGD(SERVICE, "ReportTimer::IsSaveWithChange saveWithChange_ is false");
            return false;
        }
        if(propertyName.empty()) {
            LOGE(SERVICE, "ReportTimer::IsSaveWithChange invalid params");
            return false;
        }
        auto iter = propertyMap_.find(propertyName);
        if(iter == propertyMap_.end()) {
            LOGD(SERVICE, "ReportTimer::IsSaveWithChange can not find property:%{public}s in propertyMap", propertyName.c_str());
            propertyMap_.insert(std::make_pair(propertyName, PropertyData(propertyName, propertyValue)));
            return true;
        }
        bool ret = false;
        if(!std::is_same_v<T, std::string>) {
            //计算变化率
            try {
                T value = std::get<T>(iter->second.GetValue());
                float changeRate = 0;
                if(value == 0) {
                    if(propertyValue != value) {
                        // 使用反向变化率   
                        changeRate = std::round(std::abs((propertyValue - value) / propertyValue) * 10000) / 100;
                    }
                } else {
                    // 使用正向变化率
                    changeRate = std::round(std::abs((propertyValue - value) / value) * 10000) / 100; 
                }
                if(changeRate >= saveWithChangeThreshold_) {
                    ret = true;
                }
                LOGD(SERVICE, "ReportTimer::IsSaveWithChange changeRate:%{public}f", changeRate);
                LOGD(SERVICE, "ReportTimer::IsSaveWithChange saveWithChangeThreshold_:%{public}f", saveWithChangeThreshold_);
            } catch(const std::bad_variant_access& e) {
                LOGE(SERVICE, "error happened, errmsg: %{public}s", e.what());
                return false;
            }
        } else {
            ret = true;
        }
        iter->second.SetValue(propertyValue);
        return ret;
    }

private:
    bool saveWithChange_ { true };
    float saveWithChangeThreshold_ {5.0}; //百分比, 已经乘过100, 最好保留2位小数
    int32_t collectionPeriod_ {10000};
    int32_t storagePeriod_ {10000};
    long long lastStorageTime_ {0};
    long long lastCollectTime_ {0};
    std::map<std::string, PropertyData> propertyMap_;
};

} // namespace ThingAccessManager
} // namespace OHOS
#endif // REPORT_TIMER_H