#include "util_tools.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include "thing_accessmanager_logs.h"
#include <csignal>

namespace OHOS {
namespace ThingAccessManager {

bool UtilTools::ExecShellCmdForRet(const std::string &cmd, const int32_t &size, std::vector<std::string> &resvec)
{
    LOGI(SERVICE, "UtilTools::ExecShellCmdForRet in.");

    if (size <= 0) {
        return false;
    }
    resvec.clear();
    FILE *file = popen(cmd.c_str(), "r");
    if (file == nullptr) {
        return false;
    }

    char tmp[size];
    tmp[0] = '\0';
    while (fgets(tmp, sizeof(tmp), file) != nullptr) {
        if (tmp[strlen(tmp) - 1] == '\n') {
            tmp[strlen(tmp) - 1] = '\0';
        }
        std::string iem(tmp);
        LOGI(SERVICE, "UtilTools::ExecShellCmdForRet get result info: %{public}s.", iem.c_str());
        resvec.push_back(iem);
    }

    auto ret = pclose(file);
    if (ret != 0) {
        return false;
    }
    return true;
}

bool UtilTools::ExecShellCmd(const std::string &cmd)
{
    FILE *file = popen(cmd.c_str(), "r");
    if (file == nullptr) {
        return false;
    }
    auto ret = pclose(file);
    if (ret != 0) {
        return false;
    }
    return true;
}

std::vector<std::string> UtilTools::StringSplit(const std::string &str, char delim)
{
    std::size_t previous = 0;
    std::size_t current = str.find_first_of(delim);
    std::vector<std::string> elems;
    while (current != std::string::npos) {
        if (current > previous) {
            elems.push_back(str.substr(previous, current - previous));
        }
        previous = current + 1;
        current = str.find_first_of(delim, previous);
    }
    if (previous != str.size()) {
        elems.push_back(str.substr(previous));
    }
    return elems;
}

} // ThingAccessManager
} // OHOS