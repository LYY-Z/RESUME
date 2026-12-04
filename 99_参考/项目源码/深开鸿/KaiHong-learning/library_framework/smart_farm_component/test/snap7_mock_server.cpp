/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "snap7_mock_server.h"
#include "snap7_libmain.h"
#include "thing_accessmanager_logs.h"
#include "thing_accessmanager_errors.h"

#include <cstring>
#include <cstdio>
#include <algorithm>

namespace OHOS {
namespace ThingAccessManager {

// 服务器数据区域代码
const int srvAreaPE = 0;   // 输入
const int srvAreaPA = 1;   // 输出
const int srvAreaMK = 2;   // 标志位
const int srvAreaDB = 3;   // DB块

// ==================== Snap7MockServer 实现 ====================

Snap7MockServer::Snap7MockServer()
    : server_(nullptr)
{
    // 创建Snap7服务器
    server_ = reinterpret_cast<void*>(Srv_Create());
    if (server_ == nullptr) {
        LOGE(SERVICE, "Snap7MockServer: Failed to create server");
    }
    
    // 默认初始化数据区域
    mkArea_.resize(256, 0);   // 256字节M区
    peArea_.resize(128, 0);   // 128字节I区
    paArea_.resize(128, 0);   // 128字节Q区
}

Snap7MockServer::~Snap7MockServer()
{
    Stop();
    if (server_ != nullptr) {
        S7Object obj = reinterpret_cast<S7Object>(server_);
        Srv_Destroy(obj);
        server_ = nullptr;
    }
}

Snap7MockServer& Snap7MockServer::GetInstance()
{
    static Snap7MockServer instance;
    return instance;
}

int32_t Snap7MockServer::Start(const std::string& ipAddress)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (server_ == nullptr) {
        LOGE(SERVICE, "Snap7MockServer: Server not initialized");
        return EM_ERR_FAILED;
    }
    
    if (running_) {
        LOGW(SERVICE, "Snap7MockServer: Already running");
        return EM_ERR_OK;
    }
    
    LOGI(SERVICE, "Snap7MockServer: Starting on %{public}s", ipAddress.c_str());
    
    S7Object obj = reinterpret_cast<S7Object>(server_);
    
    // 设置事件回调
    Srv_SetEventsCallback(obj, EventCallback, this);
    
    // 设置读写回调（用于监控数据变化）
    Srv_SetRWAreaCallback(obj, RWAreaCallback, this);
    
    // 设置CPU状态
    Srv_SetCpuStatus(obj, cpuStatus_);
    
    // 先启动服务器
    printf("[START] Starting server on %s...\n", ipAddress.c_str());
    fflush(stdout);
    
    int ret;
    if (ipAddress == "0.0.0.0" || ipAddress.empty()) {
        ret = Srv_Start(obj);
    } else {
        ret = Srv_StartTo(obj, ipAddress.c_str());
    }
    
    if (ret != 0) {
        printf("[START] Srv_Start failed with error %d\n", ret);
        LOGE(SERVICE, "Snap7MockServer: Failed to start, error=%{public}d", ret);
        return EM_ERR_FAILED;
    }
    
    printf("[START] Server started, now registering areas...\n");
    fflush(stdout);
    
    // 服务器启动后再注册数据区域
    // 注册M区
    if (!mkArea_.empty()) {
        int r = Srv_RegisterArea(obj, srvAreaMK, 0, mkArea_.data(), static_cast<int>(mkArea_.size()));
        printf("[START] Register MK area: ret=%d\n", r);
    }
    
    // 注册I区
    if (!peArea_.empty()) {
        int r = Srv_RegisterArea(obj, srvAreaPE, 0, peArea_.data(), static_cast<int>(peArea_.size()));
        printf("[START] Register PE area: ret=%d\n", r);
    }
    
    // 注册Q区
    if (!paArea_.empty()) {
        int r = Srv_RegisterArea(obj, srvAreaPA, 0, paArea_.data(), static_cast<int>(paArea_.size()));
        printf("[START] Register PA area: ret=%d\n", r);
    }
    
    // 注册所有已配置的DB块
    for (auto& pair : dbAreas_) {
        printf("[START] Registering DB%d buffer=%p size=%d\n", 
               pair.first, static_cast<void*>(pair.second.data()), 
               static_cast<int>(pair.second.size()));
        fflush(stdout);
        int regRet = Srv_RegisterArea(obj, srvAreaDB, static_cast<word>(pair.first), 
                        pair.second.data(), static_cast<int>(pair.second.size()));
        printf("[START] Srv_RegisterArea DB%d returned %d\n", pair.first, regRet);
        fflush(stdout);
    }
    
