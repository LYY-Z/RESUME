/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * 
 * Snap7 模拟PLC服务端 - 可执行程序
 * 用于本地测试西门子S7插件通信功能
 */

#include "snap7_mock_server.h"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <vector>
#include <ctime>

using namespace OHOS::ThingAccessManager;

// 全局运行标志
static volatile bool g_running = true;

// 信号处理
void SignalHandler(int signum)
{
    std::cout << "\n[INFO] 收到信号 " << signum << "，正在停止服务..." << std::endl;
    g_running = false;
}

// 打印帮助信息
void PrintHelp()
{
    std::cout << R"(
========================================
  Snap7 模拟PLC服务端 - 命令帮助
========================================
命令列表:
  help, h          - 显示帮助信息
  status, s        - 显示服务器状态
  list, l          - 列出所有DB块
  
数据操作:
  set db<n> <offset> <type> <value>
                   - 设置DB块数据
                   - offset支持10进制或16进制(0x开头)
                   - type支持:
                     byte/int8   (1字节)
                     short/int16 (2字节, 大端)
                     int/int32   (4字节, 大端)
                     real/float  (4字节, 浮点)
                     bool        (1位)
                   - 示例: set db1 0x652 byte 222
  
  get db<n> <offset> <type>
                   - 读取DB块数据
                   - 示例: get db1 0x11CC short
  
  dump db<n> [start] [len]
                   - 显示DB块原始数据
                   - 示例: dump db1 0 20
  
DB块管理:
  adddb <n> <size> - 添加DB块
                   - 示例: adddb 2 100
  deldb <n>        - 删除DB块
  
PLC控制:
  run              - 设置CPU为运行状态
  stop             - 设置CPU为停止状态
  
其他:
  clear, c         - 清屏
  quit, q, exit    - 退出程序
========================================
)" << std::endl;
}

// 打印状态
void PrintStatus(Snap7MockServer& server)
{
    uint32_t readCount, writeCount;
    server.GetStats(readCount, writeCount);
    
    std::cout << "\n===== 服务器状态 =====" << std::endl;
    std::cout << "运行状态: " << (server.IsRunning() ? "运行中" : "已停止") << std::endl;
    std::cout << "连接客户端: " << server.GetClientCount() << std::endl;
    std::cout << "读操作次数: " << readCount << std::endl;
    std::cout << "写操作次数: " << writeCount << std::endl;
    std::cout << "======================" << std::endl;
}

// 辅助函数：大端写入 Int16
void WriteInt16BE(Snap7MockServer& server, int dbNum, int offset, int16_t value) {
    server.SetDBByte(dbNum, offset, (uint8_t)((value >> 8) & 0xFF));
    server.SetDBByte(dbNum, offset + 1, (uint8_t)(value & 0xFF));
}

// 辅助函数：大端读取 Int16
int16_t ReadInt16BE(Snap7MockServer& server, int dbNum, int offset) {
    uint8_t b0 = 0, b1 = 0;
    server.GetDBByte(dbNum, offset, b0);
    server.GetDBByte(dbNum, offset + 1, b1);
    return (int16_t)((b0 << 8) | b1);
}

// 辅助函数：解析Offset (支持10进制和16进制)
int ParseOffset(const std::string& str) {
    try {
        if (str.find("0x") == 0 || str.find("0X") == 0) {
            return std::stoi(str, nullptr, 16);
        }
        return std::stoi(str);
    } catch (...) {
        return -1;
    }
}

// 预置点位结构
struct PointDef {
    int offset;
    std::string type;
};

