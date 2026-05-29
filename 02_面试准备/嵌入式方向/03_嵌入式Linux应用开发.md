# 嵌入式方向 · 03 · 嵌入式 Linux 应用开发

> **覆盖简历条目**：AIRS SCHED_FIFO 实时优化（控制延迟 3ms→0.8ms）、VLAI xArm SDK、ROS 应用层
> **难度**：⭐⭐⭐ 与驱动并列，Linux 系统编程面试必考

---

## 目录

- [一、进程与线程基础](#一进程与线程基础)
- [二、POSIX 多线程编程](#二posix-多线程编程)
- [三、线程同步——互斥锁/条件变量/信号量](#三线程同步互斥锁条件变量信号量)
- [四、Linux 实时调度（SCHED_FIFO）](#四linux-实时调度sched_fifo)
- [五、CPU 亲和性绑定](#五cpu-亲和性绑定)
- [六、进程间通信（IPC）](#六进程间通信ipc)
- [七、epoll 异步 IO](#七epoll-异步-io)
- [八、Socket 编程](#八socket-编程)
- [九、内存管理与 mmap](#九内存管理与-mmap)
- [十、信号处理](#十信号处理)
- [十一、你的实时优化实战案例](#十一你的实时优化实战案例)
- [十二、面试高频问答](#十二面试高频问答)

---

## 一、进程与线程基础

### 1.1 进程 vs 线程

```
进程（Process）：
- 操作系统分配资源的基本单位
- 有独立的虚拟地址空间、文件描述符、信号处理
- 进程间内存隔离，互不干扰（一个崩了不影响另一个）
- 创建开销大（fork 要复制页表等）

线程（Thread）：
- CPU 调度的基本单位
- 共享同一进程的地址空间和文件描述符
- 通信快（直接访问共享内存），但需要锁来保护
- 创建开销小（比 fork 小 10倍以上）

在嵌入式/机器人场景的选择：
- 同一机器人控制系统内：用多线程（需要共享数据，线程更合适）
- 不同功能模块（如 ROS 节点）：用进程（隔离故障）
```

### 1.2 fork 和 exec

```c
#include <unistd.h>
#include <sys/wait.h>

// fork：创建子进程（复制当前进程）
pid_t pid = fork();
if (pid < 0) {
    perror("fork failed");
} else if (pid == 0) {
    // 子进程：pid == 0
    printf("I am child, pid = %d\n", getpid());
    // exec 用来执行另一个程序，替换当前进程的映像
    execl("/usr/bin/ls", "ls", "-la", NULL);
    // exec 成功后不会返回；失败才会继续往下
    perror("exec failed");
    exit(1);
} else {
    // 父进程：pid > 0，值是子进程的 PID
    printf("I am parent, child pid = %d\n", pid);
    int status;
    waitpid(pid, &status, 0);  // 等待子进程结束，回收资源（避免僵尸进程）
    printf("Child exited with status %d\n", WEXITSTATUS(status));
}
```

---

## 二、POSIX 多线程编程

### 2.1 线程创建与管理

```c
#include <pthread.h>

// 线程函数原型
void *thread_func(void *arg) {
    int *param = (int *)arg;
    printf("Thread running, param = %d\n", *param);
    // ... 做工作 ...
    return NULL;  // 或 pthread_exit(NULL);
}

int main(void) {
    pthread_t tid;
    int param = 42;
    
    // 创建线程
    int ret = pthread_create(&tid, NULL, thread_func, &param);
    if (ret != 0) {
        fprintf(stderr, "pthread_create: %s\n", strerror(ret));
        return -1;
    }
    
    // 等待线程结束（必须！否则主线程退出时线程被强制终止）
    pthread_join(tid, NULL);
    
    return 0;
}
// 编译时加 -lpthread：gcc main.c -o main -lpthread
```

### 2.2 线程属性设置

```c
// 设置线程属性（栈大小、调度策略等）
pthread_attr_t attr;
pthread_attr_init(&attr);

// 设置栈大小（默认 8MB，嵌入式可能需要减小）
pthread_attr_setstacksize(&attr, 512 * 1024);  // 512KB

// 设置为分离状态（不需要 join，线程结束自动回收资源）
pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

// 创建带属性的线程
pthread_create(&tid, &attr, thread_func, &param);
pthread_attr_destroy(&attr);  // 属性对象用完要销毁
```

---

## 三、线程同步——互斥锁/条件变量/信号量

### 3.1 互斥锁（Mutex）

```c
#include <pthread.h>

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;  // 静态初始化
// 或动态初始化：pthread_mutex_init(&lock, NULL);

// 临界区保护示例
int shared_counter = 0;

void *increment_thread(void *arg) {
    for (int i = 0; i < 1000000; i++) {
        pthread_mutex_lock(&lock);    // 加锁（阻塞，直到获得锁）
        shared_counter++;             // 临界区：只有这一行需要保护
        pthread_mutex_unlock(&lock);  // 解锁
    }
    return NULL;
}

// 注意事项：
// 1. 锁的粒度要小：只保护必要的代码，不要把整个函数放在锁里
// 2. 避免在持锁时睡眠或做耗时操作
// 3. 两个锁要按固定顺序加锁，避免死锁
// 4. pthread_mutex_trylock：非阻塞尝试加锁，失败立即返回 EBUSY
```

### 3.2 条件变量

条件变量用于"等待某个条件成立"，比互斥锁更高效（不需要轮询）。

```c
// 生产者-消费者模型（你的 IMU 数据缓冲场景）
#include <pthread.h>

#define QUEUE_SIZE 64
typedef struct {
    float data[QUEUE_SIZE][6];  // [acc_x, acc_y, acc_z, gyro_x, gyro_y, gyro_z]
    int head, tail, count;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;  // 非空条件（消费者等这个）
    pthread_cond_t not_full;   // 非满条件（生产者等这个）
} IMUQueue;

IMUQueue imu_queue;

// 初始化
void queue_init(IMUQueue *q) {
    q->head = q->tail = q->count = 0;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    pthread_cond_init(&q->not_full, NULL);
}

// 生产者（IMU 驱动线程，1kHz）
void queue_push(IMUQueue *q, float *sample) {
    pthread_mutex_lock(&q->mutex);
    while (q->count >= QUEUE_SIZE) {
        // 队列满了，等待消费者消费
        pthread_cond_wait(&q->not_full, &q->mutex);
        // wait 会：1.释放锁 2.等待信号 3.重新加锁  → 所以 while 不是 if！
    }
    memcpy(q->data[q->tail], sample, sizeof(float) * 6);
    q->tail = (q->tail + 1) % QUEUE_SIZE;
    q->count++;
    pthread_cond_signal(&q->not_empty);  // 通知消费者有数据了
    pthread_mutex_unlock(&q->mutex);
}

// 消费者（控制线程，500Hz）
void queue_pop(IMUQueue *q, float *sample) {
    pthread_mutex_lock(&q->mutex);
    while (q->count <= 0) {
        // 队列空了，等待生产者生产
        pthread_cond_wait(&q->not_empty, &q->mutex);
    }
    memcpy(sample, q->data[q->head], sizeof(float) * 6);
    q->head = (q->head + 1) % QUEUE_SIZE;
    q->count--;
    pthread_cond_signal(&q->not_full);  // 通知生产者有空位了
    pthread_mutex_unlock(&q->mutex);
}

// 关键：为什么用 while 不用 if？
// 因为存在"虚假唤醒"：pthread_cond_wait 可能在没有 signal 的情况下返回
// 用 while 确保被唤醒后重新检查条件是否真的满足
```

### 3.3 读写锁（rwlock）

```c
// 读写锁：多个读者可以并发，但写者独占
// 适合读多写少场景（如配置参数）
pthread_rwlock_t rwlock = PTHREAD_RWLOCK_INITIALIZER;

// 读者线程（可以多个同时读）
pthread_rwlock_rdlock(&rwlock);
// 读取共享数据...
pthread_rwlock_unlock(&rwlock);

// 写者线程（独占）
pthread_rwlock_wrlock(&rwlock);
// 修改共享数据...
pthread_rwlock_unlock(&rwlock);
```

---

## 四、Linux 实时调度（SCHED_FIFO）

### 4.1 Linux 调度策略

```
Linux 调度策略（policy）：

SCHED_OTHER（默认）：
- CFS（完全公平调度器）
- 所有进程公平分配 CPU
- 没有实时保障，可能被高负载任务延迟几十毫秒

SCHED_FIFO（实时）：
- 基于优先级的抢占式实时调度
- 同优先级：先进先出（不会被时间片中断）
- 高优先级任务可以立即抢占低优先级任务
- 用于对延迟敏感的控制线程

SCHED_RR（实时轮转）：
- 类似 SCHED_FIFO，但同优先级有时间片轮转
- 防止高优先级线程长时间霸占 CPU
```

### 4.2 设置实时调度（你的 AIRS 优化代码）

```c
#include <sched.h>
#include <pthread.h>

// 方法1：设置当前线程为实时调度
void set_realtime_priority(int priority) {
    // priority 范围：1（最低）~ 99（最高）
    struct sched_param param;
    param.sched_priority = priority;
    
    // SCHED_FIFO：占 CPU 到主动让出或被更高优先级抢占
    int ret = sched_setscheduler(0, SCHED_FIFO, &param);
    // 0 表示当前进程；非 root 需要 CAP_SYS_NICE 权限
    if (ret != 0) {
        perror("sched_setscheduler");
        // 常见原因：没有 root 权限
        // 解决：sudo 运行，或给程序 setcap cap_sys_nice+ep ./program
    }
}

// 方法2：创建线程时设置实时属性（你的 AIRS 项目用这个）
void create_realtime_thread(pthread_t *tid, void *(*func)(void*), void *arg) {
    pthread_attr_t attr;
    struct sched_param param;
    
    pthread_attr_init(&attr);
    
    // 必须设置为显式继承（否则子线程继承父线程调度策略）
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    
    param.sched_priority = 80;  // 0~99，越大越高，建议控制线程设 80
    pthread_attr_setschedparam(&attr, &param);
    
    // 需要 root 权限或 CAP_SYS_NICE
    int ret = pthread_create(tid, &attr, func, arg);
    if (ret != 0) {
        fprintf(stderr, "Failed to create realtime thread: %s\n", strerror(ret));
        // 降级为普通线程
        pthread_attr_setschedpolicy(&attr, SCHED_OTHER);
        pthread_create(tid, &attr, func, arg);
    }
    
    pthread_attr_destroy(&attr);
}

// 完整的实时控制线程示例
void *control_thread(void *arg) {
    // 设置为实时线程（也可以在创建时通过属性设置）
    struct sched_param param = { .sched_priority = 80 };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    
    // 锁定内存（防止缺页中断导致实时性抖动）
    mlockall(MCL_CURRENT | MCL_FUTURE);
    
    // 预热：预先触碰关键内存，强制建立页映射
    volatile char dummy;
    for (char *p = (char*)stack_start; p < (char*)stack_end; p += 4096)
        dummy = *p;
    
    // 精确周期控制
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    
    while (1) {
        // 执行控制逻辑
        do_control();
        
        // 等到下一个周期
        next.tv_nsec += 2000000;  // 2ms 周期（500Hz）
        if (next.tv_nsec >= 1000000000L) {
            next.tv_sec++;
            next.tv_nsec -= 1000000000L;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    return NULL;
}
```

### 4.3 为什么 clock_nanosleep 比 usleep 更适合实时控制？

```c
// usleep/nanosleep 的问题（相对时间）：
nanosleep((struct timespec){0, 2000000}, NULL);
// 问题：从"现在"开始睡 2ms
// 如果 do_control() 花了 0.5ms，总周期就变成 2.5ms，误差累积！

// clock_nanosleep 的正确用法（绝对时间）：
// 记录"应该在什么时刻醒来"，每次加固定时间
// 即使 do_control() 执行时间变化，周期也是精确的
struct timespec deadline;
clock_gettime(CLOCK_MONOTONIC, &deadline);
while (1) {
    do_control();
    deadline.tv_nsec += 2000000;  // +2ms
    // 处理进位
    while (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }
    // 睡到绝对时间 deadline（TIMER_ABSTIME）
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
}
```

---

## 五、CPU 亲和性绑定

### 5.1 为什么绑 CPU？

```
问题：
多核系统（RK3588 有 8 核）中，线程可能被调度器随时迁移到不同核心
迁移本身有开销（约 10μs），而且新核心的 L1/L2 缓存是冷的
结果：控制线程出现不可预测的延迟抖动

解决：
把关键线程绑定到固定 CPU 核心
- 该核心的缓存常驻控制代码和数据，缓存命中率高
- 不会有核间迁移开销
- 如果把某个核心"隔离"（isolcpus），不运行普通任务，实时性更好
```

```c
#include <sched.h>

void bind_to_cpu(int cpu_id) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);       // 清空 CPU 集合
    CPU_SET(cpu_id, &cpuset); // 添加 CPU core 4（RK3588 的大核心之一）
    
    // 设置当前线程的 CPU 亲和性
    int ret = sched_setaffinity(0, sizeof(cpuset), &cpuset);
    // 0 = 当前线程
    if (ret != 0) {
        perror("sched_setaffinity");
    }
}

// 实战：AIRS 优化方案
// RK3588 架构：core 0-3 小核(A55)，core 4-7 大核(A76)
void setup_realtime_control(void) {
    // 把控制线程绑定到 core 4（大核心，性能强）
    bind_to_cpu(4);
    
    // 设置实时调度
    struct sched_param param = { .sched_priority = 80 };
    sched_setscheduler(0, SCHED_FIFO, &param);
    
    printf("Realtime control thread: CPU4, SCHED_FIFO priority 80\n");
}
```

---

## 六、进程间通信（IPC）

### 6.1 管道（Pipe）

```c
// 无名管道：只能用于父子进程
int pipefd[2];
pipe(pipefd);  // pipefd[0]=读端, pipefd[1]=写端

if (fork() == 0) {
    // 子进程：写数据
    close(pipefd[0]);  // 关闭未使用的读端
    write(pipefd[1], "hello", 5);
    close(pipefd[1]);
} else {
    // 父进程：读数据
    close(pipefd[1]);  // 关闭未使用的写端
    char buf[10];
    read(pipefd[0], buf, sizeof(buf));
    printf("Received: %s\n", buf);
    close(pipefd[0]);
}
```

### 6.2 共享内存（最快的 IPC）

```c
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>

// POSIX 共享内存
// 场景：ROS2 的 intra-process 通信、高频传感器数据共享

// 创建/打开共享内存
int shm_fd = shm_open("/imu_data", O_CREAT | O_RDWR, 0666);
ftruncate(shm_fd, sizeof(IMU_Data_t));  // 设置大小

// mmap 映射
IMU_Data_t *shared_imu = (IMU_Data_t *)mmap(NULL, sizeof(IMU_Data_t),
                                              PROT_READ | PROT_WRITE,
                                              MAP_SHARED, shm_fd, 0);

// 写入数据（生产者进程）
shared_imu->acc_x = 1.5f;
shared_imu->timestamp = get_timestamp_us();

// 读取数据（消费者进程，通过同名 /imu_data 打开同一块共享内存）
printf("IMU acc_x = %.2f\n", shared_imu->acc_x);

// 清理
munmap(shared_imu, sizeof(IMU_Data_t));
close(shm_fd);
shm_unlink("/imu_data");  // 删除共享内存对象（只需一个进程做）
```

### 6.3 消息队列

```c
#include <mqueue.h>
// 消息队列：适合需要保序、消息大小固定的场景

struct mq_attr attr = {
    .mq_flags   = 0,
    .mq_maxmsg  = 10,           // 队列最大消息数
    .mq_msgsize = sizeof(CAN_Msg_t),  // 每条消息大小
    .mq_curmsgs = 0,
};

// 创建消息队列
mqd_t mqd = mq_open("/can_queue", O_CREAT | O_RDWR, 0666, &attr);

// 发送（生产者）
CAN_Msg_t msg = {.id = 0x141, .dlc = 8};
mq_send(mqd, (const char *)&msg, sizeof(msg), 0);  // 优先级 0

// 接收（消费者）
CAN_Msg_t recv_msg;
mq_receive(mqd, (char *)&recv_msg, sizeof(recv_msg), NULL);

// 清理
mq_close(mqd);
mq_unlink("/can_queue");
```

---

## 七、epoll 异步 IO

### 7.1 select / poll / epoll 对比

```
select 的问题：
- 支持最多 1024 个 fd（FD_SETSIZE 限制）
- 每次调用需要把 fd_set 从用户空间复制到内核
- O(n) 扫描所有 fd，即使只有1个就绪也要遍历所有

poll 的问题：
- 去掉了 fd 数量限制（pollfd 数组任意大）
- 但还是 O(n) 扫描，大量连接时性能差

epoll 的优势：
- 支持海量 fd（只受系统内存限制）
- 只返回就绪的 fd（不需要轮询）
- 内部用红黑树管理 fd，O(log n) 插入/删除
- 边沿触发（ET）模式：只在状态变化时通知一次（效率更高）
```

### 7.2 epoll 使用示例

```c
#include <sys/epoll.h>

// epoll 用于你的 SocketCAN 多接口监听场景
// 同时监听 can_hand、can_head、can_led 三个 CAN socket

int epoll_fd = epoll_create1(0);  // 创建 epoll 实例

// 注册三个 CAN socket
int can_fds[3];
const char *can_names[] = {"can_hand", "can_head", "can_led"};
for (int i = 0; i < 3; i++) {
    can_fds[i] = can_socket_init(can_names[i]);
    
    struct epoll_event ev;
    ev.events   = EPOLLIN;     // 监听可读事件（有数据到来）
    ev.data.fd  = can_fds[i];  // 与 fd 关联（回调时用这个区分）
    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, can_fds[i], &ev);
}

// 事件循环
#define MAX_EVENTS 16
struct epoll_event events[MAX_EVENTS];

while (1) {
    // 等待事件（-1 = 无限等待，超时返回 0）
    int nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
    
    for (int i = 0; i < nfds; i++) {
        int fd = events[i].data.fd;
        
        if (events[i].events & EPOLLIN) {
            struct can_frame frame;
            ssize_t n = read(fd, &frame, sizeof(frame));
            if (n > 0) {
                // 处理 CAN 帧
                process_can_frame(fd, &frame);
            }
        }
        
        if (events[i].events & EPOLLERR) {
            // 错误处理：从 epoll 中移除，重新初始化
            epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
            // 重新连接...
        }
    }
}

close(epoll_fd);
```

---

## 八、Socket 编程

### 8.1 TCP 服务端/客户端

```c
// TCP 服务端（你的 xArm SDK 通信基础）
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

int server_fd = socket(AF_INET, SOCK_STREAM, 0);

// 允许端口复用（快速重启不报 Address in use）
int opt = 1;
setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

struct sockaddr_in addr = {
    .sin_family = AF_INET,
    .sin_port   = htons(8080),        // 端口，转换字节序
    .sin_addr.s_addr = INADDR_ANY,    // 监听所有网卡
};

bind(server_fd, (struct sockaddr *)&addr, sizeof(addr));
listen(server_fd, 5);  // 监听，5 = 连接队列长度

while (1) {
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
    
    printf("Client connected: %s:%d\n",
           inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
    
    // 处理客户端请求（实际项目中会开线程处理）
    char buf[1024];
    ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
    send(client_fd, buf, n, 0);  // echo
    close(client_fd);
}

// TCP 客户端
int cli_fd = socket(AF_INET, SOCK_STREAM, 0);
struct sockaddr_in server_addr = {
    .sin_family = AF_INET,
    .sin_port   = htons(8080),
};
inet_pton(AF_INET, "192.168.1.100", &server_addr.sin_addr);
connect(cli_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));
send(cli_fd, "hello", 5, 0);
close(cli_fd);
```

### 8.2 TCP 粘包问题（面试常问）

```
问题描述：
TCP 是流协议，没有消息边界。连续发两条消息 [msg1][msg2]，
接收端可能一次 recv 收到 [msg1 msg2]（粘包），
也可能分两次收到 [msg1] 和 [msg2]（正常），
还可能收到 [msg1 + msg2的一半] 和 [msg2的另一半]（拆包）

解决方案：
1. 定长协议：每条消息固定 N 字节，循环读 N 字节
2. 分隔符：用特殊字节（如 0x0A 换行）分隔，读到分隔符则消息完整
3. 长度前缀（最常用）：
   | 4字节长度 | N字节数据 |
   先读 4 字节长度，再读对应字节的数据
   
你在 xArm SDK 通信中的方案：
xArm 协议：| 帧头(2B) | 长度(2B) | 帧数据 | 校验(1B) |
先读 4 字节头，解析出数据长度，再读剩余字节
```

```c
// 安全的 recv 封装（处理粘包/拆包）
ssize_t recv_all(int fd, void *buf, size_t len) {
    size_t total = 0;
    while (total < len) {
        ssize_t n = recv(fd, (char *)buf + total, len - total, 0);
        if (n <= 0) return n;  // 错误或连接关闭
        total += n;
    }
    return total;
}

// 读取一个完整的 xArm 协议帧
int read_xarm_frame(int fd, uint8_t *buf, size_t buf_size) {
    uint8_t header[4];
    // 先读 4 字节头（帧头+长度）
    if (recv_all(fd, header, 4) != 4) return -1;
    if (header[0] != 0x55 || header[1] != 0xAA) return -1;  // 帧头校验
    
    uint16_t data_len = (header[2] << 8) | header[3];
    if (data_len > buf_size) return -1;
    
    // 再读指定长度的数据
    if (recv_all(fd, buf, data_len) != data_len) return -1;
    return data_len;
}
```

---

## 九、内存管理与 mmap

### 9.1 内存区域

```
进程虚拟地址空间（从低到高）：

代码段（Text）：.text 节，只读，存程序指令
数据段（Data）：.data 节，已初始化的全局/静态变量
BSS 段：       .bss 节，未初始化的全局/静态变量（零初始化）
堆（Heap）：    malloc/new 分配的内存，向高地址增长
...空隙...
栈（Stack）：   局部变量、函数调用帧，向低地址增长
内存映射区域：  mmap 映射的文件和共享内存
内核区域：     用户不可直接访问
```

### 9.2 mmap 详解

```c
#include <sys/mman.h>

// mmap 五种常用场景：

// 1. 映射文件（随机读取大文件，比 read 高效）
int fd = open("data.bin", O_RDONLY);
struct stat st;
fstat(fd, &st);
void *map = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
// 直接通过指针访问文件内容，OS 按需加载页面
close(fd);  // mmap 后可以关闭 fd
munmap(map, st.st_size);

// 2. 匿名共享内存（父子进程共享）
void *shared = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                    MAP_SHARED | MAP_ANONYMOUS, -1, 0);
// fork 后父子进程共享这块内存

// 3. V4L2 摄像头帧缓冲（见驱动文档）

// mmap 参数说明：
// addr：建议映射到的虚拟地址（NULL 让系统决定，推荐）
// length：映射长度（字节）
// prot：访问权限（PROT_READ/WRITE/EXEC）
// flags：
//   MAP_SHARED：修改会写回文件/共享
//   MAP_PRIVATE：写时复制，不影响原文件
//   MAP_ANONYMOUS：不关联文件（匿名内存）
// fd：文件描述符（MAP_ANONYMOUS 时传 -1）
// offset：文件偏移（必须是页大小的整数倍）
```

---

## 十、信号处理

```c
#include <signal.h>

// 信号是异步通知机制
// 常用信号：
// SIGINT（Ctrl+C）：中断请求
// SIGTERM：终止请求（kill 命令默认发这个）
// SIGSEGV：段错误（访问非法内存）
// SIGKILL：强制终止（无法捕获！）

// 优雅退出（你的 ROS 节点需要这个，收到 Ctrl+C 时关闭电机）
volatile sig_atomic_t g_running = 1;

void signal_handler(int signum) {
    printf("Received signal %d, shutting down...\n", signum);
    g_running = 0;
    // 注意：信号处理函数中只能调用"异步安全"函数
    // write() 是安全的，printf() 不保证！
    // 所以最好只设置 flag，在主循环中检查
}

int main(void) {
    // 注册信号处理函数
    struct sigaction sa;
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);  // 处理函数执行期间不屏蔽其他信号
    sa.sa_flags = SA_RESTART;  // 被信号中断的系统调用自动重试
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    
    // 主循环
    while (g_running) {
        do_control();
        usleep(2000);  // 2ms
    }
    
    // 清理：停止电机
    stop_all_motors();
    printf("Shutdown complete\n");
    return 0;
}
```

---

## 十一、你的实时优化实战案例

这是 AIRS 简历条目"SCHED_FIFO 实时线程 + CPU 亲和性绑定，控制帧端到端延迟从 3ms 压至 0.8ms"的详细技术方案，面试时要能完整讲述。

### 问题定位

```
症状：灵巧手控制延迟不稳定，平均 3ms，峰值甚至 8ms
预期：控制周期 2ms（500Hz），端到端延迟要 < 1ms

定位工具：
1. clock_gettime(CLOCK_MONOTONIC) 打点，测量从上位机发命令
   到 CAN 帧发出去的时间

2. 发现主要延迟在两处：
   a. 控制线程被其他任务抢占导致 2-4ms 的调度延迟
   b. CAN 发送时 mutex 争抢（少量）
```

### 优化方案

```c
// 优化1：控制线程改为 SCHED_FIFO
void *realtime_control_thread(void *arg) {
    // 设置实时优先级
    struct sched_param param = { .sched_priority = 80 };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    
    // 优化2：绑定到大核（RK3588 core 4, A76 架构）
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(4, &cpuset);
    sched_setaffinity(0, sizeof(cpuset), &cpuset);
    
    // 优化3：锁定内存（防止缺页中断，这是最常被忽略的优化！）
    mlockall(MCL_CURRENT | MCL_FUTURE);
    // MCL_CURRENT：锁定当前已映射的所有内存
    // MCL_FUTURE：锁定未来新映射的内存
    
    // 优化4：预触碰栈内存（强制建立页表映射）
    // 控制线程的栈如果没有被访问过，第一次访问会触发缺页中断，延迟高达 100μs
    char stack_probe[65536];  // 64KB 预触碰
    memset(stack_probe, 0, sizeof(stack_probe));
    
    // 精确周期控制
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    
    while (g_running) {
        // 执行控制逻辑
        uint64_t t_start = get_monotonic_us();
        
        update_motor_feedback();  // 读取电机反馈
        run_control_loop();       // PID 计算
        send_can_frame();         // 发送控制帧
        
        uint64_t t_end = get_monotonic_us();
        printf("Control loop: %lu us\n", t_end - t_start);
        
        // 绝对时间睡眠（2ms = 500Hz）
        next.tv_nsec += 2000000;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_sec++;
            next.tv_nsec -= 1000000000L;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    return NULL;
}
```

### 优化结果

```
优化前：
  平均延迟：3.2ms
  最大延迟：8.1ms
  抖动（jitter）：±2.5ms

优化后（SCHED_FIFO + CPU亲和性 + mlockall）：
  平均延迟：0.8ms
  最大延迟：1.3ms
  抖动（jitter）：±0.2ms

每项优化的贡献：
  SCHED_FIFO 实时调度：消除了被普通任务抢占的 2ms 延迟（贡献最大）
  CPU 亲和性绑定：减少缓存失效导致的 ~0.3ms 抖动
  mlockall：消除了偶发的 100μs 缺页中断
```

---

## 十二、面试高频问答

---

**Q1：进程和线程的区别是什么？**

A：进程是操作系统分配资源的基本单位，有独立的虚拟地址空间，进程间内存隔离；线程是调度的基本单位，同一进程的多个线程共享地址空间和文件描述符。创建线程比创建进程开销小得多（不需要复制页表）。线程间通信快（直接访问共享内存），但需要同步机制；进程间通信需要显式 IPC 机制（管道/共享内存/消息队列）。实践中，如果需要数据共享频繁且延迟低，用多线程；如果需要故障隔离（一个崩了不影响其他），用多进程。

---

**Q2：SCHED_FIFO 和 SCHED_OTHER 的区别？**

A：`SCHED_OTHER` 是 Linux 默认的 CFS（完全公平调度），所有进程公平竞争 CPU 时间，没有实时保证，可能被延迟几十甚至上百毫秒。`SCHED_FIFO` 是实时调度策略，高优先级任务只要就绪就立即运行，低优先级任务无法抢占它，延迟非常低且可预测。用 `SCHED_FIFO` 需要 root 权限或 `CAP_SYS_NICE` 能力，要小心设置优先级，如果一个高优先级 SCHED_FIFO 线程死循环，会导致系统无响应。

---

**Q3：mutex 和 spinlock 的区别？**

A：mutex（互斥锁）在获取锁失败时会让线程进入睡眠，等待被唤醒，适合锁持有时间较长的情况；spinlock（自旋锁）在获取锁失败时会忙等（CPU一直循环检查），适合锁持有时间极短（几十纳秒）的情况。在内核中：中断上下文不能用 mutex（因为不能睡眠），只能用 spinlock；用户空间一般用 mutex。在实时控制代码里，如果临界区只有几行原子操作，可以考虑用 spinlock，但大多数情况 mutex 更合适。

---

**Q4：什么是条件变量的虚假唤醒？**

A：虚假唤醒是指 `pthread_cond_wait` 在没有 `pthread_cond_signal` 调用的情况下自发返回。POSIX 标准允许这种情况存在，原因是某些平台的硬件或系统调用实现会导致这种行为。因此等待条件变量时必须用 while 循环而不是 if：`while (!condition) { pthread_cond_wait(...); }`。被唤醒后重新检查条件，如果条件还不满足就继续等待。用 if 的话，虚假唤醒后条件不满足却继续执行，会出现逻辑错误。

---

**Q5：epoll 的 ET（边沿触发）和 LT（水平触发）有什么区别？**

A：LT（Level Triggered，水平触发，默认）：只要 fd 上有数据，每次 `epoll_wait` 都会通知，直到数据被读完。ET（Edge Triggered，边沿触发）：只在状态变化时通知一次，比如从无数据变为有数据。ET 效率更高，但编程更复杂：必须在收到通知时把数据**全部读完**（循环 read 直到 EAGAIN），否则下次不会再通知。ET 必须配合非阻塞 I/O 使用，因为 read 完所有数据后，最后一次 read 会返回 -1/EAGAIN（表示没有更多数据了），这时才停止。

---

**Q6：如何检测和解决死锁？**

A：死锁的四个必要条件：互斥访问、持有并等待、不可剥夺、循环等待。
检测：`/proc/<pid>/fd` 查看持有的锁；pstack 或 gdb 查看线程调用栈；`pthread_mutex_timedlock` 设置超时（超时说明可能死锁）。
预防：始终按照**固定顺序**加锁（破坏循环等待条件）；使用 `pthread_mutex_trylock` 加超时（失败就释放已持有锁，重试）；尽量减少持锁时间和嵌套层级。我在 RoboMaster 项目里遇到过类似问题（云台任务和发射任务争 CAN 锁），解决方案是统一由一个专门的 CAN 发送线程负责发送，其他任务只往发送队列里写数据，把锁的竞争转化为无锁队列操作。

---

## 推荐学习资源

| 资料 | 类型 | 说明 |
|---|---|---|
| 《UNIX环境高级编程》（APUE）| 书籍 | Linux系统编程圣经，必读 |
| 《UNIX网络编程》（UNP）| 书籍 | Socket编程权威，2卷 |
| 《Linux多线程服务端编程》(陈硕) | 书籍 | C++多线程实践，国内最好 |
| B站"黑马程序员Linux系统编程" | 视频 | 系统全面，中文 |
| man 手册 | 本地命令 | `man 2 epoll_wait` 等 |