    running_ = true;
    printf("[START] All areas registered, server ready!\n");
    fflush(stdout);
    LOGI(SERVICE, "Snap7MockServer: Started successfully");
    return EM_ERR_OK;
}

int32_t Snap7MockServer::Stop()
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!running_ || server_ == nullptr) {
        return EM_ERR_OK;
    }
    
    LOGI(SERVICE, "Snap7MockServer: Stopping");
    
    S7Object obj = reinterpret_cast<S7Object>(server_);
    Srv_Stop(obj);
    
    running_ = false;
    LOGI(SERVICE, "Snap7MockServer: Stopped");
    return EM_ERR_OK;
}

bool Snap7MockServer::IsRunning() const
{
    return running_;
}

int32_t Snap7MockServer::RegisterDB(int dbNumber, int size)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    printf("[REG] RegisterDB %d, size=%d\n", dbNumber, size);
    
    // 创建数据区域
    dbAreas_[dbNumber].resize(size, 0);
    
    printf("[REG] DB%d buffer addr=%p, size=%d\n", 
           dbNumber, static_cast<void*>(dbAreas_[dbNumber].data()), size);
    fflush(stdout);
    
    // 如果服务器正在运行，立即注册到Snap7
    if (running_ && server_ != nullptr) {
        S7Object obj = reinterpret_cast<S7Object>(server_);
        int ret = Srv_RegisterArea(obj, srvAreaDB, static_cast<word>(dbNumber), 
                                   dbAreas_[dbNumber].data(), size);
        printf("[REG] Srv_RegisterArea DB%d ret=%d\n", dbNumber, ret);
        fflush(stdout);
        if (ret != 0) {
            return EM_ERR_FAILED;
        }
    }
    
    return EM_ERR_OK;
}

int32_t Snap7MockServer::UnregisterDB(int dbNumber)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (running_ && server_ != nullptr) {
        S7Object obj = reinterpret_cast<S7Object>(server_);
        Srv_UnregisterArea(obj, srvAreaDB, static_cast<word>(dbNumber));
    }
    
    dbAreas_.erase(dbNumber);
    return EM_ERR_OK;
}

int32_t Snap7MockServer::SetMKSize(int size)
{
    std::lock_guard<std::mutex> lock(mutex_);
    mkArea_.resize(size, 0);
    return EM_ERR_OK;
}

int32_t Snap7MockServer::SetPESize(int size)
{
    std::lock_guard<std::mutex> lock(mutex_);
    peArea_.resize(size, 0);
    return EM_ERR_OK;
}

int32_t Snap7MockServer::SetPASize(int size)
{
    std::lock_guard<std::mutex> lock(mutex_);
    paArea_.resize(size, 0);
    return EM_ERR_OK;
}

// ==================== 数据操作 ====================

int32_t Snap7MockServer::WriteDB(int dbNumber, int start, const std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = dbAreas_.find(dbNumber);
    if (it == dbAreas_.end()) {
        LOGE(SERVICE, "Snap7MockServer: DB%{public}d not found", dbNumber);
        return EM_ERR_FAILED;
    }
    
    if (start + static_cast<int>(data.size()) > static_cast<int>(it->second.size())) {
        LOGE(SERVICE, "Snap7MockServer: WriteDB out of range");
        return EM_ERR_FAILED;
    }
    
    // 锁定区域
    if (running_ && server_ != nullptr) {
        S7Object obj = reinterpret_cast<S7Object>(server_);
        Srv_LockArea(obj, srvAreaDB, static_cast<word>(dbNumber));
    }
    
    std::memcpy(it->second.data() + start, data.data(), data.size());
    
    // 解锁区域
    if (running_ && server_ != nullptr) {
        S7Object obj = reinterpret_cast<S7Object>(server_);
        Srv_UnlockArea(obj, srvAreaDB, static_cast<word>(dbNumber));
    }
    
    return EM_ERR_OK;
}

int32_t Snap7MockServer::ReadDB(int dbNumber, int start, int size, std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = dbAreas_.find(dbNumber);
    if (it == dbAreas_.end()) {
        return EM_ERR_FAILED;
    }
    
    if (start + size > static_cast<int>(it->second.size())) {
        return EM_ERR_FAILED;
    }
    
    data.resize(size);
    std::memcpy(data.data(), it->second.data() + start, size);
    return EM_ERR_OK;
}

