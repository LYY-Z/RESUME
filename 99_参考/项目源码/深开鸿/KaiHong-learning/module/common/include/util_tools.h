#ifndef UTIL_TOOLS_H_H
#define UTIL_TOOLS_H_H

#include <map>
#include <vector>
#include <string>

namespace OHOS {
namespace ThingAccessManager {


class UtilTools {
public:
    static bool ExecShellCmdForRet(const std::string &cmd, const int32_t &size, std::vector<std::string> &resvec);
    static bool ExecShellCmd(const std::string &cmd);
    static std::vector<std::string> StringSplit(const std::string &str, char delim);
};

} // ThingAccessManager
} // OHOS

#endif // UTIL_TOOLS_H_H