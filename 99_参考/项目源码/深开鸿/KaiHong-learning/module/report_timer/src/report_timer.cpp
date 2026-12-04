#include <string>
#include <iostream>
#include <vector>

#include "report_timer.h"

namespace OHOS {
namespace ThingAccessManager {

using json = nlohmann::json;

int32_t ReportTimer::Init(const std::string& reportConfigStr)
{  
    LOGD(SERVICE, "ReportTimer::Init in");
    if(reportConfigStr.empty()) {
        LOGE(SERVICE, "ReportTimer::Init reportConfigStr is empty");
        return EM_ERR_INVALID_PARAM;
    }

    LOGD(SERVICE, "ReportTimer::Init reportConfigStr:%{public}s", reportConfigStr.c_str());
    json reportConfigJson;
    try {
        reportConfigJson = nlohmann::json::parse(reportConfigStr);
        if(reportConfigJson.is_null()||reportConfigJson.is_discarded()) {
            LOGE(SERVICE,"ReportTimer::Init reportConfigJson is null or discarded");
            return EM_ERR_INVALID_PARAM;
        }
        saveWithChange_ = reportConfigJson[SAVE_WITH_CHANGE].get<bool>();
        saveWithChangeThreshold_ = reportConfigJson[SAVE_WITH_CHANGE_THRESHOLD].get<float>();
        collectionPeriod_ =  reportConfigJson[COLLECTION_PERIOD].get<int32_t>();
        storagePeriod_ = reportConfigJson[STORAGE_PERIOD].get<int32_t>();
    } catch (nlohmann::detail::exception& e) {
        LOGE(SERVICE,"ReportTimer::Init parse reportConfigStr failed, err:%{public}s", e.what());
        return EM_ERR_INVALID_PARAM;
    }

    return EM_ERR_OK;
}

int32_t ReportTimer::SetReportConfig(const std::string& reportConfigStr, std::string& output)
{
    LOGD(SERVICE, "ReportTimer::SetReportConfig in");

    if (reportConfigStr.empty()) {
        LOGE(SERVICE, "ReportTimer::SetReportConfig invalid params");
        return EM_ERR_INVALID_PARAM;
    }

    json reportConfigJson;
    try {
        reportConfigJson = json::parse(reportConfigStr);
        if(reportConfigJson.is_null()||reportConfigJson.is_discarded()) {
            LOGE(SERVICE,"ReportTimer::SetReportConfig reportConfigJson is null or discarded");
            output = "reportConfigJson is null or discarded";
            return EM_ERR_INVALID_PARAM;
        }
        if(!reportConfigJson.is_array()) {
            LOGE(SERVICE,"ReportTimer::SetReportConfig reportConfigJson is not array");
            output = "reportConfigJson is not array";
            return EM_ERR_INVALID_PARAM;
        }
        for (auto& reportConfig : reportConfigJson) {
            if(reportConfig.contains(INPUT_NAME) && reportConfig.contains(INPUT_VALUE)) {
                if(reportConfig[INPUT_NAME] == COLLECTION_PERIOD) {
                    collectionPeriod_ = reportConfig[INPUT_VALUE].get<int32_t>();
                } else if(reportConfig[INPUT_NAME] == STORAGE_PERIOD) {
                    storagePeriod_ = reportConfig[INPUT_VALUE].get<int32_t>();
                } else if(reportConfig[INPUT_NAME] == SAVE_WITH_CHANGE) {
                    saveWithChange_ = reportConfig[INPUT_VALUE].get<bool>();
                } else if (reportConfig[INPUT_NAME] == SAVE_WITH_CHANGE_THRESHOLD) {
                    saveWithChangeThreshold_ = reportConfig[INPUT_VALUE].get<float>();
                }
            }
        }
    } catch (nlohmann::json::exception& e) {
        LOGE(SERVICE, "ReportTimer::SetReportConfig parse valueStr failed:%{public}s", e.what());
        output = "parse valueStr failed";
        return EM_ERR_INVALID_PARAM;
    }

    json outputJson;
    outputJson[COLLECTION_PERIOD] = collectionPeriod_;
    outputJson[STORAGE_PERIOD] = storagePeriod_;
    outputJson[SAVE_WITH_CHANGE] = saveWithChange_;
    outputJson[SAVE_WITH_CHANGE_THRESHOLD] = saveWithChangeThreshold_;
    output = outputJson.dump();

    LOGD(SERVICE, "ReportTimer::SetReportConfig output = %{public}s", output.c_str());
    return EM_ERR_OK;
}

bool ReportTimer::IsCollect()
{
    LOGD(SERVICE, "ReportTimer::IsCollect in");
    auto now = std::chrono::system_clock::now();
    auto nowTimeStampMs = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    if(nowTimeStampMs - lastCollectTime_ >= collectionPeriod_) {
        lastCollectTime_ = nowTimeStampMs;
        return true;
    }
    return false;
}

bool ReportTimer::IsStorage()
{
    LOGD(SERVICE, "ReportTimer::IsStorage in");
    auto now = std::chrono::system_clock::now();
    auto nowTimeStampMs = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    if(nowTimeStampMs - lastStorageTime_ >= storagePeriod_) {
        lastStorageTime_ = nowTimeStampMs;
        return true;
    }
    return false;
}

std::string ReportTimer::GetReportConfigParam()
{
    LOGD(SERVICE, "ReportTimer::GetReportConfigParam in");
    json reportConfigParamJson;
    reportConfigParamJson.push_back(COLLECTION_PERIOD);
    reportConfigParamJson.push_back(STORAGE_PERIOD);
    reportConfigParamJson.push_back(SAVE_WITH_CHANGE);
    reportConfigParamJson.push_back(SAVE_WITH_CHANGE_THRESHOLD);
    LOGD(SERVICE, "ReportTimer::GetReportConfigParam config:%{public}s", reportConfigParamJson.dump().c_str());
    return reportConfigParamJson.dump();
}

std::string ReportTimer::GetReportConfig()
{
    LOGD(SERVICE, "ReportTimer::GetReportConfig in");
    json reportConfigJson;
    reportConfigJson[COLLECTION_PERIOD] = collectionPeriod_;
    reportConfigJson[STORAGE_PERIOD] = storagePeriod_;
    reportConfigJson[SAVE_WITH_CHANGE] = saveWithChange_;
    reportConfigJson[SAVE_WITH_CHANGE_THRESHOLD] = saveWithChangeThreshold_;
    LOGD(SERVICE, "ReportTimer::GetReportConfig config: %{public}s", reportConfigJson.dump().c_str());
    return reportConfigJson.dump();
}

}
}