int32_t Snap7MockServer::WriteMK(int start, const std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (start + static_cast<int>(data.size()) > static_cast<int>(mkArea_.size())) {
        return EM_ERR_FAILED;
    }
    
    std::memcpy(mkArea_.data() + start, data.data(), data.size());
    return EM_ERR_OK;
}

int32_t Snap7MockServer::ReadMK(int start, int size, std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (start + size > static_cast<int>(mkArea_.size())) {
        return EM_ERR_FAILED;
    }
    
    data.resize(size);
    std::memcpy(data.data(), mkArea_.data() + start, size);
    return EM_ERR_OK;
}

int32_t Snap7MockServer::WritePE(int start, const std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (start + static_cast<int>(data.size()) > static_cast<int>(peArea_.size())) {
        return EM_ERR_FAILED;
    }
    
    std::memcpy(peArea_.data() + start, data.data(), data.size());
    return EM_ERR_OK;
}

int32_t Snap7MockServer::ReadPA(int start, int size, std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (start + size > static_cast<int>(paArea_.size())) {
        return EM_ERR_FAILED;
    }
    
    data.resize(size);
    std::memcpy(data.data(), paArea_.data() + start, size);
    return EM_ERR_OK;
}

// ==================== 便捷数据操作 ====================

int32_t Snap7MockServer::SetDBInt32(int dbNumber, int offset, int32_t value)
{
    // S7使用大端序
    std::vector<uint8_t> data(4);
    data[0] = static_cast<uint8_t>((value >> 24) & 0xFF);
    data[1] = static_cast<uint8_t>((value >> 16) & 0xFF);
    data[2] = static_cast<uint8_t>((value >> 8) & 0xFF);
    data[3] = static_cast<uint8_t>(value & 0xFF);
    return WriteDB(dbNumber, offset, data);
}

int32_t Snap7MockServer::GetDBInt32(int dbNumber, int offset, int32_t& value)
{
    std::vector<uint8_t> data;
    int32_t ret = ReadDB(dbNumber, offset, 4, data);
    if (ret != EM_ERR_OK || data.size() < 4) {
        return EM_ERR_FAILED;
    }
    
    value = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
    return EM_ERR_OK;
}

int32_t Snap7MockServer::SetDBReal(int dbNumber, int offset, float value)
{
    uint32_t intVal;
    std::memcpy(&intVal, &value, sizeof(float));
    
    std::vector<uint8_t> data(4);
    data[0] = static_cast<uint8_t>((intVal >> 24) & 0xFF);
    data[1] = static_cast<uint8_t>((intVal >> 16) & 0xFF);
    data[2] = static_cast<uint8_t>((intVal >> 8) & 0xFF);
    data[3] = static_cast<uint8_t>(intVal & 0xFF);
    return WriteDB(dbNumber, offset, data);
}

int32_t Snap7MockServer::GetDBReal(int dbNumber, int offset, float& value)
{
    std::vector<uint8_t> data;
    int32_t ret = ReadDB(dbNumber, offset, 4, data);
    if (ret != EM_ERR_OK || data.size() < 4) {
        return EM_ERR_FAILED;
    }
    
    uint32_t intVal = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
    std::memcpy(&value, &intVal, sizeof(float));
    return EM_ERR_OK;
}

int32_t Snap7MockServer::SetDBBool(int dbNumber, int byteOffset, int bitOffset, bool value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = dbAreas_.find(dbNumber);
    if (it == dbAreas_.end() || byteOffset >= static_cast<int>(it->second.size())) {
        return EM_ERR_FAILED;
    }
    
    if (value) {
        it->second[byteOffset] |= (1 << bitOffset);
    } else {
        it->second[byteOffset] &= ~(1 << bitOffset);
    }
    
    return EM_ERR_OK;
}

int32_t Snap7MockServer::GetDBBool(int dbNumber, int byteOffset, int bitOffset, bool& value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = dbAreas_.find(dbNumber);
    if (it == dbAreas_.end() || byteOffset >= static_cast<int>(it->second.size())) {
        return EM_ERR_FAILED;
    }
    
    value = (it->second[byteOffset] & (1 << bitOffset)) != 0;
    return EM_ERR_OK;
}

