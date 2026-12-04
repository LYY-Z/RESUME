# 嵌入式方向 · 03 · 嵌入式 Linux 应用开发

> **覆盖简历条目**：AIRS SCHED_FIFO 实时优化（控制延迟 3ms→0.8ms）、VLAI xArm SDK、ROS 应用层
> **难度**：⭐⭐⭐ 与驱动并列，Linux 系统编程面试必考

---

## 目录

- [目录](#目录)
- [一、进程与线程基础](#一进程与线程基础)
- [二、POSIX 多线程编程](#二posix多线程编程)
- [三、线程同步——互斥锁 / 条件变量 / 信号量](#三线程同步互斥锁条件变量信号量)
- [四、Linux 实时调度（SCHED_FIFO）](#四linux实时调度schedfifo)
- [五、CPU 亲和性绑定](#五cpu亲和性绑定)
- [六、实时优化实战案例](#六实时优化实战案例)
- [七、epoll 与高性能 I/O](#七epoll与高性能io)
- [八、文件系统与 I/O 优化](#八文件系统与io优化)
- [九、内存映射与共享内存](#九内存映射与共享内存)
- [十、进程间通信（IPC）](#十进程间通信ipc)
- [十一、Socket 网络编程](#十一socket网络编程)
- [十二、信号处理](#十二信号处理)
- [十三、定时器与高精度时间](#十三定时器与高精度时间)
- [十四、Linux 调试工具实战](#十四linux调试工具实战)
- [十五、面试高频问答（综合）](#十五面试高频问答综合)
- [附录、推荐学习资源](#附录推荐学习资源)

---

## 一、进程与线程基础

### 进程 vs 线程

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

### fork 和 exec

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

### Linux 应用编程基础概览（文件 I/O / IPC / 多线程 / epoll）

#### 文件 I/O 系统调用

```c
/* Linux 文件操作的底层接口（不是 C 标准库的 fopen/fread）*/

#include <fcntl.h>    /* open/creat */
#include <unistd.h>   /* read/write/close/lseek */
#include <sys/ioctl.h>/* ioctl */

/* open 标志（可以组合）*/
int fd = open("/dev/ttyS0", O_RDWR | O_NOCTTY | O_NONBLOCK);
/* O_RDWR:      读写                                           */
/* O_NOCTTY:    不将设备设置为控制终端（串口必加）             */
/* O_NONBLOCK:  非阻塞（read/write 立即返回）                  */
/* O_CREAT:     不存在则创建                                   */
/* O_TRUNC:     截断（写文件时清空原内容）                     */

/* read：最多读 count 字节，返回实际读的字节数 */
char buf[256];
ssize_t n = read(fd, buf, sizeof(buf));
/* 返回值：
   >0：实际读的字节数
   0：EOF（文件末尾 或 对端关闭连接）
   -1：错误（errno 记录原因）*/

/* write：写 count 字节，返回实际写的字节数 */
n = write(fd, "Hello\n", 6);

/* ioctl：设备控制（非读写操作，如设置波特率、设置IO状态）*/
struct termios tio;
ioctl(fd, TCGETS, &tio);  /* 获取串口配置 */
tio.c_cflag = B115200 | CS8 | CLOCAL | CREAD;
ioctl(fd, TCSETS, &tio);  /* 设置串口配置 */

/* lseek：移动文件位置（设备文件通常不支持）*/
off_t pos = lseek(fd, 0, SEEK_SET);  /* 跳到文件开头 */
/* SEEK_SET：从头开始；SEEK_CUR：从当前；SEEK_END：从末尾 */

close(fd);
```

#### 进程间通信（IPC）完整指南

```
Linux IPC 七种方式（从简单到复杂）：

1. 管道（Pipe）：
   特点：单向，亲缘进程（父子）
   用法：pipe(fd) → fork() → 父写fd[1]，子读fd[0]
   适用：简单父子进程数据流

2. 命名管道（FIFO）：
   特点：双向（两个FIFO实现），无亲缘关系也可
   用法：mkfifo("/tmp/myfifo", 0666) → open → read/write
   适用：无亲缘进程间通信

3. 信号（Signal）：
   特点：异步，只传递信号号
   用法：signal(SIGTERM, handler) 或 sigaction()
   适用：进程控制（SIGTERM终止，SIGUSR1自定义）

4. 消息队列（Message Queue）：
   特点：有类型消息，有消息优先级
   用法：msgget() → msgsnd() → msgrcv()
   适用：需要消息分类的场景

5. 共享内存（Shared Memory）：★最快★
   特点：进程共享同一块物理内存，无需数据拷贝
   用法：
   shmget(key, size, IPC_CREAT|0666)  // 创建
   shmat(shmid, NULL, 0)              // 映射到进程地址空间
   // 通过指针直接读写，速度极快
   shmdt(ptr)                         // 取消映射
   注意：共享内存需要配合信号量保证同步！

6. 信号量（Semaphore，System V）：
   特点：同步工具，不是通信工具
   用法：semget() → semop() → semctl()
   适用：保护共享内存的并发访问

7. UNIX Domain Socket：
   特点：本地 Socket（同机器），接口与网络 Socket 相同
   适用：同机器进程间，高性能（无网络协议栈开销）
   ROS 底层通信：同机器 Node 之间就用 UNIX Domain Socket

AIRS 项目中 IPC 应用：
  ROS 话题（Topic）底层：
    同机器：UNIX Domain Socket（延迟 <100μs）
    跨机器：TCP Socket（延迟 ~1ms）
  SocketCAN 通信：
    用户态 → 内核 CAN 驱动：Socket（AF_CAN）
```

#### 多线程编程（POSIX Threads）

```c
#include <pthread.h>

/* 创建线程 */
pthread_t tid;
pthread_attr_t attr;
pthread_attr_init(&attr);
pthread_attr_setstacksize(&attr, 64 * 1024);  // 64KB 栈
int ret = pthread_create(&tid, &attr, thread_func, arg);
pthread_attr_destroy(&attr);

/* 线程函数 */
void* thread_func(void *arg) {
    // 线程主体
    return NULL;  // 或 pthread_exit(retval)
}

/* 等待线程结束 */
pthread_join(tid, &retval);

/* 互斥量（Mutex） */
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_lock(&lock);
// 临界区
pthread_mutex_unlock(&lock);

/* 条件变量（等待事件发生）*/
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

// 等待线程：
pthread_mutex_lock(&mutex);
while (!condition_met) {         // 必须用 while（防止虚假唤醒）
    pthread_cond_wait(&cond, &mutex);  // 原子释放 mutex 并等待
}
pthread_mutex_unlock(&mutex);

// 通知线程：
pthread_mutex_lock(&mutex);
condition_met = true;
pthread_cond_signal(&cond);     // 唤醒一个等待的线程
// pthread_cond_broadcast：唤醒所有等待的线程
pthread_mutex_unlock(&mutex);

/* 读写锁（多读单写，读多写少场景）*/
pthread_rwlock_t rwlock = PTHREAD_RWLOCK_INITIALIZER;
pthread_rwlock_rdlock(&rwlock);  // 读锁（多个线程可同时持有）
pthread_rwlock_wrlock(&rwlock);  // 写锁（排他）
pthread_rwlock_unlock(&rwlock);
```

#### epoll I/O 多路复用（Linux 网络编程核心）

```c
#include <sys/epoll.h>

/* select/poll/epoll 三者对比：

select：
  最多监控 FD_SETSIZE=1024 个 fd
  每次调用都需要重新设置 fd_set（调用后会清空）
  内核遍历所有 fd 找到就绪的（O(n)）
  适合：fd 数量少（<100）

poll：
  无 fd 数量限制（但有硬限制，通常65535）
  每次调用仍需传入所有 fd 的 pollfd 数组
  内核遍历仍是 O(n)
  适合：fd 中等数量（<1000）

epoll：
  使用内核事件表，只需注册一次
  每次只返回就绪的 fd（O(就绪数量)，不是O(总fd数)）
  无 fd 数量限制（受内存限制）
  适合：fd 大量（>10000），如 Web 服务器
  AIRS RK3588 服务器节点使用 epoll 同时处理多路 Socket 连接
*/

int epfd = epoll_create1(0);  // 创建 epoll 实例

/* 注册 fd */
struct epoll_event ev;
ev.events = EPOLLIN | EPOLLET;  // EPOLLIN：可读; EPOLLET：边沿触发
ev.data.fd = sockfd;
epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev);
/* EPOLL_CTL_ADD：添加 */
/* EPOLL_CTL_MOD：修改 */
/* EPOLL_CTL_DEL：删除 */

/* 等待事件 */
struct epoll_event events[64];
while (1) {
    int n = epoll_wait(epfd, events, 64, -1);  // -1 = 永久等待
    for (int i = 0; i < n; i++) {
        if (events[i].data.fd == listen_fd) {
            // 有新连接
            int conn_fd = accept(listen_fd, NULL, NULL);
            ev.events = EPOLLIN | EPOLLET;
            ev.data.fd = conn_fd;
            epoll_ctl(epfd, EPOLL_CTL_ADD, conn_fd, &ev);
        } else {
            // 已有连接有数据
            handle_data(events[i].data.fd);
        }
    }
}

/* LT（水平触发）vs ET（边沿触发）：
   LT（默认）：只要 fd 中有数据，epoll_wait 每次都返回
   ET（EPOLLET）：只在数据到来时通知一次（新增数据触发）
   ET 需要一次性读完所有数据（否则不会再通知），用 while + read 直到 EAGAIN
   ET 性能更高（通知次数少），但编程更复杂
*/
```

---

## 二、POSIX 多线程编程

### 线程创建与管理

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

### 线程属性设置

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

## 三、线程同步——互斥锁 / 条件变量 / 信号量

### 互斥锁（Mutex）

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

### 条件变量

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

### 读写锁（rwlock）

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

### Linux 调度策略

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

### 设置实时调度（你的 AIRS 优化代码）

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

### 为什么 clock_nanosleep 比 usleep 更适合实时控制？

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

### 为什么绑 CPU？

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

## 六、实时优化实战案例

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

## 七、epoll 与高性能 I/O

### select / poll / epoll 对比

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

### epoll 使用示例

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

### 多路复用与高性能 I/O 深度

#### epoll LT 与 ET 模式对比

```c
// LT（Level Triggered，电平触发）：有数据就一直通知，直到读完
// ET（Edge Triggered，边沿触发）：只在数据到来时通知一次

// ET 模式要求：必须一次读完全部数据（非阻塞 + 循环读）
// 否则：数据残留，但下次不会再通知 → 数据永远读不完

// ET 模式正确读法
void handle_read_et(int fd) {
    char buf[4096];
    while (1) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n > 0) {
            process_data(buf, n);
        } else if (n == 0) {
            // 对端关闭
            close_connection(fd);
            break;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // 数据已读完（非阻塞socket无数据时返回 EAGAIN）
                break;
            } else if (errno == EINTR) {
                continue;  // 信号中断，继续读
            } else {
                perror("read error");
                close_connection(fd);
                break;
            }
        }
    }
}

// ET vs LT 性能对比：
// LT：内核每次 epoll_wait 都检查所有已就绪 fd，通知开销大
// ET：内核只在状态变化时通知，减少无效唤醒
// nginx 使用 ET 模式：高并发下性能好 20-30%
```

#### Reactor 模式实现

```c
// Reactor 核心：事件循环 + 事件分发
// 适用：多客户端 TCP 服务器（如机器人远程控制 WebSocket 服务）

typedef void (*event_handler_t)(int fd, void *ctx);

typedef struct {
    int         epoll_fd;
    event_handler_t handlers[MAX_FD];  // fd → 处理函数
    void*       handler_ctx[MAX_FD];   // 上下文
} Reactor;

void reactor_run(Reactor *reactor) {
    struct epoll_event events[MAX_EVENTS];
    while (1) {
        int n = epoll_wait(reactor->epoll_fd, events, MAX_EVENTS, -1);
        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
            if (reactor->handlers[fd]) {
                reactor->handlers[fd](fd, reactor->handler_ctx[fd]);
            }
        }
    }
}
```

### 异步 I/O 与高性能模式

#### select / poll 对比回顾

```c
/* select（最古老，限制最多）*/
#include <sys/select.h>

fd_set readfds;
FD_ZERO(&readfds);
FD_SET(fd1, &readfds);
FD_SET(fd2, &readfds);

struct timeval tv = {.tv_sec = 5, .tv_usec = 0};  // 超时5秒

int ret = select(max_fd + 1, &readfds, NULL, NULL, &tv);
// ret > 0：有 fd 就绪
// ret == 0：超时
// ret < 0：错误

if (FD_ISSET(fd1, &readfds)) {
    read(fd1, buf, sizeof(buf));
}
// 问题：每次 select 后，fd_set 被修改，必须重新设置！

/* poll（无 fd 数量限制，但 O(n) 扫描）*/
#include <poll.h>

struct pollfd fds[2];
fds[0] = (struct pollfd){.fd = fd1, .events = POLLIN};
fds[1] = (struct pollfd){.fd = fd2, .events = POLLIN};

poll(fds, 2, 5000);  // 等5000ms

if (fds[0].revents & POLLIN) {
    read(fd1, buf, sizeof(buf));
}
// 优点：不用重新设置（revents 每次被内核写入）
// 缺点：每次都要传入所有fd的数组，O(n)扫描
```

#### POSIX AIO（异步 I/O）

```c
/* aio：完全异步，不阻塞线程
   适合：磁盘 I/O（网络 I/O 通常用 epoll）*/

#include <aio.h>

struct aiocb cb;
char buf[4096];

memset(&cb, 0, sizeof(cb));
cb.aio_fildes = fd;      // 文件描述符
cb.aio_buf    = buf;     // 缓冲区
cb.aio_nbytes = 4096;    // 读取字节数
cb.aio_offset = 0;       // 文件偏移量

/* 发出异步读取请求（立即返回，不阻塞）*/
aio_read(&cb);

/* 继续做其他工作 */
do_other_work();

/* 等待完成（或注册信号回调）*/
while (aio_error(&cb) == EINPROGRESS) {
    // 可以去做其他事
    sleep_ms(1);
}

ssize_t n = aio_return(&cb);
if (n > 0) {
    printf("Read %zd bytes\n", n);
}

/* 使用信号通知（真正异步）*/
cb.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
cb.aio_sigevent.sigev_signo  = SIGIO;
cb.aio_sigevent.sigev_value.sival_ptr = &cb;

signal(SIGIO, aio_completion_handler);
aio_read(&cb);  // 完成后发 SIGIO 信号

void aio_completion_handler(int sig) {
    // I/O 完成处理
    ssize_t n = aio_return(&cb);
}
```

---

## 八、文件系统与 I/O 优化

### 零拷贝（Zero-Copy）

```c
// 普通 read+write：4 次拷贝，4 次上下文切换
// 1. 磁盘 → 内核缓冲区（DMA）
// 2. 内核缓冲区 → 用户缓冲区（CPU 拷贝）
// 3. 用户缓冲区 → socket 发送缓冲区（CPU 拷贝）
// 4. socket 发送缓冲区 → NIC（DMA）

// sendfile（2 次拷贝，2 次上下文切换）
// 适用：静态文件服务，日志上传
ssize_t sendfile(int out_fd, int in_fd, off_t *offset, size_t count);

// 实际用法（发送摄像头帧到远端）
int video_fd = open("/dev/video0_frame", O_RDONLY);
int sock_fd  = connect_to_server("192.168.1.100", 8080);
sendfile(sock_fd, video_fd, NULL, frame_size);  // 直接内核空间发送

// mmap 方案（可以处理+发送）
void *buf = mmap(NULL, file_size, PROT_READ, MAP_PRIVATE, file_fd, 0);
write(sock_fd, buf, file_size);  // 少一次内核→用户拷贝
munmap(buf, file_size);
```

### 直接 I/O（Direct I/O）

```c
// 绕过 Page Cache，直接从磁盘读写
// 适用场景：数据库、大文件顺序写（不需要缓存）
// 要求：内存地址和长度必须是块大小（512B 或 4096B）的倍数

int fd = open("data.bin", O_RDWR | O_DIRECT);  // O_DIRECT 标志

// 对齐内存分配
void *buf;
posix_memalign(&buf, 4096, 4096);  // 4096 字节对齐，4096 字节大小
read(fd, buf, 4096);  // 直接读，不经过 Page Cache
```

---

## 九、内存映射与共享内存

### 内存区域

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

### mmap 详解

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

### 内存映射文件与共享内存

#### mmap 文件映射

```c
/* mmap 文件映射：将文件内容映射到内存
   比 read/write 快（减少数据拷贝），OS 自动管理页缓存 */

#include <sys/mman.h>
#include <sys/stat.h>

/* 只读映射（用于快速读取配置文件、模型权重等）*/
int fd = open("model_weights.bin", O_RDONLY);
struct stat st;
fstat(fd, &st);

void *data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
// MAP_PRIVATE：私有映射，写时复制（修改不影响文件）
close(fd);  // 映射建立后可以关闭 fd

// 直接通过指针访问（OS 按需加载页，不用一次性读入内存）
float *weights = (float*)data;
printf("First weight: %f\n", weights[0]);

munmap(data, st.st_size);

/* 读写映射（修改会写回文件）*/
int fd = open("shared_state.bin", O_RDWR | O_CREAT, 0644);
ftruncate(fd, 4096);  // 设置文件大小

void *mem = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
close(fd);

// 修改内存
int *counter = (int*)mem;
(*counter)++;  // 修改会同步到文件

// 立即同步到磁盘（不等 OS 自动刷）
msync(mem, 4096, MS_SYNC);

munmap(mem, 4096);
```

#### POSIX 共享内存

```c
/* POSIX 共享内存（不需要文件，纯内存）*/
#include <sys/mman.h>
#include <fcntl.h>

/* 进程 A（创建）*/
int shm_fd = shm_open("/my_shared_mem",   // 名字（以/开头）
                        O_CREAT | O_RDWR, 
                        0666);
ftruncate(shm_fd, sizeof(SharedData));

SharedData *shared = mmap(NULL, sizeof(SharedData),
                           PROT_READ | PROT_WRITE,
                           MAP_SHARED, shm_fd, 0);
shared->value = 42;

/* 进程 B（打开使用）*/
int shm_fd = shm_open("/my_shared_mem", O_RDWR, 0);
SharedData *shared = mmap(NULL, sizeof(SharedData),
                           PROT_READ | PROT_WRITE,
                           MAP_SHARED, shm_fd, 0);
printf("Value: %d\n", shared->value);  // 42

/* 清理 */
munmap(shared, sizeof(SharedData));
shm_unlink("/my_shared_mem");  // 删除共享内存对象

/* RK3588 AI 推理结果共享（AIRS 项目实践）：
   AI 线程（NPU 推理）把检测结果写入共享内存
   控制线程读取最新检测结果
   用 sem_t 信号量保证同步 */
```

---

## 十、进程间通信（IPC）

### 管道（Pipe）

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

### 共享内存（最快的 IPC）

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

### 消息队列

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

### 进程间通信（IPC）深度

#### 共享内存（最快 IPC）

```c
// POSIX 共享内存（无拷贝，最高性能）
// 适用场景：同一主机上大量数据传输（如图像 → 处理进程）

// 创建者进程
int shm_fd = shm_open("/sensor_data", O_CREAT | O_RDWR, 0666);
ftruncate(shm_fd, sizeof(SensorFrame));  // 设置大小

SensorFrame *shm = (SensorFrame*)mmap(NULL, sizeof(SensorFrame),
    PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);

// 配合信号量同步
sem_t *sem = sem_open("/sensor_sem", O_CREAT, 0666, 0);

// 写者：更新数据后 V 操作
shm->temperature = 25.0f;
shm->humidity    = 60.0f;
sem_post(sem);  // 通知读者

// 读者进程
sem_wait(sem);  // 等待新数据
float temp = shm->temperature;

// 性能：1GB/s 以上（无拷贝）
// 注意：需要手动同步，多写者需要互斥
```

#### Unix Domain Socket（进程间 Socket）

```c
// Unix Domain Socket：同主机高性能 IPC（比 TCP 快，因为不走网络栈）
// 适用场景：ROS2 同机通信（rcl 底层用 unix socket）

// 服务器端
int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
struct sockaddr_un addr = {.sun_family = AF_UNIX};
strcpy(addr.sun_path, "/tmp/robot_ipc.sock");
bind(server_fd, (struct sockaddr*)&addr, sizeof(addr));
listen(server_fd, 5);

// 客户端连接
int client_fd = accept(server_fd, NULL, NULL);

// 特殊功能：fd 传递（SCM_RIGHTS）
// 可以把一个 fd（如 V4L2 摄像头 fd）传给另一个进程
struct msghdr msg = {};
struct cmsghdr *cmsg;
char ctrl_buf[CMSG_SPACE(sizeof(int))];
// ...（完整代码略，通过 sendmsg/recvmsg 实现）
```

---

## 十一、Socket 网络编程

### TCP 服务端/客户端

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

### TCP 粘包问题（面试常问）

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

### Socket 网络编程完整实战

#### TCP 服务器完整实现

```c
/* TCP 服务器：接受多个客户端，用 epoll 处理并发 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>

#define MAX_EVENTS  64
#define BUF_SIZE    4096
#define PORT        8080

/* 设置非阻塞 */
static void set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int main(void) {
    /* 1. 创建监听 Socket */
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    
    /* SO_REUSEADDR：允许重用 TIME_WAIT 状态的端口（服务器重启不用等2MSL）*/
    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    /* 2. 绑定地址 */
    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(PORT),   // htons：主机字节序→网络字节序（大端）
        .sin_addr.s_addr = INADDR_ANY,    // 监听所有网卡
    };
    bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr));
    
    /* 3. 开始监听（backlog=128：等待队列长度）*/
    listen(listen_fd, 128);
    set_nonblocking(listen_fd);
    
    /* 4. 创建 epoll 实例 */
    int epfd = epoll_create1(0);
    struct epoll_event ev, events[MAX_EVENTS];
    
    /* 5. 注册监听 fd */
    ev.events  = EPOLLIN;        // 关注可读事件（有新连接）
    ev.data.fd = listen_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);
    
    printf("Server listening on port %d\n", PORT);
    char buf[BUF_SIZE];
    
    /* 6. 主事件循环 */
    while (1) {
        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);
        
        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
            
            if (fd == listen_fd) {
                /* 新连接 */
                struct sockaddr_in client_addr;
                socklen_t addr_len = sizeof(client_addr);
                int conn_fd = accept(listen_fd, 
                                      (struct sockaddr*)&client_addr, 
                                      &addr_len);
                if (conn_fd < 0) continue;
                
                printf("New client: %s:%d, fd=%d\n",
                       inet_ntoa(client_addr.sin_addr),
                       ntohs(client_addr.sin_port),
                       conn_fd);
                
                set_nonblocking(conn_fd);
                
                /* 注册新连接到 epoll（ET 模式）*/
                ev.events  = EPOLLIN | EPOLLET;
                ev.data.fd = conn_fd;
                epoll_ctl(epfd, EPOLL_CTL_ADD, conn_fd, &ev);
                
            } else if (events[i].events & EPOLLIN) {
                /* 已有连接有数据（ET 模式：必须一次读完）*/
                int total = 0;
                while (1) {
                    ssize_t ret = read(fd, buf + total, sizeof(buf) - total);
                    if (ret > 0) {
                        total += ret;
                    } else if (ret == 0) {
                        /* 对端关闭连接 */
                        printf("Client fd=%d disconnected\n", fd);
                        epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                        close(fd);
                        break;
                    } else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            break;  /* 数据读完（ET 特有：读到 EAGAIN 为止）*/
                        }
                        /* 真正的错误 */
                        perror("read");
                        close(fd);
                        break;
                    }
                }
                
                if (total > 0) {
                    /* Echo 回去（示例：简单回声服务器）*/
                    write(fd, buf, total);
                }
            }
        }
    }
    
    close(listen_fd);
    close(epfd);
    return 0;
}
```

#### 粘包问题与解决方案

```
TCP 粘包（Packet Sticking）问题：

TCP 是流协议（字节流），没有消息边界！
  发送：send("Hello")，send("World")
  接收：可能收到 "HelloWorld"（两次发送粘在一起）
        也可能收到 "Hel"/"loWorld"（一次发送被分包）

粘包原因：
  Nagle 算法（小数据聚合，提高效率）
  接收缓冲区一次性读取多帧数据

解决方案：

方案1：固定长度消息
  每条消息固定 N 字节，不够则填充
  简单但浪费带宽（短消息也要 N 字节）

方案2：长度前缀（最常用）
  消息格式：[4字节长度][实际数据]
  接收：先读4字节得到长度L，再精确读L字节
  
  // 发送：
  uint32_t len = htonl(data_len);  // 网络字节序
  send(fd, &len, 4, 0);
  send(fd, data, data_len, 0);
  
  // 接收：
  uint32_t net_len;
  recv_exact(fd, &net_len, 4);     // 精确读4字节
  uint32_t data_len = ntohl(net_len);
  recv_exact(fd, buf, data_len);   // 精确读数据

方案3：分隔符（文本协议）
  HTTP 用 "\r\n\r\n" 分隔头和体
  自定义协议用 '\0' 或特定字节
  缺点：数据中不能出现分隔符（或需要转义）

AIRS 项目通信协议（方案2，二进制帧）：
  typedef struct {
      uint8_t  header[2];  // 0xAA, 0x55（帧头标志）
      uint8_t  cmd;        // 命令字
      uint16_t length;     // 数据长度（小端）
      uint8_t  data[];     // 可变长数据
      // 末尾：uint16_t checksum（CRC16）
  } __attribute__((packed)) Frame_t;
```

#### 心跳机制与断线检测

```c
/* TCP 心跳：检测对端是否已离线（网络中断时不会立即知道）*/

/* 方法1：应用层心跳（推荐）
   每隔 N 秒发送一个心跳包，对端必须回 ACK
   超过 M 次无响应，认为断线 */

typedef struct {
    int fd;
    int missed_heartbeats;
    time_t last_heartbeat;
} Connection_t;

// 心跳包（简单示例）
#define HEARTBEAT_CMD  0xFF
#define HEARTBEAT_INTERVAL  5    // 每5秒发一次
#define MAX_MISSED_BEATS    3    // 最多错过3次

void* heartbeat_thread(void *arg) {
    Connection_t *conn = arg;
    while (1) {
        sleep(HEARTBEAT_INTERVAL);
        
        // 发送心跳
        uint8_t hb = HEARTBEAT_CMD;
        if (write(conn->fd, &hb, 1) < 0) {
            // 连接已断开
            handle_disconnect(conn);
            return NULL;
        }
        
        // 检查是否收到回复（由接收线程更新 last_heartbeat）
        time_t now = time(NULL);
        if (now - conn->last_heartbeat > HEARTBEAT_INTERVAL * MAX_MISSED_BEATS) {
            printf("Connection timeout! Reconnecting...\n");
            handle_disconnect(conn);
            return NULL;
        }
    }
}

/* 方法2：TCP Keepalive（内核实现，不需要额外线程）*/
int keepalive = 1;
setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));

// 配置参数（Linux specific）
int keepidle  = 60;   // 60秒无活动后开始探测
int keepintvl = 10;   // 每10秒探测一次
int keepcnt   = 3;    // 探测3次不回应则断开

setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE,  &keepidle,  sizeof(keepidle));
setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT,   &keepcnt,   sizeof(keepcnt));
// 之后：60 + 3×10 = 90秒后断线会被检测到，read() 返回 -1, errno=ETIMEDOUT
```

---

## 十二、信号处理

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

### 信号处理深度

#### 信号机制完整

```c
/* 信号（Signal）：软件中断，异步通知进程 */

/* 常用信号：
   SIGINT  (2)：Ctrl+C，用户中断
   SIGTERM (15)：请求终止（kill 默认，可以捕捉/处理）
   SIGKILL (9)：强制终止（不能捕捉，不能忽略）
   SIGSEGV (11)：段错误（访问非法地址）
   SIGUSR1 (10)：用户自定义信号1
   SIGUSR2 (12)：用户自定义信号2
   SIGCHLD (17)：子进程结束
   SIGPIPE (13)：向已关闭的管道/socket写入（默认行为：终止进程）*/

/* 使用 sigaction（推荐，比 signal 更可靠）*/
#include <signal.h>

void sigterm_handler(int sig) {
    printf("Received SIGTERM, cleaning up...\n");
    cleanup();
    exit(0);
}

struct sigaction sa = {
    .sa_handler = sigterm_handler,
    .sa_flags   = SA_RESTART,  // 被信号中断的系统调用自动重试
};
sigemptyset(&sa.sa_mask);       // 处理期间不阻塞其他信号
sigaction(SIGTERM, &sa, NULL);

/* 防止 SIGPIPE 导致进程退出（网络编程必加）*/
signal(SIGPIPE, SIG_IGN);  // 忽略 SIGPIPE，write() 返回 -1 + EPIPE

/* 信号安全函数（Async-signal-safe）：
   信号处理函数中只能调用"信号安全"函数！
   安全：write(), read(), _exit(), kill(), sem_post()
   不安全：printf()（内部有锁，可能死锁）, malloc(), free()
   
   实践：信号处理函数只做：设置标志位（volatile sig_atomic_t）
         主循环检查标志位后做实际处理 */

volatile sig_atomic_t g_running = 1;
void signal_handler(int sig) { g_running = 0; }  // 只设标志

int main(void) {
    signal(SIGTERM, signal_handler);
    while (g_running) {
        do_work();
    }
    cleanup();
    return 0;
}
```

---

## 十三、定时器与高精度时间

### Linux 定时器方法对比

```c
/* 方法1：sleep/usleep（最简单，精度低）*/
sleep(1);       // 秒
usleep(1000);   // 微秒（精度受系统调度影响，通常 ≥10ms）
nanosleep(&(struct timespec){0, 1000000}, NULL);  // 纳秒参数，但精度仍约1ms

/* 方法2：POSIX 定时器（进程内，精确）*/
#include <time.h>
#include <signal.h>

timer_t timerid;
struct sigevent sev = {
    .sigev_notify          = SIGEV_SIGNAL,
    .sigev_signo           = SIGALRM,
    .sigev_value.sival_ptr = &timerid,
};
timer_create(CLOCK_MONOTONIC, &sev, &timerid);

struct itimerspec its = {
    .it_interval = {.tv_sec = 0, .tv_nsec = 10000000},  // 10ms 周期
    .it_value    = {.tv_sec = 0, .tv_nsec = 10000000},  // 首次触发 10ms
};
timer_settime(timerid, 0, &its, NULL);

signal(SIGALRM, timer_handler);  // 定时触发 SIGALRM

/* 方法3：timerfd（最适合 epoll 集成）*/
#include <sys/timerfd.h>

int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);
struct itimerspec its = {
    .it_interval = {0, 10000000},  // 10ms 周期
    .it_value    = {0, 10000000},
};
timerfd_settime(tfd, 0, &its, NULL);

// timerfd 可以加入 epoll！
epoll_ctl(epfd, EPOLL_CTL_ADD, tfd, &ev);
// 定时器到期时，tfd 变为可读
// read(tfd, &expirations, 8) 返回到期次数

/* AIRS 项目控制循环（1kHz = 1ms 周期）：
   用 timerfd + epoll 实现精确 1ms 控制循环
   同时监控：timerfd（定时）+ CAN socket（接收反馈）+ 命令 fd
   一个 epoll_wait 搞定所有 I/O */

/* 获取高精度时间戳 */
struct timespec ts;
clock_gettime(CLOCK_MONOTONIC, &ts);  // 单调时钟（不受 NTP 影响）
// CLOCK_REALTIME：墙钟时间（受 NTP 调整）
// CLOCK_MONOTONIC：单调递增（计算时间差用这个）
// CLOCK_MONOTONIC_RAW：不受 NTP 校准（最精确的时间差）

uint64_t time_ns = (uint64_t)ts.tv_sec * 1000000000ULL + ts.tv_nsec;
```

---

## 十四、Linux 调试工具实战

### GDB 调试

```bash
# 编译时加 -g（保留调试信息）、-O0（关闭优化，调试更直观）
gcc -g -O0 -o myapp main.c

# GDB 基本命令
gdb ./myapp

(gdb) run [args]       # 运行程序
(gdb) break main       # 在 main 函数设断点
(gdb) break file.c:42  # 在第42行设断点
(gdb) break func_name  # 在函数设断点
(gdb) condition 1 i==5 # 条件断点（断点1，当 i==5 时）

(gdb) next             # 执行下一行（不进入函数，n）
(gdb) step             # 执行下一行（进入函数，s）
(gdb) finish           # 执行到函数返回（跳出当前函数）
(gdb) continue         # 继续运行到下一个断点（c）

(gdb) print var        # 打印变量值（p）
(gdb) print *ptr       # 打印指针指向的值
(gdb) print arr[0]@10  # 打印数组前10个元素
(gdb) display var      # 每次停止自动显示变量
(gdb) info locals      # 显示所有局部变量

(gdb) backtrace        # 显示调用栈（bt）
(gdb) frame 2          # 切换到栈帧2（上层函数）
(gdb) info registers   # 显示所有寄存器

# 调试 core dump（程序崩溃后的内存快照）
ulimit -c unlimited    # 允许生成 core 文件
./myapp                # 程序崩溃后生成 core
gdb ./myapp core       # 加载 core 文件
(gdb) backtrace        # 查看崩溃时的调用栈 → 找出崩溃位置

# 远程调试嵌入式 Linux（RK3588）
# 目标板：gdbserver :2345 ./myapp   # 在板子上运行 gdbserver
# 主机：gdb ./myapp
#       (gdb) target remote 192.168.1.100:2345
#       (gdb) continue
```

### strace / ltrace

```bash
# strace：追踪进程的系统调用
strace ./myapp           # 追踪所有系统调用
strace -p PID            # 追踪已运行的进程
strace -e trace=read,write,open,ioctl ./myapp  # 只追踪特定调用
strace -o trace.log ./myapp  # 输出到文件

# 典型输出示例：
# openat(AT_FDCWD, "/dev/can0", O_RDWR) = 3
# ioctl(3, SIOCGIFINDEX, {ifr_name="can0"}) = 0
# bind(3, {sa_family=AF_CAN, can_ifindex=3}, 16) = 0

# 诊断问题：
# 1. 程序卡住：strace 看是哪个系统调用在阻塞
# 2. 找不到库：strace 看 openat 失败的路径
# 3. 权限问题：strace 看哪个调用返回 EACCES

# ltrace：追踪库函数调用（比 strace 更上层）
ltrace ./myapp           # 追踪动态库调用
# 输出：strlen("Hello") = 5
#        malloc(256) = 0x55a1bc

# valgrind：内存检测工具
valgrind --leak-check=full --show-leak-kinds=all ./myapp
# 检测：内存泄漏、越界访问、未初始化内存使用

# perf：性能分析
perf stat ./myapp        # 统计 CPU 事件（缓存命中率等）
perf record ./myapp      # 采样记录
perf report              # 分析热点函数（CPU 占用率最高的函数）
```

---

## 十五、面试高频问答（综合）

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

### 高频追问

---

**Q：epoll_wait 的 timeout 设为 -1、0、> 0 分别有什么行为？**

A：
- `-1`：永远等待，直到有事件就绪（阻塞）
- `0`：立即返回，不等待（非阻塞轮询，用于游戏主循环）
- `> 0`：等待指定毫秒数，超时后返回 0（用于定时任务）

---

**Q：如何在高并发下避免"惊群效应"（Thundering Herd）？**

A：
惊群效应：多个进程/线程同时 `epoll_wait` 同一个监听 fd，新连接到来时全部唤醒，但只有一个成功 accept，其余重新睡眠

解决方案：
1. `EPOLLEXCLUSIVE` 标志（Linux 4.5+）：每次只唤醒一个等待者（推荐）
2. `SO_REUSEPORT`：每个线程有独立的监听 socket，内核做负载均衡（nginx）
3. 锁（互斥量/文件锁）：接受连接前加锁，仍会唤醒多个但只有一个能 accept

---

**Q：为什么 select 最多只能监听 1024 个 fd？**

A：
原因：`fd_set` 是固定大小的位图，在 Linux 上默认 `FD_SETSIZE = 1024`
- 编译时就定死大小，不能动态扩展
- 每次调用都要传递整个 fd_set（内核复制开销随 fd 增多线性增加）
- 内核遍历所有 fd 检查是否就绪（O(n) 时间）

epoll 没有这些限制：
- 红黑树管理已注册 fd（O(log n) 添加/删除）
- 就绪队列：只返回就绪的 fd（无需遍历全部）
- 无数量限制（受 `/proc/sys/fs/file-max` 限制，通常数万到数十万）

### 补充问答

**Q：如何实现高精度的 1ms 控制循环？（AIRS 项目实际经历）**

```
问题：普通 usleep(1000) 精度 ≈ 10ms（受调度影响），1ms 控制循环用不了

方案：timerfd + SCHED_FIFO 实时线程

步骤：
1. 设置线程实时调度（SCHED_FIFO，优先级80）
   struct sched_param param = {.sched_priority = 80};
   pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);

2. 创建 timerfd（1ms 周期）
   int tfd = timerfd_create(CLOCK_MONOTONIC, 0);
   struct itimerspec its = {{0, 1000000}, {0, 1000000}};  // 1ms
   timerfd_settime(tfd, 0, &its, NULL);

3. 控制循环
   uint64_t expirations;
   while (running) {
       read(tfd, &expirations, 8);  // 阻塞等待定时器到期
       if (expirations > 1) {
           // 超时！处理时间超过1ms，记录告警
           missed_cycles += expirations - 1;
       }
       // 执行控制算法（必须 < 1ms 完成）
       control_loop_tick();
   }

实际效果：
  普通线程 + usleep：抖动约 ±5ms
  SCHED_FIFO + timerfd：抖动约 ±50μs（100倍改善）
```

**Q：errno 是线程安全的吗？**

```
是的！errno 在现代 Linux 下是线程局部变量（Thread-Local Storage）

实现方式：
  在每个线程的 TCB（线程控制块）中有独立的 errno
  实际上是宏展开为：(*__errno_location())
  __errno_location() 返回当前线程专属的 errno 地址

注意事项：
  1. 系统调用返回 -1 后，立即检查 errno
     因为后续操作可能修改 errno（即使同线程内）
  
  2. 在信号处理函数中使用 errno：
     // 信号处理函数可能中断正在检查 errno 的代码
     // 需要先保存再恢复：
     void handler(int sig) {
         int saved_errno = errno;  // 保存
         // ... 操作 ...
         errno = saved_errno;      // 恢复
     }
```

**Q：fork() 创建的子进程和父进程有什么区别？**

```
相同（复制自父进程）：
  虚拟地址空间（COW：写时复制，读共享、写时才真正复制）
  文件描述符（共享！父子进程指向同一文件表项）
  信号处理程序
  环境变量

不同：
  PID（子进程新PID，父进程PID不变）
  fork() 返回值（父进程返回子进程PID，子进程返回0）
  内存锁（子进程不继承内存锁）
  线程（子进程只有一个线程！即调用fork的线程）

多线程 + fork 陷阱：
  父进程有 N 个线程，fork 后子进程只有 1 个线程（调用fork的那个）
  其他线程持有的 mutex 在子进程中处于锁定状态，且不会被解锁 → 死锁！
  
  解决：子进程 fork 后立即 exec（替换整个进程映像）
        或：使用 pthread_atfork 注册 fork 前后的清理函数

文件描述符共享问题：
  父子进程共享同一文件偏移量！
  父进程 write() 会改变子进程看到的文件位置
  解决：fork 后，父子进程各自关闭不需要的 fd
        管道标准用法：pipe() → fork() → 父关read端，子关write端（或反）
```

---

> 文档版本：v3.0 | 更新日期：2026-06-01  
> 新增：§13 TCP服务器完整实现+粘包解决+心跳机制 | §14 AIO异步IO | §15 mmap文件映射与共享内存 | §16 定时器与高精度时间（timerfd） | §17 信号处理深度 | §18 调试工具（GDB/strace/perf） | §19 高频面试Q&A

---

## 附录、推荐学习资源

| 资料 | 类型 | 说明 |
|---|---|---|
| 《UNIX环境高级编程》（APUE）| 书籍 | Linux系统编程圣经，必读 |
| 《UNIX网络编程》（UNP）| 书籍 | Socket编程权威，2卷 |
| 《Linux多线程服务端编程》(陈硕) | 书籍 | C++多线程实践，国内最好 |
| B站"黑马程序员Linux系统编程" | 视频 | 系统全面，中文 |
| man 手册 | 本地命令 | `man 2 epoll_wait` 等 |

---

## 模板方法模式与插件框架设计（新版简历新增）

> 📌 **新版简历**：开鸿实习基于 BaseDeviceHandler 插件框架开发设备接入插件。框架使用模板方法模式定义标准化生命周期。

### 模板方法模式

模板方法模式（Template Method Pattern）：父类定义算法骨架（步骤顺序），子类负责填充具体步骤。

```
传统方式（每个插件自己写 Init）：
  插件A: 创建线程→注册命令→初始化硬件→设置轮询→启动调度器
  插件B: 创建线程→注册命令→初始化硬件→设置轮询→启动调度器
  （每段 200 行，10 个插件 = 2000 行重复代码）

框架方式（BaseDeviceHandler 统一 Init）：
  Init() { 创建线程池 → OnInit(子类) → 加入调度表 → 启动调度器 }
  OnInit() { 子类只写：注册命令 + 初始化硬件 + 设置轮询函数 }
  （每段 50 行，10 个插件 = 500 行业务代码）
```

### 面试追问：模板方法 vs 策略模式

模板方法用**继承**（子类覆写钩子方法），策略模式用**组合**（传入策略对象）。模板方法适合"流程固定、细节可变"——如插件生命周期 Init→Run→Release 是固定的，但具体业务不同。策略模式适合"算法可替换"——如排序算法可换（快排/归并/冒泡），但排序的输入输出接口不变。

---

## GN + Ninja 构建系统（新版简历新增）

> 📌 **新版简历开鸿实习使用 GN+Ninja 构建系统**。

### GN vs CMake vs Makefile

| | GN | CMake | Makefile |
|------|-----|------|---------|
| 作用 | 生成 Ninja | 生成 Makefile/Ninja | 直接执行 |
| 语法 | Python-like 函数调用 | 自创命令式 DSL | Shell + 宏 |
| 依赖处理 | 自动精确（全局依赖图） | 需手动 PUBLIC/PRIVATE | 手动写 |
| 并行编译 | Ninja 原生，快 | 需配置 | 需 `-jN` |
| OpenHarmony | ✅ 官方标准 | ❌ | ❌ |

### GN 构建文件示例

```gn
# 插件编译配置 (BUILD.gn)
ohos_shared_library("libframework_weather_station") {
    sources = [ "src/weather_station_handler.cpp" ]
    include_dirs = [ "include" ]
    
    deps = [
        "../device_handler:libbase_device_handler",  # 依赖框架
    ]
    
    external_deps = [ "hilog:libhilog" ]
    
    subsystem_name = "edgecompute"    # 子系统归属
    part_name = "thingaccessmanager"  # 部件归属
}
```

### 关键概念

- **subsystem_name + part_name**：OpenHarmony 组件归属，决定编译产物安装位置
- **ohos_shared_library**：编译为 .so 动态库（插件由平台 dlopen 加载）
- **deps vs external_deps**：deps 引用项目内目标，external_deps 引用系统组件