// 初始化默认值
void InitDefaultValues(Snap7MockServer& server) {
    // 随机数种子
    std::srand(std::time(nullptr));

    // 完整点位列表
    std::vector<PointDef> points = {
        {0xE16, "int16"}, {0xE18, "int16"}, {0x11CE, "int16"}, {0x11CC, "int16"}, 
        {0x11CA, "int16"}, {0x11C8, "int16"}, {0x11C6, "int16"}, {0xE10, "int8"}, 
        {0xDB4, "int32"}, {0x7FD, "int8"}, {0x7FC, "int8"}, {0x11FC, "float"}, 
        {0x11F8, "float"}, {0x11B2, "int16"}, {0x11C0, "int16"}, {0x11C2, "int16"}, 
        {0x838, "int8"}, {0x83B, "int8"}, {0x83E, "int16"}, {0x83C, "int16"}, 
        {0x836, "int16"}, {0x834, "int16"}, {0xDDE, "int16"}, {0xDD4, "int16"}, 
        {0xDD6, "int16"}, {0xDD8, "int16"}, {0xDE0, "int16"}, {0xDDC, "int16"}, 
        {0xDDA, "int16"}, {0x6AD, "int8"}, {0x6AC, "int8"}, {0x652, "int8"}, 
        {0x653, "int8"}, {0x646, "int8"}, {0x647, "int8"}, {0x63A, "int8"}, 
        {0x63B, "int8"}, {0x62E, "int8"}, {0x62F, "int8"}, {0x622, "int8"}, 
        {0x623, "int8"}, {0x616, "int8"}, {0x617, "int8"}, {0x60A, "int8"}, 
        {0x60B, "int8"}, {0x5FE, "int8"}, {0x5FF, "int8"}, {0x5F2, "int8"}, 
        {0x5F3, "int8"}, {0x5E6, "int8"}, {0x5E7, "int8"}, {0x5DA, "int8"}, 
        {0x5DB, "int8"}, {0x5CE, "int8"}, {0x5CF, "int8"}, {0x5C2, "int8"}, 
        {0x5C3, "int8"}, {0x5B6, "int8"}, {0x5B7, "int8"}, {0x5AA, "int8"}, 
        {0x5AB, "int8"}, {0x59E, "int8"}, {0x59F, "int8"}, {0x592, "int8"}, 
        {0x593, "int8"}, {0x586, "int8"}, {0x587, "int8"}, {0x57A, "int8"}, 
        {0x57B, "int8"}, {0x56E, "int8"}, {0x56F, "int8"}, {0x562, "int8"}, 
        {0x563, "int8"}, {0x555, "int16"}, {0x557, "int8"}, {0x54A, "int8"}, 
        {0x54B, "int8"}, {0x53E, "int8"}, {0x53F, "int8"}, {0x532, "int8"}, 
        {0x533, "int8"}, {0x526, "int8"}, {0x527, "int8"}, {0x51A, "int8"}, 
        {0x51B, "int8"}, {0x50E, "int8"}, {0x50F, "int8"}, {0x502, "int8"}, 
        {0x503, "int8"}, {0x4F6, "int8"}, {0x4F7, "int8"}, {0x4EA, "int8"}, 
        {0x4EB, "int8"}, {0x4DE, "int8"}, {0x4DF, "int8"}, {0x4D2, "int8"}, 
        {0x4D3, "int8"}, {0x4C6, "int8"}, {0x4C7, "int8"}, {0x4BA, "int8"}, 
        {0x4BB, "int8"}, {0x4AE, "int8"}, {0x4AF, "int8"}, {0x4A2, "int8"}, 
        {0x4A3, "int8"}, {0x496, "int8"}, {0x497, "int8"}, {0x48A, "int8"}, 
        {0x48B, "int8"}, {0x47E, "int8"}, {0x47F, "int8"}, {0x472, "int8"}, 
        {0x473, "int8"}, {0x466, "int8"}, {0x467, "int8"}, {0x45B, "int8"}, 
        {0x45A, "int8"}, {0x44F, "int8"}, {0x44E, "int8"}, {0x442, "int8"}, 
        {0x443, "int8"}, {0x437, "int8"}, {0x436, "int8"}, {0x42B, "int8"}, 
        {0x42A, "int8"}, {0x41F, "int8"}, {0x41E, "int8"}, {0x413, "uint8"}, 
        {0x412, "int8"}, {0x407, "uint8"}, {0x407, "int8"}, {0xE16, "int16"}, 
        {0xE14, "int16"}, {0xE12, "int16"}, {0xDB0, "float"}, {0xDAC, "float"}, 
        {0xDB4, "int32"}, {0x11C8, "int16"}, {0x11CE, "int16"}, {0x11CC, "int16"}, 
        {0x11CA, "int16"}, {0x11C6, "int16"}, {0x11F6, "int16"}, {0x11F4, "int16"}, 
        {0x11F2, "int16"}, {0x11F0, "int16"}, {0x11EE, "int16"}, {0xDB4, "int32"}, 
        {0x7FD, "int8"}, {0x7FC, "int8"}, {0x11FC, "float"}, {0x11F8, "float"}, 
        {0x11C2, "int16"}, {0x11C0, "int16"}, {0x11B2, "int16"}, {0x836, "int16"}, 
        {0x834, "int16"}, {0x83E, "int16"}, {0x83C, "int16"}, {0x83B, "int8"}, 
        {0x838, "int8"}, {0x1204, "float"}, {0x1200, "float"}, {0x11E8, "int16"}, 
        {0x11EA, "int16"}, {0x11DA, "int16"}, {0x84A, "int16"}, {0x848, "int16"}, 
        {0x852, "int16"}, {0x850, "int16"}, {0x84F, "int8"}, {0x84C, "int8"}, 
        {0x761, "int8"}, {0x760, "int8"}, {0x757, "int8"}, {0x756, "int8"}, 
        {0x74D, "int8"}, {0x74C, "int8"}, {0x743, "int8"}, {0x742, "int8"}, 
        {0x739, "int8"}, {0x738, "int8"}, {0x72F, "int8"}, {0x72E, "int8"}, 
        {0x725, "int8"}, {0x724, "int8"}, {0x71B, "int8"}, {0x71A, "int8"}, 
        {0x6B7, "int8"}, {0x6B6, "int8"}, {0x6AD, "int8"}, {0x6AC, "int8"}, 
        {0x407, "int8"}, {0x406, "int8"}, {0x413, "int8"}, {0x412, "int8"}, 
        {0x41F, "int8"}, {0x41E, "int8"}, {0x42B, "int8"}, {0x42A, "int8"}, 
        {0x437, "int8"}, {0x436, "int8"}, {0x443, "int8"}, {0x442, "int8"}, 
        {0x44F, "int8"}, {0x44E, "int8"}, {0x45B, "int8"}, {0x45A, "int8"}, 
        {0xDB4, "int32"}, {0xDB0, "float"}, {0xDAC, "float"}, {0xDC0, "int32"}, 
        {0xDB8, "float"}, {0xDBC, "float"}, {0x467, "int8"}, {0x466, "int8"}, 
        {0x473, "int8"}, {0x472, "int8"}, {0x47F, "int8"}, {0x47E, "int8"}, 
        {0x48B, "int8"}, {0x48A, "int8"}, {0x497, "int8"}, {0x496, "int8"}, 
        {0x4A3, "int8"}, {0x4A2, "int8"}, {0x4AE, "int8"}, {0x4AF, "int8"}, 
        {0x4BA, "int8"}, {0x4BB, "int8"}, {0x4C7, "int8"}, {0x4C6, "int8"}, 
        {0x4D3, "int8"}, {0x4D2, "int8"}, {0x4DF, "int8"}, {0x4DE, "int8"}, 
        {0x4EB, "int8"}, {0x4EA, "int8"}, {0x4F7, "int8"}, {0x4F6, "int8"}, 
        {0x503, "int8"}, {0x502, "int8"}, {0x50E, "int8"}, {0x50F, "int8"}, 
        {0x51B, "int8"}, {0x51A, "int8"}, {0x527, "int8"}, {0x526, "int8"}, 
        {0x533, "int8"}, {0x532, "int8"}, {0x53E, "int8"}, {0x53F, "int8"}, 
        {0x54B, "int8"}, {0x54A, "int8"}, {0x556, "int8"}, {0x557, "int8"}, 
        {0x563, "int8"}, {0x562, "int8"}, {0x56F, "int8"}, {0x56E, "int8"}, 
        {0x57B, "int8"}, {0x57A, "int8"}, {0x587, "int8"}, {0x586, "int8"}, 
        {0x593, "int8"}, {0x592, "int8"}, {0x59F, "int8"}, {0x59E, "int8"}, 
        {0x5AB, "int8"}, {0x5AA, "int8"}, {0x5B7, "int8"}, {0x5B6, "int8"}, 
        {0x5C3, "int8"}, {0x5C2, "int8"}
    };

    std::cout << "[INFO] 正在初始化 " << points.size() << " 个点位 (随机值)..." << std::endl;

    for (const auto& p : points) {
        // 生成合理的随机值
        if (p.type == "int16" || p.type == "short") {
            int16_t val = (std::rand() % 1000); // 0-999
            WriteInt16BE(server, 1, p.offset, val);
            std::cout << "  Set DB1.0x" << std::hex << p.offset << " (" << p.type << ") = " << std::dec << val << std::endl;
        }
        else if (p.type == "int32" || p.type == "int") {
            int32_t val = (std::rand() % 100000); // 0-99999
            server.SetDBInt32(1, p.offset, val);
            std::cout << "  Set DB1.0x" << std::hex << p.offset << " (" << p.type << ") = " << std::dec << val << std::endl;
        }
        else if (p.type == "float" || p.type == "real") {
            float val = 20.0f + static_cast<float>(std::rand() % 100) / 10.0f; // 20.0 - 30.0
            server.SetDBReal(1, p.offset, val);
            std::cout << "  Set DB1.0x" << std::hex << p.offset << " (" << p.type << ") = " << std::dec << val << std::endl;
        }
        else if (p.type == "int8" || p.type == "byte" || p.type == "uint8") {
            // int8 范围是 -128 到 127，这里生成 0-100 的正数，避免负数困扰
            uint8_t val = (std::rand() % 100); 
            server.SetDBByte(1, p.offset, val);
            std::cout << "  Set DB1.0x" << std::hex << p.offset << " (" << p.type << ") = " << std::dec << (int)val << std::endl;
        }
        else if (p.type == "bool") {
            bool val = (std::rand() % 2 == 1);
            server.SetDBBool(1, p.offset, 0, val);
            std::cout << "  Set DB1.0x" << std::hex << p.offset << " (" << p.type << ") = " << (val ? "true" : "false") << std::endl;
        }
    }
    std::cout << "[INFO] 初始化完成。" << std::endl;
}