int32_t Snap7MockServer::SetDBByte(int dbNumber, int offset, uint8_t value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = dbAreas_.find(dbNumber);
    if (it == dbAreas_.end() || offset >= static_cast<int>(it->second.size())) {
        printf("[SET] DB%d offset %d out of range or not exist\n", dbNumber, offset);
        return EM_ERR_FAILED;
    }
    
    it->second[offset] = value;
    printf("[SET] DB%d[%d] = %d (buffer addr=%p)\n", 
           dbNumber, offset, value, static_cast<void*>(it->second.data()));
    fflush(stdout);
    return EM_ERR_OK;
}

int32_t Snap7MockServer::GetDBByte(int dbNumber, int offset, uint8_t& value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = dbAreas_.find(dbNumber);
    if (it == dbAreas_.end() || offset >= static_cast<int>(it->second.size())) {
        return EM_ERR_FAILED;
    }
    
    value = it->second[offset];
    return EM_ERR_OK;
}

// ==================== 状态与回调 ====================

void Snap7MockServer::SetCpuStatus(int status)
{
    cpuStatus_ = status;
    
    if (running_ && server_ != nullptr) {
        S7Object obj = reinterpret_cast<S7Object>(server_);
        Srv_SetCpuStatus(obj, status);
    }
}

int Snap7MockServer::GetClientCount() const
{
    if (!running_ || server_ == nullptr) {
        return 0;
    }
    
    S7Object obj = reinterpret_cast<S7Object>(server_);
    int serverStatus = 0;
    int cpuStatus = 0;
    int clientsCount = 0;
    Srv_GetStatus(obj, serverStatus, cpuStatus, clientsCount);
    return clientsCount;
}

void Snap7MockServer::SetDataChangeCallback(DataChangeCallback callback)
{
    std::lock_guard<std::mutex> lock(mutex_);
    dataChangeCallback_ = callback;
}

void Snap7MockServer::GetStats(uint32_t& readCount, uint32_t& writeCount) const
{
    readCount = readCount_;
    writeCount = writeCount_;
}

void Snap7MockServer::ResetStats()
{
    readCount_ = 0;
    writeCount_ = 0;
}

// ==================== 回调处理 ====================

void S7API Snap7MockServer::EventCallback(void* usrPtr, PSrvEvent pEvent, int size)
{
    auto* self = static_cast<Snap7MockServer*>(usrPtr);
    if (self != nullptr) {
        self->OnEvent(pEvent, size);
    }
}

int S7API Snap7MockServer::RWAreaCallback(void* usrPtr, int sender, int operation, 
                                          PS7Tag pTag, void* pUsrData)
{
    auto* self = static_cast<Snap7MockServer*>(usrPtr);
    if (self != nullptr) {
        return self->OnRWArea(sender, operation, pTag, pUsrData);
    }
    return 0;
}

void Snap7MockServer::OnEvent(PSrvEvent pEvent, int size)
{
    // 可以在这里处理连接/断开等事件
    if (pEvent != nullptr) {
        LOGD(SERVICE, "Snap7MockServer: Event code=%{public}u, sender=%{public}d", 
             pEvent->EvtCode, pEvent->EvtSender);
    }
}

int Snap7MockServer::OnRWArea(int sender, int operation, PS7Tag pTag, void* pUsrData)
{
    if (pTag == nullptr || pUsrData == nullptr) {
        return 0;
    }
    
    // Area 0x84 = DB块
    if (pTag->Area == 0x84) {
        auto it = dbAreas_.find(pTag->DBNumber);
        if (it != dbAreas_.end()) {
            uint8_t* userData = static_cast<uint8_t*>(pUsrData);
            int start = pTag->Start;
            int size = pTag->Size;
            
            // 确保不越界
            if (start + size <= static_cast<int>(it->second.size())) {
                if (operation == 0) {
                    // 读操作：从我们的 buffer 复制数据到 pUsrData
                    memcpy(userData, it->second.data() + start, size);
                    readCount_++;
                } else {
                    // 写操作：从 pUsrData 复制数据到我们的 buffer
                    memcpy(it->second.data() + start, userData, size);
                    writeCount_++;
                    
                    // 通知上层
                    if (dataChangeCallback_) {
                        dataChangeCallback_(MockAreaType::DB, pTag->DBNumber, start, size, userData);
                    }
                }
            }
        }
    }
    
    return 0;  // 返回0表示允许操作
}

} // namespace ThingAccessManager
} // namespace OHOS
