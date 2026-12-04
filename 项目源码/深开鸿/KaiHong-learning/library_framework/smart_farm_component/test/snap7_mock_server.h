/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef SNAP7_MOCK_SERVER_H
#define SNAP7_MOCK_SERVER_H

#include <map>
#include <mutex>
#include <atomic>
#include <thread>
#include <string>
#include <vector>
#include <functional>
#include <cstdint>
#include "snap7_libmain.h"  // For TSrvEvent, TS7Tag types

namespace OHOS {
namespace ThingAccessManager {

/**
 * @brief 模拟PLC数据区域类型
 */
enum class MockAreaType {
    PE = 0x81,      // 输入映像区 (I)
    PA = 0x82,      // 输出映像区 (Q)
    MK = 0x83,      // 标志位 (M)
    DB = 0x84,      // 数据块 (DB)
};

/**
 * @brief 数据变化回调类型
 */
using DataChangeCallback = std::function<void(MockAreaType area, int dbNumber, 
                                               int start, int size, 
                                               const uint8_t* data)>;

/**
 * @brief Snap7 模拟PLC服务端
 * @description 模拟西门子S7 PLC设备，用于测试和开发调试
 * 
 * 功能：
 * - 监听S7协议连接请求
 * - 提供DB块、M、I、Q数据区域
 * - 支持读写操作
 * - 支持数据变化回调
 * 
 * 使用场景：
 * - 插件功能测试（无需真实PLC）
 * - 开发调试
 * - 功能演示
 */
class Snap7MockServer {
public:
    /**
     * @brief 获取单例实例
     */
    static Snap7MockServer& GetInstance();

    /**
     * @brief 启动模拟PLC服务端
     * @param ipAddress 监听IP地址（默认0.0.0.0监听所有网卡）
     * @return int32_t 0成功，其他失败
     */
    int32_t Start(const std::string& ipAddress = "0.0.0.0");

    /**
     * @brief 停止服务端
     * @return int32_t 0成功，其他失败
     */
    int32_t Stop();

    /**
     * @brief 检查服务端是否运行中
     */
    bool IsRunning() const;

    /**
     * @brief 注册DB数据块
     * @param dbNumber DB块号
     * @param size 数据块大小（字节）
     * @return int32_t 0成功，其他失败
     */
    int32_t RegisterDB(int dbNumber, int size);

    /**
     * @brief 注销DB数据块
     * @param dbNumber DB块号
     * @return int32_t 0成功，其他失败
     */
    int32_t UnregisterDB(int dbNumber);

    /**
     * @brief 设置M区大小
     * @param size M区大小（字节）
     * @return int32_t 0成功，其他失败
     */
    int32_t SetMKSize(int size);

    /**
     * @brief 设置I区大小
     * @param size I区大小（字节）
     * @return int32_t 0成功，其他失败
     */
    int32_t SetPESize(int size);

    /**
     * @brief 设置Q区大小
     * @param size Q区大小（字节）
     * @return int32_t 0成功，其他失败
     */
    int32_t SetPASize(int size);

    // ==================== 数据操作 ====================

    /**
     * @brief 写入DB块数据（服务端内部设置）
     * @param dbNumber DB块号
     * @param start 起始地址
     * @param data 数据
     * @return int32_t 0成功，其他失败
     */
    int32_t WriteDB(int dbNumber, int start, const std::vector<uint8_t>& data);

    /**
     * @brief 读取DB块数据
     * @param dbNumber DB块号
     * @param start 起始地址
     * @param size 读取大小
     * @param data 输出数据
     * @return int32_t 0成功，其他失败
     */
    int32_t ReadDB(int dbNumber, int start, int size, std::vector<uint8_t>& data);

    /**
     * @brief 写入M区数据
     */
    int32_t WriteMK(int start, const std::vector<uint8_t>& data);

    /**
     * @brief 读取M区数据
     */
    int32_t ReadMK(int start, int size, std::vector<uint8_t>& data);

    /**
     * @brief 写入I区数据（模拟输入信号）
     */
    int32_t WritePE(int start, const std::vector<uint8_t>& data);

    /**
     * @brief 读取Q区数据
     */
    int32_t ReadPA(int start, int size, std::vector<uint8_t>& data);

    // ==================== 便捷数据操作 ====================

    /**
     * @brief 设置DB块整数值
     */
    int32_t SetDBInt32(int dbNumber, int offset, int32_t value);

    /**
     * @brief 获取DB块整数值
     */
    int32_t GetDBInt32(int dbNumber, int offset, int32_t& value);

    /**
     * @brief 设置DB块浮点值
     */
    int32_t SetDBReal(int dbNumber, int offset, float value);

    /**
     * @brief 获取DB块浮点值
     */
    int32_t GetDBReal(int dbNumber, int offset, float& value);

    /**
     * @brief 设置DB块布尔值
     */
    int32_t SetDBBool(int dbNumber, int byteOffset, int bitOffset, bool value);

    /**
     * @brief 获取DB块布尔值
     */
    int32_t GetDBBool(int dbNumber, int byteOffset, int bitOffset, bool& value);

    /**
     * @brief 设置DB块字节值（单字节）
     */
    int32_t SetDBByte(int dbNumber, int offset, uint8_t value);

    /**
     * @brief 获取DB块字节值（单字节）
     */
    int32_t GetDBByte(int dbNumber, int offset, uint8_t& value);

    // ==================== 状态与回调 ====================

    /**
     * @brief 设置CPU状态
     * @param status 0=停止, 8=运行
     */
    void SetCpuStatus(int status);

    /**
     * @brief 获取当前连接的客户端数量
     */
    int GetClientCount() const;

    /**
     * @brief 设置数据变化回调
     */
    void SetDataChangeCallback(DataChangeCallback callback);

    /**
     * @brief 获取统计信息
     * @param readCount 读操作计数
     * @param writeCount 写操作计数
     */
    void GetStats(uint32_t& readCount, uint32_t& writeCount) const;

    /**
     * @brief 重置统计信息
     */
    void ResetStats();

private:
    Snap7MockServer();
    ~Snap7MockServer();
    Snap7MockServer(const Snap7MockServer&) = delete;
    Snap7MockServer& operator=(const Snap7MockServer&) = delete;

    // 事件回调处理
    static void S7API EventCallback(void* usrPtr, PSrvEvent pEvent, int size);
    static int S7API RWAreaCallback(void* usrPtr, int sender, int operation, 
                                    PS7Tag pTag, void* pUsrData);
    void OnEvent(PSrvEvent pEvent, int size);
    int OnRWArea(int sender, int operation, PS7Tag pTag, void* pUsrData);

    // 内部成员
    void* server_;                          // Snap7服务器句柄
    std::atomic<bool> running_{false};
    mutable std::mutex mutex_;
    
    // 数据区域
    std::map<int, std::vector<uint8_t>> dbAreas_;    // DB块数据
    std::vector<uint8_t> mkArea_;                     // M区数据
    std::vector<uint8_t> peArea_;                     // I区数据
    std::vector<uint8_t> paArea_;                     // Q区数据
    
    // CPU状态
    int cpuStatus_ = 8;  // 默认运行状态
    
    // 回调
    DataChangeCallback dataChangeCallback_;
    
    // 统计
    std::atomic<uint32_t> readCount_{0};
    std::atomic<uint32_t> writeCount_{0};
};

} // namespace ThingAccessManager
} // namespace OHOS

#endif // SNAP7_MOCK_SERVER_H
