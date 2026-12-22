# Linux应用与系统编程

> 对应简历：技能栏"了解 Linux 多线程与实时调度""了解 TCP/UDP 网络编程""熟练使用 Git、CMake/Makefile、GN 构建系统与 Linux Shell"以及 GDB。
> 用到的项目：AIRS 球形机器人（RK3588 上经 mmap 暴露只读共享内存、systemd 开机初始化、SocketCAN 中间件状态异步回调）；开鸿 Meta 设备接入插件（互斥锁数组做端口级并发控制、基于 libuv 的 UDP 适配层、后台连接监控与断线重连）。

## 目录

- [知识地图](#知识地图)
- [1 进程与线程](#1-进程与线程)
- [2 线程同步](#2-线程同步)
- [3 进程间通信](#3-进程间通信)
- [4 共享内存与mmap](#4-共享内存与mmap)
- [5 IO模型与epoll](#5-io模型与epoll)
- [6 网络编程](#6-网络编程)
- [7 实时调度](#7-实时调度)
- [8 systemd与开机自启](#8-systemd与开机自启)
- [9 调试与性能分析](#9-调试与性能分析)
- [高频题速查](#高频题速查)

## 知识地图

本篇只讲 Linux 上怎么写程序。调度算法、虚拟内存、死锁条件、TCP 状态机在 [10_操作系统与计算机网络](10_操作系统与计算机网络.md)；`std::thread` 一族在 [01_C与C++](01_C与C++.md) 的"并发编程"；驱动侧的 mmap 和 SocketCAN 接口在 [05_Linux驱动与系统构建](05_Linux驱动与系统构建.md)。

| 知识块 | 要记住的 | 项目挂钩 | 考频 |
|---|---|---|---|
| 1 进程与线程 | fork 与写时复制、僵尸进程、task_struct 与 clone、join 与 detach | 两个项目的 Linux 侧都是多线程程序 | 必考 |
| 2 线程同步 | 互斥锁与条件变量的标准写法、死锁排查、锁粒度 | 开鸿：互斥锁数组 | 必考 |
| 3 进程间通信 | 八种机制的对比与选型 | AIRS：为什么选共享内存 | 必考 |
| 4 共享内存与mmap | mmap 四种组合、shm_open 流程、seqlock 保证整帧一致 | AIRS：状态数据共享接口 | 简历重点，必被追问 |
| 5 IO模型与epoll | 五种模型、epoll 原理、LT 与 ET、libuv 结构 | 开鸿：libuv UDP 适配层；AIRS：异步回调 | 必考 |
| 6 网络编程 | TCP 与 UDP 调用流程、socket 选项、广播发现、粘包、重连 | 开鸿：UDP 适配层、断线重连 | 常考 |
| 7 实时调度 | FIFO 与 RR、绑核、mlockall、PREEMPT_RT、cyclictest | 技能栏写的是"了解" | 概念和手段说清即可 |
| 8 systemd与开机自启 | unit 三段、依赖与顺序、自动重启 | AIRS：开机初始化 | 常考 |
| 9 调试与性能分析 | gdb、core dump、gdbserver、ASan、perf、CMake 交叉编译 | 技能栏的工具链 | 常考 |

## 1 进程与线程

### 核心结论

- 内核里进程和线程都是 `task_struct`，区别只在 `clone` 时共享了哪些资源。线程共享地址空间、文件描述符表和信号处理方式，独占栈、寄存器、线程局部存储、信号屏蔽字和 `errno`。
- `fork` 只复制页表，物理页靠写时复制；`exec` 换程序映像不换 PID；`wait` 取走退出状态，父进程不取，子进程就是僵尸。
- 线程要么 `pthread_join` 要么 `pthread_detach`，两样都不做，线程栈和描述符不会释放。
- 信号处理函数里只能调异步信号安全的函数；多线程程序把信号屏蔽掉，交给一个专门线程用 `sigwait` 同步处理。

调度算法和进程状态的理论见 [10_操作系统与计算机网络](10_操作系统与计算机网络.md) 的"进程线程与调度"。

### 原理

#### fork exec wait 与写时复制

`fork` 调用一次返回两次：父进程拿到子进程 PID，子进程拿到 0。内核为子进程复制 `task_struct`、页表和文件描述符表，把双方的可写页都标成只读；任何一方写某一页时触发缺页异常，内核这时才复制这一页。所以 `fork` 的开销取决于页表大小而不是内存用量，`fork` 后立刻 `exec` 几乎不浪费。`exec` 族用新程序重建整个地址空间，PID 不变，没有设 `FD_CLOEXEC` 的描述符会被继承。`waitpid(pid, &status, WNOHANG)` 回收子进程，用 `WIFEXITED`、`WEXITSTATUS`、`WIFSIGNALED` 解析退出原因。

#### 僵尸孤儿与守护进程

| | 成因 | 危害 | 处理 |
|---|---|---|---|
| 僵尸进程 | 子进程已退出，父进程没 `wait`，内核保留它的 PID 和退出状态 | 占 PID 和进程表项，积累多了无法再创建进程 | 父进程在 `SIGCHLD` 处理函数里循环 `waitpid(-1, NULL, WNOHANG)`；或把 `SIGCHLD` 设为 `SIG_IGN` 让内核自动回收 |
| 孤儿进程 | 父进程先退出 | 无 | 被 1 号进程收养并由它回收 |

#### 线程的实现与回收

- `fork` 相当于不带共享标志的 `clone`；`pthread_create` 相当于 `clone(CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD | ...)`，新任务共享地址空间、fd 表和信号处理方式，并加入同一线程组。
- `pthread_join` 阻塞等待并回收；`pthread_detach` 声明退出后自动回收，之后不能再 `join`。

#### 信号与可重入

- 线程安全是多线程同时调用结果正确，可以靠加锁做到；可重入是执行到一半被打断、同一线程再次进入仍然正确，要求不用静态数据、不持锁。`malloc` 和 `printf` 线程安全但不可重入，信号处理函数里调用它们可能对同一把内部锁二次加锁而死锁。所以处理函数里只置一个 `volatile sig_atomic_t` 标志，或向 `eventfd` 写一个字节，真正的处理放到主循环。
- 多线程下，信号的处理方式全进程共享，屏蔽字每线程独立；发给进程的信号由任意一个未屏蔽它的线程处理。稳妥做法是主线程在创建其它线程之前用 `pthread_sigmask` 屏蔽，再由一个专门线程 `sigwait`。

### 项目落点

两个项目的 Linux 侧都是多线程用户态程序。AIRS 的 SocketCAN 中间件收到状态帧后异步回调上层，见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md)；开鸿插件跑在框架的线程池上，另有后台线程做连接监控和断线重连，见 [3_开鸿Meta设备接入插件_旧简历版](../01_项目/3_开鸿Meta设备接入插件_旧简历版.md) 的"设备接入插件开发"。新简历版：线程池分短任务（命令）和长任务（轮询）；设备掉线由连续超时判定，见 [3_开鸿物联网设备接入插件_新简历版](../01_项目/3_开鸿物联网设备接入插件_新简历版.md#4-简历要点逐条拆解)。

### 面试题

**Q：进程和线程的区别？Linux 里是怎么实现的？** ★

答：进程是资源分配的单位，有独立的地址空间；线程是调度的单位，同一进程的线程共享地址空间和打开的文件。在 Linux 内核里两者是同一种结构 `task_struct`，都由 `clone` 创建，线程只是多带了 `CLONE_VM`、`CLONE_FILES`、`CLONE_SIGHAND`、`CLONE_THREAD` 这些共享标志。所以线程创建和切换更便宜，切换时不换页表、不刷 TLB；代价是一个线程写坏内存，整个进程都受影响。

- 追问：一个线程段错误，其它线程还能跑吗？ → 不能。`SIGSEGV` 的默认动作是终止整个进程，地址空间是共享的，没法只销毁一个线程。
- 追问：多进程和多线程怎么选？ → 要隔离故障、模块要能独立重启选多进程，代价是数据交换要走 IPC；数据共享频繁、对切换开销敏感选多线程。机器人上常见的是模块间多进程、模块内多线程。
- 追问：线程既不 join 也不 detach 会怎样？ → 它的栈和线程描述符一直不释放，循环创建线程的程序跑久了 `pthread_create` 会返回 `EAGAIN`。

**Q：fork 之后父子进程的内存和文件是什么关系？**

答：内存在逻辑上各有一份，物理上先共享：`fork` 只复制页表并把可写页标成只读，谁先写哪一页，缺页异常里才复制哪一页。文件描述符表被复制，但两边的 fd 指向同一个打开文件表项，共享文件偏移，所以管道用不到的一端父子都要各自关掉，否则读端永远等不到 EOF。

- 追问：多线程程序里能 fork 吗？ → 子进程里只剩调用 `fork` 的那一个线程，其它线程持有的锁（包括 `malloc` 内部的锁）永远不会释放。所以 `fork` 之后只调异步信号安全的函数并尽快 `exec`。

## 2 线程同步

### 核心结论

- 锁保护的是数据而不是代码：一把锁对应一组必须一起变化的状态。
- 条件变量必须配互斥锁、用 `while` 检查条件，原因是虚假唤醒和条件被别的线程抢先消费。
- 临界区可能睡眠或较长用互斥锁；多核上只有几条指令的临界区用自旋锁或原子操作；读远多于写用读写锁。
- 死锁靠 gdb 的 `thread apply all bt` 定位，靠固定加锁顺序和缩小持锁范围预防。

死锁的四个必要条件见 [10_操作系统与计算机网络](10_操作系统与计算机网络.md) 的"同步与死锁"；`std::mutex`、`std::condition_variable`、`std::atomic` 见 [01_C与C++](01_C与C++.md) 的"并发编程"。

### 原理

#### 互斥锁及其属性

`pthread_mutex_t` 建在 futex 上：没有竞争时加锁解锁只是用户态的一次原子操作，不进内核；有竞争才通过 `futex` 系统调用睡眠和唤醒。

| 属性 | 取值 | 用途 |
|---|---|---|
| 类型 | `NORMAL`（默认，同线程重复加锁会死锁）、`ERRORCHECK`（重复加锁返回错误）、`RECURSIVE`（同线程可重复加锁，解锁次数要匹配） | 递归锁容易掩盖设计问题，优先拆函数 |
| 协议 | `PTHREAD_PRIO_INHERIT`、`PTHREAD_PRIO_PROTECT` | 实时线程之间防优先级反转，见第 7 节 |
| 进程共享 | `PTHREAD_PROCESS_SHARED` | 锁放在共享内存里跨进程使用 |
| 健壮性 | `PTHREAD_MUTEX_ROBUST` | 持锁者死亡后，下一个加锁者得到 `EOWNERDEAD` 而不是永久阻塞 |

#### 条件变量的标准用法

```c
pthread_mutex_lock(&mtx);               /* 消费者 */
while (queue_empty(&q))                 /* 必须是 while，不是 if */
    pthread_cond_wait(&cond, &mtx);     /* 原子地解锁并睡眠，返回前重新加锁 */
item = queue_pop(&q);
pthread_mutex_unlock(&mtx);

pthread_mutex_lock(&mtx);               /* 生产者 */
queue_push(&q, item);                   /* 条件的修改必须在锁内 */
pthread_mutex_unlock(&mtx);
pthread_cond_signal(&cond);
```

生产者如果不加锁就改条件，通知可能落在消费者"检查完条件"和"睡下去"之间，这就是丢失唤醒。带超时的等待用 `pthread_condattr_setclock` 设成 `CLOCK_MONOTONIC`，避免系统时间被修改后超时错乱。

#### 其它同步手段

| 手段 | 等待方式 | 适用 | 注意 |
|---|---|---|---|
| 读写锁 `pthread_rwlock_t` | 睡眠 | 读多写少且读临界区较长 | glibc 默认读者优先，写者可能饿死；临界区很短时不如互斥锁 |
| 自旋锁 `pthread_spinlock_t` | 忙等 | 多核、临界区只有几条指令 | 用户态的持锁线程可能被调度走，等待者白白空转；单核上没有意义 |
| 信号量 `sem_t` | 睡眠 | 资源计数、生产者消费者、跨进程（`sem_open`） | 没有所有者，任何线程都能 `sem_post`；`sem_post` 可以在信号处理函数里调用 |
| 原子操作 | 不等待 | 计数器、标志位、序号 | C11 `stdatomic.h` 或 GCC `__atomic` 内建；只能保护单个变量 |

#### 死锁排查

先用 `top -H -p <pid>` 看线程：全部睡眠、CPU 为 0，多半是死锁；某个线程 100% 是死循环。然后 `gdb -p <pid>` 附加 → `thread apply all bt` → 找停在 `__lll_lock_wait` 的线程 → 切到对应栈帧 `p mutex.__data.__owner`，得到持锁线程的 LWP → 用 `info threads` 对上号，看它又在等谁，成环就是死锁。现场不能停就先用 `gcore` 生成 core 离线分析。开发阶段用 `-fsanitize=thread` 或 valgrind 的 helgrind 报告加锁顺序不一致。

#### 锁粒度与按资源分锁

一把全局锁最简单，但不相关的资源会互相阻塞；锁分得太细，加锁开销和死锁风险又会上升。原则是锁的范围等于必须串行化的那份资源的范围。以 Modbus RTU 为例：半双工主从协议，同一路串口上一次"请求 + 应答"不能被别的请求插进来，不同串口之间互不相干，所以资源的天然边界是端口。做法是每个串口一把互斥锁，放在定长数组里按端口取下标，一次事务从发请求到收完应答全程持锁，靠事务超时给持锁时间一个上界。

### 项目落点

开鸿的 Modbus RTU/TCP 通用适配层通过互斥锁数组实现端口级并发控制。锁的数量、下标怎么算、和框架线程池的关系，见 [3_开鸿Meta设备接入插件_旧简历版](../01_项目/3_开鸿Meta设备接入插件_旧简历版.md) 的"通信适配层开发"。新简历版：命令线程发出请求后在条件变量上等应答（超时 6 s），端口级互斥锁串行化共享链路，见 [3_开鸿物联网设备接入插件_新简历版](../01_项目/3_开鸿物联网设备接入插件_新简历版.md#4-简历要点逐条拆解)。

### 面试题

**Q：条件变量为什么要和互斥锁一起用，等待为什么写成 while？** ★

答：条件变量本身不保存状态，它等的"条件"是一份共享数据，读写这份数据必须加锁；`pthread_cond_wait` 把解锁和睡眠做成原子操作，才不会丢通知。写成 `while` 是因为被唤醒不等于条件成立：可能是标准允许的虚假唤醒，也可能数据已被另一个先拿到锁的线程取走，所以醒来后要重新检查。

- 追问：`signal` 放在解锁前还是解锁后？ → 两种都正确。放在锁内，被唤醒的线程可能马上又阻塞在锁上，多一次切换；放在锁外省这次切换。条件的修改必须在锁内，这一点不能变。
- 追问：`signal` 和 `broadcast` 怎么选？ → 等待者等的是同一个条件、任何一个都能处理，用 `signal`；状态变化对所有等待者都有意义（例如退出标志），用 `broadcast`。

**Q：你的互斥锁数组是怎么设计的，为什么不用一把全局锁？** ★

答：按资源分锁，每个端口一把，放在定长数组里按端口取。Modbus 是一问一答的协议，同一条总线上的请求和应答必须成对，所以锁保护的是总线的占用权，一次事务全程持锁。全局锁会让不同串口上的设备互相等，一台设备超时，其它总线上的设备都跟着卡住。

- 追问：为什么不用 `map` 按端口动态创建锁？ → `map` 的查找和插入本身要再加一把锁保护；数组是定长的，下标访问不需要保护，也没有动态分配。端口数量有上限，数组足够。
- 追问：持锁期间做串口读写，时间会不会太长？ → 这是有意的，被保护的就是这段 IO。超时即放锁并返回错误，由上层决定是否重试。
- 追问：一个操作要同时占两个端口怎么办？ → 固定按下标从小到大加锁，破坏循环等待条件。

## 3 进程间通信

### 核心结论

- 数据量大、刷新频率高、多个读者：共享内存，一致性自己解决。
- 请求应答、命令下发、需要知道对端是否还在：Unix 域套接字。
- 父子进程之间的单向字节流用管道；只通知"有事发生"用信号或 `eventfd`；跨主机只能用网络套接字。

### 原理

| 机制 | 一句话原理 | 速度 | 需要自己同步 | 适用场景 |
|---|---|---|---|---|
| 匿名管道 | 内核里的一块缓冲区（默认 64 KB），一端写一端读，单向字节流 | 中，两次拷贝 | 否 | 有亲缘关系的进程，shell 的管道符 |
| FIFO | 有文件系统路径名的管道 | 中 | 否 | 无亲缘关系进程间的简单单向流 |
| 消息队列 | 内核维护的消息链表，保留消息边界，可带优先级 | 中，两次拷贝 | 否 | 小消息、要边界和优先级；长度和条数有上限 |
| 共享内存 | 多个进程把同一批物理页映射进各自的地址空间 | 最快，建立后无系统调用、无内核拷贝 | 是 | 大块数据、高频刷新、一写多读 |
| 信号量 | 内核维护的计数器，减到 0 时调用者睡眠 | 不传数据 | 它本身是同步工具 | 配合共享内存做互斥或计数 |
| 信号 | 内核向进程投递异步通知，基本只带一个编号 | 不传数据 | 处理函数受限 | 通知退出、重载配置、子进程结束 |
| Unix 域套接字 | socket 接口，数据不经网络协议栈，在内核里直接拷到对端缓冲区 | 较快，两次拷贝 | 否 | 本机 C/S、双向通信；可用文件权限控制访问，可传递 fd |
| 网络套接字 | 走完整的 TCP/IP 协议栈 | 最慢 | 否 | 跨主机 |

- 管道的读写规则：写端全部关闭后读返回 0；读端全部关闭后写触发 `SIGPIPE`；不超过 `PIPE_BUF`（4096 字节）的写是原子的，多个写者不会交错。
- System V 接口（`shmget`、`msgget`、`semget`）用 key 标识，用 `ipcs` 和 `ipcrm` 管理；POSIX 接口（`shm_open`、`mq_open`、`sem_open`）用名字标识，共享内存对象就是一个 fd，直接配合 `mmap`。新代码用 POSIX 接口。

### 项目落点

AIRS 在 RK3588 上要把融合后的整帧状态提供给多个进程读，用的是共享内存加只读映射，一致性做法在第 4 节，实现见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md) 的"状态数据共享接口"。

### 面试题

**Q：进程间通信有哪些方式，怎么选？** ★

答：管道和 FIFO、消息队列、共享内存、信号量、信号、Unix 域套接字、网络套接字。选型看三件事：传的是数据流还是最新状态，一对一还是一对多，要不要感知对端存活。传最新状态且读者多，用共享内存；传命令和应答，用 Unix 域套接字；只是通知，用信号或 `eventfd`；跨机器只能用网络套接字。

- 追问：哪个最快，为什么？ → 共享内存。映射建立之后读写就是普通内存访问，不进内核、不拷贝。其它方式每条消息至少两次系统调用和两次拷贝。
- 追问：共享内存有什么代价？ → 内核不管同步，读写一致性要自己保证；没有"消息到达"的通知，读者要轮询或另配通知手段；结构体布局成了进程间的二进制接口，改字段要有版本管理。

## 4 共享内存与mmap

### 核心结论

- `mmap` 只建立虚拟地址区间到文件或匿名内存的映射，物理页在第一次访问触发缺页时才挂上。
- 共享内存的标准流程是 `shm_open` + `ftruncate` + `mmap(MAP_SHARED)`；读者用 `O_RDONLY` 打开、`PROT_READ` 映射，由页表权限保证写不进去。
- "零拷贝"指数据在进程间传递时不经过内核缓冲区：写者和读者的虚拟地址指向同一批物理页。
- 一写多读的整帧一致性用序列锁：写者改前改后各加一次序号，读者拷贝前后比较序号，相等且为偶数才采用。读者全程不写共享内存，正好配合只读映射。

### 原理

#### mmap 的参数与四种组合

原型是 `void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset)`。`addr` 一般传 `NULL` 让内核选地址；`prot` 是 `PROT_READ`、`PROT_WRITE`、`PROT_EXEC` 的组合；`offset` 必须是页大小的整数倍；失败返回 `MAP_FAILED` 而不是 `NULL`。

| | `MAP_SHARED` | `MAP_PRIVATE` |
|---|---|---|
| 文件映射 | 修改对其它进程可见并写回文件。用途：进程间共享、大文件读写、驱动把设备缓冲区映射到用户态 | 修改触发写时复制，不写回文件。用途：加载可执行文件和动态库 |
| 匿名映射 | 父子进程间共享的内存，内核用 tmpfs 实现 | 进程私有的清零内存。用途：`malloc` 的大块分配（默认 128 KB 以上）、线程栈 |

`mmap` 返回时只是登记了一段虚拟地址区间，没有分配物理页。第一次访问触发缺页异常，内核找到对应的页（文件映射从页缓存里找，没有就从磁盘读入），填好页表后返回。`MAP_SHARED` 的文件映射直接把页缓存里的页映射给进程，所以多个进程映射同一个文件，看到的是同一批物理页。`/dev/shm` 是 tmpfs，文件内容只存在于页缓存，没有磁盘 IO，POSIX 共享内存对象就放在这里。

#### 共享内存的建立流程

```
写者                                          读者
fd = shm_open("/name", O_CREAT|O_RDWR, 0644)  fd = shm_open("/name", O_RDONLY, 0)
ftruncate(fd, size)        设定对象大小        fstat(fd) 核对大小
p = mmap(NULL, size, PROT_READ|PROT_WRITE,    p = mmap(NULL, size, PROT_READ,
         MAP_SHARED, fd, 0)                            MAP_SHARED, fd, 0)
close(fd)                  映射不受影响        close(fd)
munmap(p, size); shm_unlink("/name")          munmap(p, size)
```

- 新建对象的大小是 0，不 `ftruncate` 就访问会收到 `SIGBUS`。
- 只读有两层保证：对象权限 0644 加 `O_RDONLY`，读者想以 `PROT_WRITE` 做共享映射会被拒绝（`EACCES`）；映射成 `PROT_READ` 后页表项没有写权限，写操作触发 `SIGSEGV`。

#### 一写多读的整帧一致性

写者更新一帧要写很多字节，读者如果在中途读，会拿到前半帧新、后半帧旧的数据。三种方案的取舍：

| 方案 | 做法 | 问题 |
|---|---|---|
| 进程共享的互斥锁或读写锁 | 锁放在共享内存里，读写都加锁 | 加锁要写共享内存，读者不能只读映射；读者持锁时崩溃会卡住写者 |
| 序列锁 seqlock | 写者改前改后各把序号加 1，读者比较前后序号 | 读者可能重试；只适合单写者、读多写少 |
| 双缓冲切换索引 | 写者写到非活动缓冲区，写完原子地切换索引 | 读者读到一半时该缓冲区可能又被写者绕回来覆盖，仍要配序号校验或增加缓冲区数量 |

序列锁的示意代码（字段是通用写法，项目里的实际布局见项目文档）：

```c
typedef struct {
    uint32_t magic, version, reserved;    /* 布局校验；reserved 显式填充 */
    _Atomic uint32_t seq;                 /* 偶数稳定，奇数写者正在写 */
    state_t  payload;                     /* 只放定宽类型和定长数组，不放指针 */
} shm_frame_t;

void frame_write(shm_frame_t *f, const state_t *in) {        /* 唯一的写者 */
    uint32_t s = atomic_load_explicit(&f->seq, memory_order_relaxed);
    atomic_store_explicit(&f->seq, s + 1, memory_order_relaxed);   /* 变奇数 */
    atomic_thread_fence(memory_order_release);        /* 序号先于数据对读者可见 */
    memcpy(&f->payload, in, sizeof(*in));
    atomic_store_explicit(&f->seq, s + 2, memory_order_release);   /* 变回偶数 */
}

void frame_read(const shm_frame_t *f, state_t *out) {        /* 任意多个读者 */
    uint32_t s1, s2;
    do {
        s1 = atomic_load_explicit(&f->seq, memory_order_acquire);
        memcpy(out, &f->payload, sizeof(*out));
        atomic_thread_fence(memory_order_acquire);    /* 数据读完之后再读序号 */
        s2 = atomic_load_explicit(&f->seq, memory_order_relaxed);
    } while ((s1 & 1) || s1 != s2);
}
```

两处内存栅栏对应内核 seqlock 里的 `smp_wmb` 和 `smp_rmb`。x86 是强内存序，它们不产生指令；RK3588 是 ARM64，弱内存序下 CPU 可以把数据的读写和序号的读写乱序，没有栅栏，读者可能在序号校验通过的情况下拿到撕裂的帧。读者在校验通过之前只做 `memcpy`，不解释这份数据，尤其不能把里面的值当下标或长度用。

#### 结构体布局与残留清理

- 结构体是进程间的二进制接口：只用 `uint32_t`、`float` 这类定宽类型，显式写出填充字段，用 `_Static_assert` 锁住大小；头部放 magic 和版本号，读者不匹配就拒绝使用。新增字段只往末尾追加。
- 不放指针，也不放 `std::string`、`std::vector`：同一块共享内存在各进程里的虚拟地址不同，容器内部又指向本进程的堆。需要引用就存相对偏移。
- 写者崩溃后对象还留在 `/dev/shm`。写者重启时用 `O_CREAT` 打开同名对象并重新初始化头部和序号，不要先 `shm_unlink` 再新建：那样旧读者还映射着已经没有名字的旧对象，永远看不到新数据。

### 项目落点

AIRS 在 RK3588 平台上把用户态融合后的整帧状态经 mmap 暴露为只读共享内存，供多个进程零拷贝访问。项目里共享页由一个字符设备驱动提供、读者 mmap 设备节点，本节的 `shm_open` 是用户态等价做法，只读与序号校验的原理相同。实现细节见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md) 的"状态数据共享接口"。园艺系统的视频采集用的是另一种 mmap：把 V4L2 驱动的帧缓冲区映射到用户态，见 [05_Linux驱动与系统构建](05_Linux驱动与系统构建.md) 的"V4L2与MIPI CSI"。

### 面试题

**Q：mmap 做了什么？为什么说共享内存是零拷贝？**

答：`mmap` 在进程地址空间里建立一段虚拟地址到文件或匿名内存的映射，第一次访问时通过缺页把物理页挂进页表。多个进程用 `MAP_SHARED` 映射同一个对象，各自的页表项指向同一批物理页，写者写进去，读者直接就能读到，中间没有系统调用，也没有经过内核缓冲区的拷贝。管道和 socket 传同样的数据要两次系统调用、两次拷贝。

- 追问：读者不是还要 `memcpy` 一份吗，算零拷贝吗？ → 零拷贝说的是进程间传递这一段没有内核参与的拷贝。读者为了拿到一致的快照在用户态拷一份到本地，这是一次普通的内存拷贝，不涉及系统调用，帧只有几百字节时开销在纳秒量级。

**Q：一个进程写、多个进程读，怎么保证读到的是完整的一帧？** ★

答：用序列锁。帧头放一个序号，写者写之前加 1 变成奇数，写完再加 1 变回偶数；读者先读序号，拷贝整帧，再读一次序号，两次相等且为偶数才采用，否则重读。它不阻塞写者，读者也不需要写共享内存，所以可以只读映射。前提是只有一个写者，并且写一帧的时间远短于写周期，这样读者重试的概率很低。

- 追问：为什么不直接用互斥锁？ → 加锁要修改锁的状态，读者就必须以可写方式映射，只读保护没有了；而且任何一个读者持锁时崩溃或被挂起，都会卡住写者，等于让数据源受读者的影响。
- 追问：写者写到一半崩溃了，读者会怎样？ → 序号停在奇数，读者会一直重试。所以读者的循环要有次数上限，超过就返回错误；写者重启时把序号重置为偶数并重写整帧。
- 追问：在 ARM 上只比较序号够不够？ → 不够，还要有内存栅栏。弱内存序下数据的写可能先于"序号变奇数"被读者看到，读者的数据读取也可能被排到第二次读序号之后，所以写者在第一次改序号后、读者在第二次读序号前各要一道栅栏。

**Q：为什么映射成只读，是怎么做到的？**

答：目的是隔离故障：状态数据只能由融合进程写，其它进程即使有 bug 也改不了。做法是读者用 `O_RDONLY` 打开共享内存对象、用 `PROT_READ` 映射。内核给这段映射建立的页表项没有写权限，写操作触发异常后内核发现权限不符，给进程发 `SIGSEGV`。配合对象的文件权限，读者也没有办法重新映射成可写。

- 追问：结构体加了字段，旧的读者怎么办？ → 头部有版本号和大小，读者映射后先核对，不认识的版本直接拒绝。新增字段只往末尾追加，旧读者按旧长度读，仍然兼容。
- 追问：进程崩溃后共享内存会残留吗？ → 映射随进程退出自动解除，但 `/dev/shm` 下的对象在 `shm_unlink` 之前一直存在，里面还是崩溃前的数据。写者重启时重新初始化，读者靠时间戳判断数据是否过期。

## 5 IO模型与epoll

### 核心结论

- 五种模型的区别在两个阶段：等数据就绪、把数据从内核拷到用户态。前四种在拷贝阶段都要自己调 `read`，属于同步 IO；只有异步 IO 由内核完成拷贝后再通知。
- epoll 高效的原因：fd 集合常驻内核的红黑树，不用每次传入；设备就绪时通过回调把 fd 挂到就绪链表，`epoll_wait` 只返回就绪的 fd。
- ET 模式必须配非阻塞 fd，并且一次读到 `EAGAIN` 为止。
- Reactor 就是"事件循环 + 回调分发"。libuv 是一个现成的单线程 Reactor：回调都在 loop 线程执行，跨线程只能用 `uv_async_send`。

### 原理

#### 五种 IO 模型

| 模型 | 等待就绪阶段 | 拷贝阶段 | 典型接口 |
|---|---|---|---|
| 阻塞 IO | 阻塞 | 阻塞 | 默认的 `read`、`recv` |
| 非阻塞 IO | 立即返回 `EAGAIN`，自己轮询 | 阻塞 | `O_NONBLOCK` |
| IO 多路复用 | 阻塞在 `select`、`poll`、`epoll_wait` 上，一次等多个 fd | 阻塞 | epoll |
| 信号驱动 IO | 不阻塞，就绪时内核发 `SIGIO` | 阻塞 | `O_ASYNC` |
| 异步 IO | 不阻塞 | 内核完成后通知 | io_uring、POSIX AIO |

#### select poll epoll

| | select | poll | epoll |
|---|---|---|---|
| fd 集合 | 位图，上限 `FD_SETSIZE`（1024） | `pollfd` 数组，无上限 | 内核里的红黑树，`epoll_ctl` 增删改 |
| 每次调用 | 整个集合拷进内核，返回时被改写，下次要重设 | 整个数组拷进内核 | 只取回就绪事件 |
| 内核怎么找就绪 fd | 遍历全部，O(n) | 遍历全部，O(n) | 就绪时回调入链表，O(就绪数) |

epoll 的三个系统调用：`epoll_create1` 创建实例；`epoll_ctl` 把 fd 插入红黑树，同时在该 fd 的等待队列上注册回调，设备有数据时回调把对应节点挂到就绪链表并唤醒等待者；`epoll_wait` 把就绪链表里的事件拷到用户态。连接数多而活跃连接少时优势最大；fd 很少或者全都活跃时，和 poll 差别不大。epoll 不支持普通磁盘文件，因为它们永远"就绪"。

#### LT 与 ET

水平触发 LT：只要缓冲区里还有数据，每次 `epoll_wait` 都报告，一次没读完没关系。边沿触发 ET：只在状态变化时报告一次，没读完的数据不会再通知，所以必须循环读到 `EAGAIN`，fd 必须非阻塞，否则最后一次 `read` 会把线程卡住。

```c
/* fd 已设为 O_NONBLOCK，并以 EPOLLIN | EPOLLET 注册 */
for (;;) {
    ssize_t n = read(fd, buf, sizeof(buf));
    if (n > 0) { on_data(buf, n); continue; }
    if (n == 0) { close_conn(fd); break; }                 /* 对端关闭 */
    if (errno == EINTR) continue;                          /* 被信号打断，重试 */
    if (errno == EAGAIN || errno == EWOULDBLOCK) break;    /* 读空了，等下一次事件 */
    close_conn(fd); break;                                 /* 真正的错误 */
}
```

#### Reactor 与 libuv

Reactor 模式：一个循环阻塞在多路复用调用上，事件到了按 fd 找到注册的处理函数并调用。常见形态有单线程 Reactor（Redis、libuv）、单 Reactor 加工作线程池、主从 Reactor（主线程只 `accept`，每个 IO 线程各一个循环）。

```
uv_loop_t      事件循环，一个 loop 只属于一个线程
  handle       长期存在的对象：uv_tcp_t  uv_udp_t  uv_timer_t  uv_async_t
  request      一次性的操作：  uv_write_t  uv_udp_send_t  uv_connect_t  uv_fs_t  uv_work_t
```

- 网络 IO 用非阻塞 socket 加 epoll，回调全部在 loop 线程里执行，所以回调里不能做阻塞操作，loop 内部的状态也不需要加锁。
- loop 和 handle 不是线程安全的。其它线程想让 loop 做事，唯一安全的接口是 `uv_async_send`：它唤醒 loop，让 loop 线程执行 async 回调。多次调用可能合并成一次回调，所以回调里要把待处理队列取空。
- 文件 IO、DNS 解析和 `uv_queue_work` 走线程池（默认 4 个线程），因为普通文件无法用 epoll 等待；完成后回调仍回到 loop 线程。
- `uv_close` 是异步的，handle 的内存要在关闭回调里释放。

### 项目落点

开鸿的 UDP 通信适配层基于 libuv 异步 I/O：一个 loop 线程负责收发，业务线程通过 `uv_async_send` 把发送请求交给 loop 线程，见 [3_开鸿Meta设备接入插件_旧简历版](../01_项目/3_开鸿Meta设备接入插件_旧简历版.md) 的"通信适配层开发"。AIRS 的 SocketCAN 中间件做状态异步回调也是 Reactor 的结构：CAN 套接字同样是 fd，等它可读、读出帧、解包、调用上层注册的回调，见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md) 的"通信协议设计"。

### 面试题

**Q：select、poll、epoll 的区别，epoll 为什么快？** ★

答：select 用位图，有 1024 的上限，每次调用都要把集合拷进内核并遍历；poll 换成数组去掉了上限，其它没变。epoll 把 fd 集合放在内核的红黑树里，只需注册一次；每个 fd 上挂了回调，就绪时自动进就绪链表，`epoll_wait` 只取这个链表。所以它的开销和就绪 fd 的数量成正比，和监听总数无关。

- 追问：epoll 用了 mmap 在内核和用户态之间共享内存吗？ → 没有。这是流传很广的错误说法，`epoll_wait` 是把就绪事件拷贝到用户提供的数组里。

**Q：水平触发和边沿触发的区别？ET 要注意什么？**

答：LT 是只要有数据就一直通知，ET 是只在状态变化时通知一次。ET 下必须把 fd 设为非阻塞并循环读到 `EAGAIN`，否则剩下的数据不会再有通知，这条连接就不再有事件了；`accept` 同理，要循环接受到 `EAGAIN`。ET 的好处是减少重复通知，代价是代码更容易写错，没有明确的性能需求时用 LT。

- 追问：ET 为什么一定要非阻塞？ → 循环读的最后一次必然读不到数据，阻塞 fd 会让线程停在这次 `read` 上，整个事件循环就停了。

**Q：libuv 的线程模型是怎样的？业务线程想发数据怎么办？**

答：一个 loop 对应一个线程，所有回调都在调用 `uv_run` 的线程里执行，loop 和 handle 都不是线程安全的。业务线程不能直接调 `uv_udp_send`，要把数据放进一个加锁的队列，再调 `uv_async_send` 唤醒 loop 线程，由 loop 线程在 async 回调里取出来发送。

- 追问：`uv_async_send` 调三次，回调执行三次吗？ → 不保证，多次调用可能合并成一次，回调里要循环把队列取空。
- 追问：为什么选事件循环，而不是一个线程阻塞收、一个线程发？ → 收包、发包、定时集中在一个线程里，socket 相关的状态不用加锁；多线程方案要处理发送和关闭 socket 之间的竞争。代价是回调里不能阻塞，一个回调耗时过长，其它 IO 和定时器都被推迟。

## 6 网络编程

### 核心结论

- TCP 服务端：`socket → bind → listen → accept → read/write → close`；客户端：`socket → connect → write/read → close`。三次握手由内核完成，`accept` 只是从队列里取已建好的连接。
- UDP 没有连接，`sendto` 和 `recvfrom` 一次收发一个完整数据报，保留边界，不保证到达和顺序，可靠性要在应用层自己做。
- TCP 是字节流，消息边界靠应用层协议定义，最常用"长度字段 + 负载"。
- 断线检测不能只靠 `recv` 返回 0，拔网线和对端掉电都不会有 FIN，要靠心跳或保活。

握手挥手、滑动窗口和拥塞控制的原理见 [10_操作系统与计算机网络](10_操作系统与计算机网络.md) 的"TCP"；确认重传这类应用层可靠机制的通用设计见 [04_通信协议](04_通信协议.md) 的"协议设计通用问题"。

### 原理

#### 系统调用流程

```
TCP 服务端                      TCP 客户端            UDP 接收方           UDP 发送方
socket(SOCK_STREAM)             socket()              socket(SOCK_DGRAM)   socket(SOCK_DGRAM)
setsockopt(SO_REUSEADDR)                              bind(端口)
bind(地址, 端口); listen(backlog)
accept()  ←── 三次握手 ──────── connect()
read() / write()  ←─ 数据 ─→    write() / read()      recvfrom(&对端地址) ← sendto(目的地址)
close()   ←── 四次挥手 ──────   close()
```

- `listen` 的 `backlog`：Linux 上是全连接队列（已完成握手、等待 `accept`）的长度，实际取它和 `net.core.somaxconn` 中较小的那个。队列满了，内核默认丢弃握手的最后一个 ACK，客户端表现为连接建立慢或超时。`ss -lnt` 的 Send-Q 是队列上限，Recv-Q 是当前长度。
- `recv` 返回 0 表示对端正常关闭；返回 -1 时看 `errno`，`EINTR` 重试，`EAGAIN` 是非阻塞下暂时没有数据。

#### 常用 socket 选项

| 选项 | 作用 | 什么时候用 |
|---|---|---|
| `SO_REUSEADDR` | 允许绑定处于 `TIME_WAIT` 的地址 | 服务端必设，否则重启后 `bind` 报地址已被占用 |
| `SO_BROADCAST` | 允许发送广播报文 | UDP 广播前必须设置，否则 `sendto` 返回 `EACCES` |
| `TCP_NODELAY` | 关闭 Nagle 算法 | 小包、低延迟的控制指令。Nagle 和延迟确认叠加，会带来约 40 ms 的延迟 |
| `SO_KEEPALIVE` | 空闲时内核发保活探测 | 检测对端掉电。默认空闲 7200 s 才开始探测，要配合 `TCP_KEEPIDLE`、`TCP_KEEPINTVL`、`TCP_KEEPCNT` 调小 |

#### 字节序与粘包

网络字节序是大端，ARM 和 x86 通常跑小端，多字节整数发送前用 `htons`、`htonl` 转换，收到后用 `ntohs`、`ntohl` 转回；地址用 `inet_pton`、`inet_ntop`。不要把结构体整块发出去：填充字节和字节序都依赖平台，应该逐字段序列化。

TCP 不保留消息边界，一次 `recv` 可能拿到半条、一条半或多条消息。处理办法是自己定界：定长、分隔符、或者"长度字段 + 负载"。接收端把数据追加到缓冲区，循环切帧：不足头部或不足一帧就留着等下一次 `recv`；长度字段超过上限说明协议已错位，直接断开；完整一帧交给处理函数后从缓冲区移除。

#### UDP 广播发现设备

1. 主机创建 UDP socket，设置 `SO_BROADCAST`，向子网广播地址（`IP | ~掩码`，例如 192.168.1.255）的约定端口发送发现报文。
2. 设备端的 socket 绑定 `INADDR_ANY` 和该端口，收到后从 `recvfrom` 得到主机地址，单播回复自己的标识、型号和服务端口。
3. 主机在一个时间窗口内收集应答，按设备标识去重。UDP 可能丢包，所以发现报文要连发几次。

#### 非阻塞 connect 与断线重连

非阻塞 `connect` 的四步：fd 设 `O_NONBLOCK` → `connect` 返回 -1 且 `errno` 为 `EINPROGRESS` → 用 `poll` 或 `epoll` 等可写，带超时 → 可写后用 `getsockopt(SO_ERROR)` 取结果，0 才是连上了。只看可写不够，连接失败时 fd 同样变为可写。

断线检测：`recv` 返回 0 或 `ECONNRESET` 能发现对端正常关闭和进程崩溃；对端掉电、网线断开不会有任何报文，要靠应用层心跳（定期发请求，连续几次无应答判定断线）或 TCP 保活。心跳还能发现对端进程挂死但连接还在的情况，所以优先用心跳。

重连的要点：关掉旧 fd 重新 `socket`，连接失败过的 socket 不复用；重连放在后台线程或定时器里，不阻塞业务；失败后等待时间按指数退避，`delay = min(base × 2^n, max)` 再加一点随机抖动，成功后清零；重连成功后恢复会话状态，例如重新订阅。

### 项目落点

开鸿的 UDP 通信适配层实现了命令发送、超时重传与局域网广播发现：命令带消息 ID，对端回 ACK，超时未确认就重传，接收方按 ID 去重。智慧农业插件用后台线程监控连接并在断线后自动重连。报文格式、超时时间、重传次数和监控周期见 [3_开鸿Meta设备接入插件_旧简历版](../01_项目/3_开鸿Meta设备接入插件_旧简历版.md) 的"通信适配层开发"和"设备接入插件开发"。项目里重传和重连用的是固定间隔，指数退避是该文档"不足与改进"里写的改进方向。新简历版：重传和重连都按协议分别设计：UDP 序号确认重传与去重，MQTT 1~30 s 退避重连并恢复订阅，连续超时判离线，见 [3_开鸿物联网设备接入插件_新简历版](../01_项目/3_开鸿物联网设备接入插件_新简历版.md#4-简历要点逐条拆解)。

### 面试题

**Q：什么是粘包，怎么解决？UDP 有没有这个问题？** ★

答：TCP 是字节流，发送方的两次 `send` 在接收方可能一次读出来，也可能一条消息分几次才读全，协议栈不保留消息边界，"粘包"其实是应用层没有定界。解决办法是在应用层协议里定边界，最常用的是固定头部里带长度字段，接收端按长度从缓冲区里切帧，不够一帧就留着等下次。UDP 一次 `recvfrom` 就是一个完整数据报，没有这个问题。

- 追问：长度字段被对方填了一个很大的值怎么办？ → 设上限，超过就判定协议错位并断开连接，否则缓冲区会被撑爆。
- 追问：你在 UDP 上补了什么？ → 只补了确认和重传：消息 ID、ACK、超时重传、接收方去重，没有做连接管理和拥塞控制。命令是短报文、频率低，这样够用，同一个 socket 还能做广播发现。

## 7 实时调度

### 核心结论

- 线程的调度策略分两类：普通策略 `SCHED_OTHER`（CFS，按权重公平分时）和实时策略 `SCHED_FIFO`、`SCHED_RR`（静态优先级 1–99，数值大的优先）。实时线程只要就绪，就抢占所有普通线程。
- 让周期任务抖动变小的常规手段有四样：实时策略加优先级、绑核、`mlockall` 锁内存、用绝对时间睡眠。
- 标准内核是软实时，最坏延迟在毫秒量级；PREEMPT_RT 让内核基本全程可抢占，最坏延迟可以压到百微秒量级。硬实时的控制环仍然放在 MCU 上。

CFS 的虚拟运行时间等算法细节见 [10_操作系统与计算机网络](10_操作系统与计算机网络.md) 的"进程线程与调度"；RTOS 的调度见 [03_RTOS](03_RTOS.md) 的"任务与调度"。

### 原理

#### 调度策略与设置方法

| 策略 | 规则 |
|---|---|
| `SCHED_OTHER` | 默认策略。按 nice 值（-20 到 19）换算权重，选虚拟运行时间最小的运行；没有固定优先级，保证的是公平 |
| `SCHED_FIFO` | 高优先级抢占低优先级；同优先级先到先运行，不主动让出就一直运行，没有时间片 |
| `SCHED_RR` | 同 FIFO，但同优先级之间按时间片轮转（默认 100 ms） |

- 代码里对进程用 `sched_setscheduler(0, SCHED_FIFO, &param)`，对线程用 `pthread_setschedparam`。通过线程属性设置时必须同时调用 `pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED)`，否则新线程继承创建者的策略，设置不生效。
- 命令行：`chrt -f 80 ./app` 以 FIFO 优先级 80 启动，`chrt -p <pid>` 查看。需要 root 或 `CAP_SYS_NICE` 权限。

#### 减小延迟的手段

| 手段 | 接口 | 解决什么 |
|---|---|---|
| CPU 亲和性 | `sched_setaffinity`、`pthread_setaffinity_np`、`taskset -c` | 避免线程在核间迁移带来的缓存失效；大小核的 SoC（RK3588 是 4 个 A76 加 4 个 A55）上避免在大小核之间漂移 |
| 隔离 CPU | 内核启动参数 `isolcpus=`，并把中断亲和性调到其它核 | 让这个核上只跑实时线程 |
| 锁内存 | `mlockall(MCL_CURRENT \| MCL_FUTURE)` | 页不会被换出或回收，运行时不再缺页；启动时还要把栈和堆预先触碰一遍 |
| 绝对时间睡眠 | `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)` | 周期不随执行时间漂移 |
| 优先级继承 | 互斥锁属性 `PTHREAD_PRIO_INHERIT` | 防止优先级反转，原理见 [03_RTOS](03_RTOS.md) 的"优先级反转与死锁" |

周期任务的标准写法：

```c
struct timespec next;
clock_gettime(CLOCK_MONOTONIC, &next);
for (;;) {
    next.tv_nsec += PERIOD_NS;                  /* 在上一次的理论时刻上累加 */
    while (next.tv_nsec >= 1000000000L) { next.tv_nsec -= 1000000000L; next.tv_sec++; }
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    control_step();
}
```

#### 延迟的来源与 PREEMPT_RT

PREEMPT_RT 是一组内核补丁（6.12 起主体已合入主线），做了三件事：把内核里绝大多数自旋锁换成可睡眠、带优先级继承的锁；把中断处理线程化，使其成为可调度、可设优先级的内核线程；缩小关抢占的区间。结果是高优先级实时线程几乎可以在任何时刻抢占内核，最坏延迟有了上界。它提升的是确定性，不是平均性能，吞吐量反而会下降一些。

测量用 cyclictest：`cyclictest -m -p 90 -t 4 -i 1000 -D 10m`，含义是锁内存、优先级 90、4 个线程、周期 1000 µs、跑 10 分钟。它记录每次"期望唤醒时刻"和"实际唤醒时刻"的差，输出最小、平均、最大值。只看最大值，而且要在加负载（`stress-ng`、`hackbench`）的情况下测，空载的数字没有参考价值。

### 项目落点

简历在这一项上写的是"了解"。AIRS 的架构就是这个分工：舵机和灯光的实时控制放在 STM32F103 上由 FreeRTOS 保证，RK3588 上的 Linux 做状态融合、协议转换和上层通信，对它的要求是软实时。见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md) 的"系统全貌"。

### 面试题

**Q：Linux 有哪些调度策略？怎么把一个线程设成实时的？**

答：普通策略是 `SCHED_OTHER`，由 CFS 按 nice 权重分时；实时策略是 `SCHED_FIFO` 和 `SCHED_RR`，优先级 1 到 99，实时线程永远优先于普通线程。FIFO 一直运行到自己阻塞或被更高优先级抢占，RR 在同优先级之间加了时间片轮转。设置用 `sched_setscheduler` 或 `pthread_setschedparam`，命令行用 `chrt`，需要 root 权限。

- 追问：实时线程里写了死循环会怎样？ → 它所在的核上普通线程几乎得不到运行。内核默认给普通任务保留每秒 5% 的时间，所以还能登录进去把它结束掉。
- 追问：nice 值和实时优先级是什么关系？ → 两套体系。nice 只在普通策略内部调整权重，nice 再低的普通线程也抢不过优先级为 1 的实时线程。

**Q：Linux 为什么不是硬实时系统？怎么改善？** ★

答：标准内核里有很多不可抢占的区间：关中断、持有自旋锁、处理软中断时，高优先级线程即使就绪也要等；再加上缺页和 CPU 空闲状态切换，最坏延迟没有保证。改善分两层：应用层用实时策略、绑核、`mlockall`、绝对时间睡眠，循环里不做动态分配和阻塞 IO；内核层换 PREEMPT_RT，把自旋锁变成可抢占的锁、把中断线程化。做完之后用 cyclictest 在加负载的情况下测最大延迟来验证。

- 追问：打了 PREEMPT_RT 是不是就能替代 MCU？ → 百微秒量级的抖动对 1 kHz 以下的控制环够用，更快的电流环或者有功能安全要求的部分仍然放在 MCU 上。而且 MCU 在 Linux 侧崩溃或重启时还能独立完成安全停车。
- 追问：`mlockall` 解决什么问题？ → Linux 是按需分页的，第一次访问某页或者页被回收后再访问都会缺页，要从磁盘调页时可达毫秒级。锁住之后所有页常驻内存。

## 8 systemd与开机自启

### 核心结论

- 一个服务对应一个 unit 文件，分三段：`[Unit]` 写描述和依赖，`[Service]` 写怎么启动和怎么重启，`[Install]` 写挂到哪个 target 上实现开机自启。
- `After` 只管顺序，`Requires` 和 `Wants` 只管依赖，两者要一起写。
- `enable` 是建立开机自启的符号链接，`start` 是现在启动，互不包含。
- 相比 rc.local 和 init 脚本，systemd 多出来的是依赖声明、并行启动、进程监管与自动重启、统一日志。

### 原理

#### unit 文件

自己写的 unit 放在 `/etc/systemd/system/`，软件包自带的在 `/usr/lib/systemd/system/`，前者优先。一个最短的例子（名称是示意）：

```ini
[Unit]
Description=Robot state service
Requires=can0.service
After=can0.service network.target

[Service]
Type=simple
ExecStartPre=/usr/bin/test -d /sys/class/net/can0
ExecStart=/usr/local/bin/robot_stated
Restart=on-failure
RestartSec=2

[Install]
WantedBy=multi-user.target
```

| 字段 | 含义 |
|---|---|
| `After`、`Before` | 启动顺序。只写 `After` 不会把对方拉起来 |
| `Requires`、`Wants` | 强依赖：启动本服务时一并启动对方，对方启动失败或被停止，本服务也不运行。弱依赖：尝试启动对方，失败不影响本服务 |
| `Type` | `simple`：`ExecStart` 的进程就是主进程，程序留在前台；`forking`：传统的自己转后台的守护进程；`oneshot`：执行完就退出的初始化命令，常配 `RemainAfterExit=yes`；`notify`：程序就绪后调用 `sd_notify` 告知 |
| `ExecStartPre`、`ExecStart` | 启动前的检查或准备、主命令。命令要写绝对路径 |
| `Restart`、`RestartSec` | `no`、`on-failure`（非零退出或被信号终止时重启）、`always`；两次重启之间的间隔 |
| `WantedBy` | `enable` 时在哪个 target 的 `.wants` 目录下建链接。无图形界面的设备用 `multi-user.target` |

#### 依赖顺序与自动重启

systemd 默认并行启动所有没有顺序约束的服务。"先拉起 can0 再启动中间件"要写两个 unit：`can0.service` 是 `Type=oneshot` 加 `RemainAfterExit=yes`，`ExecStart` 里用 `ip link set can0 up type can bitrate <速率>` 配置并拉起接口；中间件的 unit 同时写 `Requires=can0.service` 和 `After=can0.service`。只写 `Requires`，两者会同时启动，中间件打开 CAN 套接字时接口可能还没起来；只写 `After`，单独启动中间件时 can0 不会被带起来。

崩溃自动重启用 `Restart=on-failure` 加 `RestartSec`。systemd 默认限制 10 s 内最多启动 5 次（`StartLimitIntervalSec`、`StartLimitBurst`），超过就放弃并标记为 failed，防止坏掉的程序无限重启。进程还在但已经卡死的情况，用 `Type=notify` 加 `WatchdogSec`，程序定期调用 `sd_notify("WATCHDOG=1")`，超时没喂就被结束并重启。

Buildroot 裁剪出的最小系统常用 BusyBox init，自启动脚本放在 `/etc/init.d/` 下按 `S` 加两位编号命名，见 [05_Linux驱动与系统构建](05_Linux驱动与系统构建.md) 的"启动流程与Buildroot"。

### 项目落点

AIRS 在 RK3588 上通过 systemd 服务实现开机初始化，见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md) 的"状态数据共享接口"。

### 面试题

**Q：怎么让一个程序开机自启？为什么用 systemd 不用 rc.local？** ★

答：写一个 `.service` 文件放到 `/etc/systemd/system/`，`[Service]` 里用 `ExecStart` 指定程序，`[Install]` 里写 `WantedBy=multi-user.target`，然后 `systemctl daemon-reload`、`systemctl enable --now`。不用 rc.local 是因为它只是开机时顺序执行的一个脚本：没法声明"等 CAN 接口起来再启动"这种依赖，程序崩溃了没人重启，日志也要自己管。这些 systemd 用几行配置就能做到。

- 追问：`enable` 和 `start` 的区别？ → `enable` 只是在 target 的 `.wants` 目录下建符号链接，下次开机才生效；`start` 是现在启动，重启后不保留。
- 追问：服务起不来怎么查？ → `systemctl status` 看退出码和最后几行日志，`journalctl -u 服务名 -b` 看完整日志。常见原因是 `ExecStart` 没写绝对路径、依赖的设备还没就绪、工作目录或环境变量和手动运行时不一样。

## 9 调试与性能分析

### 核心结论

- 崩溃类问题：开 core dump，用 gdb 加载 core 看调用栈；板子上跑不了完整的 gdb，就用 gdbserver 加主机上的交叉 gdb。
- 内存类问题：能重新编译就用 AddressSanitizer，不能就用 valgrind。
- 卡住或行为异常：`strace` 看它停在哪个系统调用上。CPU 高：`top -H` 找到线程，`perf top` 找到函数。

MCU 侧的调试手段（J-Link、HardFault 分析）见 [02_ARM与MCU外设](02_ARM与MCU外设.md) 的"调试手段"。

### 原理

#### gdb 与 core dump

编译时加 `-g`，调试阶段用 `-O0` 或 `-Og`，否则变量被优化掉、单步的行号来回跳。

| 用途 | 命令 |
|---|---|
| 启动与附加 | `gdb ./app`、`run 参数`、`start`、`gdb -p <pid>`、`gdb ./app core` |
| 断点 | `b file.c:120`、`b func`、`b func if n == 10`、`info b`、`delete` |
| 执行 | `n` 单步不进函数、`s` 进函数、`finish` 跑完当前函数、`c` 继续 |
| 查看 | `p var`、`p *ptr@8`、`x/16xb addr`、`info locals`、`bt`、`frame 2` |
| 观察点 | `watch var`：变量被写时停下，查"谁改了这个变量"最有效 |
| 多线程 | `info threads`、`thread 3`、`thread apply all bt`、`set scheduler-locking on`（单步时只让当前线程运行）、`b file.c:100 thread 3` |

core dump 是进程异常终止时内核把它的内存和寄存器写成的文件。打开：`ulimit -c unlimited`，systemd 服务里写 `LimitCORE=infinity`；路径和文件名由 `/proc/sys/kernel/core_pattern` 决定。分析：`gdb ./app core`，先 `bt` 看崩在哪，再 `frame N` 切到自己的代码看变量。可执行文件必须和产生 core 的是同一次构建并且带符号，板子上部署的通常是 strip 过的版本，所以带符号的原始文件要留档。

交叉调试两种用法。离线：把 core 拷回主机，`aarch64-linux-gnu-gdb ./app core`，用 `set sysroot` 指向目标板的根文件系统，才能解析动态库里的栈帧。在线：板子上 `gdbserver :1234 ./app` 或 `gdbserver --attach :1234 <pid>`，主机上用交叉 gdb 打开带符号的程序后 `target remote <板子 IP>:1234`，之后和本地调试一样。

#### 跟踪与内存检查工具

| 工具 | 看什么 | 用法和特点 |
|---|---|---|
| `strace` | 系统调用 | `strace -f -tt -p <pid>`，`-e trace=network` 过滤，`-c` 统计。查程序卡在哪个调用、哪个文件打不开、返回了什么错误码 |
| valgrind | 内存泄漏、越界读写、使用未初始化的值 | 不需要重新编译，`valgrind --leak-check=full ./app`。程序慢 10 到 50 倍，对栈和全局数组的越界检测能力弱 |
| AddressSanitizer | 堆、栈、全局区的越界，释放后使用，重复释放，泄漏 | 编译和链接都加 `-fsanitize=address -g`，慢约 2 倍，出错时直接打印访问位置和分配位置的调用栈 |

CPU 分析：`top` 里按 `1` 看每个核，按 `H` 看线程，`us` 高是用户态计算，`sy` 高是系统调用太多，`wa` 高是在等 IO。`perf top -p <pid>` 实时看热点函数，`perf record -g` 采样后用 `perf report` 看调用关系。一个线程占满 CPU 的排查顺序：`top -H` 记下线程号 → `perf top` 看它在哪个函数里，或者 gdb 附加后切到对应的 LWP 看 `bt`。

#### Makefile 与 CMake

Makefile 的基本单位是规则：目标、依赖、命令，`make` 比较修改时间，依赖更新了才重新执行命令。常用自动变量 `$@`（目标）、`$^`（全部依赖）、`$<`（第一个依赖），编译选项加 `-MMD` 生成头文件依赖，`CC := $(CROSS_COMPILE)gcc` 方便切换交叉编译器。

CMake 是生成器，由 `CMakeLists.txt` 生成 Makefile 或 Ninja 文件。最小的工程三行：`cmake_minimum_required`、`project`、`add_executable`，再用 `target_include_directories` 和 `target_link_libraries` 按目标声明头文件路径和依赖库。交叉编译不改 `CMakeLists.txt`，另写一个工具链文件，用 `cmake -B build -DCMAKE_TOOLCHAIN_FILE=aarch64.cmake` 传入：

```cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER   aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(CMAKE_SYSROOT /opt/rk3588/sysroot)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)    # 工具用主机上的
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)     # 库和头文件只在 sysroot 里找
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
```

#### 常用 Shell 命令

日常用到的：`grep -rn` 递归查找，`find -name ... -exec` 批量处理，`awk '{print $2}'` 取列，`sed -i 's/a/b/g'` 原地替换，`ps -eLf` 看线程，`ss -tunlp` 看监听端口，`dmesg -w` 看内核日志，`lsof -p` 看打开的文件，`ip -details link show can0` 看接口状态。

### 项目落点

RK3588 和 RK3568 上的程序都是在主机上交叉编译后推到板子上运行。开鸿侧的构建系统是 GN 加 Ninja，调试工具是 hdc 和 hilog，见 [3_开鸿Meta设备接入插件_旧简历版](../01_项目/3_开鸿Meta设备接入插件_旧简历版.md) 的"系统全貌"。

### 面试题

**Q：程序段错误了，你怎么定位？** ★

答：先拿到现场。开了 core dump 就用 gdb 加载 core，`bt` 看崩溃时的调用栈，切到自己代码的栈帧看变量。没有 core 就看 `dmesg` 里的 segfault 记录，用 `addr2line` 把指令地址换成源码行。栈已经被写坏、`bt` 是乱的，或者崩溃点和出错点不在一处（比如堆被写坏，后面 `malloc` 才崩），就用 AddressSanitizer 重新编译复现，它会在第一次越界时直接报出位置。

- 追问：板子上的程序是 strip 过的，core 怎么分析？ → 用同一次构建里没有 strip 的版本配这个 core，在主机上用交叉 gdb 打开，并用 `set sysroot` 指向目标板的库。
- 追问：崩溃是偶发的，复现不了怎么办？ → 让 core dump 常开并保留带符号的文件；怀疑是数据竞争就用 ThreadSanitizer 跑压力测试；在关键路径上加带时间戳和线程号的日志，缩小范围。

## 高频题速查

| 问题 | 一行答案 |
|---|---|
| 进程和线程的区别 | 进程有独立地址空间，线程共享；内核里都是 `task_struct`，线程是带共享标志的 `clone` |
| 条件变量为什么用 while | 虚假唤醒；条件可能已被别的线程消费 |
| 互斥锁数组 | 每个端口一把锁，一次事务全程持锁；定长数组下标访问，不需要再保护 |
| IPC 怎么选 | 高频大块最新状态用共享内存；请求应答用 Unix 域套接字；通知用信号或 `eventfd`；跨机用网络 |
| 为什么是零拷贝 | 多个进程映射同一批物理页，建立后读侧没有系统调用和内核拷贝；读者本地拷贝一份快照是普通内存拷贝 |
| 只读映射 | 读者 `O_RDONLY` 加 `PROT_READ`，页表项无写权限，写即 `SIGSEGV` |
| 整帧一致性 | 序列锁：写前写后序号各加 1，读者前后序号相等且为偶数才采用；ARM 上要加内存栅栏 |
| LT 与 ET | LT 有数据就一直通知；ET 只在变化时通知，必须非阻塞并读到 `EAGAIN` |
| libuv 线程模型 | 回调都在 loop 线程；跨线程只能 `uv_async_send`，回调里把队列取空；文件 IO 走线程池 |
| 断线检测与重连 | 掉电和断网没有 FIN，靠心跳；后台线程重连，间隔可用指数退避加抖动 |
| 粘包 | TCP 是字节流没有边界；用长度字段定界，接收端缓冲区循环切帧，长度设上限 |
| 实时调度策略 | `SCHED_FIFO`、`SCHED_RR`，优先级 1–99，高于一切普通线程；`chrt` 或 `sched_setscheduler` 设置 |
| PREEMPT_RT | 自旋锁变为可睡眠的锁、中断线程化，内核基本全程可抢占；用 cyclictest 测最大延迟 |
| systemd 开机自启 | 写 `.service`，`WantedBy=multi-user.target`，`systemctl enable --now` |
| 段错误怎么查 | core dump 加 gdb 的 `bt`；没有 core 看 `dmesg` 加 `addr2line`；栈坏了上 ASan |
