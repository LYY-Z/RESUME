#include <string>
#include <iostream>
#include "property_data.h"
#include "thing_accessmanager_logs.h"

namespace OHOS {
namespace ThingAccessManager{

PropertyData::PropertyData(std::string name, bool value) : name_(name), value_(value)
{
    LOGD(SERVICE, "name: %{public}s, value: %{public}d", name.c_str(), value);
}

PropertyData::PropertyData(std::string name, int32_t value): name_(name)
{
    LOGD(SERVICE, "name: %{public}s, value: %{public}d", name.c_str(), value);
    value_ = static_cast<int32_t>(value);
}

PropertyData::PropertyData(std::string name, float value): name_(name), value_(value)
{
    LOGD(SERVICE, "name: %{public}s, value: %{public}f", name.c_str(), value);
}

PropertyData::PropertyData(std::string name, double value): name_(name), value_(value)
{
    LOGD(SERVICE, "name: %{public}s, value: %{public}f", name.c_str(), value);
}

PropertyData::PropertyData(std::string name, std::string value): name_(name), value_(value)
{
    LOGD(SERVICE, "name: %{public}s, value: %{public}s", name.c_str(), value.c_str());
}

std::string PropertyData::GetName() const
{
    return name_;
}

std::variant<int32_t, bool, float, double, std::string> PropertyData::GetValue() const
{
    LOGD(SERVICE, "enter");
    return value_;
}

void PropertyData::SetValue(bool value)
{
    LOGD(SERVICE, "enter");
    value_ = value;
}

void PropertyData::SetValue(int32_t value)
{
    LOGD(SERVICE, "enter");
    value_ = value;
}

void PropertyData::SetValue(float value)
{
    LOGD(SERVICE, "enter");
    value_ = value;
}

void PropertyData::SetValue(double value)
{
    LOGD(SERVICE, "enter");
    value_ = value;
}

void PropertyData::SetValue(std::string value)
{
    LOGD(SERVICE, "enter");
    value_ = value;
}

bool PropertyData::operator==(const PropertyData& other) const
{
    return name_ == other.GetName() && value_ == other.GetValue();
}

bool PropertyData::operator!=(const PropertyData& other) const
{
    return !(*this == other);
}

}
}