// 解析并执行命令
void ProcessCommand(const std::string& line, Snap7MockServer& server)
{
    std::istringstream iss(line);
    std::string cmd;
    iss >> cmd;
    
    if (cmd.empty()) {
        return;
    }
    
    // 转小写
    for (auto& c : cmd) {
        c = std::tolower(c);
    }
    
    if (cmd == "help" || cmd == "h") {
        PrintHelp();
    }
    else if (cmd == "status" || cmd == "s") {
        PrintStatus(server);
    }
    else if (cmd == "quit" || cmd == "q" || cmd == "exit") {
        g_running = false;
    }
    else if (cmd == "clear" || cmd == "c") {
        std::cout << "\033[2J\033[H";  // ANSI清屏
    }
    else if (cmd == "run") {
        server.SetCpuStatus(8);  // 运行状态
        std::cout << "[OK] CPU状态已设置为: 运行" << std::endl;
    }
    else if (cmd == "stop") {
        server.SetCpuStatus(4);  // 停止状态
        std::cout << "[OK] CPU状态已设置为: 停止" << std::endl;
    }
    else if (cmd == "list" || cmd == "l") {
        std::cout << "\n已注册的数据区域:" << std::endl;
        std::cout << "  - M区 (标志位)" << std::endl;
        std::cout << "  - I区 (输入)" << std::endl;
        std::cout << "  - Q区 (输出)" << std::endl;
        std::cout << "  - DB1 (2000字节) [默认]" << std::endl;
    }
    else if (cmd == "adddb") {
        int dbNum, size;
        if (iss >> dbNum >> size) {
            if (server.RegisterDB(dbNum, size) == 0) {
                std::cout << "[OK] 已添加 DB" << dbNum << "，大小: " << size << " 字节" << std::endl;
            } else {
                std::cout << "[ERROR] 添加DB块失败" << std::endl;
            }
        } else {
            std::cout << "[ERROR] 用法: adddb <db号> <大小>" << std::endl;
        }
    }
    else if (cmd == "deldb") {
        int dbNum;
        if (iss >> dbNum) {
            server.UnregisterDB(dbNum);
            std::cout << "[OK] 已删除 DB" << dbNum << std::endl;
        } else {
            std::cout << "[ERROR] 用法: deldb <db号>" << std::endl;
        }
    }
    else if (cmd == "set") {
        std::string area;
        std::string offsetStr;
        std::string type;
        
        if (iss >> area >> offsetStr >> type) {
            // 解析DB号
            int dbNum = 1;
            if (area.length() > 2 && (area.substr(0, 2) == "db" || area.substr(0, 2) == "DB")) {
                try {
                    dbNum = std::stoi(area.substr(2));
                } catch(...) {
                    std::cout << "[ERROR] 无效的DB号" << std::endl;
                    return;
                }
            }

            int offset = ParseOffset(offsetStr);
            if (offset < 0) {
                std::cout << "[ERROR] 无效的地址偏移: " << offsetStr << std::endl;
                return;
            }
            
            // 转小写方便比较
            for (auto& c : type) c = std::tolower(c);

            if (type == "int" || type == "int32") {
                int32_t value;
                if (iss >> value) {
                    if (server.SetDBInt32(dbNum, offset, value) == 0) {
                        std::cout << "[OK] DB" << dbNum << ".DBD0x" << std::hex << offset << std::dec << " = " << value << std::endl;
                    } else {
                        std::cout << "[ERROR] 写入失败" << std::endl;
                    }
                }
            }
            else if (type == "short" || type == "int16") {
                int16_t value;
                if (iss >> value) {
                    WriteInt16BE(server, dbNum, offset, value);
                    std::cout << "[OK] DB" << dbNum << ".DBW0x" << std::hex << offset << std::dec << " = " << value << std::endl;
                }
            }
            else if (type == "byte" || type == "int8") {
                int value;
                if (iss >> value) {
                    uint8_t byteValue = static_cast<uint8_t>(value & 0xFF);
                    if (server.SetDBByte(dbNum, offset, byteValue) == 0) {
                        std::cout << "[OK] DB" << dbNum << ".DBB0x" << std::hex << offset << std::dec << " = " << (int)byteValue << std::endl;
                    } else {
                        std::cout << "[ERROR] 写入失败" << std::endl;
                    }
                }
            }
            else if (type == "real" || type == "float") {
                float value;
                if (iss >> value) {
                    if (server.SetDBReal(dbNum, offset, value) == 0) {
                        std::cout << "[OK] DB" << dbNum << ".DBD0x" << std::hex << offset << std::dec << " = " << value << std::endl;
                    } else {
                        std::cout << "[ERROR] 写入失败" << std::endl;
                    }
                }
            }
            else if (type == "bool") {
                std::string valueStr;
                if (iss >> valueStr) {
                    bool value = (valueStr == "true" || valueStr == "1");
                    // 使用字节偏移，位偏移默认为0
                    int byteOff = offset;
                    int bitOff = 0;
                    
                    if (server.SetDBBool(dbNum, byteOff, bitOff, value) == 0) {
                        std::cout << "[OK] DB" << dbNum << ".DBX0x" << std::hex << byteOff << std::dec << "." << bitOff 
                                  << " = " << (value ? "true" : "false") << std::endl;
                    } else {
                        std::cout << "[ERROR] 写入失败" << std::endl;
                    }
                }
            }
            else {
                std::cout << "[ERROR] 未知类型: " << type << std::endl;
            }
        } else {
            std::cout << "[ERROR] 用法: set db<n> <offset> <type> <value>" << std::endl;
        }
    }
    else if (cmd == "get") {
        std::string area;
        std::string offsetStr;
        std::string type;
        
        if (iss >> area >> offsetStr >> type) {
            int dbNum = 1;
            if (area.length() > 2 && (area.substr(0, 2) == "db" || area.substr(0, 2) == "DB")) {
                 try {
                    dbNum = std::stoi(area.substr(2));
                } catch(...) {
                    std::cout << "[ERROR] 无效的DB号" << std::endl;
                    return;
                }
            }

            int offset = ParseOffset(offsetStr);
            if (offset < 0) {
                std::cout << "[ERROR] 无效的地址偏移: " << offsetStr << std::endl;
                return;
            }

            // 转小写
            for (auto& c : type) c = std::tolower(c);
            
            if (type == "int" || type == "int32") {
                int32_t value;
                if (server.GetDBInt32(dbNum, offset, value) == 0) {
                    std::cout << "DB" << dbNum << ".DBD0x" << std::hex << offset << std::dec << " = " << value << std::endl;
                } else {
                    std::cout << "[ERROR] 读取失败" << std::endl;
                }
            }
            else if (type == "short" || type == "int16") {
                int16_t value = ReadInt16BE(server, dbNum, offset);
                std::cout << "DB" << dbNum << ".DBW0x" << std::hex << offset << std::dec << " = " << value << std::endl;
            }
            else if (type == "byte" || type == "int8") {
                uint8_t value;
                if (server.GetDBByte(dbNum, offset, value) == 0) {
                    std::cout << "DB" << dbNum << ".DBB0x" << std::hex << offset << std::dec << " = " << static_cast<int>(value) << std::endl;
                } else {
                    std::cout << "[ERROR] 读取失败" << std::endl;
                }
            }
            else if (type == "real" || type == "float") {
                float value;
                if (server.GetDBReal(dbNum, offset, value) == 0) {
                    std::cout << "DB" << dbNum << ".DBD0x" << std::hex << offset << std::dec << " = " << value << std::endl;
                } else {
                    std::cout << "[ERROR] 读取失败" << std::endl;
                }
            }
            else if (type == "bool") {
                bool value;
                if (server.GetDBBool(dbNum, offset, 0, value) == 0) {
                    std::cout << "DB" << dbNum << ".DBX0x" << std::hex << offset << std::dec << ".0 = " 
                              << (value ? "true" : "false") << std::endl;
                } else {
                    std::cout << "[ERROR] 读取失败" << std::endl;
                }
            }
        } else {
            std::cout << "[ERROR] 用法: get db<n> <offset> <type>" << std::endl;
        }
    }
    else if (cmd == "dump") {
        std::string area;
        int start = 0, len = 20;
        
        if (iss >> area) {
            iss >> start >> len;
            
            int dbNum = 1;
            if (area.length() > 2 && (area.substr(0, 2) == "db" || area.substr(0, 2) == "DB")) {
                try {
                    dbNum = std::stoi(area.substr(2));
                } catch(...) {}
            }
            
            std::vector<uint8_t> data;
            if (server.ReadDB(dbNum, start, len, data) == 0) {
                std::cout << "\nDB" << dbNum << " [" << start << " - " << (start + len - 1) << "]:" << std::endl;
                
                for (size_t i = 0; i < data.size(); i++) {
                    if (i % 16 == 0) {
                        std::cout << std::setw(4) << std::setfill('0') << std::hex << (start + i) << ": ";
                    }
                    std::cout << std::setw(2) << std::setfill('0') << std::hex 
                              << static_cast<int>(data[i]) << " ";
                    if ((i + 1) % 16 == 0) {
                        std::cout << std::endl;
                    }
                }
                std::cout << std::dec << std::endl;
            } else {
                std::cout << "[ERROR] 读取失败" << std::endl;
            }
        } else {
            std::cout << "[ERROR] 用法: dump db<n> [start] [len]" << std::endl;
        }
    }
    else {
        std::cout << "[ERROR] 未知命令: " << cmd << " (输入 help 查看帮助)" << std::endl;
    }
}

