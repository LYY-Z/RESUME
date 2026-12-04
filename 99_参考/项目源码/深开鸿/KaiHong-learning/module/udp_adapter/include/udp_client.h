#ifndef THING_ACCESS_UDP_CLEINT_h
#define THING_ACCESS_UDP_CLEINT_h

#include <map>
#include <uv.h>
#include <vector>
#include <thread>
#include <unistd.h>
#include <functional>
#include <shared_mutex>
#include <condition_variable>
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_constant.h"

namespace OHOS {
namespace ThingAccessManager {

using ResponseCallback = std::function<void(const std::string&)>;

enum MessageType {
    MSG_TYPE_COMMAND = 0,
    MSG_TYPE_FILE,
    MSG_TYPE_ACK,
    MSG_TYPE_PROPERTY_REPORT,
    MSG_TYPE_EVENT_REPORT,
    MSG_TYPE_RESULT_REPORT
};

struct Task {
    std::string requestId;
    std::string ip;
    int32_t port;
    std::string data;
    int32_t requestTime;
    int32_t retryCount; // 最多5次
};

class UdpClient {
public:
    ~UdpClient();
    static std::shared_ptr<UdpClient> GetInstance();
    //send
    int32_t SendCommand(const std::string& data, std::string& requestId, const std::string& ip, const uint32_t port = 8080);
    int32_t SendFile(const std::string& filePath, const std::string& fileName, const std::string& ip, const uint32_t port = 8080);
    //recv
    int32_t Register(const std::string& pluginName, ResponseCallback cb);
    int32_t UnRegister(const std::string& pluginName);
    int32_t BroadCast(const std::string& data);
    //task
    void EraseTask(const std::string& requestId);
private:
    UdpClient();
    UdpClient(const UdpClient& other) = delete;
    UdpClient& operator=(const UdpClient& other) = delete;
    //send
    void ClientLoop();
    void TimeoutReSend(Task& task);
    static void onSend(uv_udp_send_t* req, int status);
    //recv
    void ServerLoop();
    static void onRecv(uv_udp_t* handle, ssize_t nread, const uv_buf_t* buf, const struct sockaddr* addr, unsigned flags);
    static void AllocBuffer(uv_handle_t* handle, size_t suggested_size, uv_buf_t* buf);
    //task
    void TaskLoop();
    //tool
    std::string GenerateRequestId();
    int32_t CalcFileMD5(std::string fileName, char* md5);

private:
    uv_loop_t clientloop_;
    uv_loop_t* serverloop_;
    uv_udp_t sendHandle_;
    // uv_udp_t recvHandle_;
    
    bool isRun_ { false };
    std::thread taskThread_;
    std::thread serverThread_;
    std::mutex taskMutex_;
    std::map <std::string, Task> taskMap_;

    std::mutex callbackMutex_;
    std::map<std::string, ResponseCallback> callbackMap_;

    static std::shared_ptr<UdpClient> instance_;
    static std::mutex instanceMutex_;
};

} // namespace ThingAccessManager
} // namespace OHOS

#endif //THING_ACCESS_UDP_CLEINT_h