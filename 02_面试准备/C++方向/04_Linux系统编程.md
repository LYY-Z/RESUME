# C++ 方向 · 04 · Linux 系统编程

> **覆盖简历条目**：SCHED_FIFO 实时调度（3ms→0.8ms）、CPU 亲和性、epoll 封装、mmap、信号处理
> **难度**：⭐⭐⭐ 嵌入式/机器人 C++ 岗必考

---

## 目录

- [目录](#目录)
- [一、进程与线程](#一进程与线程)
- [二、进程间通信（IPC）](#二进程间通信ipc)
- [三、信号处理](#三信号处理)
- [四、文件描述符与 I/O 管理](#四文件描述符与io管理)
- [五、epoll 高性能 I/O](#五epoll高性能io)
- [六、Linux 特殊文件描述符：timerfd/eventfd/signalfd](#六linux特殊文件描述符timerfdeventfdsignalfd)
- [七、mmap 文件映射](#七mmap文件映射)
- [八、实时系统编程](#八实时系统编程)
- [九、调试与性能分析工具](#九调试与性能分析工具)
- [十、面试高频问答（综合）](#十面试高频问答综合)
- [附录、推荐学习资源](#附录推荐学习资源)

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

### 进程间通信（IPC）完整对比

#### IPC 机制对比表

| IPC 方式 | 速度 | 方向 | 跨主机 | 典型用途 |
|---------|------|------|--------|---------|
| Pipe（无名管道）| 快 | 单向 | 否 | 父子进程通信 |
| Named Pipe（FIFO）| 快 | 单向 | 否 | 无关进程通信 |
| Unix Domain Socket | 极快 | 双向 | 否 | 本机高速IPC |
| TCP Socket | 慢（有协议栈）| 双向 | 是 | 网络通信 |
| Shared Memory | 最快（零拷贝）| 双向 | 否 | 大数据共享（如帧缓冲）|
| Message Queue（POSIX）| 中 | 单向 | 否 | 异步消息传递 |
| Signal | 最轻量 | 单向 | 否 | 简单事件通知 |
| mmap（文件映射）| 快 | 双向 | 否 | 文件共享/大块数据 |

#### 共享内存使用示例

```c
// 进程A（写者）
int shm_fd = shm_open("/myshm", O_CREAT | O_RDWR, 0666);
ftruncate(shm_fd, sizeof(SharedData));
SharedData* data = (SharedData*)mmap(NULL, sizeof(SharedData),
    PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);

// 需要同步！（共享内存本身不同步）
sem_t* sem = sem_open("/mysem", O_CREAT, 0666, 1);
sem_wait(sem);
data->value = 42;
sem_post(sem);

// 进程B（读者）
int shm_fd = shm_open("/myshm", O_RDONLY, 0666);
SharedData* data = (SharedData*)mmap(NULL, sizeof(SharedData),
    PROT_READ, MAP_SHARED, shm_fd, 0);
// 同样需要 sem_wait/sem_post

// ROS 进程间大量数据传输时使用 shared memory transport（rmw_cyclonedds）
// 避免序列化和socket拷贝，对图像/点云数据性能提升3-5倍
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

## 四、文件描述符与 I/O 管理

```cpp
// ---- 非阻塞 I/O 设置 ----
#include <fcntl.h>

// 设置 fd 为非阻塞模式（epoll ET 模式必须）
int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

// 设置 O_CLOEXEC（exec 后自动关闭 fd，防止 fd 泄漏给子进程）
// 推荐在所有 open/socket 调用时直接加 O_CLOEXEC
int fd = open("/dev/video0", O_RDWR | O_CLOEXEC);
int sock = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);

// ---- 文件描述符限制 ----
// 默认每进程最多 1024 个 fd（ulimit -n 查看）
// 高并发服务器需要提升：
// /etc/security/limits.conf:
//   * soft nofile 65536
//   * hard nofile 65536
// 代码中动态设置：
#include <sys/resource.h>
struct rlimit rl = {65536, 65536};
setrlimit(RLIMIT_NOFILE, &rl);

// ---- sendfile：零拷贝文件发送 ----
#include <sys/sendfile.h>
// 不经用户空间，内核直接 disk → socket buffer
ssize_t sent = sendfile(socket_fd, file_fd, nullptr, file_size);
// 比 read()+write() 少两次内存拷贝，适合大文件传输

// ---- dup2：重定向 fd ----
// 将 stdout 重定向到日志文件
int log_fd = open("/var/log/robot.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
dup2(log_fd, STDOUT_FILENO);  // 之后 printf 都写入日志文件
close(log_fd);  // dup2 后可以关闭原 fd（stdout 保持打开）
```

**面试追问**：`select`/`poll`/`epoll` 的区别？

| 特性 | select | poll | epoll |
|------|--------|------|-------|
| fd 上限 | 1024（FD_SETSIZE） | 无（但 O(n) 遍历） | 系统最大（数十万） |
| 时间复杂度 | O(n) | O(n) | O(1)（红黑树+就绪链表） |
| 内核/用户空间拷贝 | 每次调用都拷贝 fd_set | 每次调用都拷贝 pollfd 数组 | 仅注册时拷贝（`epoll_ctl`） |
| 跨平台 | POSIX，可移植 | POSIX，可移植 | Linux 专有 |
| 适用场景 | 少量 fd、可移植代码 | 少量 fd | 高并发服务器（首选） |

---

## 五、epoll 高性能 I/O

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

## 六、Linux 特殊文件描述符：timerfd/eventfd/signalfd

### timerfd（定时器文件描述符）

```c
// 创建定时器 fd（可以和 epoll 一起用）
int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);

struct itimerspec ts = {};
ts.it_value.tv_sec = 0;
ts.it_value.tv_nsec = 1000000;  // 初始触发：1ms后
ts.it_interval.tv_nsec = 1000000;  // 重复：每1ms触发

timerfd_settime(tfd, 0, &ts, NULL);

// 在 epoll 中使用（替代 select 的 timeout，精度更高）
epoll_ctl(epfd, EPOLL_CTL_ADD, tfd, &ev);

// 触发后必须读出超时次数（否则 epoll 继续报告可读）
uint64_t expirations;
read(tfd, &expirations, sizeof(expirations));  // 读出跳过了几次
// expirations > 1 说明我们来不及处理（实时性不足！）

// 机器人应用：精确的控制循环定时
// 替代 sleep/usleep（精度低，受调度影响）
int ctrl_timer = timerfd_create(CLOCK_MONOTONIC, 0);
// 设置 5ms 控制周期
timerfd_settime(ctrl_timer, 0, &ts_5ms, NULL);
while (running) {
    uint64_t n; read(ctrl_timer, &n, sizeof(n));  // 等待定时
    if (n > 1) log_overrun(n);  // 检测超时
    run_control_cycle();
}
```

### eventfd（事件通知）

```c
// 创建 eventfd（轻量级，比 pipe 省一个 fd）
int efd = eventfd(0, EFD_NONBLOCK | EFD_SEMAPHORE);

// 发送通知（写 1）
uint64_t val = 1;
write(efd, &val, sizeof(val));

// 接收通知（读出计数，EFD_SEMAPHORE 模式每次只减1）
uint64_t count;
read(efd, &count, sizeof(count));

// 应用：线程间"有新任务"通知，比 mutex+condvar 更适合 epoll 场景
// 传感器数据到来时 write(efd)，控制线程在 epoll 中等待 efd
```

### signalfd（信号文件描述符）

```c
// 将信号转换为文件描述符事件（可以在 epoll 中处理信号）
sigset_t mask;
sigemptyset(&mask);
sigaddset(&mask, SIGINT);
sigaddset(&mask, SIGTERM);
sigprocmask(SIG_BLOCK, &mask, NULL);  // 先屏蔽信号（防止默认处理）

int sfd = signalfd(-1, &mask, SFD_NONBLOCK);

// 在 epoll 中添加 sfd
// 触发时读取信号信息
struct signalfd_siginfo si;
read(sfd, &si, sizeof(si));
if (si.ssi_signo == SIGTERM) graceful_shutdown();

// 好处：统一在 epoll 事件循环中处理信号，无需 signal handler 的异步安全问题
```

---

## 七、mmap 文件映射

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

## 八、实时系统编程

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

### Linux 实时调度深度

#### 调度策略详解

```
Linux 调度策略（policy）：

SCHED_OTHER（默认）：
  CFS（完全公平调度器），基于 nice 值（-20 到 +19）
  动态优先级，时间片轮转
  适合：普通用户进程

SCHED_FIFO（先进先出实时）：
  固定优先级（1-99，99最高）
  不会被同优先级或低优先级抢占
  没有时间片（一直运行到主动放弃或被更高优先级抢占）
  适合：精确时序的实时控制

SCHED_RR（轮转实时）：
  与 SCHED_FIFO 类似，但同优先级有时间片（轮转）
  适合：多个同等优先级的实时任务

SCHED_DEADLINE（截止期限调度，Linux 3.14+）：
  参数：runtime, deadline, period
  内核保证在截止期限前执行够 runtime 时间
  适合：周期性实时任务（最精确）
  
设置方式：
  struct sched_param sp = { .sched_priority = 80 };
  sched_setscheduler(0, SCHED_FIFO, &sp);  // 0 = 当前进程
  
  // 或 pthread
  pthread_attr_t attr;
  pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
  pthread_attr_setschedparam(&attr, &sp);
  // 需要 CAP_SYS_NICE 权限（或 sudo）
```

#### CPU 亲和性与 NUMA

```c
// 将线程绑定到特定 CPU 核
cpu_set_t cpuset;
CPU_ZERO(&cpuset);
CPU_SET(2, &cpuset);  // 绑定到 CPU 2
pthread_setaffinity_np(pthread_self(), sizeof(cpuset), &cpuset);

// 好处：
//   1. 避免缓存失效（L1/L2 cache 不需要跨核迁移）
//   2. NUMA 感知（进程尽量在本地内存节点分配）
//   3. 实时任务独占一个核（与其他进程隔离）

// 嵌入式实践（四核 RK3588）：
//   Core 0-1: 大核，运行实时控制任务（SCHED_FIFO + 绑核）
//   Core 2-3: 小核，运行 ROS 通信/UI 等非实时任务
//   Core 4-7: 使用 isolcpus 内核参数隔离，专用于高频控制

// NUMA 感知内存分配（多路服务器）
#include <numa.h>
numa_set_preferred(0);     // 优先从 NUMA node 0 分配
void* mem = numa_alloc_onnode(size, 0);  // 强制在 node 0 分配
```

---

## 九、调试与性能分析工具

### strace：系统调用追踪

```bash
# 追踪程序的所有系统调用
strace -o strace.log ./robot_node

# 只追踪特定系统调用
strace -e trace=read,write,ioctl ./driver_test

# 追踪正在运行的进程（嵌入式调试必备）
strace -p $(pgrep robot_node)

# 统计各系统调用的耗时（找性能瓶颈）
strace -c ./robot_node
# 输出类似：
# % time     seconds  usecs/call  calls syscall
# 45.12     0.003456          34    100 read
# 30.21     0.002315          23    100 write
```

**调试用途**：
- 程序卡死 → `strace -p PID` 看它在哪个系统调用阻塞
- 文件找不到 → `strace -e trace=openat` 看它打开了什么路径
- 权限问题 → 找 EACCES 错误

### perf：性能计数器分析

```bash
# CPU 热点分析（找哪个函数最耗时）
perf record -g ./robot_node  # 采样
perf report                   # 查看报告（交互式）

# 实时查看 CPU 事件
perf top -p $(pgrep robot_node)

# 统计 cache miss（缓存性能分析）
perf stat -e cache-misses,cache-references ./algorithm_test

# 追踪上下文切换（实时性分析）
perf stat -e context-switches,cpu-migrations -p $(pgrep control_loop)
```

**嵌入式应用**：在 RK3588 上用 `perf top` 发现控制循环 60% 时间在 YOLOv5 后处理的 NMS 排序，优化排序算法后延迟从 8ms→3ms。

### valgrind：内存错误检测

```bash
# 内存泄漏检测
valgrind --leak-check=full --show-leak-kinds=all ./robot_node

# AddressSanitizer（更快，推荐用于开发阶段）
# 编译时加 -fsanitize=address,undefined
g++ -fsanitize=address -g -o robot_node robot.cpp
./robot_node  # 有内存错误时立刻终止并打印详细信息
```

### ftrace：内核级延迟追踪

```bash
# 在嵌入式 Linux 上追踪调度延迟（AIRS 项目用于优化实时性）
cd /sys/kernel/debug/tracing

# 追踪最坏调度延迟
echo wakeup_rt > current_tracer
echo 1 > tracing_on
# ... 运行程序一段时间 ...
echo 0 > tracing_on
cat trace | head -50  # 查看延迟最大的事件

# 追踪函数（找内核中的热点）
echo function > current_tracer
echo 'sched_*' > set_ftrace_filter
```

### 系统调用性能优化

#### 减少上下文切换

```
上下文切换代价（大致）：
  自愿切换（syscall等待）：1-10μs
  非自愿切换（时间片耗尽）：1-10μs
  L1 cache 失效（进程切换后）：+额外 100-500ns

减少上下文切换的方法：
  1. 轮询（busy-wait）：完全消除切换，但浪费CPU（适合极高频任务）
  2. SCHED_FIFO + 高优先级：减少被抢占的次数
  3. 绑核：避免进程迁移（缓存更友好）
  4. io_uring（Linux 5.1+）：批量提交IO操作，减少 syscall 次数
  5. 减少锁的使用：锁争用导致自愿切换

io_uring 简介（C++高性能网络编程）：
  - 提交队列（SQ）+ 完成队列（CQ），无锁无 syscall 的 IO 操作
  - 一次 io_uring_submit() 提交多个操作
  - 比 epoll+read 的 syscall 次数减少 50-70%
  - 适合：高并发网络服务（HTTP 服务器、数据库）
```

---

## 十、面试高频问答（综合）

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

### 进阶高频问答（刁钻题）

---

**Q1：epoll 的 ET（边沿触发）和 LT（水平触发）有什么区别？**

A：
- **LT（Level Triggered，默认）**：只要文件描述符就绪（缓冲区有数据），每次 `epoll_wait` 都会返回它。如果没有读完，下次还会通知。编程简单，不容易漏数据。
- **ET（Edge Triggered）**：只在状态**变化时**（从未就绪→就绪）通知一次。如果没有读完，不再通知（直到下一次有新数据到来）。效率更高，但编程复杂——必须用循环一次性读完所有数据（读到 EAGAIN）。

**ET 的编程模式**：
```c
// ET 模式下必须循环读直到 EAGAIN
while (true) {
    int n = read(fd, buf, sizeof(buf));
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            break;  // 读完了，退出循环
        // 其他错误处理
        break;
    }
    if (n == 0) { close(fd); break; }  // 对端关闭
    process(buf, n);
}
```

**ET 必须配合非阻塞 fd 使用**（否则最后一次 read 会永久阻塞）。

**本项目应用**：RK3588 的 V4L2 摄像头读帧用 ET 模式，每次有帧准备好通知一次，结合非阻塞读避免漏帧。

---

**Q2：mmap 的用途有哪些？和 read/write 相比有什么优势？**

A：mmap 用途：
1. **文件读写**：直接将文件映射到内存，像操作数组一样操作文件
2. **共享内存 IPC**：多进程映射同一文件（或匿名映射），共享内存段
3. **零拷贝网络 IO**（配合 `sendfile`）
4. **大文件处理**：不需要一次性加载全部数据到内存

**相比 read/write 的优势**：
- 减少数据拷贝：read 需要内核→用户空间拷贝；mmap 直接访问内核缓冲区（少一次拷贝）
- 按需换页：不使用的页不占用物理内存
- 进程间共享：多个进程映射同一物理内存，不需要复制

**劣势**：mmap 建立/拆除有开销（修改页表）；小文件反而比 read/write 慢；随机写可能导致大量 page fault。

---

**Q3：信号处理函数有什么约束？signal-safe 函数是什么？**

A：信号处理函数（signal handler）在任意时刻中断主流程执行，约束严格：

**只能调用 async-signal-safe 函数**（POSIX 定义的约 180 个）：
- 可以用：`write()`、`_exit()`、`sem_post()`、`signal()`
- **不能用**：`printf()`（内部用了 mutex，可能死锁）、`malloc()/free()`（堆不是 signal-safe）、`exit()`（会调用 atexit 注册的函数）

**正确的信号处理模式**（self-pipe trick 或 signalfd）：
```c
// 方案1：self-pipe
int signal_pipe[2];
pipe2(signal_pipe, O_NONBLOCK);

void sig_handler(int sig) {
    write(signal_pipe[1], &sig, 1);  // 只写一个字节（write 是 signal-safe）
}
// 主循环用 epoll 监听 signal_pipe[0]，收到字节再处理信号

// 方案2（Linux 推荐）：signalfd
// int sfd = signalfd(-1, &mask, SFD_NONBLOCK);
// 把 signalfd 加到 epoll，信号变成文件描述符事件，可以用 read() 读取信号信息
```

---

**Q4：什么是写时复制（Copy-on-Write，CoW）？fork 时如何利用 CoW？**

A：CoW 是一种延迟复制优化：两个实体共享同一份数据，只有在其中一方**写入**时，才真正复制一份独立的数据。

**fork + CoW**：`fork()` 创建子进程时，**不立即复制父进程的所有内存页**。而是：
1. 子进程的页表和父进程一样，指向相同物理页，所有页标记为**只读**
2. 父进程或子进程首次**写入**某页时，触发缺页异常（page fault）
3. 内核此时才复制该页，给写入方独立副本
4. 修改页表，该方指向新副本，另一方仍指向原页

**好处**：`fork()` + `exec()` 模式中（shell 执行命令的方式），fork 后立刻 exec，根本不写父进程的内存，CoW 使得几乎不发生实际复制，fork 速度极快。

---

**Q5：进程间通信（IPC）有哪几种方式？各自的优缺点？**

A：

| IPC 方式 | 速度 | 复杂度 | 适用场景 |
|----------|------|--------|----------|
| **管道（pipe）** | 中 | 低 | 父子进程、命令管道（`ls \| grep`） |
| **FIFO（命名管道）** | 中 | 低 | 无关进程间，按文件名访问 |
| **Unix Socket** | 快 | 中 | 本机进程间，类似网络 socket |
| **共享内存** | 最快（零拷贝） | 高（需要同步） | 大数据量传输（图像帧、点云） |
| **消息队列** | 中 | 中 | 结构化消息，有内核缓冲 |
| **信号（signal）** | - | 低 | 通知事件（SIGTERM、SIGCHLD），不传数据 |

**ROS2 的 intra-process communication**：同一进程内的节点间通信直接传 shared_ptr（零拷贝），比进程间 TCP 快 10~100 倍。本项目 IMU 节点和 EKF 节点如果在同一进程，自动用 intra-process。

---

**Q6：/proc 文件系统有哪些常用的信息？**

A：`/proc` 是 Linux 的虚拟文件系统，提供内核和进程信息：

| 路径 | 内容 |
|------|------|
| `/proc/[pid]/maps` | 进程的内存映射（代码段/堆/栈/mmap区域地址） |
| `/proc/[pid]/status` | 进程状态（VmRSS=实际物理内存用量，Threads=线程数） |
| `/proc/[pid]/fd/` | 进程打开的所有文件描述符 |
| `/proc/cpuinfo` | CPU 型号、核心数、频率 |
| `/proc/meminfo` | 系统内存使用情况 |
| `/proc/interrupts` | 中断统计（各核各中断次数） |
| `/proc/sys/kernel/` | 内核参数（可写，如 `sched_rt_runtime_us`） |

**调试用途**：
- 查内存泄漏：`watch -n 1 'cat /proc/[pid]/status | grep VmRSS'`（观察 RSS 是否持续增长）
- 查文件描述符泄漏：`ls -la /proc/[pid]/fd | wc -l`
- 实时查 CPU 使用：`top -p [pid]`（底层读 `/proc/[pid]/stat`）

### 深度面试追问

**Q：你项目中是如何解决控制循环抖动的？量化效果如何？**

A（AIRS 项目实战）：
1. **根因分析**：用 ftrace `wakeup_rt` 追踪，发现抖动来源是：a) 非实时进程抢占（解决：`SCHED_FIFO + priority=80`）；b) 内存 page fault（解决：`mlockall(MCL_CURRENT|MCL_FUTURE)` + 栈预触碰）；c) CPU 频率切换（解决：`cpufreq-set -g performance`）
2. **CPU 绑核**：`isolcpus=6,7`（内核启动参数），将 CPU 6/7 从调度器隔离，控制线程绑定到 CPU 6（`pthread_attr_setaffinity_np`），其他线程不会占用该核心
3. **效果**：最坏抖动从 3ms → 0.8ms（用 ftrace 验证 100 万次唤醒的最大延迟）

---

**Q：`epoll_wait` 返回 EPOLLERR 或 EPOLLHUP，如何处理？**

A：
- `EPOLLERR`：文件描述符上发生了错误（例如 TCP 连接被重置）。应该 `close(fd)` 并从 epoll 移除
- `EPOLLHUP`：挂起事件（对端关闭连接，或 pipe 写端关闭）。可能同时触发 `EPOLLIN`（有数据可读，包括 EOF），应先 `read()` 直到返回 0，再 `close(fd)`
- 推荐：每次 `epoll_wait` 返回后，先检查 `events & (EPOLLERR | EPOLLHUP)`

```cpp
for (int i = 0; i < nready; i++) {
    int fd = events[i].data.fd;
    if (events[i].events & (EPOLLERR | EPOLLHUP)) {
        // 错误处理：关闭连接
        close(fd);
        continue;
    }
    if (events[i].events & EPOLLIN) {
        handle_read(fd);
    }
}
```

---

**Q：如何实现一个进程内的高精度定时器（不用 POSIX 实时信号）？**

A：使用 `timerfd` + `epoll` 组合：

```cpp
#include <sys/timerfd.h>

int create_timer(int period_ms) {
    int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    
    struct itimerspec ts{};
    ts.it_interval.tv_nsec = period_ms * 1000000LL;  // 周期
    ts.it_value.tv_nsec    = period_ms * 1000000LL;  // 首次触发
    timerfd_settime(tfd, 0, &ts, nullptr);
    
    return tfd;  // 加入 epoll 监听
}

// 定时器触发时（EPOLLIN 就绪），读取触发次数
uint64_t exp;
read(timer_fd, &exp, sizeof(exp));
// exp > 1 说明超时了多次（丢失了 tick），需要报警
if (exp > 1) LOG_WARN("Missed %lu timer ticks!", exp - 1);
```

**优点**：`timerfd` 触发时机比 `SIGALRM` 更精确，且可以纳入 `epoll` 统一管理（不需要信号处理函数），在你的 TCP 服务器中作为心跳定时器使用。

---

## 附录、推荐学习资源

| 资料 | 说明 |
|---|---|
| 《Unix 环境高级编程（APUE）》| Linux 系统编程圣经 |
| 《Linux 高性能服务器编程》游双 | epoll/TCP 实战 |
| man 手册 | `man 2 epoll_wait`，最权威 |
| Linux man-pages | man7.org/linux/man-pages |