int main(int argc, char* argv[])
{
    // 设置信号处理
    signal(SIGINT, SignalHandler);
    signal(SIGTERM, SignalHandler);
    
    // 解析参数
    std::string ipAddress = "0.0.0.0";
    if (argc > 1) {
        ipAddress = argv[1];
    }
    
    std::cout << R"(
╔═══════════════════════════════════════════════════════════╗
║         Snap7 模拟PLC服务端 v1.5                          ║
║         用于西门子S7协议插件本地测试                      ║
╚═══════════════════════════════════════════════════════════╝
)" << std::endl;
    
    // 获取服务器实例
    Snap7MockServer& server = Snap7MockServer::GetInstance();
    
    // 注册默认DB块
    std::cout << "[INFO] 初始化数据区域..." << std::endl;
    server.RegisterDB(1, 5000);   // DB1, 5000字节
    
    // 初始化点位默认值
    InitDefaultValues(server);

    // 启动服务器
    std::cout << "[INFO] 启动服务器，监听地址: " << ipAddress << ":102" << std::endl;
    
    if (server.Start(ipAddress) != 0) {
        std::cerr << "[ERROR] 服务器启动失败！" << std::endl;
        std::cerr << "        请检查:" << std::endl;
        std::cerr << "        1. 端口102是否被占用" << std::endl;
        std::cerr << "        2. 是否有足够权限（可能需要sudo）" << std::endl;
        return 1;
    }
    
    std::cout << "[OK] 服务器启动成功！" << std::endl;
    std::cout << "\n输入 'help' 查看可用命令\n" << std::endl;
    
    // 主循环 - 交互式命令行
    std::string line;
    while (g_running) {
        std::cout << "PLC> ";
        std::cout.flush();
        
        if (!std::getline(std::cin, line)) {
            break;
        }
        
        ProcessCommand(line, server);
    }
    
    // 停止服务器
    std::cout << "\n[INFO] 正在停止服务器..." << std::endl;
    server.Stop();
    std::cout << "[OK] 服务器已停止，再见！" << std::endl;
    
    return 0;
}
