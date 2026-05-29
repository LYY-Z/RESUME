# C++ 方向 · 04 · Linux 系统编程

> **覆盖简历条目**：SCHED_FIFO 实时调度（3ms→0.8ms）、CPU 亲和性、epoll 封装、mmap、信号处理
> **难度**：⭐⭐⭐ 嵌入式/机器人 C++ 岗必考

---

## 目录

- [一、进程与线程](#一进程与线程)
- [二、进程间通信（IPC）](#二进程间通信ipc)
- [三、信号处理](#三信号处理)
- [四、epoll 高性能 I/O](#四epoll-高性能-io)
- [五、实时系统编程](#五实时系统编程)
- [六、mmap 文件映射](#六mmap-文件映射)
- [七、面试高频问答](#七面试高频问答)

---

## 一、进程与线程

```cpp
#include <unistd.h>
#include <sys/wait.h>

// fork：创建子进程（复制父进程的地址空间）
pid_t pid = fork();
if (pid < 0) {
    perror("fork");
} else if (pid == 0) {
    // 子进程
    execl("/bin/ls", "ls", "-l", nullptr);  // 替换进程映像
    // exec 成功后不返回，失败才返回
    _exit(1);  // 子进程失败用 _exit，不调 atexit handlers
} else {
    // 父进程，pid 是子进程 ID
    int status;
    waitpid(pid, &status, 0);  // 等待子进程结束（防止僵尸进程）
    if (WIFEXITED(status)) {
        std::cout << "Exit code: " << WEXITSTATUS(status) << "\n";
    }
}

// pthread vs std::thread
// std::thread 是对 pthread 的 C++ 封装
// 底层都是 clone() 系统调用
// 区别：std::thread 更安全（RAII），但不能设置高级属性（栈大小、实时调度）
// 解决：创建后用 native_handle() 获取 pthread_t，再设置属性

std::thread t(worker);
pthread_t native = t.native_handle();
// 设置实时调度
struct sched_param param{.sched_priority = 80};
pthread_setschedparam(native, SCHED_FIFO, &param);
t.join();
```

---

## 二、进程间通信（IPC）

```cpp
// 方式1：共享内存（最快的 IPC，读写延迟 < 1μs）
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>

// 创建/打开共享内存
int shm_fd = shm_open("/my_shm", O_CREAT | O_RDWR, 0666);
ftruncate(shm_fd, sizeof(SharedData));
SharedData *shm = static_cast<SharedData *>(
    mmap(nullptr, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0));

// 写入（需要同步机制，如信号量或原子变量）
shm->value = 42;

// 清理
munmap(shm, sizeof(SharedData));
shm_unlink("/my_shm");

// 方式2：POSIX 消息队列
#include <mqueue.h>
mqd_t mq = mq_open("/my_queue", O_CREAT | O_RDWR, 0666, nullptr);

char buf[256] = "hello";
mq_send(mq, buf, strlen(buf), 0);  // 发送

char recv_buf[256];
mq_receive(mq, recv_buf, sizeof(recv_buf), nullptr);  // 接收

mq_close(mq);
mq_unlink("/my_queue");

// 方式3：POSIX 信号量（用于同步，不是通信）
#include <semaphore.h>
sem_t *sem = sem_open("/my_sem", O_CREAT, 0666, 0);  // 初始值=0
sem_post(sem);   // V 操作（+1，可能唤醒等待者）
sem_wait(sem);   // P 操作（-1，若=0则阻塞等待）
sem_close(sem);
sem_unlink("/my_sem");

// 方式4：Unix Domain Socket（本机进程间可靠全双工通信）
// 适合数据量大、需要双向通信的场景（如 ROS 节点通信底层）
int sock = socket(AF_UNIX, SOCK_STREAM, 0);
// ...（和 TCP socket 操作类似，但 sockaddr_un 替代 sockaddr_in）
```

---

## 三、信号处理

```cpp
#include <signal.h>
#include <atomic>

// 信号：异步通知（SIGINT=Ctrl+C, SIGTERM=kill, SIGSEGV=段错误）

// 不推荐（旧风格）：
signal(SIGINT, [](int sig) { printf("Interrupted\n"); });

// 推荐（POSIX sigaction，更多控制）：
struct sigaction sa{};
sa.sa_handler = [](int sig) {
    // 信号处理函数中可以安全调用的函数极少（异步信号安全函数）
    // printf 是异步信号不安全的！不要用
    // 常见做法：设置一个 volatile sig_atomic_t 标志
};
sigemptyset(&sa.sa_mask);
sa.sa_flags = SA_RESTART;  // 被信号中断的系统调用自动重启
sigaction(SIGINT, &sa, nullptr);

// 正确的优雅退出（你的 ROS 节点/驱动程序必备）
namespace {
    volatile sig_atomic_t g_shutdown = 0;
}

void signal_handler(int sig) {
    g_shutdown = 1;  // sig_atomic_t 是唯一在信号处理函数中安全写的类型
}

// 或者用 C++ 的 atomic（实际上也可以，atomic store 对信号是安全的）
std::atomic<bool> g_running{true};

void signal_handler_cpp(int sig) {
    g_running.store(false, std::memory_order_relaxed);
}

int main() {
    struct sigaction sa{};
    sa.sa_handler = signal_handler_cpp;
    sigaction(SIGINT,  &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    
    // 主循环
    while (g_running.load()) {
        do_work();
    }
    
    cleanup();  // 优雅退出：释放资源、停止电机等
    return 0;
}
```

---

## 四、epoll 高性能 I/O

```cpp
#include <sys/epoll.h>
#include <fcntl.h>

// epoll：Linux 高性能 I/O 多路复用（O(1) 事件通知，select/poll 是 O(n)）
// 在你的项目中：用于同时监听多个 CAN 通道 + TCP 控制连接

class EpollServer {
    int epoll_fd_;
    int server_fd_;
    static constexpr int MAX_EVENTS = 64;

public:
    EpollServer(int port) {
        // 创建 epoll 实例
        epoll_fd_ = epoll_create1(EPOLL_CLOEXEC);
        
        // 创建服务器 socket
        server_fd_ = create_server_socket(port);
        
        // 设置非阻塞
        set_nonblocking(server_fd_);
        
        // 注册 server_fd 到 epoll（监听可读事件）
        add_fd(server_fd_, EPOLLIN | EPOLLET);  // ET：边缘触发
    }
    
    ~EpollServer() {
        close(epoll_fd_);
        close(server_fd_);
    }
    
    void add_fd(int fd, uint32_t events) {
        epoll_event ev{};
        ev.events = events;
        ev.data.fd = fd;
        epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &ev);
    }
    
    void remove_fd(int fd) {
        epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr);
    }
    
    // 主事件循环
    void run() {
        epoll_event events[MAX_EVENTS];
        
        while (g_running) {
            // 等待事件（-1 表示无限等待，也可设超时）
            int nfds = epoll_wait(epoll_fd_, events, MAX_EVENTS, 100/*ms*/);
            
            if (nfds < 0) {
                if (errno == EINTR) continue;  // 被信号中断，继续
                break;
            }
            
            for (int i = 0; i < nfds; i++) {
                if (events[i].data.fd == server_fd_) {
                    handle_new_connection();
                } else {
                    handle_client_data(events[i].data.fd);
                }
            }
        }
    }
    
private:
    void set_nonblocking(int fd) {
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    
    void handle_new_connection() {
        // ET模式：必须循环 accept 直到 EAGAIN
        while (true) {
            int client_fd = accept4(server_fd_, nullptr, nullptr, SOCK_NONBLOCK);
            if (client_fd < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;  // 没有更多连接了
                break;
            }
            add_fd(client_fd, EPOLLIN | EPOLLET);  // 注册新客户端
        }
    }
    
    void handle_client_data(int fd) {
        // ET模式：必须循环 read 直到 EAGAIN
        char buf[4096];
        while (true) {
            ssize_t n = read(fd, buf, sizeof(buf));
            if (n < 0) {
                if (errno == EAGAIN) break;   // 读完了
                close(fd); remove_fd(fd); break;
            }
            if (n == 0) {
                close(fd); remove_fd(fd); break;  // 连接断开
            }
            process_data(buf, n);
        }
    }
};
```

---

## 五、实时系统编程

```cpp
// 你在 AIRS 项目中的完整实时线程实现
// 效果：控制循环抖动 3ms → 0.8ms

#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <time.h>

class RealtimeController {
    pthread_t thread_;
    std::atomic<bool> running_{false};
    
    struct Stats {
        std::atomic<int64_t> max_jitter_ns{0};
        std::atomic<int64_t> avg_jitter_ns{0};
        std::atomic<uint64_t> loop_count{0};
    } stats_;

public:
    void start(int priority = 80, int cpu_core = 4) {
        running_ = true;
        
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        
        // 1. 设置实时调度策略
        pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
        struct sched_param param{.sched_priority = priority};
        pthread_attr_setschedparam(&attr, &param);
        pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
        
        // 2. 指定 CPU 亲和性
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(cpu_core, &cpuset);
        pthread_attr_setaffinity_np(&attr, sizeof(cpuset), &cpuset);
        
        // 3. 锁定内存（防止 page fault 导致的延迟）
        mlockall(MCL_CURRENT | MCL_FUTURE);
        
        pthread_create(&thread_, &attr, thread_func, this);
        pthread_attr_destroy(&attr);
    }
    
    void stop() {
        running_ = false;
        pthread_join(thread_, nullptr);
    }
    
private:
    static void *thread_func(void *arg) {
        auto *self = static_cast<RealtimeController *>(arg);
        self->run_loop();
        return nullptr;
    }
    
    void run_loop() {
        // 预触碰栈（避免运行时缺页）
        char stack_touch[65536];
        volatile char *p = stack_touch;
        for (size_t i = 0; i < sizeof(stack_touch); i += 4096) p[i] = 0;
        
        const int64_t PERIOD_NS = 2'000'000;  // 2ms = 500Hz
        
        struct timespec next_wakeup;
        clock_gettime(CLOCK_MONOTONIC, &next_wakeup);  // 获取当前时间
        
        while (running_) {
            // 记录实际唤醒时间，计算抖动
            struct timespec actual_wakeup;
            clock_gettime(CLOCK_MONOTONIC, &actual_wakeup);
            
            int64_t expected_ns = next_wakeup.tv_sec * 1'000'000'000LL + next_wakeup.tv_nsec;
            int64_t actual_ns   = actual_wakeup.tv_sec * 1'000'000'000LL + actual_wakeup.tv_nsec;
            int64_t jitter_ns   = actual_ns - expected_ns;
            
            // 更新统计
            auto max_j = stats_.max_jitter_ns.load();
            if (jitter_ns > max_j) stats_.max_jitter_ns.store(jitter_ns);
            
            // ===== 控制逻辑 =====
            control_loop_body();
            // ===== 控制逻辑结束 =====
            
            // 计算下一个唤醒时间
            next_wakeup.tv_nsec += PERIOD_NS;
            if (next_wakeup.tv_nsec >= 1'000'000'000LL) {
                next_wakeup.tv_sec++;
                next_wakeup.tv_nsec -= 1'000'000'000LL;
            }
            
            // 精确睡眠到下一个周期（CLOCK_MONOTONIC 不受 NTP 影响）
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, nullptr);
        }
    }
    
    void control_loop_body() {
        // 读取传感器 → 计算控制量 → 发送电机指令
    }
};
```

---

## 六、mmap 文件映射

```cpp
#include <sys/mman.h>
#include <fcntl.h>

// mmap 的两个主要用途：
// 1. 大文件高效读写（不需要 read/write 系统调用）
// 2. 进程间共享内存

// 映射文件到内存
int fd = open("large_data.bin", O_RDONLY);
struct stat sb;
fstat(fd, &sb);  // 获取文件大小

void *map = mmap(
    nullptr,          // 让内核选择虚拟地址
    sb.st_size,       // 映射大小
    PROT_READ,        // 只读
    MAP_PRIVATE,      // 私有映射（写操作不影响文件，用 MAP_SHARED 才写回）
    fd,               // 文件描述符
    0                 // 偏移量
);
close(fd);  // mmap 后可以关闭 fd

// 直接当内存用，内核按需换入页面（延迟加载）
const float *data = static_cast<const float *>(map);
for (size_t i = 0; i < sb.st_size / sizeof(float); i++) {
    process(data[i]);  // 访问时才从磁盘加载页面（透明的）
}

munmap(map, sb.st_size);  // 取消映射

// 在你的 AI 推理中：加载 RKNN 模型（几十MB），mmap 比 read 快很多
// （RKNN Toolkit2 内部就是 mmap 读模型文件）
void *load_model(const char *path, size_t &size) {
    int fd = open(path, O_RDONLY);
    struct stat sb;
    fstat(fd, &sb);
    size = sb.st_size;
    void *model = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    return model;  // 调用者负责 munmap
}
```

---

## 七、面试高频问答

---

**Q1：进程和线程的区别？**

A：
- **进程**：独立的地址空间（代码、数据、堆栈各自独立），资源单位（文件描述符、内存等）。fork() 创建，exec() 替换镜像。进程间通信需要 IPC（管道/socket/共享内存）。
- **线程**：共享进程的地址空间（代码段、数据段、堆共享，但每个线程有自己的栈和寄存器状态）。pthread_create()/std::thread 创建。线程间通信直接访问共享内存（需要同步）。

切换开销：线程切换比进程切换快，因为不需要切换页表（地址空间相同）；但两者都有内核态切换开销（~1μs）。

---

**Q2：select/poll/epoll 的区别？**

A：
- **select**：传入 fd_set 位图（最多 1024 个 fd），每次调用都把 fd_set 从用户态拷到内核态，内核遍历所有 fd 检查就绪，返回就绪 fd 数量。用户还需再遍历找哪些 fd 就绪。O(n) 时间复杂度，n 为监听 fd 数量。
- **poll**：类似 select，用 pollfd 数组替代位图（无1024限制），但仍然是 O(n) 的内核遍历。
- **epoll**：内核维护就绪队列。`epoll_ctl` 注册 fd 时 O(1) 复杂度，`epoll_wait` 只返回就绪的 fd（不用遍历），O(就绪数) 复杂度。适合大量连接但活跃连接少的场景（如 Web 服务器）。

---

**Q3：SCHED_FIFO 和 SCHED_RR 的区别？**

A：
- **SCHED_FIFO**：先进先出，同优先级线程运行到主动放弃 CPU 或被更高优先级线程抢占为止（不会因时间片耗尽被切换）。适合需要连续运行的实时任务（你的控制循环）。
- **SCHED_RR**：轮转调度，同优先级线程有时间片，时间片用完后轮到下一个同优先级线程。比 FIFO 更公平。

你选 SCHED_FIFO 是因为控制循环需要独占 CPU 运行（从读传感器到发送指令中间不能被中断），时间片轮转会引入不确定延迟。

注意：使用 SCHED_FIFO 的线程如果死循环，普通进程完全无法运行（系统卡死），需要谨慎。

---

**Q4：什么是 POSIX 中的 fork-after-mutex 问题？**

A：如果进程持有 mutex 时被 fork，子进程继承了 mutex 的锁定状态，但持有该 mutex 的线程在子进程中不存在（fork 只复制当前线程）。子进程再尝试 lock 该 mutex → 死锁。

解决：`pthread_atfork()` 注册 prefork（在 fork 前加锁）、parent（fork 后父进程解锁）、child（fork 后子进程解锁）回调。或者 fork 后立即 exec，不在子进程中操作 mutex。

---

## 推荐学习资源

| 资料 | 说明 |
|---|---|
| 《Unix 环境高级编程（APUE）》| Linux 系统编程圣经 |
| 《Linux 高性能服务器编程》游双 | epoll/TCP 实战 |
| man 手册 | `man 2 epoll_wait`，最权威 |
| Linux man-pages | man7.org/linux/man-pages |
