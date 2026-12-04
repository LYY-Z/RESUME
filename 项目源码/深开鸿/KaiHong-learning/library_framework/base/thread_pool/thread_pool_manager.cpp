/*
 * Copyright (c) 2025 Shenzhen Kaihong Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "thread_pool_manager.h"
#include <sstream>
#include <iomanip>

namespace OHOS {
namespace ThingAccessManager {

ThreadPoolManager::ThreadPoolManager()
{
    // 支持多实例，每个插件独立拥有线程池
}

ThreadPoolManager::~ThreadPoolManager()
{
    Shutdown();
}

void ThreadPoolManager::Init(size_t shortTaskThreads, size_t longTaskThreads)
{
    if (isInitialized_.load()) {
        return; // 已初始化，防止重复初始化
    }
    
    maxShortTaskThreads_ = shortTaskThreads;
    maxLongTaskThreads_ = longTaskThreads;
    
    // 为当前插件创建短期任务线程（每个插件独立）
    for (size_t i = 0; i < shortTaskThreads; ++i) {
        shortTaskWorkers_.emplace_back(&ThreadPoolManager::ShortTaskWorker, this);
    }
    
    // 为当前插件创建长期任务线程（每个插件独立）
    for (size_t i = 0; i < longTaskThreads; ++i) {
        longTaskWorkers_.emplace_back(&ThreadPoolManager::LongTaskWorker, this);
    }
    
    isInitialized_.store(true);
}

void ThreadPoolManager::Shutdown()
{
    if (!isInitialized_.load()) {
        return;
    }
    
    isShutdown_.store(true);
    
    // 唤醒所有等待的线程
    shortTaskCv_.notify_all();
    longTaskCv_.notify_all();
    
    // 等待短期任务线程结束
    for (auto& worker : shortTaskWorkers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    
    // 等待长期任务线程结束
    for (auto& worker : longTaskWorkers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    
    shortTaskWorkers_.clear();
    longTaskWorkers_.clear();
    
    isInitialized_.store(false);
}

std::string ThreadPoolManager::SubmitTask(std::function<void()> task, 
                                          TaskPriority priority)
{
    if (!isInitialized_.load()) {
        Init(); // 自动初始化
    }
    
    std::string taskId = GenerateTaskId();
    
    Task newTask;
    newTask.taskId = taskId;
    newTask.func = std::move(task);
    newTask.priority = priority;
    newTask.type = TaskType::SHORT_RUNNING;
    newTask.submitTime = std::chrono::steady_clock::now();
    
    // 创建取消标志
    {
        std::lock_guard<std::mutex> lock(taskFlagMutex_);
        taskCancelFlags_[taskId] = std::make_shared<std::atomic<bool>>(false);
    }
    
    // 加入队列
    {
        std::lock_guard<std::mutex> lock(shortTaskMutex_);
        shortTaskQueue_.push(std::move(newTask));
        shortTaskCount_++;
    }
    
    shortTaskCv_.notify_one();
    
    return taskId;
}

std::string ThreadPoolManager::SubmitLongRunningTask(std::function<void()> task, 
                                                      TaskPriority priority)
{
    if (!isInitialized_.load()) {
        Init(); // 自动初始化
    }
    
    std::string taskId = GenerateTaskId();
    
    Task newTask;
    newTask.taskId = taskId;
    newTask.func = std::move(task);
    newTask.priority = priority;  // 使用传入的优先级
    newTask.type = TaskType::LONG_RUNNING;
    newTask.submitTime = std::chrono::steady_clock::now();
    
    // 创建取消标志
    {
        std::lock_guard<std::mutex> lock(taskFlagMutex_);
        taskCancelFlags_[taskId] = std::make_shared<std::atomic<bool>>(false);
    }
    
    // 加入优先级队列
    {
        std::lock_guard<std::mutex> lock(longTaskMutex_);
        longTaskQueue_.push(std::move(newTask));
    }
    
    longTaskCv_.notify_one();
    
    return taskId;
}

bool ThreadPoolManager::CancelTask(const std::string& taskId)
{
    std::lock_guard<std::mutex> lock(taskFlagMutex_);
    auto it = taskCancelFlags_.find(taskId);
    if (it != taskCancelFlags_.end()) {
        it->second->store(true);
        return true;
    }
    return false;
}

bool ThreadPoolManager::IsTaskCancelled(const std::string& taskId)
{
    std::lock_guard<std::mutex> lock(taskFlagMutex_);
    auto it = taskCancelFlags_.find(taskId);
    if (it != taskCancelFlags_.end()) {
        return it->second->load();
    }
    return false;
}

bool ThreadPoolManager::HasRunningShortTask()
{
    return runningShortTaskCount_.load() > 0;
}

void ThreadPoolManager::ClearPendingLongTasks()
{
    std::lock_guard<std::mutex> lock(longTaskMutex_);
    
    // 清空长任务队列（优先级队列需要循环pop）
    while (!longTaskQueue_.empty()) {
        const auto& task = longTaskQueue_.top();
        
        // 标记任务为已取消
        {
            std::lock_guard<std::mutex> flagLock(taskFlagMutex_);
            auto it = taskCancelFlags_.find(task.taskId);
            if (it != taskCancelFlags_.end()) {
                it->second->store(true);  // 设置取消标志
            }
        }
        
        longTaskQueue_.pop();
    }
}

void ThreadPoolManager::GetStatus(size_t& shortThreads, size_t& longThreads, size_t& pendingTasks)
{
    shortThreads = shortTaskWorkers_.size();
    longThreads = longTaskWorkers_.size();
    
    {
        std::lock_guard<std::mutex> lock(shortTaskMutex_);
        pendingTasks = shortTaskQueue_.size();
    }
}

void ThreadPoolManager::WaitForAllShortTasks()
{
    while (shortTaskCount_.load() > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void ThreadPoolManager::ShortTaskWorker()
{
    while (!isShutdown_.load()) {
        Task task;
        
        {
            std::unique_lock<std::mutex> lock(shortTaskMutex_);
            shortTaskCv_.wait(lock, [this] {
                return !shortTaskQueue_.empty() || isShutdown_.load();
            });
            
            if (isShutdown_.load() && shortTaskQueue_.empty()) {
                return;
            }
            
            if (!shortTaskQueue_.empty()) {
                task = std::move(const_cast<Task&>(shortTaskQueue_.top()));
                shortTaskQueue_.pop();
            } else {
                continue;
            }
        }
        
        // ✅ 增加全局短任务计数（表示有短任务正在执行，所有长任务应该暂停）
        int32_t prevCount = runningShortTaskCount_.fetch_add(1);
        
        // ✅ 如果这是第一个短任务（从0变为1），清空所有等待中的长任务
        if (prevCount == 0) {
            ClearPendingLongTasks();
        }
        
        // ✅ 使用 RAII 确保计数一定被减少
        auto decreaseCount = [this]() {
            runningShortTaskCount_.fetch_sub(1);
        };
        std::shared_ptr<void> countGuard(nullptr, [decreaseCount](void*) { decreaseCount(); });
        
        // 检查是否被取消
        if (!IsTaskCancelled(task.taskId)) {
            try {
                task.func();
            } catch (...) {
                // 捕获异常,防止线程崩溃
            }
        }
        
        // 清理取消标志
        {
            std::lock_guard<std::mutex> lock(taskFlagMutex_);
            taskCancelFlags_.erase(task.taskId);
        }
        
        shortTaskCount_--;
        // countGuard 析构时会自动减少全局短任务计数
    }
}

void ThreadPoolManager::LongTaskWorker()
{
    while (!isShutdown_.load()) {
        Task task;
        
        {
            std::unique_lock<std::mutex> lock(longTaskMutex_);
            longTaskCv_.wait(lock, [this] {
                return !longTaskQueue_.empty() || isShutdown_.load();
            });
            
            if (isShutdown_.load() && longTaskQueue_.empty()) {
                return;
            }
            
            if (!longTaskQueue_.empty()) {
                task = std::move(const_cast<Task&>(longTaskQueue_.top()));
                longTaskQueue_.pop();
            } else {
                continue;
            }
        }
        
        // ✅ 执行前检查：如果有短任务正在执行，则放弃执行
        // 说明：短任务开始时会清空队列，但为防止任务取出后、执行前短任务开始的时间窗口，这里再次检查
        if (runningShortTaskCount_.load() > 0) {
            std::lock_guard<std::mutex> lock(taskFlagMutex_);
            taskCancelFlags_.erase(task.taskId);
            continue;
        }
        
        // 如果关闭中，跳过执行
        if (isShutdown_.load()) {
            std::lock_guard<std::mutex> lock(taskFlagMutex_);
            taskCancelFlags_.erase(task.taskId);
            continue;
        }
        
        // 执行长期任务(可能需要定期检查取消标志)
        if (!IsTaskCancelled(task.taskId)) {
            try {
                task.func();
            } catch (...) {
                // 捕获异常,防止线程崩溃
            }
        }
        
        // 清理取消标志
        {
            std::lock_guard<std::mutex> lock(taskFlagMutex_);
            taskCancelFlags_.erase(task.taskId);
        }
    }
}

std::string ThreadPoolManager::GenerateTaskId()
{
    uint64_t id = taskIdCounter_.fetch_add(1);
    std::ostringstream oss;
    oss << "task_" << std::this_thread::get_id() << "_" << id;
    return oss.str();
}

void ThreadPoolManager::CleanupTaskFlags()
{
    std::lock_guard<std::mutex> lock(taskFlagMutex_);
    // 定期清理已完成的任务标志(可选实现)
}

} // ThingAccessManager
} // OHOS

