#include <iostream>
#include <dlfcn.h>
#include <random>
#include <fstream>
#include <openssl/md5.h>

#include "encode.h"
#include "udp_client.h"
#include "nlohmann/json.hpp"
#include "thing_accessmanager_errors.h"
#include "thing_accessmanager_logs.h"

namespace OHOS {
namespace ThingAccessManager {

using json = nlohmann::json;

const int32_t BUFFER_SIZE = 4096;
const int32_t MD5_LEN = 32;

std::shared_ptr<UdpClient> UdpClient::instance_ = nullptr;
std::mutex UdpClient::instanceMutex_;

std::shared_ptr<UdpClient> UdpClient::GetInstance() 
{
    if(instance_ == nullptr) {
        std::unique_lock<std::mutex> lk(instanceMutex_);
        if(instance_ == nullptr) {
            instance_.reset(new UdpClient());
        }
    }
    return instance_;
}

UdpClient::UdpClient()
{
    ClientLoop();
    isRun_ = true;
    taskThread_ = std::thread(&UdpClient::TaskLoop, this);
    serverThread_ = std::thread(&UdpClient::ServerLoop, this);
}

UdpClient::~UdpClient() 
{
    LOGD(SERVICE,"UdpClient::~UdpClient in.");
    uv_close((uv_handle_t*)&sendHandle_, nullptr);
    uv_stop(&clientloop_);
    uv_loop_close(&clientloop_);

    isRun_ = false;
    taskThread_.join();
    serverThread_.join();
    LOGD(SERVICE,"UdpClient::~UdpClient out.");
}

int32_t UdpClient::SendCommand(const std::string& data, std::string& requestId, const std::string& ip, const uint32_t port)
{
    LOGD(SERVICE,"UdpClient::SendCommand in.");
    LOGD(SERVICE, "UdpClient::SendCommand ip:%{public}s, port:%{public}d", ip.c_str(), port);
    struct sockaddr_in dest_addr;
    uv_udp_send_t* sendReq = new uv_udp_send_t;

    json messageJson;
    requestId = GenerateRequestId();
    messageJson["message_type"] =  MessageType::MSG_TYPE_COMMAND;
    messageJson["message_id"]   =  requestId;
    messageJson["command_msg"]  =  nlohmann::json::parse(data);
    std::string sendMsg = messageJson.dump();

    uv_buf_t buf = uv_buf_init(const_cast<char*>(sendMsg.c_str()), sendMsg.size());
    uv_ip4_addr(ip.c_str(), port, &dest_addr);
    uv_udp_send(sendReq, &sendHandle_, &buf, 1, (const struct sockaddr*)&dest_addr, onSend);
    uv_run(&clientloop_, UV_RUN_DEFAULT);
    LOGD(SERVICE,"UdpClient::SendCommand sendMsg:%{public}s", sendMsg.c_str());

    //生成Task
    Task task {
        .requestId = requestId,
        .ip = ip,
        .port = port,
        .data = sendMsg,
        .requestTime = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count(),
        .retryCount = 0
    };

    std::unique_lock<std::mutex> lk(taskMutex_);
    taskMap_.insert(std::make_pair(requestId, task));
    return EM_ERR_OK;
}

int32_t UdpClient::SendFile(const std::string& filePath, const std::string& fileName, const std::string& ip, const uint32_t port)
{
    LOGD(SERVICE,"UdpClient::SendFile in.");
    LOGI(SERVICE, "UdpClient::SendFile ip:%{public}s, port:%{public}d",ip.c_str(), port);
    if(filePath.empty() || fileName.empty()) {
        LOGE(SERVICE, "UdpClient::SendFile file path is empty");
        return EM_ERR_INVALID_PARAM;
    }

    std::string realPath;
    if(filePath.back() != '/') {
        realPath = filePath + "/" + fileName;
    } else {
        realPath = filePath + fileName;
    }

    std::ifstream file(realPath, std::ios::binary);
    if(!file.is_open()) {
        LOGE(SERVICE, "UdpClient::SendFile failed to open file");
        return EM_ERR_FAILED;
    }

    //计算文件md5
    char md5[MD5_LEN + 1];
    int32_t ret = CalcFileMD5(realPath, md5);
    if(ret != EM_ERR_OK) {
        LOGE(SERVICE, "UdpClient::SendFile failed to calc file md5");
        return ret;
    }

    //计算包个数
    file.seekg(0, std::ios::end);
    size_t fileSize = file.tellg();
    file.seekg(0, std::ios::beg);
    size_t totalPackets = fileSize / BUFFER_SIZE;
    if(fileSize % BUFFER_SIZE != 0) {
        totalPackets++;
    }

    struct sockaddr_in dest_addr;
    std::vector<uint8_t> buffer(BUFFER_SIZE);
    std::vector<uint8_t> resultBuffer;
    int32_t seqId = 1;
    while(!file.eof()) {
        resultBuffer.clear();
        file.read(reinterpret_cast<char*>(buffer.data()), BUFFER_SIZE);
        auto readSize = file.gcount();
        if(readSize > 0) {
            resultBuffer.insert(resultBuffer.end(), buffer.begin(), buffer.begin() + readSize);
            std::string sendData = EncodeTool::EncodeToBase64(resultBuffer);

            json sendDataJson;
            std::string messageId = GenerateRequestId();
            sendDataJson["message_type"] = MessageType::MSG_TYPE_FILE;
            sendDataJson["message_id"] = messageId;
            sendDataJson["file_transfer"]["file_name"] = fileName;
            sendDataJson["file_transfer"]["file_content"] = sendData;
            sendDataJson["file_transfer"]["sequence_id"] = seqId;
            sendDataJson["file_transfer"]["md5"] = std::string(md5);
            sendDataJson["file_transfer"]["total_packets"] = totalPackets;
            std::string sendDataStr = sendDataJson.dump();
            LOGD(SERVICE, "UdpClient::SendFile send data: %{public}s", sendDataStr.c_str());

            uv_udp_send_t* sendReq = new uv_udp_send_t;
            uv_buf_t buf = uv_buf_init(const_cast<char*>(sendDataStr.c_str()), sendDataStr.size());
            uv_ip4_addr(ip.c_str(), port, &dest_addr);
            uv_udp_send(sendReq, &sendHandle_, &buf, 1, (const struct sockaddr*)&dest_addr, onSend);
            uv_run(&clientloop_, UV_RUN_DEFAULT);

            Task task { 
                .requestId = messageId,
                .ip = ip,
                .port = port,
                .data = sendDataStr,
                .requestTime = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::system_clock::now().time_since_epoch()).count(),
                .retryCount = 0
            };

            {
                std::unique_lock<std::mutex> lk(taskMutex_);
                taskMap_.insert(std::make_pair(messageId, task));
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            seqId++;
        }
    }
    file.close();
    LOGD(SERVICE, "UdpClient::SendFile end");
    return EM_ERR_OK;
}

int32_t UdpClient::Register(const std::string& pluginName, ResponseCallback cb) 
{
    LOGD(SERVICE, "UdpClient::Register in");
    if(pluginName.empty() || cb == nullptr) {
        LOGE(SERVICE, "UdpClient::Register invalid param");
        return EM_ERR_INVALID_PARAM;
    }
    std::unique_lock<std::mutex> lk(callbackMutex_);
    callbackMap_.insert(std::make_pair(pluginName, cb));
    return EM_ERR_OK;
}

int32_t UdpClient::UnRegister(const std::string& pluginName)
{
    LOGD(SERVICE, "UdpClient::UnRegister in");
    std::unique_lock<std::mutex> lk(callbackMutex_);
    callbackMap_.erase(pluginName);
    return EM_ERR_OK;
}

int32_t UdpClient::BroadCast(const std::string& data)
{
    LOGD(SERVICE, "UdpClient::BroadCast in");
    std::unique_lock<std::mutex> lk(callbackMutex_);
    for(auto& [k,v] : callbackMap_) {
        if(v != nullptr) {
            v(data);
        }
    }
    return EM_ERR_OK;
}

void UdpClient::ServerLoop() 
{
    LOGD(SERVICE, "UdpClient::ServerLoop in.");
    struct sockaddr_in addr;
    uv_udp_t recvHandle_;
    serverloop_ = uv_default_loop();
    uv_udp_init(serverloop_, &recvHandle_);
    uv_ip4_addr("0.0.0.0", 8080, &addr);
    int32_t bindResult = uv_udp_bind(&recvHandle_, (const struct sockaddr*)&addr, 0);
    if(bindResult != 0) {
        LOGE(SERVICE, "UdpClient::ServerLoop uv_udp_bind error, err: %{public}s", uv_strerror(bindResult));
        uv_close((uv_handle_t*)&recvHandle_, nullptr);
        uv_stop(serverloop_);
        return;
    }
    uv_udp_recv_start(&recvHandle_, AllocBuffer, &onRecv);
    while(isRun_) {
        uv_run(serverloop_, UV_RUN_NOWAIT);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    uv_udp_recv_stop(&recvHandle_);
    uv_close((uv_handle_t*)&recvHandle_, nullptr);
    uv_stop(serverloop_);
    uv_loop_close(serverloop_);
    LOGD(SERVICE, "UdpClient::ServerLoop in.");
    return;
}

void UdpClient::EraseTask(const std::string& requestId) 
{
    LOGD(SERVICE, "UdpClient::EraseTask in");
    std::unique_lock<std::mutex> lk(taskMutex_);
    taskMap_.erase(requestId);
    return;
}

void UdpClient::onSend(uv_udp_send_t* req, int status)
{
    LOGD(SERVICE, "UdpClient::onSend in");
    if(status) {
        LOGE(SERVICE, "UdpClient::onSend error: %{public}d", status);
    }
    delete req;
    return;
}

void UdpClient::ClientLoop() 
{
    LOGD(SERVICE, "UdpClient::ClientLoop in");
    uv_loop_init(&clientloop_);
    uv_udp_init(&clientloop_, &sendHandle_);
    return;
}

void UdpClient::TimeoutReSend(Task& task)
{
    LOGD(SERVICE, "UdpClient::TimeoutResend in");
    struct sockaddr_in dest_addr;
    uv_udp_send_t* sendReq = new uv_udp_send_t;
    uv_buf_t buf = uv_buf_init(const_cast<char*>(task.data.c_str()), task.data.size());
    LOGD(SERVICE, "UdpClient::TimeoutResend task.data:%{public}s", task.data.c_str());
    LOGD(SERVICE, "UdpClient::TimeoutResend task.retryCount:%{public}d", task.retryCount);
    uv_ip4_addr(task.ip.c_str(), task.port, &dest_addr);
    uv_udp_send(sendReq, &sendHandle_, &buf, 1, (const struct sockaddr*)&dest_addr, onSend);
    uv_run(&clientloop_, UV_RUN_DEFAULT);
    return;
}

void UdpClient::AllocBuffer(uv_handle_t* handle, size_t suggested_size, uv_buf_t* buf)
{
    LOGD(SERVICE, "UdpClient::AllocBuffer in");
    buf->base = new char[suggested_size];
    buf->len = suggested_size;
    return;
}

void UdpClient::onRecv(uv_udp_t* handle, ssize_t nread, const uv_buf_t* buf, const struct sockaddr* addr, unsigned flags)
{  
    LOGD(SERVICE,"UdpClient::OnRecv in");
    if(nread < 0) {
        LOGE(SERVICE, "UdpClient::OnRecv error reading UDP packet: %{public}s", uv_err_name(nread));
        uv_close((uv_handle_t*)handle, nullptr);
        delete[] buf->base;
        return; 
    } else if (nread > 0) {
        LOGD(SERVICE,"UdpClient::OnRecv nread > 0");
        //get ip
        char addr_str[17]; 
        uv_ip4_name((const struct sockaddr_in*)addr, addr_str, sizeof(addr_str));
        std::string ipStr = std::string(addr_str);
        std::string recvDataStr(buf->base, nread);
        LOGD(SERVICE, "UdpClient::OnRecv recv data = %{public}s", recvDataStr.c_str());

        json recvJson;
        try {
            recvJson = nlohmann::json::parse(recvDataStr);
        } catch(nlohmann::json::parse_error& e) {
            LOGE(SERVICE, "UdpClient::OnRecv parse error: %{public}s", e.what());
            return;
        }

        int32_t messageType = recvJson["message_type"].get<int32_t>();
        std::string messageId = recvJson["message_id"].get<std::string>();
        switch(messageType) {
            case MSG_TYPE_ACK: {
                UdpClient::GetInstance()->EraseTask(messageId);
                break;
            }
            case MSG_TYPE_PROPERTY_REPORT: 
            case MSG_TYPE_EVENT_REPORT: 
            case MSG_TYPE_RESULT_REPORT: {
                std::string recvData = recvJson["report_msg"].dump();
                UdpClient::GetInstance()->BroadCast(recvData);
                break;
            }
            default:
                break;
        }
    }
    delete[] buf->base;
    LOGD(SERVICE,"UdpClient::OnRecv out");
    return;
}

void UdpClient::TaskLoop()
{
    LOGD(SERVICE, "UdpClient::TaskLoop in");
    while(isRun_) {
        {
            std::unique_lock<std::mutex> lk(taskMutex_);
            if(taskMap_.empty()) {
                continue; 
            }
            for(auto iter = taskMap_.begin(); iter != taskMap_.end(); ) {
                if(iter->second.requestTime + 500 <= (int32_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                                        std::chrono::system_clock::now().time_since_epoch()).count()) {
                    LOGD(SERVICE, "UdpClient::TaskLoop timeout requestTime = %{public}d",iter->second.requestTime);
                    LOGD(SERVICE, "UdpClient::TaskLoop timeout currentTime = %{public}lld",std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());

                    if(iter->second.retryCount >= 5) {
                        iter = taskMap_.erase(iter);
                    } else {
                        TimeoutReSend(iter->second);
                        iter->second.retryCount++;
                        iter++;
                    }
                } else {
                    iter ++;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    LOGD(SERVICE, "UdpClient::TaskLoop out");
    return;
}

std::string UdpClient::GenerateRequestId() 
{
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
    std::string timestampStr = std::to_string(ms);
    timestampStr = std::string(13 - timestampStr.length(), '0') + timestampStr;
    thread_local std::random_device rd;
    thread_local std::mt19937 gen(rd());
    thread_local std::uniform_int_distribution<> dis(0, 999999);
    std::string randomStr = std::to_string(dis(gen));
    randomStr = std::string(6 - randomStr.length(), '0') + randomStr;
    return timestampStr + randomStr;
}

int32_t UdpClient::CalcFileMD5(std::string fileName, char *md5)
{
    if (md5 == nullptr) {
        LOGE(SERVICE, "CalcFileMD5() invalid output buffer");
        return EM_ERR_IO_ERROR;
    }

    std::ifstream file(fileName, std::ios::binary);
    if (!file.is_open()) {
        LOGE(SERVICE, "CalcFileMD5() open file failed");
        return EM_ERR_IO_ERROR;
    }

    MD5_CTX md5Context;
    if (MD5_Init(&md5Context) != 1) {
        LOGE(SERVICE, "CalcFileMD5() MD5_Init failed");
        return EM_ERR_IO_ERROR;
    }

    char buffer[BUFFER_SIZE];
    while (file.read(buffer, sizeof(buffer))) {
        if (MD5_Update(&md5Context, buffer, static_cast<size_t>(file.gcount())) != 1) {
            LOGE(SERVICE, "CalcFileMD5() MD5_Update failed");
            return EM_ERR_IO_ERROR;
        }
    }
    if (file.gcount() > 0) {
        if (MD5_Update(&md5Context, buffer, static_cast<size_t>(file.gcount())) != 1) {
            LOGE(SERVICE, "CalcFileMD5() MD5_Update tail failed");
            return EM_ERR_IO_ERROR;
        }
    }
    if (file.bad()) {
        LOGE(SERVICE, "CalcFileMD5() failed");
        return EM_ERR_IO_ERROR;
    }

    unsigned char digest[MD5_DIGEST_LENGTH];
    if (MD5_Final(digest, &md5Context) != 1) {
        LOGE(SERVICE, "CalcFileMD5() MD5_Final failed");
        return EM_ERR_IO_ERROR;
    }

    const char hex[] = "0123456789abcdef";
    for (int i = 0; i < MD5_DIGEST_LENGTH; ++i) {
        md5[i * 2] = hex[(digest[i] >> 4) & 0x0F];
        md5[i * 2 + 1] = hex[digest[i] & 0x0F];
    }
    md5[MD5_LEN] = '\0';
    LOGI(SERVICE, "CalcFileMD5() success");
    return EM_ERR_OK;
}

}
}