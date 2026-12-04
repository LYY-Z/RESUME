#ifndef PROPERTY_VALUE_V1_H
#define PROPERTY_VALUE_V1_H

#include <string>
#include <variant>
#include <optional>

namespace OHOS {
namespace ThingAccessManager {

class PropertyData {
public:
    virtual ~PropertyData() = default;

    PropertyData(std::string name, int32_t value);
    PropertyData(std::string name, bool value);
    PropertyData(std::string name, float value);
    PropertyData(std::string name, double value);
    PropertyData(std::string name, std::string value);

    std::string GetName() const;
    std::variant<int32_t, bool, float, double, std::string> GetValue() const;

    void SetValue(bool value);
    void SetValue(int32_t value);
    void SetValue(float value);
    void SetValue(double value);
    void SetValue(std::string value);

    bool operator==(const PropertyData& other) const;
    bool operator!=(const PropertyData& other) const;
private:
    std::string name_ {""};
    std::variant<int32_t, bool, float, double, std::string> value_ {0};
};
} // namespace ThingAccessManager
} // namespace OHOS
#endif // PROPERTY_VALUE_H