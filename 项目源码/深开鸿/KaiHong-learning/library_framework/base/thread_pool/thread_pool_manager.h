/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef THREAD_POOL_MANAGER_H
#define THREAD_POOL_MANAGER_H

#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <atomic>
#include <unordered_map>
#include <memory>
#include <chrono>

namespace OHOS {
namespace ThingAccessManager {

/**
 * @brief 任务优先级
 */
enum class TaskPriority : uint8_t {
    HIGH = 0,      // 高优先级(紧急命令)
    NORMAL = 1,    // 普通优先级(常规命令)
    LOW = 2        // 低优先级(后台任务)
};

/**
 * @brief 任务类型
 */
enum class TaskType : uint8_t {
    SHORT_RUNNING,   // 短期任务(< 100ms)
    LONG_RUNNING     // 长期任务(监听/轮询等)
};

/**
 * @brief 任务结构
 */
struct Task {
    std::string taskId;
    std::function<void()> func;
    TaskPriority priority;
    TaskType type;
    std::chrono::steady_clock::time_point submitTime;
    
    // 优先级队列比较器
    bool operator<(const Task& other) const {
        if (priority != other.priority) {
            return priority > other.priority; // 数值小的优先级高
        }
        return submitTime > other.submitTime; // 先提交的优先
    }
};

/**
 * @brief 线程池管理器
 * @description 每个插件独立拥有自己的线程池,实现插件间的资源隔离
 * 
 * 特性:
 * 1. 优先级队列(高/中/低)
 * 2. 任务类型分离(短期/长期)
 * 3. 任务取消
 * 4. 线程安全
 * 5. 支持多实例(每个插件独立)
 * 
 * 使用示例:
 * @code
 * // 创建插件独立的线程池
 * auto threadPool = std::make_unique<ThreadPoolManager>();
 * threadPool->Init(2, 2);  // 2个短任务线程 + 2个长任务线程
 * 
 * // 提交短期任务
 * std::string taskId = threadPool->SubmitTask([]() {
 *     // 执行快速任务
 * }, TaskPriority::HIGH);
 * 
 * // 提交长期任务
 * std::string longTaskId = threadPool->SubmitLongRunningTask([]() {
 *     while (isRunning) {
 *         // 轮询任务
 *     }
 * });
 * 
 * // 取消任务
 * threadPool->CancelTask(longTaskId);
 * @endcode
 */
class ThreadPoolManager {
public:
    /**
     * @brief 构造函数（支持多实例）
     */
    ThreadPoolManager();
    
    ~ThreadPoolManager();
    
    // 禁止拷贝和赋值
    ThreadPoolManager(const ThreadPoolManager&) = delete;
    ThreadPoolManager& operator=(const ThreadPoolManager&) = delete;
    
    /**
     * @brief 初始化线程池
     * @param shortTaskThreads 短期任务线程数(每个插件独立拥有，默认2个)
     * @param longTaskThreads 长期任务线程数(每个插件独立拥有，默认2个)
     * @note 方案2: 每个插件独立拥有2个短任务线程和2个长任务线程
     */
    void Init(size_t shortTaskThreads = 2, size_t longTaskThreads = 2);
    
    /**
     * @brief 停止线程池
     * @description 等待所有任务完成后停止
     */
    void Shutdown();
    
    /**
     * @brief 提交短期任务
     * @param task 任务函数
     * @param priority 优先级
     * @return taskId 任务ID
     * @note 短任务执行时，所有长任务会自动暂停，避免资源冲突
     */
    std::string SubmitTask(std::function<void()> task, 
                          TaskPriority priority = TaskPriority::NORMAL);
    
    /**
     * @brief 提交长期运行任务
     * @param task 任务函数
     * @param priority 优先级(默认LOW，轮询任务使用)
     * @return taskId 任务ID
     * @note 长任务在执行前会检查是否有短任务运行，有则跳过本次执行
     */
    std::string SubmitLongRunningTask(std::function<void()> task, 
                                     TaskPriority priority = TaskPriority::LOW);
    
    /**
     * @brief 取消任务
     * @param taskId 任务ID
     * @return true成功, false失败
     */
    bool CancelTask(const std::string& taskId);
    
    /**
     * @brief 检查任务是否被取消
     * @param taskId 任务ID
     * @return true已取消, false未取消
     */
    bool IsTaskCancelled(const std::string& taskId);
    
    /**
     * @brief 检查是否有任何短任务正在执行
     * @return true有短任务执行中, false没有短任务
     * @note 用于长任务（轮询）判断是否应该跳过本次执行，避免与短任务（命令）冲突
     */
    bool HasRunningShortTask();
    
    /**
     * @brief 清空所有等待中的长任务
     * @note 在短任务开始时调用，确保长任务不会在短任务期间执行
     */
    void ClearPendingLongTasks();
    
    /**
     * @brief 获取线程池状态
     * @param shortThreads 短期任务线程数
     * @param longThreads 长期任务线程数
     * @param pendingTasks 等待中的任务数
     */
    void GetStatus(size_t& shortThreads, size_t& longThreads, size_t& pendingTasks);
    
    /**
     * @brief 等待所有短期任务完成
     */
    void WaitForAllShortTasks();

private:
    
    /**
     * @brief 短期任务工作线程
     */
    void ShortTaskWorker();
    
    /**
     * @brief 长期任务工作线程
     */
    void LongTaskWorker();
    
    /**
     * @brief 生成任务ID
     */
    std::string GenerateTaskId();
    
    /**
     * @brief 清理已完成的任务标志
     */
    void CleanupTaskFlags();
    
    // 短期任务相关
    std::vector<std::thread> shortTaskWorkers_;
    std::priority_queue<Task> shortTaskQueue_;
    std::mutex shortTaskMutex_;
    std::condition_variable shortTaskCv_;
    std::atomic<size_t> shortTaskCount_{0};
    
    // 长期任务相关
    std::vector<std::thread> longTaskWorkers_;
    std::priority_queue<Task> longTaskQueue_;  // 改为优先级队列
    std::mutex longTaskMutex_;
    std::condition_variable longTaskCv_;
    
    // 任务管理
    std::unordered_map<std::string, std::shared_ptr<std::atomic<bool>>> taskCancelFlags_;
    std::mutex taskFlagMutex_;
    
    // ✅ 全局短任务执行计数器（用于暂停所有长任务）
    std::atomic<int32_t> runningShortTaskCount_{0};
    
    // 控制标志
    std::atomic<bool> isShutdown_{false};
    std::atomic<bool> isInitialized_{false};
    std::atomic<uint64_t> taskIdCounter_{0};
    
    // 配置
    size_t maxShortTaskThreads_{2};
    size_t maxLongTaskThreads_{2};
};

} // ThingAccessManager
} // OHOS

#endif // THREAD_POOL_MANAGER_H

