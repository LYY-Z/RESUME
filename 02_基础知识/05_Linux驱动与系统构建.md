# Linux驱动与系统构建

> 对应简历：技能栏"嵌入式 Linux 开发：掌握字符设备驱动与设备树配置；掌握 SocketCAN 与 V4L2 框架；熟悉 Buildroot 系统构建与内核裁剪"。
> 用到的项目：AIRS 球形机器人（RK3588 上基于 SocketCAN 的通信中间件、mmap 只读共享内存）；OpenHarmony 智能园艺系统（Buildroot 最小化系统与内核裁剪、改设备树移植 MIPI CSI 摄像头、V4L2 与 mmap 视频采集中间件）；开鸿设备接入插件（运行在 RK3568 的 OpenHarmony 标准系统上，工作在用户态，只在相关处点到）。

## 目录

- [知识地图](#知识地图)
- [1 内核模块与驱动模型](#1-内核模块与驱动模型)
- [2 字符设备驱动](#2-字符设备驱动)
- [3 设备树](#3-设备树)
- [4 platform总线](#4-platform总线)
- [5 中断与并发控制](#5-中断与并发控制)
- [6 用户态与内核态数据交互](#6-用户态与内核态数据交互)
- [7 SocketCAN](#7-socketcan)
- [8 V4L2与MIPI CSI](#8-v4l2与mipi-csi)
- [9 启动流程与Buildroot](#9-启动流程与buildroot)
- [10 内核内存与DMA](#10-内核内存与dma)
- [11 常用外设子系统](#11-常用外设子系统)
- [12 根文件系统与升级](#12-根文件系统与升级)
- [13 OpenHarmony构建与HDF](#13-openharmony构建与hdf)
- [14 内核调试手段](#14-内核调试手段)
- [高频题速查](#高频题速查)

## 知识地图

| 知识块 | 要能讲清的内容 | 项目挂钩 | 考频 |
|---|---|---|---|
| 1 内核模块与驱动模型 | 模块加载、参数与符号导出、内核态限制（无浮点、不能随意睡眠）、总线-设备-驱动、节点自动创建 | AIRS 的状态共享内核模块；智能园艺的内核裁剪与模块化 | 高 |
| 2 字符设备驱动 | 注册流程、open 调用路径、各回调、copy_to_user、阻塞读与 poll、misc 设备、节点权限 | 技能栏"掌握字符设备驱动"；AIRS 的 misc 设备；`/dev/videoX` 就是字符设备 | 必考 |
| 3 设备树 | 语法与常用属性、覆盖规则、of 接口、节点怎么变成设备、延迟探测、probe 不进的排查 | 智能园艺改设备树移植摄像头 | 必考 |
| 4 platform总线 | 匹配顺序、probe 做什么、devm、sysfs 属性、绑定与解绑、I2C 驱动同构 | 摄像头 sensor 驱动是 I2C 设备驱动 | 高 |
| 5 中断与并发控制 | 上下半部、线程化中断、各种锁能在哪用、顺序锁与 RCU、完成量、死锁排查 | AIRS 内核写入路径的互斥锁、关抢占区间和序号协议 | 必考 |
| 6 用户态与内核态数据交互 | ioctl 命令号与结构体设计、四种 mmap 实现、只读映射、序号法一致性 | AIRS 的 mmap 只读共享内存；V4L2 缓冲区映射 | 必考 |
| 7 SocketCAN | 架构、编程流程、过滤器、Bus-Off、发送路径与 ENOBUFS、时间戳、测试工具 | AIRS 的 CAN 通信中间件 | 必考 |
| 8 V4L2与MIPI CSI | 采集流程、videobuf2、CSI-2 包结构与 D-PHY、sensor 驱动结构、ISP 与 3A、DMA-BUF、不出图排查 | 智能园艺的摄像头移植与视频采集中间件 | 必考 |
| 9 启动流程与Buildroot | 启动各阶段、镜像格式、initramfs、交叉编译与 sysroot、Buildroot 机制、Kconfig 与裁剪、启动时间 | 智能园艺的最小化系统 | 高 |
| 10 内核内存与DMA | kmalloc 与 vmalloc、GFP 标志、ioremap、DMA 映射与缓存一致性、CMA | V4L2 帧缓冲与 dma-buf；AIRS 共享页的分配 | 高 |
| 11 常用外设子系统 | GPIO、pinctrl、时钟、复位、电源、I2C 与 regmap、SPI、input、串口 | sensor 上电用到的电源、时钟、复位引脚和 pinctrl | 高 |
| 12 根文件系统与升级 | 根文件系统组成、文件系统选型、只读根加数据分区、原子写文件、A/B 升级、硬件看门狗 | 智能园艺的掉电安全与进程守护 | 中 |
| 13 OpenHarmony构建与HDF | 三种系统类型、GN 与 hb、HDF 与 Linux 驱动模型的对应 | 开鸿插件所在的 RK3568 标准系统；Hi3861 轻量系统 | 中 |
| 14 内核调试手段 | dmesg、动态调试、proc 与 sys、debugfs、ftrace、Oops 读法、常见内核报错 | AIRS 内核模块调试；智能园艺摄像头逐层排查 | 高 |

一条主线把前九块串起来：应用调 `open/ioctl/mmap/socket` → 系统调用进内核 → VFS 或 socket 层 → 子系统（V4L2、CAN）→ 具体驱动 → 硬件；驱动由设备树节点触发 probe，整套东西由 Buildroot 构建并经 U-Boot 引导起来。后五块是横向的支撑：驱动里的内存和 DMA（10）、probe 时用到的各个外设子系统（11）、系统做成产品要解决的掉电和升级（12）、同一套东西在 OpenHarmony 上的对应（13）、出问题时的调试手段（14）。文中接口以 5.10 内核为参考，新内核有差异的地方单独注明。

面试前时间紧时的读法：每节先看"核心结论"和带 ★ 的题，再扫文末速查表；被追问到细节时再回到"原理"。

## 1 内核模块与驱动模型

### 核心结论

- 模块（.ko）是运行时链接进内核的可重定位 ELF 文件：`module_init` 指定入口，`module_exit` 指定出口，init 中途失败必须按相反顺序回滚已申请的资源。
- 内核态没有 libc，栈只有 16 KB（arm64），原子上下文不能睡眠，访问非法地址触发的是 Oops，后果不止杀掉一个进程。
- 驱动模型是 bus、device、driver 三元组：设备和驱动各自注册到总线，总线的 `match()` 配对成功后调用驱动的 `probe()`，谁先注册都可以。

### 原理

- **模块加载**：`insmod` 走 `finit_module` 系统调用进入 `load_module()`，依次校验 ELF 和 vermagic（内核版本、SMP、抢占等配置串）、拷贝各段、在内核符号表里解析未定义符号、重定位、调 init 函数。`insmod` 只装指定的一个文件；`modprobe` 先查 `/lib/modules/$(uname -r)/modules.dep`（`depmod` 生成）把依赖按序装好。
- **符号与许可证**：模块之间不能直接互相调用，提供方必须 `EXPORT_SYMBOL()`；`EXPORT_SYMBOL_GPL()` 导出的符号只有声明了 `MODULE_LICENSE("GPL")` 的模块能用，不写许可证还会让内核带上 tainted 标记。驱动编进内核（`obj-y`）时，`module_init` 展开为 6 级的 `device_initcall`，启动时由 `do_initcalls()` 统一调用。
- **三类设备**：字符设备按字节流访问，走 `file_operations`，绝大多数外设属于这类；块设备按块随机访问，经过 bio 和 IO 调度层，上面挂文件系统；网络设备没有 `/dev` 节点，以 `net_device` 注册，应用通过 socket 收发。摄像头是字符设备（主设备号 81），CAN 是网络设备。
- **总线匹配**：任何一方注册时，总线都会遍历另一方的链表做 `match()`，成功就调 `probe()`。结果在 sysfs 可见：`/sys/bus/<总线>/devices/` 和 `drivers/`，绑定成功后设备目录下有一个 `driver` 软链接。
- **节点创建**：`device_create()` 在 `/sys/class/` 下生成带设备号的条目，并经 netlink 发出 uevent。内核的 devtmpfs 直接创建 `/dev` 节点；用户态的 udev（或 BusyBox 的 mdev）收到 uevent 后按规则改权限、建软链接、按 MODALIAS 自动 modprobe。
- **printk**：8 个级别，0（EMERG）到 7（DEBUG）。级别数值小于 console_loglevel（`/proc/sys/kernel/printk` 第一个数）才上控制台，但都会进环形缓冲区，`dmesg` 能看到。驱动里优先用 `dev_info/dev_err`，自动带设备名。

| 对比项 | 用户态 | 内核态 |
|---|---|---|
| 可用的库 | libc、STL | 只有内核自带的 `printk`、`kmalloc`、`memcpy` 等 |
| 栈 | 默认 8 MB，可增长 | 固定大小，arm64 为 16 KB，不能放大数组、不能深递归 |
| 出错后果 | SIGSEGV，只杀当前进程 | Oops，严重时 panic 整机 |
| 睡眠 | 随时可以 | 进程上下文可以；中断上下文和持自旋锁期间不可以 |
| 内存分配 | `malloc` | `kmalloc(GFP_KERNEL)` 可睡眠，`GFP_ATOMIC` 不睡眠；大块用 `vmalloc` |

- **模块参数**：`module_param(名字, 类型, 权限)` 把一个全局变量声明成参数。模块形式在 `insmod demo.ko period_ms=20` 时赋值；编进内核的驱动在 bootargs 里写 `模块名.参数名=值`。权限非 0 时参数出现在 `/sys/module/<模块名>/parameters/` 下，0444 只读，0644 可在运行时 `echo` 修改；修改只是改了变量的值，驱动要感知变化得用 `module_param_cb` 注册回调。权限里不允许带其他用户可写位，写成 0666 编译就报错。
- **init 段与 exit 段**：`__init` 标记的函数和 `__initdata` 数据放在单独的段里，内建驱动全部初始化完之后这段内存整体释放，启动日志里的 "Freeing unused kernel memory" 就是它，所以初始化之后还会被调用的函数不能带 `__init`。`__exit` 的函数在驱动编进内核时直接被丢弃，因为内建驱动不会卸载。
- **模块引用计数**：`file_operations.owner = THIS_MODULE` 让 VFS 在 open 时对模块 `try_module_get()`，文件关闭才 `module_put()`。计数不为零时 `rmmod` 报模块正在使用，`lsmod` 第三列就是这个计数。漏写 `owner` 的后果是模块可以在文件还开着时被卸载，之后的 read 跳进已释放的代码段。
- **树外模块怎么编**：Makefile 里写 `obj-m := demo.o`，命令是 `make -C <内核构建目录> M=$(PWD) ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules`，借用内核自己的 Kbuild。内核构建目录必须是板子上那份内核的源码加同一份 `.config` 编过的结果，否则 vermagic 对不上。开了 `CONFIG_MODVERSIONS` 时每个导出符号还带一个按函数原型算出的 CRC，原型变了的符号会被拒绝链接。`modinfo demo.ko` 能看到 vermagic、参数、依赖和许可证。
- **为什么不能用浮点**：进入内核时只保存通用寄存器，浮点和 SIMD 寄存器里放的还是用户进程的值，内核代码一旦用了就破坏了用户态的浮点现场。arm64 内核用 `-mgeneral-regs-only` 编译，代码里写了浮点运算在编译阶段就报错。确实需要 NEON 的场合（加密、校验加速）用 `kernel_neon_begin()` 和 `kernel_neon_end()` 包住，由它们保存和恢复现场，期间不能睡眠。驱动里的小数一律用定点：先乘后除，64 位除法在 32 位平台上要用 `div_u64()`。
- **printk 的代价**：printk 可以在任何上下文调用，包括硬中断。代价在控制台：消息除了进环形缓冲区，还要同步写到串口控制台，115200 波特率下一行 60 字符约 5 ms，老内核里这段时间是关着中断的。所以高频路径上不打印，或者用 `dev_dbg`（默认不输出）、`printk_ratelimited`、`pr_err_once`。`/proc/sys/kernel/printk` 的四个数依次是控制台级别、默认消息级别、控制台级别下限、控制台级别默认值；bootargs 的 `quiet` 等价于把控制台级别设成 4，`loglevel=8` 或 `ignore_loglevel` 则全部上屏。
- **错误码与回滚**：内核函数出错返回负的 errno；返回指针的函数把错误码编码进指针，用 `IS_ERR()` 判断、`PTR_ERR()` 取出，不能用判空代替。init 或 probe 里每申请成功一样资源，后面的失败路径就要多回滚一级，惯用写法是倒序排列的 goto 标签。

带参数和回滚的 init（示意代码，变量沿用第 2 节的骨架）：

```c
static int period_ms = 10;
module_param(period_ms, int, 0644);          /* /sys/module/demo/parameters/period_ms */

static int __init demo_init(void)
{
    int ret = alloc_chrdev_region(&devno, 0, 1, "demo");
    if (ret)
        return ret;
    cdev_init(&demo_cdev, &demo_fops);
    ret = cdev_add(&demo_cdev, devno, 1);
    if (ret)
        goto err_region;
    demo_class = class_create(THIS_MODULE, "demo");
    if (IS_ERR(demo_class)) {                /* 返回的是错误指针，判空是错的 */
        ret = PTR_ERR(demo_class);
        goto err_cdev;
    }
    device_create(demo_class, NULL, devno, NULL, "demo");
    return 0;
err_cdev:
    cdev_del(&demo_cdev);
err_region:
    unregister_chrdev_region(devno, 1);
    return ret;
}
```

### 项目落点

智能园艺里裁剪内核时，启动路径不需要的驱动要么去掉、要么改成模块，依据就是这一节的模块机制，见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md) 和本文"9 启动流程与Buildroot"。

AIRS 的状态数据共享接口在内核侧是一个字符设备模块，开机由 systemd 服务加载。模块出错的后果和调试办法见 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 的"模块加载 崩溃后果与调试"；内建还是模块的取舍见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"内核配置 Kconfig 依赖与内建和模块的取舍"。

### 面试题

**Q：写内核代码和写应用程序有什么不同？**

答：四点。没有 libc，只能用内核提供的接口；内核栈固定且很小，arm64 是 16 KB，大缓冲必须 `kmalloc`；出错没有隔离，空指针直接 Oops；要时刻清楚自己在什么上下文，中断上下文和持自旋锁时不能调用任何可能睡眠的函数。另外内核代码天然可重入，多核、抢占、中断都会带来并发，共享数据必须加保护。

- 追问：kmalloc 和 vmalloc 的区别？ → kmalloc 物理连续，来自 slab，可用于 DMA，`GFP_ATOMIC` 下能在中断里用；vmalloc 只保证虚拟连续，逐页分配再建页表，能分很大但更慢、可能睡眠。

**Q：insmod 和 modprobe 有什么区别？**

答：insmod 只加载命令行给的那一个 .ko，不处理依赖；modprobe 按模块名到 `/lib/modules/<内核版本>/` 下找文件，并根据 modules.dep 先加载依赖。调试单个驱动用 insmod，正式部署用 modprobe。

- 追问：insmod 报 Unknown symbol 怎么办？ → `dmesg` 看缺哪个符号，先装导出它的模块；符号在内核里但没有 `EXPORT_SYMBOL` 的话模块用不了。
- 追问：报 Invalid module format 呢？ → vermagic 不匹配，模块不是用板子上这份内核的源码和配置编出来的，要用同一棵内核树重编。

**Q：内核模块里出了空指针，和用户程序段错误有什么不同？** ★

答：后果的范围不同。用户进程访问非法地址，内核给它发 SIGSEGV，只死这一个进程，其它进程不受影响。内核代码访问非法地址触发 Oops：发生在进程上下文时内核杀掉当前进程后继续运行，但这段代码持有的锁、引用计数停在中间状态，后面随时可能卡死；发生在中断上下文，或者配置了 `panic_on_oops`，整机直接 panic。所以内核模块要尽量薄，所有长度和指针先检查，能放用户态的逻辑不放进内核。

- 追问：Oops 之后系统还能继续用吗？ → 能跑但不可信。内核会带上 tainted 标记，出事的那条路径上的锁可能再也没人释放。产品上通常打开 `panic_on_oops` 让它直接重启，再靠看门狗和日志留存来恢复和定位。
- 追问：怎么从 Oops 找到出错的那一行？ → 看 pc 那一行的"函数名加偏移"，用带调试信息的 vmlinux 或 .ko 配合 `addr2line` 或 gdb 反查，读法见本文"14 内核调试手段"。
- 追问：怎么降低这种风险？ → 开发阶段打开 `CONFIG_DEBUG_ATOMIC_SLEEP`、lockdep、KASAN 这些检查让问题尽早暴露；发布版本关掉它们，保留 `panic_on_oops` 和看门狗。

**Q：内核里为什么不能用浮点运算，需要小数怎么办？**

答：因为内核进出时不保存浮点寄存器。系统调用和中断进入内核只压通用寄存器，浮点寄存器里是被打断的用户进程的数据，内核用了就把它改坏了，而保存全部浮点和 SIMD 寄存器的开销又太大，不值得每次进内核都做。arm64 上内核直接用只允许通用寄存器的选项编译，写了浮点编译不过。需要小数时用定点数，把量纲放大成整数来算。

- 追问：一定要用怎么办？ → 用 `kernel_neon_begin()` 和 `kernel_neon_end()` 把那段代码包起来，由内核保存和恢复浮点现场，期间不能睡眠；而且浮点代码要放在单独用允许浮点的选项编译的文件里。驱动里基本遇不到这种需求。
- 追问：定点怎么保证精度和不溢出？ → 先乘后除，中间结果用 64 位；除法用内核提供的 `div_u64()` 一类辅助函数，32 位平台上直接对 64 位数用除号会链接失败。

**Q：模块参数是怎么传进去的，运行时能改吗？**

答：用 `module_param()` 声明。加载时在 `insmod` 或 `modprobe` 的命令行里写 `参数名=值`，内建驱动写在 bootargs 里并加上模块名前缀。第三个参数是 sysfs 权限：给 0 就没有文件；给 0644 就能在 `/sys/module/<模块名>/parameters/` 下读写。运行时写入只改变量本身，驱动如果在初始化时就把值用掉了，后面再改不起作用，这种情况要么用带回调的 `module_param_cb`，要么改用 sysfs 属性或 ioctl。

- 追问：modprobe 的参数能持久化吗？ → 写在 `/etc/modprobe.d/` 下的配置文件里，`options 模块名 参数名=值`，每次 modprobe 自动带上。
- 追问：参数和设备树属性怎么分工？ → 板级硬件相关的量（地址、引脚、极性）写设备树；调试开关、策略类的全局量才用模块参数。

**Q：两个模块之间怎么互相调用函数，EXPORT_SYMBOL 做了什么？**

答：提供方用 `EXPORT_SYMBOL()` 把函数名和地址登记进内核的导出符号表，使用方加载时由模块加载器在这张表里解析未定义符号并重定位。没导出的函数即使不是 static，别的模块也链接不到，`insmod` 报 Unknown symbol。加载有顺序要求：先装提供方，`modprobe` 会按 `modules.dep` 自动处理，同时提供方的引用计数加一，使用方卸载前它卸不掉。

- 追问：EXPORT_SYMBOL_GPL 有什么不同？ → 只有声明了 GPL 兼容许可证的模块能用这些符号。内核里很多核心接口只以这种方式导出，所以驱动不写 `MODULE_LICENSE("GPL")` 往往加载不了。
- 追问：`cat /proc/kallsyms` 能看到什么？ → 内核和已加载模块的全部符号及地址，包括没导出的。调试时用它确认某个函数在不在、属于哪个模块；普通用户看到的地址是 0，这是防止泄露内核地址布局。

**Q：驱动编进内核和编成模块怎么选？**

答：看它是否在启动路径上。挂载根文件系统之前就要用的驱动（存储控制器、文件系统、串口控制台）必须内建，因为模块文件本身放在还没挂载的根文件系统里。启动时用不到的驱动做成模块，可以把它的初始化推迟到系统起来之后，还能在调试时只替换一个 .ko 而不用重烧内核。硬件固定、每个驱动都必需的产品，全部内建最省事，启动也最快。

- 追问：全部内建的代价是什么？ → 内核镜像变大、读取和解压变慢；改一个驱动要重烧内核；所有初始化都压在内核启动阶段。
- 追问：模块怎么做到开机自动加载？ → 有设备树节点的驱动靠 `MODULE_DEVICE_TABLE` 生成的别名：设备注册时内核发出带 MODALIAS 的 uevent，udev 调 modprobe 按别名装上对应模块。没有设备节点的纯软件模块，在启动脚本或 `/etc/modules-load.d/` 里显式加载。

## 2 字符设备驱动

### 核心结论

- 字符设备由设备号、`cdev`、`file_operations` 三样组成。应用对节点的每个系统调用，最后落到 `file_operations` 里的同名函数。
- 注册三步：`alloc_chrdev_region` 拿设备号 → `cdev_init/cdev_add` 登记驱动 → `class_create/device_create` 生成节点；卸载逆序。
- 用户传进来的指针不可信，读写用户内存只能用 `copy_to_user/copy_from_user`。

### 原理

- **设备号**：`dev_t` 是 32 位，高 12 位主设备号对应驱动，低 20 位次设备号区分同一驱动管理的多个设备。`register_chrdev_region` 静态指定，要自己保证不和 `/proc/devices` 里已有的冲突；`alloc_chrdev_region` 由内核动态分配，是推荐做法。
- **调用路径**：`open("/dev/demo")` → 路径查找得到 inode（`i_rdev` 是设备号，`i_fop` 是字符设备通用的 `def_chr_fops`）→ `chrdev_open()` 用设备号在 cdev_map 里查到驱动注册的 cdev → 把 `filp->f_op` 换成 `cdev->ops` → 调驱动的 open。之后 read、write、ioctl 都是 fd → `struct file` → `f_op` 直接分发，不再查 inode。
- **回调要点**：open 里用 `container_of(inode->i_cdev, struct my_dev, cdev)` 找到本设备的结构体存进 `filp->private_data`，后面的回调都从这里取；release 在该 file 的引用计数归零时才调用，不是每次 close 都调；read/write 返回实际字节数并更新 `*pos`，出错返回负的错误码。
- **阻塞、非阻塞与 poll**：三者共用一个等待队列。读时没有数据，带 `O_NONBLOCK` 返回 `-EAGAIN`，否则 `wait_event_interruptible(dev->rq, 条件)` 睡下；数据到达的一侧 `wake_up_interruptible(&dev->rq)`；poll 回调里 `poll_wait()` 只把队列登记给 select/epoll，不睡眠，再返回 `EPOLLIN` 之类的掩码。`wait_event` 内部先把进程挂上队列再查条件，所以"查完条件到睡下之间"来的唤醒不会丢。
- **misc 设备**：主设备号固定为 10，`misc_register()` 一个调用完成设备号、cdev、class、device 四件事。单实例的简单设备用它；需要一组次设备号或自己的 class 时才写完整流程。

最小骨架（示意代码，省略了每一步的返回值检查和失败回滚；5.10 的 `class_create` 带 `THIS_MODULE` 参数，6.4 以后去掉了）：

```c
static dev_t devno; static struct cdev demo_cdev; static struct class *demo_class;
static char kbuf[64] = "hello\n";
static ssize_t demo_read(struct file *f, char __user *buf, size_t len, loff_t *pos)
{
    if (*pos >= sizeof(kbuf)) return 0;                     /* 返回 0 表示 EOF */
    len = min_t(size_t, len, sizeof(kbuf) - *pos);
    if (copy_to_user(buf, kbuf + *pos, len)) return -EFAULT;
    *pos += len; return len;                                /* 返回实际读到的字节数 */
}
static const struct file_operations demo_fops = { .owner = THIS_MODULE, .read = demo_read };
static int __init demo_init(void)
{
    alloc_chrdev_region(&devno, 0, 1, "demo");              /* 动态申请 1 个设备号 */
    cdev_init(&demo_cdev, &demo_fops);
    cdev_add(&demo_cdev, devno, 1);                         /* 这一步之后驱动即可被调用 */
    demo_class = class_create(THIS_MODULE, "demo");
    device_create(demo_class, NULL, devno, NULL, "demo");   /* 生成 /dev/demo */
    return 0;
}
static void __exit demo_exit(void)
{
    device_destroy(demo_class, devno); class_destroy(demo_class);
    cdev_del(&demo_cdev); unregister_chrdev_region(devno, 1);
}
module_init(demo_init); module_exit(demo_exit); MODULE_LICENSE("GPL");
```

`file_operations` 常用回调一览：

| 回调 | 对应的系统调用 | 驱动里要做的事 |
|---|---|---|
| `open` / `release` | open / 最后一次 close | 找到设备结构体放进 `private_data`；做打开计数或独占检查；release 里撤销 |
| `read` / `write` | read / write | 在用户缓冲区和设备之间搬数据，返回字节数，更新 `*pos` |
| `unlocked_ioctl` | ioctl | 按命令号分发，见本文"6 用户态与内核态数据交互" |
| `compat_ioctl` | 32 位进程在 64 位内核上的 ioctl | 结构体里没有指针和 long 时直接填 `compat_ptr_ioctl` |
| `poll` | select / poll / epoll | `poll_wait()` 登记等待队列，返回当前就绪掩码 |
| `mmap` | mmap | 给内核建好的 vma 填页表 |
| `llseek` | lseek | 流式设备不支持定位，open 里调 `nonseekable_open()` |
| `fasync` | fcntl 设置 `FASYNC` | 维护异步通知链表，数据到达时 `kill_fasync()` 发 SIGIO |

- **copy 函数可能睡眠**：用户缓冲区所在的页可能还没分配或已被换出，访问时触发缺页，缺页处理要分配内存甚至读磁盘，当前进程会睡下去。所以 `copy_to_user/copy_from_user` 只能在进程上下文、没持自旋锁、没关抢占和中断时调用。函数入口有 `might_fault()` 检查，打开 `CONFIG_DEBUG_ATOMIC_SLEEP` 后在原子上下文里调用会立刻打印 "BUG: sleeping function called from invalid context" 和调用栈，不用等真的缺页那一次。标准写法是分两步：先在可睡眠阶段把数据拷到内核里的临时缓冲并校验，再拿锁更新共享数据。
- **只拷一次**：用户内存随时可能被别的线程改写。驱动如果先 `copy_from_user` 读出长度字段做检查，再第二次拷整个结构体，两次之间长度可能已经被改大，检查就白做了。原则是整块拷进内核一次，之后只用内核里的那份副本。单个整数用 `get_user()`、`put_user()`。
- **等待队列的细节**：`wait_event_interruptible()` 被信号打断时返回 `-ERESTARTSYS`，驱动要把它原样返回，由内核决定是自动重启这次系统调用还是让应用看到 EINTR。被唤醒不等于条件成立：多个读者等同一份数据，先醒的把数据取走，后醒的必须重新检查条件，所以条件判断写在循环里并且在锁内做。`wake_up()` 唤醒队列上所有非独占等待者；等待者很多而每次只有一个能成功时，用独占等待避免全体被唤醒后又全部睡回去。
- **poll 与 epoll 的配合**：`poll` 回调自己从不睡眠。它做两件事：对每个可能让状态变化的等待队列调 `poll_wait()`，然后返回当前掩码。epoll 在 `EPOLL_CTL_ADD` 时调一次 poll，借 `poll_wait()` 把自己的回调挂到驱动的等待队列上；以后驱动 `wake_up()`，这个回调把 fd 放进 epoll 的就绪链表并唤醒 `epoll_wait` 的线程，返回前再调一次 poll 确认掩码。所以驱动数据到达时忘了 `wake_up`，应用即使有数据可读也永远等不到。
- **独占打开**：只允许一个写者时，open 里对一个 `atomic_t` 做 `atomic_cmpxchg(&busy, 0, 1)`，换成功才放行，失败返回 `-EBUSY`，release 里清零。用普通变量先判断再赋值会被两个同时 open 的进程都通过。
- **节点的权限**：devtmpfs 建出的节点默认属主 root、权限 0600。misc 设备可以填 `miscdevice.mode` 指定权限；完整流程的驱动通过 class 的 `devnode` 回调指定；更灵活的是 udev 规则，例如 `KERNEL=="demo", MODE="0640", GROUP="robot"`，属主、属组、软链接都能定。BusyBox 的系统对应 `/etc/mdev.conf`。

阻塞读的标准写法（示意代码；中断一侧 `kfifo_in()` 之后 `wake_up_interruptible(&d->rq)`）：

```c
static ssize_t demo_read(struct file *f, char __user *buf, size_t len, loff_t *pos)
{
    struct demo *d = f->private_data;
    unsigned int copied;
    int ret;

    if (mutex_lock_interruptible(&d->lock))
        return -ERESTARTSYS;
    while (kfifo_is_empty(&d->fifo)) {            /* 循环：醒来后重新检查条件 */
        mutex_unlock(&d->lock);                   /* 睡之前必须放锁 */
        if (f->f_flags & O_NONBLOCK)
            return -EAGAIN;
        if (wait_event_interruptible(d->rq, !kfifo_is_empty(&d->fifo)))
            return -ERESTARTSYS;                  /* 被信号打断 */
        if (mutex_lock_interruptible(&d->lock))
            return -ERESTARTSYS;
    }
    ret = kfifo_to_user(&d->fifo, buf, len, &copied);
    mutex_unlock(&d->lock);
    return ret ? ret : copied;
}
```

misc 设备加 poll（示意代码，名字为举例）：

```c
static __poll_t demo_poll(struct file *f, poll_table *wait)
{
    struct demo_file *df = f->private_data;       /* 每次 open 一份，记着上次读到的序号 */

    poll_wait(f, &demo_wq, wait);                 /* 只登记，不睡眠 */
    return df->seen != atomic_read(&demo_seq) ? (EPOLLIN | EPOLLRDNORM) : 0;
}
static const struct file_operations demo_fops = {
    .owner = THIS_MODULE, .open = demo_open, .release = demo_release,
    .write = demo_write, .mmap = demo_mmap, .poll = demo_poll,
};
static struct miscdevice demo_misc = {
    .minor = MISC_DYNAMIC_MINOR, .name = "demo_state", .fops = &demo_fops, .mode = 0644,
};
/* init 里 misc_register(&demo_misc)，exit 里 misc_deregister(&demo_misc) */
```

### 项目落点

简历技能栏的"掌握字符设备驱动"对应这一节。项目里的直接体现是 V4L2：`/dev/videoX` 是主设备号 81 的字符设备，智能园艺采集中间件的 `open/ioctl/mmap/poll` 走的就是上面这条 VFS 路径，见本文"8 V4L2与MIPI CSI"。

AIRS 的状态共享接口在内核侧注册成 misc 设备，提供 open、write、mmap、poll、release 五个回调，节点权限、唯一写者和 poll 的实现见 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 的"字符设备 misc 注册与设备节点权限"；write 路径上先拷贝再更新的原因见同一文档的"内核并发 睡眠限制与上下文"。

### 面试题

**Q：讲一下字符设备驱动的注册流程。** ★

答：三步。`alloc_chrdev_region()` 动态申请设备号；`cdev_init()` 把 cdev 和 file_operations 绑定，`cdev_add()` 按设备号登记进内核的 cdev_map，此后驱动就能被调用；`class_create()` 加 `device_create()` 在 sysfs 里生成设备，`/dev` 节点随之出现。卸载按相反顺序释放，init 中途失败用 goto 逐级回滚。

- 追问：cdev_add 和 device_create 能不能调换顺序？ → 不该换。节点先出现的话，应用可能在 cdev 登记前 open，得到 -ENXIO；原则是先准备好再对外可见。

**Q：inode、file、private_data 各是什么，一个驱动怎么支持多个设备？**

答：inode 一个节点一份，描述这个文件是什么，里面有设备号；file 每次 open 一份，记录这次打开的读写位置、标志和 private_data，两个进程打开同一节点是一个 inode、两个 file。多设备的写法是每个设备一个结构体，内嵌 cdev、各占一个次设备号，open 时用 container_of 从 `inode->i_cdev` 找到对应结构体放进 private_data，全程不用全局变量。

**Q：为什么必须用 copy_to_user 和 copy_from_user，不能直接 memcpy？** ★

答：因为用户指针不可信，而且访问它可能出错。这两个函数做了三件 memcpy 不做的事：`access_ok` 检查地址范围确实落在用户空间，防止应用传一个内核地址骗驱动改写内核；访问过程中缺页或地址非法时通过异常表修复，返回"没拷完的字节数"，不会 Oops；在开了 PAN 的 ARMv8.1 以上 CPU 上，内核默认被硬件禁止直接访问用户页，只有这组函数会临时放开。

- 追问：返回值怎么判断？ → 返回未拷贝的字节数，0 表示成功，非 0 时驱动返回 -EFAULT。
- 追问：中断处理函数里能调吗？ → 不能。它可能触发缺页而睡眠，而且中断里的 current 并不是发起请求的那个进程。

**Q：驱动里的阻塞读是怎么实现的，为什么条件要放在循环里检查？** ★

答：靠等待队列。读的时候没有数据：文件带 `O_NONBLOCK` 就返回 `-EAGAIN`；否则调 `wait_event_interruptible()` 把当前进程挂到设备的等待队列上并让出 CPU。数据到达的一侧（通常是中断处理函数）把数据放进缓冲后 `wake_up_interruptible()`。条件要循环检查，是因为被唤醒只说明"条件可能成立"：同一个队列上可能睡着多个读者，先被调度的那个把数据取走了，后面的醒来时缓冲又是空的，必须拿到锁之后重新判断，不成立就再睡。

- 追问：检查条件和睡下去之间来了唤醒，会不会丢？ → 不会。`wait_event` 的顺序是先把进程状态改成睡眠并挂上队列，再检查条件，最后才调度。唤醒发生在检查之后的话，进程状态已经被改回可运行，接下来的调度不会让它真的睡下去。
- 追问：睡眠的时候能拿着锁吗？ → 互斥锁要先放掉，否则写入方拿不到锁放不进数据，两边互相等；自旋锁更不行，持自旋锁睡眠本身就是错误。
- 追问：返回 -ERESTARTSYS 之后应用看到什么？ → 信号处理函数注册时带了 `SA_RESTART`，内核自动重新发起这次 read，应用无感知；没带的话 read 返回 -1，errno 是 EINTR。

**Q：驱动的 poll 回调怎么写，epoll_wait 是怎么被它唤醒的？** ★

答：回调里两步：`poll_wait(file, &等待队列, wait)` 登记，然后根据当前状态返回掩码，可读是 `EPOLLIN | EPOLLRDNORM`，可写是 `EPOLLOUT | EPOLLWRNORM`。它不睡眠，睡眠发生在 select 或 epoll 的核心代码里。epoll 把 fd 加进来时调一次 poll，通过 `poll_wait` 在驱动的等待队列上挂一个回调；之后驱动每次 `wake_up`，回调把这个 fd 放进就绪链表并唤醒 `epoll_wait`。

- 追问：应用用 epoll 一直等不到事件，但 read 能读到数据，哪里错了？ → 驱动在数据到达的路径上没有 `wake_up`，或者 wake 的队列和 `poll_wait` 登记的不是同一个。
- 追问：一个设备多个进程各自 poll，"有没有新数据"怎么区分？ → 状态要按打开实例存。每次 open 分配一个小结构放进 `private_data`，记录这个打开者已经看过的序号，poll 时拿它和全局序号比较。
- 追问：poll 返回的掩码和边沿触发有什么关系？ → 驱动只管如实返回当前状态。水平还是边沿是 epoll 的行为：边沿模式只在 wake_up 触发的那一刻报告一次，所以应用要一次读到 EAGAIN。

**Q：copy_from_user 为什么可能睡眠，持着自旋锁调用会怎样？**

答：因为它访问的是用户页，用户页可能不在内存里。访问触发缺页异常，缺页处理要分配物理页、可能还要从文件或交换区读回来，这些都会让当前进程睡眠。持自旋锁时关了抢占，这时睡眠等于拿着锁把 CPU 让给别人：别的核上要这把锁的代码一直空转，如果被换上来的任务也要这把锁，就死锁了。内核检查到会报 "scheduling while atomic"。

- 追问：这种 bug 平时测不出来怎么办？ → 用户页恰好在内存里时不会缺页，所以偶发。打开 `CONFIG_DEBUG_ATOMIC_SLEEP`，`might_fault()` 在入口处就检查上下文，第一次调用就报错并打印调用栈。
- 追问：正确的写法是什么？ → 先 `copy_from_user` 到内核栈上或 `kmalloc` 的临时缓冲，这一步可以睡眠；然后拿自旋锁或关抢占，只做内存到内存的拷贝。需要整段串行化就在最外层用互斥锁，它允许持有期间睡眠。
- 追问：内核栈上的临时缓冲能放多大？ → 几百字节以内。arm64 内核栈一共 16 KB，调用链上每一层都在用，放几 KB 的数组就有溢出风险，大的用 `kmalloc`。

**Q：misc 设备和完整的 cdev 流程怎么选，节点权限怎么控制？**

答：只有一个实例、不需要自己的设备类时用 misc：填一个 `miscdevice` 结构，`misc_register()` 一次调用完成次设备号分配、cdev 登记和节点创建，主设备号固定是 10，卸载只要 `misc_deregister()`。需要一组次设备号管理多个同类设备、需要自己的 class 和 sysfs 属性组时走完整流程。权限有三层可以设：`miscdevice.mode` 给默认权限，udev 规则改属主和属组，驱动的 open 或 mmap 回调里再按打开方式做检查。

- 追问：只靠节点权限够不够？ → 不够严格。文件权限只管"能不能以这种方式打开"，同一个用户的进程都能打开。要强制只读映射、唯一写者这类规则，得在回调里检查。
- 追问：misc 设备 open 时 private_data 里是什么？ → misc 核心在调驱动的 open 之前把 `file->private_data` 设成对应的 `miscdevice` 指针，驱动用 `container_of` 就能找到自己的设备结构体。
- 追问：close 一次，release 一定被调吗？ → 不一定。fork 或 dup 之后多个 fd 指向同一个 `struct file`，要等最后一个引用关闭才调 release；每次 close 都会调的是 `flush` 回调。

## 3 设备树

### 核心结论

- 设备树把"板子上有什么硬件、怎么连接"从内核 C 代码里拿出来变成一份数据，同一个内核镜像配不同的 dtb 就能跑不同的板子。
- `compatible` 决定匹配哪个驱动，`reg` 给地址，`status` 是开关，其余属性由驱动在 probe 里用 `of_*` 或 `devm_*` 接口读取。
- 改板级硬件基本只动 dts：在板级文件里用 `&label { ... }` 追加或覆盖 dtsi 里的节点。

### 原理

dtsi 放 SoC 级公共描述（各控制器节点，默认 `status = "disabled"`），板级 dts 把它 include 进来并打开用到的外设；dtc 把 dts 编译成二进制 dtb；U-Boot 把 dtb 装进内存，arm64 通过 x0 把地址传给内核。内核启动时 `unflatten_device_tree()` 把它展开成 `device_node` 树，再由 `of_platform_default_populate()` 把根节点下带 compatible 的节点（以及 simple-bus 的子节点）转成 platform_device。I2C、SPI 控制器下面的子节点不在这一步处理，要等控制器驱动 probe、注册 adapter 时由总线核心转成 `i2c_client`、`spi_device`。

一个挂在 I2C 上的外设节点（示意，节点名与引脚均为举例）：

```dts
&i2c3 {                                        /* 引用 dtsi 里的控制器节点，追加或覆盖属性 */
    status = "okay";
    sensor@1a {                                /* 节点名@单元地址，地址与 reg 第一项一致 */
        compatible = "vendor,sensor-x";        /* 与驱动 of_match_table 逐字匹配 */
        reg = <0x1a>;                          /* I2C 从地址 */
        clocks = <&cru CLK_X>;                 /* phandle + 说明符，个数看对方的 #clock-cells */
        reset-gpios = <&gpio1 RK_PB2 GPIO_ACTIVE_LOW>;
        interrupt-parent = <&gpio1>;
        interrupts = <RK_PA4 IRQ_TYPE_EDGE_FALLING>;
    };
};
```

| 属性 | 含义 | 驱动里怎么取 |
|---|---|---|
| `compatible` | "厂商,型号"列表，从具体到通用 | 总线自动匹配；`of_device_get_match_data()` 取型号私有数据 |
| `reg` | 地址和长度，格式由父节点的 cells 决定 | `devm_platform_ioremap_resource()`；I2C 设备是 `client->addr` |
| `interrupts` | 中断号和触发方式，格式由中断控制器的 `#interrupt-cells` 决定 | `platform_get_irq()`；I2C 设备是 `client->irq` |
| `clocks` `clock-names` | 时钟来源 | `devm_clk_get(dev, "名字")` |
| `xxx-gpios` `xxx-supply` | GPIO（控制器、引脚、有效电平）和供电 | `devm_gpiod_get()`、`devm_regulator_get()` |
| `pinctrl-names` `pinctrl-0` | 引脚复用与电气属性 | 一般不用取，default 状态在 probe 前自动生效 |
| `status` | `okay` 或 `disabled` | disabled 的节点不会生成设备 |
| 自定义属性 | 驱动私有参数 | `of_property_read_u32()`、`device_property_read_bool()` |

- **cells**：`#address-cells` 和 `#size-cells` 写在父节点上，规定子节点 `reg` 里地址和长度各占几个 32 位单元。64 位 SoC 的外设总线是 `<2 2>`，所以写成 `reg = <0x0 0xfe2b0000 0x0 0x1000>`；I2C 控制器下是 `<1 0>`，`reg` 只有一个从地址。
- **phandle**：给节点加标签 `label:`，别处用 `&label` 引用，dtc 会给被引用节点分配一个唯一整数。时钟、GPIO、中断父节点、endpoint 互连都靠它表达"我用的是谁"。
- **overlay**：把对基础 dtb 的修改写成单独的 dtbo，在 U-Boot 阶段（`fdt apply`）或运行时叠加，用于扩展板和可选外设。基础 dtb 要用 `dtc -@` 编译以保留符号表，否则 overlay 里的 `&label` 解析不了。
- **覆盖规则**：同一个节点可以在多个文件里多次出现，内容按出现顺序合并，同名属性后写的覆盖先写的。所以板级 dts 在 include 之后用 `&label { ... }` 改 dtsi 的内容。要去掉继承来的东西用 `/delete-property/ 属性名;` 和 `/delete-node/ &label;`。排查"我改了但没生效"时要想到后面还有文件把它又覆盖了一次。
- **compatible 列表**：可以写多个字符串，从最具体到最通用，例如先写"厂商,具体芯片"再写它兼容的通用 IP 核。内核按设备这一侧的顺序给匹配打分，优先选匹配到靠前字符串的驱动；没有专用驱动时退到通用驱动。驱动的 `of_match_table` 里每一项可以带 `.data`，probe 里用 `of_device_get_match_data()` 取出，一个驱动靠它区分同系列的几个型号。
- **几个特殊节点**：`/chosen` 放启动参数，U-Boot 把 bootargs 写在这里，`stdout-path` 指定早期控制台；`/aliases` 给节点起固定编号，`serial2 = &uart2` 决定这个串口叫 ttyS2，I2C 总线号、MMC 设备号同理；`/memory` 描述物理内存；`/reserved-memory` 划出不交给内核通用分配器的区域，CMA 池和给协处理器保留的内存都在这里声明。
- **pinctrl 的写法**：引脚组节点定义在 pinctrl 控制器节点下面，每组写明哪几个引脚、复用成哪个功能、上下拉和驱动强度。设备节点里用 `pinctrl-names = "default", "sleep"` 列出状态名，`pinctrl-0`、`pinctrl-1` 依次给出每个状态引用的引脚组。驱动核心在调 probe 之前自动切到 default 状态，驱动一般不用写代码。漏写的后果是外设控制器本身工作正常，但信号到不了引脚，内核没有任何报错。
- **属性值的存储**：dtb 里所有数值按大端存放，`<>` 里每个数是一个 32 位单元，字符串以 0 结尾，布尔属性没有值、出现即为真。所以在板子上 `cat /proc/device-tree/.../reg` 看到的是二进制，要用 `hexdump -C` 或 `xxd`；`status`、`compatible` 这类字符串属性可以直接 cat。
- **of 接口**：驱动通过 `dev->of_node` 拿到自己的节点后读属性，常用的见下表。新代码更推荐 `device_property_read_*()` 这一组，它不关心固件是设备树还是 ACPI。
- **延迟探测的完整过程**：probe 里向时钟、电源、GPIO、复位等框架要资源，提供者的驱动还没 probe 时这些接口返回 `-EPROBE_DEFER`，驱动把它原样返回。驱动核心把设备挂到延迟链表，此后每当有任何驱动 probe 成功就把链表重试一遍，直到依赖到齐。提供者如果被裁掉或者自己 probe 失败，这个设备就永远留在链表里，没有任何报错，只能在 `/sys/kernel/debug/devices_deferred` 里看到。用 `dev_err_probe()` 返回错误的驱动会把等待原因一并记在这个文件里，并且在 defer 时不刷错误日志。新一些的内核还有 fw_devlink 机制：按设备树里的 phandle 引用提前建立供需关系，让使用方排在提供者之后 probe，减少无谓的重试。
- **绑定文档**：每个 compatible 该有哪些属性，写在内核源码的 `Documentation/devicetree/bindings/` 下，新格式是 YAML，可以用 `make dtbs_check` 校验 dts；说明符里用的宏（时钟号、引脚号、中断触发方式）定义在 `include/dt-bindings/`。写节点之前先查绑定文档和同平台已有的板级文件，比照着 datasheet 填。

| 接口 | 作用 | 备注 |
|---|---|---|
| `of_property_read_u32(np, "名字", &val)` | 读一个 32 位整数 | 成功返回 0，属性不存在返回 `-EINVAL`，val 保持原值，可先赋默认值 |
| `of_property_read_u32_array()` | 读整数数组 | 长度不够返回 `-EOVERFLOW` |
| `of_property_read_string()` | 读字符串 | 得到的指针指向 dtb 内部，不要释放 |
| `of_property_read_bool()` | 布尔属性是否存在 | 没有值的属性用它 |
| `of_parse_phandle(np, "名字", index)` | 把 phandle 解析成对方节点 | 用完要 `of_node_put()` |
| `of_get_child_by_name()`、`for_each_child_of_node()` | 找子节点、遍历子节点 | 循环中途 break 要手动 `of_node_put()` |
| `of_device_is_available()` | 节点 status 是否为 okay | 遍历子节点时用它跳过禁用的 |
| `of_graph_get_next_endpoint()` 等 | 遍历 port 和 endpoint | 摄像头、显示链路用，见本文"8 V4L2与MIPI CSI" |

板级文件里的几种常见写法（示意，标签名以实际 dtsi 为准）：

```dts
/ {
    aliases { serial2 = &uart2; i2c3 = &i2c3; };      /* 决定 ttyS2、i2c-3 这些编号 */
    chosen  { stdout-path = "serial2:1500000n8"; };   /* bootargs 由 U-Boot 写进这个节点 */
};
&uart2 {
    pinctrl-names = "default";
    pinctrl-0 = <&uart2m0_xfer>;                      /* 引脚组节点定义在 pinctrl 节点下 */
    /delete-property/ dmas;                           /* 删掉从 dtsi 继承来的属性 */
    status = "okay";
};
/delete-node/ &unused_node;                           /* 删掉整个节点 */
```

probe 里读属性（示意代码，属性名为举例）：

```c
static int demo_probe(struct platform_device *pdev)
{
    struct device *dev = &pdev->dev;
    struct device_node *np = dev->of_node;
    struct gpio_desc *rst;
    u32 period = 10;                                         /* 属性缺省时的默认值 */

    of_property_read_u32(np, "sample-period-ms", &period);   /* 没有该属性时 period 不变 */
    if (of_property_read_bool(np, "vendor,invert"))
        dev_info(dev, "inverted\n");
    rst = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);      /* 找 reset-gpios，逻辑 1 为有效 */
    if (IS_ERR(rst))                                         /* defer 时不刷日志，并记录原因 */
        return dev_err_probe(dev, PTR_ERR(rst), "no reset gpio\n");
    /* 后面接着拿时钟、电源，初始化硬件，向子系统注册 */
    return 0;
}
```

### 项目落点

智能园艺里"修改设备树完成 MIPI CSI 摄像头驱动移植"，改的就是 sensor 节点的 I2C 地址、时钟、复位引脚、电源，以及各级 port/endpoint 的互连，见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)；摄像头链路特有的属性放在本文"8 V4L2与MIPI CSI"。

摄像头节点的匹配、延迟探测和三次排错的过程见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"设备树匹配 驱动 probe 与延迟探测"，时钟写了但引脚没有复用的问题见同一文档的"IMX415 上电时序 时钟 复位 电源"。开鸿项目的控制器是 RK3568，板级硬件同样由设备树描述，我的工作在用户态，没有改它的设备树。

### 面试题

**Q：为什么要引入设备树？**

答：为了把板级硬件描述和内核代码分开。早期 ARM 内核里每块板子一个 C 文件，用结构体硬编码寄存器地址和中断号，板子一多就是大量重复代码，而且每块板都要单独编内核。设备树把这些信息变成数据交给 bootloader 传入，驱动只写一份，硬件差异全在 dts 里。

- 追问：dts、dtsi、dtb 的关系？ → dtsi 是被包含的公共部分，dts 是板级顶层文件，dtb 是 dtc 编译出的二进制；可以用 `dtc -I dtb -O dts` 反编译核对。

**Q：驱动的 probe 没有被调用，怎么排查？** ★

答：按"节点 → 设备 → 驱动 → 配对 → 依赖"的链路从前往后查，最常见的原因是 compatible 拼写不一致、status 没打开、驱动没编进去。

1. `/proc/device-tree/` 下节点在不在、`status` 是不是 okay。没有就是 dts 没改对，或者板子上跑的还是旧 dtb。
2. `/sys/bus/platform/devices/`（I2C 设备看 `/sys/bus/i2c/devices/`）里设备有没有生成。节点在而设备不在，多半是父控制器没起来。
3. `/sys/bus/<总线>/drivers/` 里驱动有没有注册。没有就查 `/proc/config.gz` 和模块是否加载。
4. 两边都在但设备目录下没有 `driver` 软链接：对比两边的 compatible 字符串；再看 `/sys/kernel/debug/devices_deferred` 是不是在等依赖。
5. `dmesg` 看 probe 是否进了但返回错误，如读 chip ID 失败、引脚被别的节点占用。

- 追问：probe defer 是什么？ → probe 里拿时钟、电源、GPIO 时提供者还没注册，接口返回 `-EPROBE_DEFER`，驱动核心把设备放进延迟队列，之后每有新驱动绑定成功就重试，解决的是初始化顺序依赖。

**Q：设备树里的中断是怎么描述的，驱动怎么拿到中断号？**

答：节点用 `interrupt-parent` 指明中断控制器，`interrupts` 给出说明符，几个单元由控制器的 `#interrupt-cells` 决定：GPIO 中断是"引脚加触发方式"两个单元，GIC 是"类型、编号、触发方式"三个单元。驱动里 platform 设备用 `platform_get_irq()`，I2C 设备直接用 `client->irq`，得到的是内核的虚拟中断号，再去申请中断。

**Q：板级 dts 是怎么修改 dtsi 里的节点的，同一个属性写了两次谁生效？**

答：用标签引用。dtsi 里给节点起了标签，板级文件 include 之后写 `&标签 { ... }`，里面的内容和原节点合并：新属性追加，同名属性覆盖，以最后出现的为准。最常见的改动就是把 `status` 从 disabled 改成 okay，再补上板级相关的引脚、电源、子节点。要删掉继承来的属性或节点，用 `/delete-property/` 和 `/delete-node/`。

- 追问：怎么确认最终生效的内容？ → 编译产物用 `dtc -I dtb -O dts` 反编译看合并后的结果；板子上看 `/proc/device-tree/` 下对应节点的属性，数值属性用 `hexdump -C` 看，注意是大端。
- 追问：改了 dts 板子上没变化，可能是什么原因？ → 烧进去的不是新编的那份 dtb；改的文件没有被板级 dts 包含；或者后面还有别的文件把同一属性又覆盖了。三种都靠看 `/proc/device-tree` 确认。
- 追问：dts 里的 `RK_PB2`、`GPIO_ACTIVE_LOW` 这些名字哪来的？ → dts 先经过 C 预处理器，这些是 `include/dt-bindings/` 头文件里的宏，编译后就是数字。

**Q：compatible 写多个字符串是什么意思，驱动怎么区分同系列的不同芯片？**

答：多个字符串表示从具体到通用的兼容关系，内核优先用匹配到最靠前那个字符串的驱动，没有专用驱动时退到后面更通用的。驱动一侧，一个匹配表可以列出多个 compatible，每项的 `.data` 指向这个型号特有的数据，比如寄存器偏移表或能力标志；probe 里用 `of_device_get_match_data()` 取出来，后面的代码按它走分支，一份驱动就能支持一个系列。

- 追问：compatible 拼错一个字母会看到什么？ → 没有任何报错。设备会生成，但没有驱动和它匹配，probe 不会被调用，dmesg 里搜不到这个设备。查 sysfs：设备目录存在而里面没有 `driver` 链接，就是没匹配上。
- 追问：驱动和设备谁先注册有关系吗？ → 没有。任何一方注册时总线都会去另一方的链表里找匹配，后到的一方触发 probe。

**Q：一个设备一直不 probe，dmesg 里也没有报错，怎么判断是不是在等依赖？** ★

答：看 `/sys/kernel/debug/devices_deferred`。里面列出的是 probe 返回了 `-EPROBE_DEFER`、还在等待重试的设备，用 `dev_err_probe()` 的驱动还会在后面写明在等什么。原理是：probe 里拿时钟、电源、GPIO 时提供者还没就绪，接口返回这个错误码，驱动核心把设备放进延迟链表，每有一个驱动 probe 成功就重试一轮。正常情况下启动完成后这个文件应该是空的；有设备长期留在里面，说明它依赖的提供者没有驱动、被裁掉了，或者提供者自己 probe 失败。

- 追问：延迟探测对启动时间有影响吗？ → 有。每次重试都要重新走一遍 probe，依赖链长时会来回好几轮。减少的办法是让提供者的驱动更早初始化，或者依赖内核按设备树引用关系自动排序的机制。
- 追问：probe 里哪些资源不该在 defer 之前申请？ → 有副作用的操作放到依赖都拿齐之后，比如上电、注册到上层子系统。否则每次重试都要撤销再重做，中途还可能被上层调用到半初始化的设备。
- 追问：裁剪内核之后怎么用它做回归？ → 每裁一组配置就启动一次，检查这个文件是否为空、dmesg 里有没有新增的 probe 失败，再跑业务链路。

**Q：驱动怎么从设备树里读自己的参数？**

答：probe 里通过 `dev->of_node` 拿到节点，然后用 `of_property_read_u32()`、`of_property_read_string()`、`of_property_read_bool()` 这一组函数读。读整数的函数成功返回 0，属性不存在返回负值并且不改输出变量，所以惯用写法是先给变量赋默认值再读，属性可有可无。标准资源不用自己解析：寄存器、中断、时钟、GPIO、电源各有对应的 `devm_*` 接口，它们内部去读 `reg`、`interrupts`、`clocks`、`xxx-gpios`、`xxx-supply`。

- 追问：自定义属性起名有什么规矩？ → 带厂商前缀，如 `vendor,xxx`，避免和标准属性冲突；能用标准属性表达的不要自造。
- 追问：`reset-gpios` 在驱动里怎么对应？ → `devm_gpiod_get(dev, "reset", ...)`，框架自动在名字后面拼上 `-gpios` 去找属性。极性写在设备树的说明符里，驱动只操作逻辑值。

**Q：设备树 overlay 是什么，什么时候用？**

答：overlay 是对基础设备树的一份增量，单独编译成 dtbo，叠加时把里面的节点和属性合并进基础树。用在同一块主板配不同扩展板、不同摄像头或屏幕模组的场合：基础 dtb 不动，按实际接的硬件选一份 dtbo。产品上通常在 U-Boot 阶段用 `fdt apply` 叠好再交给内核，这样内核看到的就是一棵完整的树。运行时叠加在主线内核里只有内核内部接口，用户态接口是部分厂商内核自己加的。

- 追问：overlay 里的 `&label` 是怎么解析的？ → 基础 dtb 要用 `dtc -@` 编译，保留 `__symbols__` 节点记录标签到路径的对应关系；overlay 里未解析的引用记在 `__fixups__` 里，叠加时按符号表修正。
- 追问：硬件固定的产品需要 overlay 吗？ → 不需要，直接改板级 dts 更简单，少一个启动环节。

## 4 platform总线

### 核心结论

- platform 是一条虚拟总线，用来把 SoC 片内那些不可枚举的外设（UART、I2C 控制器、CAN 控制器）纳入统一的总线-设备-驱动模型。
- 匹配顺序：`driver_override` → `of_match_table`（设备树 compatible）→ ACPI → `id_table` → 设备名与驱动名比较。
- `devm_*` 申请的资源在 probe 失败或设备解绑时自动按逆序释放，出错路径不用写一串 goto。

### 原理

- **两个结构**：`platform_device` 由设备树节点展开而来，带着 reg、中断等资源；`platform_driver` 由驱动定义，核心成员是 `probe`、`remove` 和 `driver.of_match_table`。匹配表是一个以空项结尾的 `of_device_id` 数组，每项一个 compatible，配上 `MODULE_DEVICE_TABLE(of, ...)` 才能按 modalias 自动加载；`module_platform_driver()` 宏展开成注册和注销驱动的 init/exit。
- **probe 的典型顺序**：`devm_kzalloc` 分配私有结构 → `devm_platform_ioremap_resource()` 映射寄存器 → `devm_clk_get()`、`devm_gpiod_get()`、`devm_regulator_get()` 拿依赖（提供者未就绪时返回 `-EPROBE_DEFER`）→ `platform_get_irq()` 加 `devm_request_irq()` → `platform_set_drvdata()` 保存私有数据 → 向上层子系统注册。
- **devm 的机制**：每个 `struct device` 上挂一条 devres 链表，`devm_*` 申请资源时同时登记一个释放回调；probe 返回错误或驱动解绑时，驱动核心按申请的逆序逐个调用。它管的是"与设备绑定期间"的生命周期，不是模块的生命周期。
- **I2C 的两层**：I2C 控制器本身是 SoC 外设，它的驱动是 platform_driver，probe 里注册一个 `i2c_adapter`；挂在这条 I2C 上的芯片，驱动是 i2c_driver。摄像头 sensor 驱动就是一个 i2c_driver：probe 里拿电源、时钟和 GPIO，按时序上电，经 I2C 读 chip ID 确认芯片在位，然后注册成 `v4l2_subdev`。5.10 的 i2c_driver 有 `probe(client, id)` 和 `probe_new(client)` 两种签名，新内核统一成了单参数。

| 对比项 | platform | I2C | SPI |
|---|---|---|---|
| 设备结构 | `platform_device` | `i2c_client` | `spi_device` |
| 驱动结构 | `platform_driver` | `i2c_driver` | `spi_driver` |
| 设备从哪来 | 根节点和 simple-bus 下的节点 | I2C 控制器节点的子节点 | SPI 控制器节点的子节点 |
| `reg` 的含义 | 寄存器基地址和长度 | 从地址 | 片选号 |
| 怎么访问硬件 | `ioremap` 后 `readl/writel` | `i2c_transfer` 或 regmap | `spi_sync` 或 regmap |
| 注册宏 | `module_platform_driver` | `module_i2c_driver` | `module_spi_driver` |

- **资源接口的返回值**：`devm_platform_ioremap_resource(pdev, n)` 取 `reg` 的第 n 项，先登记占用这段地址（冲突时返回 `-EBUSY`，占用情况在 `/proc/iomem` 可见）再映射，失败返回错误指针；`platform_get_irq()` 失败返回负值，判断要写 `irq < 0`。I2C、SPI 设备没有寄存器地址资源，硬件访问全部通过总线接口。
- **sysfs 的组织**：每个 `struct device` 内嵌一个 kobject，对应 `/sys/devices/` 下的一个目录，这是唯一的实体树；`/sys/bus/<总线>/devices/` 和 `/sys/class/<类>/` 里都是指向它的软链接，分别按总线和按功能归类。设备增删时 kobject 发 uevent，udev 靠它工作。
- **设备属性**：驱动想导出一个可读写的参数，用 `DEVICE_ATTR_RW(名字)` 定义属性，实现 `名字_show` 和 `名字_store`。约定是一个文件一个值、文本格式；show 里用 `sysfs_emit()` 输出（老内核用 `sprintf`），store 里用 `kstrtouint()` 之类解析并校验范围。属性组挂到 `driver.dev_groups`（5.4 以后的内核），驱动核心在绑定时自动创建、解绑时自动删除，比 probe 里手工 `device_create_file` 安全，后者在节点出现之后才有属性文件，udev 规则可能读不到。
- **手动绑定与解绑**：`/sys/bus/platform/drivers/<驱动名>/` 下有 `bind` 和 `unbind` 两个文件，写入设备名即可触发 remove 和 probe，用来测试 remove 路径、在不重启的情况下重新初始化一个设备。设备目录下的 `driver_override` 写入驱动名后，该设备只和这个驱动匹配。
- **remove 的签名**：5.10 的 `platform_driver.remove` 返回 int，但返回值实际被忽略。6.3 起提供返回 void 的 `remove_new` 作过渡，6.11 起 `remove` 本身改为返回 void。树外驱动跨这些版本要改签名。
- **电源管理回调**：`driver.pm` 指向一组回调。系统休眠走 suspend 和 resume，驱动在里面保存寄存器、关时钟，唤醒时恢复。运行时电源管理是按需开关：probe 里 `pm_runtime_enable()`，用设备前 `pm_runtime_resume_and_get()`（老内核里是 `pm_runtime_get_sync()`），用完 `pm_runtime_put()`，引用归零后框架调驱动的 `runtime_suspend` 关时钟断电。摄像头 sensor 驱动的上下电通常就挂在这组回调上，开流时上电，停流后下电。

platform 驱动的骨架（示意代码）：

```c
static int demo_probe(struct platform_device *pdev)
{
    struct device *dev = &pdev->dev;
    struct demo *d = devm_kzalloc(dev, sizeof(*d), GFP_KERNEL);
    int irq;

    if (!d) return -ENOMEM;
    d->base = devm_platform_ioremap_resource(pdev, 0);    /* reg 第 0 项：占用并映射 */
    if (IS_ERR(d->base)) return PTR_ERR(d->base);
    d->clk = devm_clk_get(dev, NULL);
    if (IS_ERR(d->clk)) return dev_err_probe(dev, PTR_ERR(d->clk), "no clock\n");
    irq = platform_get_irq(pdev, 0);
    if (irq < 0) return irq;                              /* 失败是负值 */
    platform_set_drvdata(pdev, d);
    return devm_request_irq(dev, irq, demo_isr, 0, dev_name(dev), d);
}
static const struct of_device_id demo_of_match[] = {
    { .compatible = "vendor,demo" }, { /* 空项结尾 */ }
};
MODULE_DEVICE_TABLE(of, demo_of_match);
static struct platform_driver demo_driver = {
    .probe  = demo_probe,
    .driver = { .name = "demo", .of_match_table = demo_of_match },
};
module_platform_driver(demo_driver);
```

导出一个 sysfs 属性（示意代码）：

```c
static ssize_t period_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct demo *d = dev_get_drvdata(dev);

    return sysfs_emit(buf, "%u\n", d->period);
}
static ssize_t period_store(struct device *dev, struct device_attribute *attr,
                            const char *buf, size_t count)
{
    struct demo *d = dev_get_drvdata(dev);
    unsigned int v;

    if (kstrtouint(buf, 0, &v) || v == 0)
        return -EINVAL;
    d->period = v;
    return count;                                 /* 返回消费掉的字节数 */
}
static DEVICE_ATTR_RW(period);
static struct attribute *demo_attrs[] = { &dev_attr_period.attr, NULL };
ATTRIBUTE_GROUPS(demo);                           /* 生成 demo_groups，填进 driver.dev_groups */
```

### 项目落点

智能园艺移植的摄像头 sensor 驱动属于上表的 I2C 一列，probe 的结构和本节一致，只是注册的上层对象是 V4L2 子设备，见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)。I2C 协议本身见 [04_通信协议](04_通信协议.md) 的"I2C"。

sensor 驱动 probe 里取资源、上电、读 ID、注册子设备的四步，以及排查时看 sysfs 里设备目录和 `driver` 链接的办法，见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"设备树匹配 驱动 probe 与延迟探测"。

### 面试题

**Q：platform 总线是什么，为什么需要它？**

答：它是内核虚拟出来的一条总线。USB、PCI 这类总线能自己枚举设备，SoC 片内外设直接挂在内存地址上，没法枚举，也没有一条物理总线可以归属。platform 总线让这些外设也能以"设备由设备树描述、驱动单独注册、匹配后 probe"的方式工作，驱动里不再硬编码地址和中断号。

- 追问：匹配规则是什么？ → 依次尝试 driver_override、设备树 compatible、ACPI、id_table、名字比较，用设备树的平台实际都在第二步匹配上。
- 追问：I2C 设备驱动和它是什么关系？ → 结构同构、层次不同：控制器驱动是 platform_driver，负责产生时序；设备驱动是 i2c_driver，只通过 `i2c_transfer` 请求收发，所以同一颗芯片的驱动换 SoC 不用改。

**Q：probe 函数里一般做什么？remove 呢？**

答：probe 分三段：从设备树取资源（寄存器映射、中断、时钟、GPIO、电源）；初始化硬件（开时钟、复位、读 ID 确认器件在位）；向上层注册（字符设备、input、net_device、v4l2_subdev 等）。注册要放在所有准备工作之后，因为注册完成就可能立刻被调用。remove 是 probe 的逆过程，先注销上层接口让新请求进不来，再关硬件；用了 devm 的资源不用手写释放。

- 追问：probe 里哪一步失败最常见？ → 资源拿不到（defer 或设备树写错）和读 ID 失败（供电、时序、地址不对）。

**Q：devm 系列函数有什么好处，有没有要注意的地方？**

答：好处是资源和设备的绑定关系自动管理，probe 中途任何一步失败直接 return，已经申请的会按逆序释放，不会漏。要注意释放时机：devm 资源在 remove 函数返回之后才释放，如果 remove 里手工释放了中断处理函数还会用到的东西，而 `devm_request_irq` 的中断此时还没注销，就有访问已释放内存的窗口。

**Q：怎么给驱动加一个 sysfs 属性文件，show 和 store 要注意什么？**

答：用 `DEVICE_ATTR_RW()` 定义属性，写两个函数：show 把值格式化进内核给的一页缓冲并返回长度，store 解析用户写入的字符串并返回消费的字节数。然后把属性放进属性组，挂到驱动的 `dev_groups`，文件就出现在设备的 sysfs 目录下，shell 里 `cat` 和 `echo` 就能读写。注意三点：一个文件只放一个值；store 的输入不可信，要用 `kstrto*` 解析并检查范围；这两个函数可能和中断、其它进程并发，访问共享数据要加锁。

- 追问：sysfs 属性和 ioctl 怎么分工？ → 零散的、人和脚本要直接看的参数用 sysfs；成组的、要求原子性或高频的控制用 ioctl。sysfs 每次访问要 open、read、close 三次系统调用，还有文本转换。
- 追问：sysfs 和 debugfs 的区别？ → sysfs 是对用户态承诺的稳定接口，格式有约定；debugfs 没有任何约定，只给开发调试用，产品里可以不挂载。
- 追问：属性文件为什么不在 probe 里用 device_create_file 创建？ → 那时设备已经发过 uevent，udev 处理事件时属性可能还不存在；挂在 `dev_groups` 上由驱动核心统一创建，时序是对的，也不用自己写删除。

**Q：怎么在不重启的情况下让一个驱动重新 probe？**

答：用 sysfs 的 bind 和 unbind。往 `/sys/bus/<总线>/drivers/<驱动名>/unbind` 写设备名，驱动核心调用 remove 并释放 devm 资源；再往 `bind` 写同一个名字，重新走 probe。驱动是模块的话 `rmmod` 再 `modprobe` 效果相同。调试上电时序、验证 remove 有没有泄漏时很有用：反复绑定解绑几十次，看内存和中断数有没有增长。

- 追问：解绑时应用还开着设备节点怎么办？ → 这是驱动必须处理的情况。remove 先注销对上层的接口、唤醒所有等待者并让后续操作返回错误，设备结构体的生命周期要用引用计数延长到最后一个文件关闭；直接用 devm 分配的结构体在 remove 之后就被释放了，文件操作再访问就是释放后使用。
- 追问：设备名是什么？ → 设备目录的名字。设备树生成的 platform 设备形如 `fe2b0000.serial`，I2C 设备形如 `3-001a`（总线号加四位十六进制地址）。

**Q：驱动怎么做运行时电源管理？**

答：按原理掌握，读 sensor 驱动时接触过。驱动提供 `runtime_suspend` 和 `runtime_resume` 两个回调，分别做关时钟断电和上电恢复；probe 里 `pm_runtime_enable()`。之后每次要访问硬件前调 `pm_runtime_resume_and_get()` 增加使用计数，计数从 0 变 1 时框架调 resume；用完 `pm_runtime_put()`，计数归零后框架调 suspend。这样设备只在有人用的时候带电。

- 追问：和系统休眠的 suspend 有什么区别？ → 系统休眠是整机进入低功耗，所有设备的 suspend 回调按依赖顺序被调用；运行时电源管理是单个设备在系统运行期间按使用情况独立开关。
- 追问：sensor 没开流时 I2C 扫不到它，和这个有关吗？ → 有关。驱动在没有使用者时把电源和复位置成下电状态，器件不应答是正常现象，要在上电窗口里扫。

## 5 中断与并发控制

### 核心结论

- 中断上下文不能睡眠：不能拿 mutex，不能 `copy_*_user`，不能用 `GFP_KERNEL` 分配，不能 `msleep`。
- 上半部只做三件事：确认并清除中断源、把数据从硬件取走、调度下半部。需要睡眠的后续处理用 workqueue 或线程化中断，不睡眠且要低延迟的用 tasklet。
- 锁的选择：进程上下文、临界区可能睡眠用 mutex；临界区极短或中断上下文参与用 spinlock；和中断处理函数共享的数据用 `spin_lock_irqsave`。

### 原理

申请中断用 `request_irq(irq, handler, flags, name, dev_id)`。常用标志：`IRQF_TRIGGER_*` 指定触发方式（设备树里已描述时传 0）；`IRQF_SHARED` 表示共享中断线，此时 dev_id 必须唯一，handler 要先读状态寄存器判断是不是自己的中断，不是就返回 `IRQ_NONE`；`IRQF_ONESHOT` 用于线程化中断，线程处理完之前保持该中断线屏蔽，电平触发必须带。handler 返回 `IRQ_HANDLED`，或返回 `IRQ_WAKE_THREAD` 唤醒线程部分。

| 下半部机制 | 运行上下文 | 能否睡眠 | 并发特性 | 用在哪 |
|---|---|---|---|---|
| softirq | 软中断 | 否 | 同一个 softirq 可在多核同时执行 | 网络收发、块层、定时器；编译期静态定义，驱动一般不直接用 |
| tasklet | 软中断 | 否 | 同一个 tasklet 同一时刻只在一个 CPU 上跑 | 短小的延后处理；新代码已不推荐 |
| workqueue | kworker 内核线程 | 能 | 可并发，可指定专用队列 | 要睡眠的处理：I2C/SPI 读写、拿 mutex、分配大内存 |
| 线程化中断 | 每个中断一个 `irq/N-名字` 线程 | 能 | 默认 SCHED_FIFO 优先级 50，可调 | I2C/SPI 外设的中断，现在的首选 |

并发有四个来源：多核同时执行同一段代码、内核抢占、硬中断和软中断打断进程上下文、多个进程同时操作同一个设备。对应的手段：

| 手段 | 拿不到时 | 中断上下文可用 | 持有期间能否睡眠 | 典型场景 |
|---|---|---|---|---|
| `atomic_t`、位操作 | 无等待 | 能 | 不涉及 | 计数器、标志位 |
| 自旋锁 | 忙等 | 能 | 不能 | 短临界区、与中断共享的数据 |
| 互斥锁 | 睡眠 | 不能 | 能 | 进程上下文的长临界区，如串行化 ioctl |
| 信号量 | 睡眠 | `down` 不能，`up` 能 | 能 | 计数型资源；纯互斥已被 mutex 取代 |
| 读写锁 `rwlock` `rw_semaphore` | 忙等或睡眠 | rwlock 能 | rwsem 能 | 读多写少 |
| 顺序锁 | 写者不等读者，读者发现序号变了就重读 | 能 | 不能 | 读多写少的小块数据，如系统时间 |
| RCU | 读者不加锁；写者拷贝、修改、替换指针，等宽限期过后释放旧数据 | 读侧能 | 读侧不能 | 读远多于写的链表，如路由表 |

- **为什么要 irqsave**：进程上下文拿着自旋锁时被本 CPU 的中断打断，中断处理函数再去拿同一把锁，就是自己等自己，永远等不到。所以和中断共享的数据，进程上下文一侧必须用 `spin_lock_irqsave()` 在持锁期间关掉本地中断。选 irqsave、不选 `spin_lock_irq`，是因为进入时中断可能本来就是关的，解锁时应恢复原状态，不能无条件打开。只和软中断共享时用 `spin_lock_bh`。
- **定时与延时**：`timer_list`（`timer_setup` 加 `mod_timer`）以 jiffies 为单位，回调在软中断上下文，不能睡眠；`hrtimer` 是纳秒级高精度定时器；要在定时回调里睡眠就用 `delayed_work`。`udelay/mdelay` 是忙等，原子上下文可用但只适合很短的时间；进程上下文里 10 us 到 20 ms 用 `usleep_range`，更长用 `msleep`。
- **中断号的两层**：硬件中断号是外设接在中断控制器上的编号，只在这个控制器内有意义；驱动拿到的是内核统一编排的虚拟中断号，由 irq_domain 负责两者的映射。RK3588 上顶层控制器是 GIC，GPIO 控制器又是挂在 GIC 下面的一级中断控制器：一组 GPIO 共用一条 GIC 中断线，GPIO 驱动在这条线的处理函数里读状态寄存器，再分发到每个引脚各自的虚拟中断号。所以设备树里 GPIO 中断写的是"哪个 GPIO 控制器的第几脚"。
- **硬中断处理函数的运行环境**：执行期间本 CPU 的中断是关的，同一条中断线也不会重入，所以同一个 handler 不用防自己。它可能和别的 CPU 上的进程上下文、别的中断同时运行，共享数据仍然要保护。
- **/proc/interrupts**：每行一个已申请的中断，依次是虚拟中断号、各 CPU 上的触发次数、中断控制器名、硬件中断号与触发类型、申请时填的名字。用法有三种：操作设备前后各看一次，次数没变说明中断根本没到 CPU；次数飞涨说明电平中断的源没被清掉；某个核上的次数远多于其它核，说明中断都压在这个核上，可以写 `/proc/irq/<号>/smp_affinity` 调整。
- **共享中断**：几个设备共用一条线时都带 `IRQF_SHARED` 申请，触发时线上所有 handler 依次被调用，每个都要读自己的状态寄存器，不是自己的返回 `IRQ_NONE`。所有 handler 都返回 `IRQ_NONE` 的情况累计到一定比例，内核判定为无人认领，打印 "irq N: nobody cared" 并把这条线禁掉。`dev_id` 在 `free_irq()` 时用来指明摘掉哪一个。
- **线程化中断与 ONESHOT**：`request_threaded_irq(irq, handler, thread_fn, flags, name, dev)` 里 handler 在硬中断上下文做快速判断并返回 `IRQ_WAKE_THREAD`，thread_fn 在专属内核线程里运行。handler 传 NULL 时必须带 `IRQF_ONESHOT`：电平触发的线在设备被服务之前一直有效，而清中断源要靠线程里的 I2C 读写，硬中断一返回、中断一打开就会立刻再次触发，线程永远得不到运行。ONESHOT 让这条线保持屏蔽直到线程函数返回。
- **disable_irq 的陷阱**：`disable_irq()` 会等这条线上正在执行的处理函数结束才返回，在该中断自己的处理函数里调它就是等自己，要用 `disable_irq_nosync()`。禁用是计数的，调几次 disable 就要调几次 enable。
- **workqueue 用法**：`INIT_WORK(&d->work, fn)` 初始化，`schedule_work(&d->work)` 丢进系统共享队列，回调在 kworker 线程里以进程上下文执行。延后执行用 `INIT_DELAYED_WORK` 加 `schedule_delayed_work(&dw, msecs_to_jiffies(50))`。同一个 work 在排队期间再次调度会被忽略，也不会在两个核上同时执行。remove 里必须 `cancel_work_sync()` 或 `cancel_delayed_work_sync()`，等正在跑的回调结束，否则回调会访问已经释放的设备结构体。处理耗时长或者要独立优先级时用 `alloc_workqueue()` 建专用队列，要求严格按序执行用 `alloc_ordered_workqueue()`。
- **完成量**：`struct completion` 表示"某件事做完了"。等待方 `wait_for_completion_timeout(&done, msecs_to_jiffies(100))`，返回 0 是超时，非 0 是剩余时间；通知方 `complete(&done)`，可以在中断里调。它内部带一个计数，通知先于等待发生也不会丢。典型用法是驱动发出一条命令后睡眠等硬件的完成中断。重复使用前调 `reinit_completion()`。
- **原子操作**：`atomic_t` 的读改写是一条不可分割的操作，arm64 上用独占加载和独占存储指令对（失败则重试）或 LSE 扩展里的单条原子指令实现。常用的有 `atomic_inc()`、`atomic_dec_and_test()`、`atomic_cmpxchg()`。引用计数用 `refcount_t`，它在溢出和从 0 增加时会告警。位标志用 `set_bit()`、`test_and_set_bit()`。原子变量只保证单个变量的单次操作，两个变量之间的关系、"先检查再修改"的组合仍然要锁。
- **互斥锁的实现特点**：mutex 记录持有者，只有持有者能解锁，不能递归加锁，不能在中断上下文使用。拿不到锁时如果持有者正在别的核上运行，内核先短暂自旋，因为对方很可能马上放锁，自旋比睡下去再被唤醒的两次上下文切换便宜；持有者不在运行才真正睡眠。信号量没有持有者的概念，可以在一个上下文 `down`、另一个上下文甚至中断里 `up`，所以适合做事件计数，不适合做互斥。
- **自旋锁的实现特点**：多核上是排队自旋锁，先到先得；持有期间关抢占。单核且内核不可抢占时，`spin_lock` 没有任何锁可言，只剩关抢占的语义；`spin_lock_irqsave` 仍然关中断，所以按规则写的代码在单核上同样正确。打了 PREEMPT_RT 的内核里 `spinlock_t` 变成可睡眠、带优先级继承的锁，中断处理全部线程化，只有 `raw_spinlock_t` 还是真正的自旋锁。
- **RCU**：读者用 `rcu_read_lock()` 和 `rcu_read_unlock()` 标出临界区，里面用 `rcu_dereference()` 取指针，这对调用在不可抢占内核里几乎没有开销，读者之间、读者和写者之间都不互相等待。写者分配新对象、拷贝并修改，用 `rcu_assign_pointer()` 原子地替换指针，然后 `synchronize_rcu()` 等一个宽限期，或者用 `call_rcu()`、`kfree_rcu()` 登记延后释放。宽限期的含义是所有 CPU 都至少离开过一次读侧临界区，此后不可能再有读者拿着旧指针。多个写者之间仍要用锁互斥。
- **识别上下文**：`in_interrupt()` 判断是否在硬中断或软中断里，`in_task()` 判断是否在进程上下文，`irqs_disabled()` 判断本地中断是否关闭。驱动里不建议靠它们写分支，接口应当在设计时就明确只能在哪种上下文调用。
- **内存屏障**：arm64 是弱内存序，两个核之间对不同变量的读写顺序不保证和代码一致。无锁共享数据时用 `smp_wmb()`、`smp_rmb()` 约束顺序，用 `READ_ONCE()`、`WRITE_ONCE()` 防止编译器把一次访问拆开或把多次访问合并。锁的加解锁本身自带屏障，用了锁就不必再加。

哪种场合用哪种锁：

| 共享数据的两方 | 进程上下文一侧 | 另一侧 |
|---|---|---|
| 进程上下文之间，临界区可能睡眠 | `mutex_lock` | `mutex_lock` |
| 进程上下文之间，临界区极短 | `spin_lock` | `spin_lock` |
| 进程上下文与线程化中断的线程函数、workqueue | `mutex_lock` | `mutex_lock` |
| 进程上下文与软中断、tasklet、定时器回调 | `spin_lock_bh` | `spin_lock` |
| 进程上下文与硬中断处理函数 | `spin_lock_irqsave` | `spin_lock` |
| 软中断与硬中断处理函数 | 软中断侧 `spin_lock_irqsave` | `spin_lock` |

三种读多写少的方案：

| 对比项 | 读写锁 | 顺序锁 | RCU |
|---|---|---|---|
| 读者是否写共享状态 | 写，要改读者计数 | 不写，只读序号 | 不写 |
| 读者之间的影响 | 计数所在的缓存行在各核间来回传递 | 无 | 无 |
| 写者是否等读者 | 等，读者多时写者可能饿死 | 不等 | 替换指针不等，释放旧对象要等宽限期 |
| 读者的代价 | 一次原子操作 | 可能重读 | 接近零，但看到的可能是旧版本 |
| 对数据的要求 | 无 | 小、能整块拷走、不含指针 | 通过指针访问，更新是"换一个新对象" |
| 典型例子 | 读写都不频繁的配置 | 系统时间、状态快照 | 路由表、设备链表 |

顺序锁里数据不能含指针，是因为读者可能读到写了一半的内容：整块数值拷出来再校验没有问题，校验不过丢掉即可；指针在校验前就被解引用的话，可能指向已经释放的对象。内核接口的用法（示意代码）：

```c
/* 写者：内部先拿自旋锁，再把序号加一变成奇数 */
write_seqlock(&d->sl);
d->state = new_state;
write_sequnlock(&d->sl);                 /* 序号再加一变回偶数，放锁 */

/* 读者：不拿锁，不写任何共享变量 */
do {
    seq  = read_seqbegin(&d->sl);        /* 序号为奇数时先等它变偶 */
    snap = d->state;                     /* 整块拷到本地 */
} while (read_seqretry(&d->sl, seq));    /* 期间序号变过就重读 */
```

硬中断加线程函数加完成量的组合（示意代码，寄存器名为举例）：

```c
static irqreturn_t demo_hardirq(int irq, void *dev_id)
{
    struct demo *d = dev_id;
    u32 st = readl(d->base + REG_STATUS);

    if (!(st & ST_PENDING))
        return IRQ_NONE;                       /* 共享中断线上不是我的 */
    writel(st, d->base + REG_STATUS);          /* 清中断源，否则电平中断会反复进 */
    d->status = st;
    return IRQ_WAKE_THREAD;
}
static irqreturn_t demo_thread(int irq, void *dev_id)
{
    struct demo *d = dev_id;

    mutex_lock(&d->lock);                      /* 线程函数是进程上下文，可以睡眠 */
    demo_handle(d, d->status);
    mutex_unlock(&d->lock);
    complete(&d->done);                        /* 唤醒等这次完成的一方 */
    return IRQ_HANDLED;
}
/* probe 里：devm_request_threaded_irq(dev, irq, demo_hardirq, demo_thread,
 *                                     IRQF_SHARED | IRQF_ONESHOT, dev_name(dev), d); */
```

### 项目落点

这一节没有单独对应的简历条目，是读驱动和排查问题的基础：sensor 驱动上电时序里的延时、CAN 控制器驱动的收帧中断都落在这里。MCU 侧的同类问题见 [03_RTOS](03_RTOS.md) 的"中断与临界区"，用户态的线程同步见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"线程同步"。

AIRS 的状态共享接口在内核写入路径上用到了这一节的三样东西：外层互斥锁串行化写者、内层关抢占的短区间、序号协议让用户态读者无锁读取，见 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 的"内核并发 睡眠限制与上下文"和"顺序锁原理与撕裂帧"。实时内核下中断线程的优先级怎么配见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"实时调度"。

### 面试题

**Q：中断上下文为什么不能睡眠？**

答：睡眠就是调用 `schedule()` 让出 CPU，等以后被唤醒时恢复。调度的单位是进程，中断处理函数不属于任何进程，只是借用被打断进程的上下文在跑；这时让出 CPU，被切走的是那个无关的进程，而中断处理函数没有可供调度器唤醒的实体。另外处理期间该中断线是屏蔽的，一旦睡下去设备就失去响应。内核检测到会报 "scheduling while atomic"。

- 追问：中断里要分配内存怎么办？ → 用 `GFP_ATOMIC`，它不睡眠但更容易失败，必须检查返回值；更好的做法是提前分配好。
- 追问：I2C 外设的中断里要读寄存器怎么办？ → `i2c_transfer` 会睡眠，不能在硬中断里调；用 `devm_request_threaded_irq()` 把处理放进中断线程。

**Q：中断上半部和下半部怎么划分，下半部的几种机制怎么选？** ★

答：上半部在屏蔽中断的状态下运行，只做必须立刻做的事：清中断、把数据从硬件 FIFO 读走、调度下半部。其余的解析、上报、唤醒等待者放到下半部，此时中断是打开的。选择看两点：处理过程要不要睡眠，要就用 workqueue 或线程化中断；不睡眠且对延迟敏感用 tasklet。现在写驱动通常直接用线程化中断，上半部传 NULL 或只做一次判断。

- 追问：线程化中断比 workqueue 好在哪？ → 每个中断有专属线程，可以单独设实时优先级和 CPU 亲和性，延迟可控；workqueue 是共享的 kworker，调度时机不确定。
- 追问：tasklet 和 softirq 的区别？ → tasklet 建立在 softirq 之上，可动态创建，且同一个 tasklet 不会在两个核上同时跑，不用考虑自身重入；softirq 会并行，必须自己加锁。

**Q：自旋锁和互斥锁有什么区别，怎么选？** ★

答：拿不到锁时，自旋锁原地忙等，互斥锁让出 CPU 去睡眠。所以自旋锁用于临界区很短和不能睡眠的场合，持有期间关抢占，临界区里不能调任何可能睡眠的函数；互斥锁用于进程上下文，临界区可以长、可以睡眠，但中断上下文不能用。判断顺序：有中断上下文参与就只能用自旋锁；都在进程上下文，临界区里要睡眠或耗时长于两次上下文切换，用互斥锁。

- 追问：spin_lock、spin_lock_irq、spin_lock_irqsave 怎么选？ → 数据只在进程上下文间共享用第一个；会被中断处理函数访问就要关中断的版本，其中 irq 版解锁时无条件开中断，irqsave 版恢复原状态，拿不准就用 irqsave。

**Q：顺序锁、读写锁、RCU 都是给读多写少用的，各自适合什么数据？** ★

答：按数据形态选。读写锁最通用，但读者进出都要原子地改读者计数，读者一多，计数所在的缓存行在各核之间来回传递，读者互相拖慢，而且读者不断时写者可能一直拿不到锁。顺序锁的读者只读一个序号，不写任何共享状态，写者也不等读者；代价是读者可能要重读，并且数据必须是能整块拷走、不含指针的小块数值，典型是系统时间。RCU 的读者几乎零开销也不用重试，它保护的是通过指针访问的对象，写者做的是拷贝一份、改好、原子替换指针，再等宽限期后释放旧的，典型是读远多于写的链表。

- 追问：顺序锁的读者会不会饿死？ → 写者极其频繁时读者会一直重试。所以它只适合写得少、每次写得快的数据；实现上给读者设重试上限，超过就退回到拿锁读。
- 追问：RCU 的宽限期是什么？ → 从写者替换指针算起，到所有 CPU 都至少经过一次不在读侧临界区的状态为止。此后新读者只能看到新指针，旧读者都已退出，旧对象可以安全释放。
- 追问：用户态和内核态共享一页内存，能用哪种？ → 只有顺序锁的思路可行。读写锁要求读者能写锁状态，而读者是只读映射；RCU 的宽限期机制只在内核内部成立。做法是在共享页里放一个序号，内核写端和用户读端各实现协议的一半，见本文"6 用户态与内核态数据交互"。

**Q：线程化中断为什么要带 IRQF_ONESHOT，共享中断的处理函数要注意什么？** ★

答：ONESHOT 是为电平触发准备的。I2C 外设的中断线拉低后，要等驱动通过 I2C 读了状态寄存器才会释放，而 I2C 读写只能在线程函数里做。没有 ONESHOT 的话，硬中断部分一返回中断就重新打开，线还是低的，立刻再进中断，CPU 被中断占满，线程根本没机会运行。带上 ONESHOT，内核在硬中断返回后保持这条线屏蔽，等线程函数处理完才解除。共享中断要注意三点：申请时各方都带 `IRQF_SHARED` 且 `dev_id` 唯一；处理函数第一件事是读自己的状态寄存器，不是自己的中断返回 `IRQ_NONE`；设备关闭时先在硬件上关掉中断输出再 `free_irq`。

- 追问：返回 IRQ_NONE 有什么用？ → 内核据此统计。一条线上所有处理函数长期都不认领，说明有设备在乱触发，内核会打印 "nobody cared" 并禁用这条线，避免中断风暴把系统拖死。
- 追问：中断线程的优先级是多少，能改吗？ → 默认是 SCHED_FIFO 优先级 50，线程名是 `irq/<中断号>-<名字>`，可以用 `chrt` 调整。实时应用的优先级要和它比较着定：比它高会抢在中断处理之前。
- 追问：在中断处理函数里想暂时关掉本中断怎么办？ → 用 `disable_irq_nosync()`。带同步语义的 `disable_irq()` 会等处理函数结束，在处理函数里调就是等自己。

**Q：/proc/interrupts 里能看出什么？**

答：能看出一个中断有没有来、来了多少次、落在哪个核上。每行是一个已申请的中断：虚拟中断号、每个 CPU 上的累计次数、中断控制器、硬件中断号和触发方式、驱动申请时起的名字。调试时在操作设备前后各 `cat` 一次：次数没有增加，问题在硬件到中断控制器这一段，查触发方式、引脚复用、设备是否使能了中断输出；次数增加但驱动没反应，问题在处理函数；次数增长得离谱，是电平中断没清掉。

- 追问：设备的中断根本没出现在这个文件里呢？ → 说明没有申请成功或驱动没 probe。出现在文件里的前提是 `request_irq` 成功。
- 追问：中断都集中在 CPU0 上有什么问题，怎么改？ → 负载高时 CPU0 上的任务延迟变大。往 `/proc/irq/<号>/smp_affinity` 写 CPU 掩码把它绑到别的核；做实时隔离时反过来，把中断都赶离跑控制线程的那个核。

**Q：完成量是什么，和等待队列、信号量怎么选？**

答：完成量是对"等一件事做完"这个场景的封装，内部是一个计数加一个等待队列。驱动发命令后调 `wait_for_completion_timeout()` 睡眠，中断处理函数里 `complete()` 唤醒它。相比直接用等待队列，它不需要自己维护条件变量，而且通知先到也不会丢；相比信号量，语义更明确，带超时的接口更顺手。等的是"条件成立"且条件可能反复变化（缓冲区非空）用等待队列；等的是"一次性的完成事件"用完成量；计数型资源用信号量。

- 追问：超时了怎么处理？ → 返回值为 0 表示超时。驱动要把硬件恢复到已知状态，比如复位控制器、取消这次传输，然后返回 `-ETIMEDOUT`。不能假装成功，也不能无限等。
- 追问：超时之后迟到的中断又调了 complete 怎么办？ → 计数会留下一次，下次等待立刻返回，读到的是上一次的结果。所以每次发命令前调 `reinit_completion()` 清掉残留。

**Q：原子变量是怎么实现的，什么情况下用它就够了？**

答：靠 CPU 的原子指令。arm64 上是独占加载、修改、独占存储三步，存储时如果这块内存被别人动过就失败重来，新一些的核心有 LSE 扩展，一条指令完成。它适用于"单个整数的单次读改写"：计数器、标志位、独占打开时的比较并交换。超出这个范围就不够了：两个变量要保持一致、先判断再修改且判断和修改之间不能被插入、更新一个结构体，这些都要用锁。

- 追问：`if (atomic_read(&v) == 0) atomic_set(&v, 1);` 有什么问题？ → 读和写是两次独立的原子操作，中间可以被别的核插入，两个执行流都会看到 0。要用 `atomic_cmpxchg(&v, 0, 1)` 一步完成并检查返回值。
- 追问：引用计数为什么推荐 refcount_t？ → 普通原子计数溢出回绕到 0 会导致对象被提前释放，这是一类安全漏洞；`refcount_t` 在溢出、从 0 增加时饱和并告警。

**Q：内核里的死锁有哪些典型形态，怎么查？**

答：四种常见形态。同一把不可递归的锁在同一条路径上拿了两次；两条路径以相反顺序拿两把锁；进程上下文持自旋锁时被中断打断，中断处理函数又要同一把锁；持自旋锁时调用了会睡眠的函数。预防靠规则：锁有固定的获取顺序，和中断共享的数据用关中断的版本，自旋锁临界区里只做内存操作。查的话开发内核打开 lockdep（`CONFIG_PROVE_LOCKING`），它记录每一类锁的获取顺序和所处的中断状态，只要出现过矛盾的顺序就报警，不需要死锁真的发生。

- 追问：系统已经卡住了怎么看？ → 串口还活着就用 SysRq 的 `t` 打印所有任务的栈、`l` 打印各 CPU 的栈，看谁停在拿锁的函数里。自旋锁死锁会触发软死锁检测，打印 "soft lockup" 和卡住的调用栈。
- 追问：互斥锁能在中断里用 trylock 吗？ → 不应该。mutex 有持有者语义，中断上下文没有对应的进程；和中断共享的数据应该一开始就用自旋锁保护。

**Q：workqueue 怎么用，驱动卸载时要注意什么？**

答：把需要睡眠的后续处理封装成一个 work。初始化时 `INIT_WORK()` 绑定回调，中断里 `schedule_work()` 把它排进队列，回调稍后在 kworker 线程里以进程上下文执行，可以拿互斥锁、做 I2C 读写。卸载或 remove 时要先保证不会再有新的调度（关中断源），再调 `cancel_work_sync()` 等正在执行的回调结束，然后才能释放回调里用到的数据。

- 追问：中断来得比 work 处理得快会怎样？ → work 还在排队时再次调度不起作用，多次中断合并成一次回调。所以回调里要把积累的事件一次处理完，比如循环读到硬件 FIFO 空。
- 追问：系统共享队列和专用队列怎么选？ → 回调短、不长时间睡眠就用共享的。回调会长时间阻塞、需要独立优先级，或者要求严格串行，就建专用队列，避免拖住别的驱动的 work。
- 追问：PREEMPT_RT 内核下这些机制有什么变化？ → 中断处理默认全部线程化，`spinlock_t` 变成可睡眠并带优先级继承的锁，软中断也在线程里跑，只有 `raw_spinlock_t` 保持自旋。驱动按规则写的话代码不用改，变化的是延迟特性。

## 6 用户态与内核态数据交互

### 核心结论

- 分工：数据流用 read/write，控制命令用 ioctl，大块数据且高频访问用 mmap，零散的参数用 sysfs，内核主动通知用户用 netlink 或 poll。
- mmap 的本质是让用户进程的页表项指向内核缓冲区所在的同一批物理页。映射建立之后读写就是普通访存，不进内核、不拷贝；代价是同步要自己解决。

### 原理

| 方式 | 数据量 | 每次访问的开销 | 典型用途 |
|---|---|---|---|
| read / write | 中等，字节流 | 1 次系统调用 + 1 次拷贝 | 串口、传感器数据流 |
| ioctl | 小，结构体 | 1 次系统调用 + 参数拷贝 | 配置与控制；V4L2 的全部控制面 |
| mmap | 大 | 建立时 1 次系统调用，之后为 0 | 视频缓冲区、帧缓冲、状态块共享 |
| sysfs | 一个文件一个值，文本 | open + read/write + close | 参数、调试开关，shell 可直接 `cat`/`echo` |
| procfs | 小 | 同上 | 进程信息和内核统计，如 `/proc/interrupts` |
| debugfs | 任意 | 同上 | 纯调试，不承诺接口稳定 |
| netlink | 中等，消息 | socket 收发 | 内核主动上报和网络配置：uevent、`ip link` 配 CAN |

- **ioctl 命令号**：32 位编码，从高到低是方向 2 位、参数大小 14 位、幻数 type 8 位、序号 nr 8 位，用宏生成：`_IO(type, nr)` 无参数，`_IOR` 表示用户从内核读，`_IOW` 表示用户向内核写，`_IOWR` 双向，方向以用户视角为准。驱动的 `unlocked_ioctl` 里先用 `_IOC_TYPE(cmd)` 校验幻数，不认识的命令返回 `-ENOTTY`；arg 是指针时照样要 `copy_from_user`。命令定义放在用户态和内核态共用的头文件里，结构体成员用定长类型。
- **vm_area_struct**：描述进程地址空间里一段连续的虚拟区间，有起止地址、权限标志 `vm_flags`、以页为单位的文件偏移 `vm_pgoff`、页保护属性。mmap 系统调用先由内核找一段空闲虚拟地址建好 vma，再调驱动的 mmap；驱动的任务只是填页表。

驱动里的 mmap（示意代码，带只读限制，5.10 的写法）：

```c
static int demo_mmap(struct file *filp, struct vm_area_struct *vma)
{
    struct demo *d = filp->private_data;
    unsigned long size = vma->vm_end - vma->vm_start;       /* 内核已按页对齐 */

    if (vma->vm_pgoff || size > PAGE_ALIGN(d->size)) return -EINVAL;
    if (vma->vm_flags & VM_WRITE) return -EPERM;            /* 拒绝 PROT_WRITE */
    vma->vm_flags &= ~VM_MAYWRITE;                          /* 堵住之后用 mprotect 改成可写 */
    return remap_pfn_range(vma, vma->vm_start,
                           virt_to_phys(d->buf) >> PAGE_SHIFT, size, vma->vm_page_prot);
}
```

`remap_pfn_range()` 把一段物理页帧一次性映射进 vma。映射以页为单位，所以缓冲区要按页分配（`__get_free_pages` 或 `dma_alloc_coherent`），长度不足一页也占一整页；`vmalloc` 的内存物理不连续，要用 `vmalloc_user` 分配并配 `remap_vmalloc_range`；映射设备寄存器还要加 `pgprot_noncached`。

驱动 mmap 和用户态共享内存用的是同一个 mmap 系统调用，差别在页从哪来：前者映射驱动分配的内核内存或设备内存，内核和硬件也能写入，只读要在驱动里检查 `vm_flags`；后者映射 tmpfs（`/dev/shm`）里的文件页，只有用户进程能写，只读靠读者以 `O_RDONLY` 打开。用户态共享内存的 API 见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"共享内存与mmap"。

驱动把内存映射给用户态有几种做法，区别在页从哪来、页表什么时候建、内核管不管这些页的引用计数：

| 做法 | 适用的内存 | 页表何时建立 | 特点 |
|---|---|---|---|
| `remap_pfn_range()` | 按页帧号给出的连续物理内存：设备寄存器、保留内存、页分配器分出的连续页 | mmap 时一次建完 | vma 被标成裸页帧映射，内核不对这些页做引用计数，生命周期由驱动负责 |
| `vm_insert_page()` | 内核正常分配、有 `struct page` 的单个页 | 调用时建一页 | 内核对页做引用计数，一次一页；多页用 `vm_map_pages()`（5.2 起） |
| `vm_ops->fault` 缺页回调 | 很大或不一定都会被访问的缓冲 | 用户第一次访问到某页时 | mmap 很快，首次访问每页有一次缺页开销 |
| `remap_vmalloc_range()` | `vmalloc_user()` 分配的内存 | mmap 时逐页建完 | 内部就是逐页 `vm_insert_page()`；普通 `vmalloc()` 的内存没有允许映射的标记，会被拒绝 |
| `dma_mmap_coherent()` | `dma_alloc_coherent()` 得到的 DMA 缓冲 | mmap 时 | 由 DMA 层处理该平台上这块内存该怎么映射，V4L2 的缓冲区映射走这条路 |

- **权限标志的两层**：`VM_READ`、`VM_WRITE`、`VM_EXEC` 是这段映射当前的权限；`VM_MAYREAD`、`VM_MAYWRITE`、`VM_MAYEXEC` 是以后用 mprotect 最多能改到的上限。mprotect 申请的权限超出上限时返回 `EACCES`。只读映射要做两件事：当前带 `VM_WRITE` 的请求直接拒绝，同时清掉 `VM_MAYWRITE`。只做前一件，应用可以先只读映射成功，再 mprotect 加上写权限。
- **内核版本差异**：6.3 起 `vma->vm_flags` 不允许直接赋值，要用 `vm_flags_set(vma, 标志)` 和 `vm_flags_clear(vma, 标志)`，上面示例里的那一行在新内核上写成 `vm_flags_clear(vma, VM_MAYWRITE)`。读取标志的写法不变。
- **按页暴露带来的要求**：映射的最小单位是一页，缓冲不足一页时整页都对用户可见。所以共享页要用 `get_zeroed_page()` 或带 `__GFP_ZERO` 的页分配，保证数据之外的部分是 0。`kmalloc` 的内存不能拿来映射：它不保证页对齐，同一页里还有别的内核对象，映射出去就是信息泄露。
- **映射的生命周期**：vma 持有对 `struct file` 的引用，文件又持有模块引用，所以只要还有进程映射着，文件不会 release、模块卸不掉。fork 时子进程复制 vma，映射数量可以多于 open 次数；需要按映射计数时实现 `vm_ops->open` 和 `vm_ops->close`。用 `remap_pfn_range` 时内核不替驱动管页的引用，缓冲只能在确定没有映射之后释放，最稳妥的是放在模块退出函数里。
- **设备内存的页属性**：映射寄存器要 `vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot)`，否则读写被缓存，读到的不是硬件当前值；显存这类只写的大块区域用 `pgprot_writecombine()`。
- **ioctl 的结构体设计**：成员用 `__u32`、`__u64` 这类定长类型，不放 `long` 和指针，手工补齐填充字节，让 32 位和 64 位用户态看到的布局相同，这样 `compat_ioctl` 直接填 `compat_ptr_ioctl` 即可。64 位内核配 32 位用户态的系统上，32 位进程的 ioctl 走的是 `compat_ioctl`，驱动没实现它应用就会得到 `ENOTTY`。结构体里留保留字段并要求为 0，以后扩展不破坏旧应用。
- **用户态直接访问寄存器**：调试时可以对 `/dev/mem` 做 mmap（BusyBox 的 `devmem` 就是这么实现的），按物理地址读写寄存器，前提是内核没有开启对它的限制。正式方案是 UIO：内核里一个很薄的驱动负责映射寄存器和把中断转成 read 事件，其余逻辑放用户态。

一个带校验的 ioctl（示意代码）：

```c
#define DEMO_MAGIC   'D'
struct demo_cfg { __u32 period_ms; __u32 flags; };
#define DEMO_SET_CFG _IOW(DEMO_MAGIC, 1, struct demo_cfg)
#define DEMO_GET_CFG _IOR(DEMO_MAGIC, 2, struct demo_cfg)

static long demo_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
    struct demo *d = f->private_data;
    struct demo_cfg cfg;

    switch (cmd) {
    case DEMO_SET_CFG:
        if (copy_from_user(&cfg, (void __user *)arg, sizeof(cfg))) return -EFAULT;
        if (cfg.period_ms == 0 || cfg.period_ms > 1000) return -EINVAL;
        mutex_lock(&d->lock); d->cfg = cfg; mutex_unlock(&d->lock);
        return 0;
    case DEMO_GET_CFG:
        mutex_lock(&d->lock); cfg = d->cfg; mutex_unlock(&d->lock);
        return copy_to_user((void __user *)arg, &cfg, sizeof(cfg)) ? -EFAULT : 0;
    }
    return -ENOTTY;                              /* 不认识的命令 */
}
```

用缺页回调做映射（示意代码，缓冲由 `vmalloc_user()` 分配）：

```c
static vm_fault_t demo_fault(struct vm_fault *vmf)
{
    struct demo *d = vmf->vma->vm_private_data;
    struct page *page;

    if (vmf->pgoff >= d->npages)
        return VM_FAULT_SIGBUS;                  /* 访问越界，进程收到 SIGBUS */
    page = vmalloc_to_page(d->vbuf + (vmf->pgoff << PAGE_SHIFT));
    get_page(page);                              /* 这次映射持有一个引用 */
    vmf->page = page;                            /* 交给内核去填页表 */
    return 0;
}
static const struct vm_operations_struct demo_vm_ops = { .fault = demo_fault };
/* mmap 回调里只做长度和权限检查，然后设置 vma->vm_ops 和 vma->vm_private_data */
```

内核写、用户读的共享页没有系统调用做边界，一致性靠序号协议：页首放一个 32 位序号，写者更新前加一（变奇数）、更新后再加一（变偶数），读者在拷贝前后各读一次序号。两端各实现一半（示意代码，`tmp` 已由 `copy_from_user` 拷入并校验）：

```c
/* 内核写端：进程上下文，区间内只有内存操作 */
preempt_disable();
WRITE_ONCE(pg->seq, pg->seq + 1);                /* 奇数：正在写 */
smp_wmb();                                       /* 序号的写先于数据的写被别的核看到 */
memcpy(pg->data, tmp, sizeof(pg->data));
smp_wmb();
WRITE_ONCE(pg->seq, pg->seq + 1);                /* 偶数：写完 */
preempt_enable();

/* 用户读端：只读映射，不写任何共享状态 */
for (int i = 0; i < MAX_RETRY; i++) {
    uint32_t s1 = atomic_load_explicit(&pg->seq, memory_order_acquire);
    if (s1 & 1) continue;                        /* 写者正在更新 */
    memcpy(&local, pg->data, sizeof(local));     /* 先整块拷到本地 */
    atomic_thread_fence(memory_order_acquire);
    if (s1 == atomic_load_explicit(&pg->seq, memory_order_relaxed))
        return 0;                                /* 前后序号相同：local 是完整的一帧 */
}
return -1;                                       /* 超过重试上限：沿用上一帧 */
```

### 项目落点

- AIRS：状态数据共享接口把整帧状态经 mmap 暴露为只读共享内存，多个进程各自映射后直接读，读取不产生拷贝和系统调用。帧布局与一致性方案见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md)。
- 智能园艺：V4L2 采集用 mmap 方式拿帧，原理相同，见本文"8 V4L2与MIPI CSI"。
- AIRS 驱动层面的追问分四处：映射方式的取舍见 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 的"mmap 实现 remap_pfn_range 与 vm_insert_page"，只读的两层保证和验证办法见"只读映射的强制与验证"，序号协议见"顺序锁原理与撕裂帧"，和用户态共享内存、管道、套接字的比较见"和 shm_open 管道 套接字对比"。

### 面试题

**Q：用户态和内核态交换数据有哪些方式，各自什么时候用？**

答：按数据特征分。连续的数据流用 read/write；配置和控制命令用 ioctl，一条命令带一个结构体；数据块大、访问频繁、不想每次拷贝就用 mmap；零散的参数和状态用 sysfs，一个文件一个值，脚本就能读写；需要内核主动通知用户态，用 netlink，或者让应用 poll 设备节点。procfs 现在主要留给进程信息，新驱动不往里加东西。

- 追问：ioctl 命令号为什么不直接用 0、1、2？ → 不同驱动的命令值会重复，发错设备时会被当成合法命令执行；用 `_IOR/_IOW` 宏把幻数、方向、参数大小编进去，发错设备会因幻数不符被拒绝。

**Q：mmap 为什么比 read 快，为什么说它是零拷贝？** ★

答：read 每次都要陷入内核，再由 `copy_to_user` 把数据从内核缓冲区拷到用户缓冲区；mmap 只在建立映射时进一次内核，把内核缓冲区的物理页填进用户进程的页表，之后用户访问这段地址直接命中那批物理页，没有系统调用，也没有第二份数据。数据量越大、访问越频繁，差距越明显。

- 追问：mmap 有什么代价？ → 建立和撤销映射要改页表、刷 TLB，小数据偶尔读一次反而不划算；另外没有系统调用做边界，读写同步要自己设计。
- 追问：读写并发怎么保证读到的是完整一帧？ → 常用两种办法。一是序号法：写者更新前后各把序号加一，读者读之前和之后各取一次序号，不相等或为奇数就重读；二是双缓冲，写完整帧后只切换一个索引。

**Q：驱动里的 mmap 怎么实现，怎么做成只读？**

答：实现 `file_operations.mmap`，拿到内核建好的 vma 后检查偏移和长度，再用 `remap_pfn_range()` 把缓冲区的物理页帧号映射到 `vma->vm_start` 开始的区间。只读要做两处：`vm_flags` 带 `VM_WRITE` 的请求直接拒绝，同时清掉 `VM_MAYWRITE`，否则应用可以先只读映射、再用 mprotect 改成可写。

- 追问：应用 mmap 的长度不是页的整数倍会怎样？ → 内核向上取整到页边界，驱动看到的区间一定页对齐；offset 不是页大小的整数倍则直接 EINVAL。
- 追问：用户态共享内存怎么做只读？ → 读者用 `O_RDONLY` 打开，内核本身就会拒绝对它做 `MAP_SHARED` 加 `PROT_WRITE` 的映射。

**Q：remap_pfn_range、vm_insert_page、缺页回调这几种映射方式怎么选？** ★

答：看内存的来源和大小。`remap_pfn_range` 按页帧号映射一段连续物理内存，一次调用建完全部页表，最初是给设备寄存器和保留内存这类没有页结构管理的内存用的，内核不对这些页做引用计数。`vm_insert_page` 映射的是内核正常分配的页，一次一页，内核会计引用，映射普通内核页时它更规范。缺页回调是惰性的，mmap 时不建页表，用户访问到哪一页才填哪一页，适合很大或不一定全部访问的缓冲。`vmalloc` 的内存物理上不连续，不能用一次 `remap_pfn_range` 覆盖，用 `remap_vmalloc_range`，并且分配时要用 `vmalloc_user`。只有一两页、又希望读者首次访问没有缺页延迟时，前两种都合适。

- 追问：缺页回调里要做什么？ → 根据 `vmf->pgoff` 算出是缓冲里的第几页，找到对应的 `struct page`，`get_page()` 加一次引用后赋给 `vmf->page` 返回 0；越界返回 `VM_FAULT_SIGBUS`。
- 追问：为什么 kmalloc 的内存不适合映射？ → 映射以整页为单位，`kmalloc` 的对象不保证页对齐，所在的页里还有别的内核数据，映射出去等于把它们一起暴露给用户态。要映射就用页分配器分整页并清零。
- 追问：DMA 缓冲区怎么映射？ → 用 `dma_mmap_coherent()`，把分配时得到的内核虚拟地址和总线地址交给它。不同平台上这块内存可能来自 CMA、可能经过 IOMMU，不能自己假设它的物理页帧号。

**Q：VM_WRITE 和 VM_MAYWRITE 有什么区别，做只读映射为什么两个都要处理？** ★

答：`VM_WRITE` 表示这段映射现在可写，`VM_MAYWRITE` 表示以后允许通过 mprotect 改成可写。驱动的 mmap 回调里检查到 `VM_WRITE` 就返回错误，挡住的是直接带 `PROT_WRITE` 的映射请求；但应用可以先用 `PROT_READ` 映射成功，再调 mprotect 申请写权限，内核只拿申请的权限和 `VM_MAY*` 上限比较，所以还必须把 `VM_MAYWRITE` 清掉，mprotect 才会返回 `EACCES`。

- 追问：这段代码在新内核上能直接编译吗？ → 6.3 以后不能直接写 `vma->vm_flags`，改成 `vm_flags_clear(vma, VM_MAYWRITE)`。树外模块可以用内核版本宏分两种写法。
- 追问：怎么验证只读真的生效？ → 写一个专门违反规则的测试：带 `PROT_WRITE` 映射应失败；只读映射后 mprotect 加写应返回 `EACCES`；对只读映射直接写内存应收到段错误。
- 追问：私有映射加可写呢？ → `MAP_PRIVATE` 加 `PROT_WRITE` 的请求 `vm_flags` 里同样带 `VM_WRITE`，按同一条规则拒绝即可。

**Q：内核和用户态共享一页数据，读者怎么保证拿到的是完整的一帧？** ★

答：用序号协议，也就是顺序锁的思路。共享页开头放一个序号：写者更新前把它加一变成奇数，写完再加一变回偶数；读者先读序号，是奇数说明正在写，稍后重试；是偶数就把数据整块拷到本地，再读一次序号，两次相同说明拷贝期间没有被写过，本地这份可用，不同就丢掉重读。读者全程不写共享页，所以可以是只读映射，读者数量也不影响写者。

- 追问：为什么要加内存屏障，序号还要用原子读？ → arm64 是弱内存序，不加屏障的话别的核可能先看到数据的修改、后看到序号变奇数。读端如果用普通变量，编译器看到两次读同一地址中间没有写，可能合并成一次，比较就恒成立。
- 追问：拷出来的数据在校验序号之前能用吗？ → 不能。校验通过之前它可能半新半旧，拿其中的字段做数组下标就可能越界。先拷贝、再校验、通过后才使用。
- 追问：写者在序号为奇数时被打断很久怎么办？ → 读者会一直重试，所以写端在更新区间里关抢占，并且区间内只做内存拷贝；可能睡眠的 `copy_from_user` 放在区间之前。读端设重试上限，超过就沿用上一帧。
- 追问：数据里能放指针吗？ → 不能。指针指向的内容不在这次整块拷贝和校验的范围里，而且内核地址对用户态没有意义。共享页里只放定长的数值结构。

**Q：ioctl 的参数结构体怎么设计，32 位应用和 64 位内核之间有什么坑？**

答：结构体只用定长类型，手工对齐，不放指针和 `long`。命令号用 `_IOW`、`_IOR` 宏生成，它把结构体大小编码进去；32 位和 64 位下结构体大小不同的话，两边算出的命令号就不一样，驱动根本认不出来。布局相同的前提下，64 位内核里驱动把 `compat_ioctl` 指向 `compat_ptr_ioctl`，32 位进程的调用就能正常分发。

- 追问：哪些写法会导致两边布局不同？ → 成员里有 `long`、指针、`size_t`；或者 `__u64` 前面有奇数个 `__u32`：x86 的 32 位用户态把 64 位成员按 4 字节对齐，和 64 位内核不同；ARM 上两边都按 8 字节对齐，但为了可移植仍然补一个显式的填充成员。
- 追问：必须传一块变长数据怎么办？ → 结构体里放 `__u64` 存用户指针再加一个长度字段，驱动里用 `u64_to_user_ptr()` 转回来，长度先校验上限，再 `copy_from_user`。
- 追问：ioctl 里要不要检查权限？ → 改变硬件状态的命令应该检查文件是不是以写方式打开（`f->f_mode & FMODE_WRITE`），特权操作再用 `capable()` 检查能力。

**Q：调试时想直接读写一个寄存器，不写驱动行不行？**

答：可以，通过 `/dev/mem`。打开它，以寄存器所在页的物理地址为偏移做 mmap，就能在用户态按地址读写，板子上的 `devmem`（Rockchip 系统里还有 `io` 命令）就是这样实现的。用来确认引脚复用、时钟门控、外设状态寄存器很方便。它只适合调试：没有互斥，和内核驱动同时写同一个寄存器会互相覆盖；产品内核通常限制或关闭这个接口。

- 追问：映射寄存器和映射普通内存有什么不同？ → 页属性要设成不缓存，访问必须按寄存器宽度读写；有些寄存器读一次就清状态，不能随手整块 dump。
- 追问：用户态驱动的正式做法是什么？ → UIO 框架或者子系统提供的用户态接口，比如 `spidev`、`i2c-dev`、GPIO 字符设备。优点是崩溃只影响一个进程，缺点是中断响应要多经过一次调度。

## 7 SocketCAN

### 核心结论

- SocketCAN 把 CAN 控制器做成网络设备（`can0`），应用用 socket 接口收发 `struct can_frame`，一次 read 或 write 恰好是一帧。
- 相比字符设备方式的好处：多个进程能同时使用同一个接口、内核统一做过滤和排队、天然支持 poll/epoll、应用代码与控制器型号无关、`ip` 和 can-utils 等工具现成可用。
- 波特率、启停、Bus-Off 自动恢复都通过 `ip link` 配置，不写在应用代码里。write 成功只表示帧进了发送队列，队列满时返回 ENOBUFS。

### 原理

```
应用：socket(PF_CAN, SOCK_RAW, CAN_RAW)、candump、cansend
────────────────── 系统调用 ──────────────────
PF_CAN 协议族：CAN_RAW（原始帧）、CAN_BCM（周期发送）、ISO-TP、J1939
af_can 核心：维护接收过滤表，按 (can_id, mask) 把每一帧分发给订阅它的 socket
────────────────── net_device 接口，数据载体是 sk_buff ──────────────────
CAN 控制器驱动：can0（片上控制器、SPI 转 CAN、USB 转 CAN）、vcan0（虚拟）
  发送：ndo_start_xmit 把帧写进硬件发送邮箱        接收：中断里取帧，封装成 skb 上送
CAN 控制器 → 收发器 → CAN_H / CAN_L
```

常用命令（数值为示例，项目实际配置见项目文档）：

```bash
ip link set can0 down                                   # 改参数前必须先 down
ip link set can0 type can bitrate 500000 restart-ms 100 # 波特率；Bus-Off 后 100 ms 自动重启
ip link set can0 txqueuelen 1000 && ip link set can0 up # 发送队列长度默认只有 10
ip -details -statistics link show can0                  # 控制器状态、收发错误计数、丢帧统计
candump can0,100:700                                    # 抓包并按 id:mask 过滤
cansend can0 123#1122334455667788                       # 发一帧标准帧
modprobe vcan && ip link add dev vcan0 type vcan        # 虚拟接口，没有硬件时测试用
```

收发的最短代码（示意，省略返回值检查，ID 为举例）：

```c
int s = socket(PF_CAN, SOCK_RAW, CAN_RAW);
struct ifreq ifr = {0};
strncpy(ifr.ifr_name, "can0", IFNAMSIZ - 1);
ioctl(s, SIOCGIFINDEX, &ifr);                              /* 接口名 → 接口索引 */
struct sockaddr_can addr = { .can_family = AF_CAN, .can_ifindex = ifr.ifr_ifindex };
bind(s, (struct sockaddr *)&addr, sizeof(addr));           /* 索引填 0 表示接收所有 CAN 接口 */

struct can_filter flt = { .can_id = 0x100, .can_mask = 0x700 };       /* 只收 0x100–0x1FF */
setsockopt(s, SOL_CAN_RAW, CAN_RAW_FILTER, &flt, sizeof(flt));

struct can_frame tx = { .can_id = 0x123, .can_dlc = 2, .data = { 0x11, 0x22 } };
write(s, &tx, sizeof(tx));                                 /* 返回 -1 且 errno 为 ENOBUFS：队列满 */

struct can_frame rx;
if (read(s, &rx, sizeof(rx)) == sizeof(rx)) {              /* 一次 read 恰好一帧 */
    if (rx.can_id & CAN_ERR_FLAG)      { /* 错误帧，需先设置 CAN_RAW_ERR_FILTER 才收得到 */ }
    else if (rx.can_id & CAN_EFF_FLAG) { /* 扩展帧，ID = rx.can_id & CAN_EFF_MASK */ }
    else                               { /* 标准帧，ID = rx.can_id & CAN_SFF_MASK */ }
}
```

- **帧结构**：`can_frame` 共 16 字节，`can_id` 的最高三位是标志（bit31 扩展帧 EFF、bit30 远程帧 RTR、bit29 错误帧 ERR），低 29 位是 ID，`can_dlc` 是数据长度 0–8。CAN FD 用 72 字节的 `canfd_frame`，`len` 为 0–64，`flags` 里有速率切换位 BRS。启用要两步：接口上 `ip link set can0 type can bitrate 500000 dbitrate 2000000 fd on`，socket 上 `setsockopt(CAN_RAW_FD_FRAMES)`；之后按 `sizeof(struct canfd_frame)` 去读，返回 16 是经典帧，返回 72 是 FD 帧。
- **过滤器**：匹配条件是 `收到的 can_id & mask == 过滤器 can_id & mask`，一个 socket 可以设多条，条与条之间是"或"。过滤发生在内核的分发阶段，不匹配的帧不会进这个 socket 的接收队列，也不会唤醒进程。只发不收的 socket 可以设一个长度为 0 的过滤器。
- **错误与 Bus-Off**：控制器按错误计数在三个状态间转移：error-active → error-passive（任一计数超过 127）→ bus-off（发送错误计数超过 255），进入 bus-off 后脱离总线，既不发也不收。`restart-ms` 非零时驱动在该时间后自动重启控制器；默认是 0，要手动 `ip link set can0 type can restart`。应用用 `CAN_RAW_ERR_FILTER` 订阅错误帧，就能在 read 里收到 `CAN_ERR_BUSOFF`、`CAN_ERR_ACK` 这类事件。错误计数规则见 [04_通信协议](04_通信协议.md) 的"CAN与CAN FD"。
- **发送队列与 ENOBUFS**：write 的路径是 socket → 接口的发送队列（长度 txqueuelen）→ 驱动 → 硬件邮箱。以 1 Mbps 为例，8 字节标准帧连同位填充约 130 位，每秒最多发 7000 多帧；应用突发写入超过总线速度，或者总线上没有节点应答导致帧一直重发，默认只有 10 帧的队列马上堆满，此时 write 不阻塞，立即返回 ENOBUFS。对策：加大 txqueuelen 吸收突发，应用层限速并有限次重试；持续出现就去查总线为什么发不出去。
- **回环与测试**：`CAN_RAW_LOOPBACK` 默认开启，本机发出的帧会回送给同一接口上的其它 socket，本机多个进程之间也像在同一条总线上；`CAN_RAW_RECV_OWN_MSGS` 默认关闭，发送者自己收不到自己的帧。vcan 是纯软件接口，配合回环可以在没有硬件的机器上跑通整套收发逻辑。

驱动侧的几件事（按原理掌握，用来解释应用层看到的现象）：

- **设备对象**：CAN 控制器驱动用 `alloc_candev()` 分配一个 `net_device`，私有数据开头是 `struct can_priv`。驱动在里面填控制器时钟频率、位时序各段的取值范围（`bittiming_const`）、支持的控制模式，以及 `do_set_mode`、`do_get_berr_counter` 这些回调，再 `register_candev()`。片上控制器本身是 platform 设备，由设备树节点触发 probe。
- **网络设备驱动的共性**：CAN 驱动是网络设备驱动的一个特例。所有网卡类驱动都是这套结构：一个 `net_device` 代表接口，`net_device_ops` 里的 `ndo_open`、`ndo_stop`、`ndo_start_xmit` 是上层调下来的入口，数据包的载体是 `sk_buff`，收包用 NAPI 把"每包一次中断"变成"中断触发后轮询一批"。以太网驱动多出来的是 PHY 管理和链路状态上报，CAN 驱动多出来的是位时序和错误状态机。
- **位时序谁来算**：`ip link` 只给 `bitrate` 时，内核的 can-dev 层根据控制器时钟和各段范围算出分频和各段长度，采样点默认按波特率取：500 kbps 及以下 87.5%，高于 500 kbps 取 80%，高于 800 kbps 取 75%。也可以显式给 `sample-point`，或者直接给 `tq`、`prop-seg`、`phase-seg1`、`phase-seg2`、`sjw`。两端采样点差得多时，线长一点就会出间歇性错误帧，所以要用 `ip -details link show` 核对实际生效的值。
- **发送路径与流控**：`write` → 协议层 → 接口的排队规则（长度 txqueuelen）→ 驱动的 `ndo_start_xmit()` 把帧写进硬件发送邮箱。邮箱用完时驱动调 `netif_stop_queue()`，之后的帧停在排队规则里；发送完成中断里驱动调 `netif_wake_queue()` 放行。总线发不出去（没人应答、总线断开）时邮箱一直不空，队列停着，排队规则被写满，应用就开始收到 ENOBUFS。
- **回环的时机**：驱动发送时用 `can_put_echo_skb()` 把帧留一份，发送完成中断里 `can_get_echo_skb()` 才把它送回协议栈。所以本机其它 socket 看到这一帧的时刻是它真正发上总线之后，顺序和总线上一致。
- **接收路径**：控制器中断 → 驱动从硬件 FIFO 取帧，`alloc_can_skb()` 封装成 skb 上送 → af_can 的 `can_rcv()` 按接口和 ID 查接收者表 → 每个匹配的 socket 得到 skb 的一份克隆，进各自的接收队列 → 唤醒 read 或 epoll。硬件 FIFO 来不及取会丢帧，计入 `rx_over_errors`；socket 队列满丢的帧计入该 socket 的丢弃计数，两者位置不同。
- **错误通知**：驱动检测到控制器状态变化时自己构造一个带 `CAN_ERR_FLAG` 的"错误报文帧"上送，数据区里是错误类别。它不是总线上真实存在的帧。进入 bus-off 时驱动调 `can_bus_off()`，设置了 `restart-ms` 的话由 can-dev 层定时重启控制器，并上送一条 `CAN_ERR_RESTARTED`。

应用侧的补充：

- **过滤器的一个坑**：掩码只写 `0x7FF` 时，低 11 位相同的扩展帧也会匹配。只想收标准帧 0x123，掩码要写成 `CAN_SFF_MASK | CAN_EFF_FLAG | CAN_RTR_FLAG`，把标志位也纳入比较。`can_id` 里或上 `CAN_INV_FILTER` 表示取反匹配；多条过滤器默认是"或"，`CAN_RAW_JOIN_FILTERS` 改成"与"。
- **接收时间戳**：打开 `SO_TIMESTAMP` 后用 `recvmsg` 收帧，控制消息里带一个 `struct timeval`，是内核收到这一帧时打的戳，不含用户线程被调度的延迟；`SO_TIMESTAMPNS` 给纳秒精度，控制器支持时 `SO_TIMESTAMPING` 能拿到硬件时间戳。不想用 `recvmsg` 也可以在 `read` 之后紧跟 `ioctl(s, SIOCGSTAMP, &tv)` 取最近一帧的时间。
- **帧的来源标志**：`recvmsg` 返回的 `msg_flags` 里，`MSG_DONTROUTE` 表示这一帧是本机发出后回环来的，`MSG_CONFIRM` 表示它是本 socket 自己发的那一帧的发送确认（要先打开 `CAN_RAW_RECV_OWN_MSGS`）。后者可以当作"这一帧确实上了总线"的通知。
- **控制器模式**：`loopback on` 是控制器内部回环，发出的帧自己收回，不需要总线上有别的节点应答，单板自测用；`listen-only on` 只收不发，连应答位和错误帧都不发，旁路抓包时不干扰总线。
- **其它协议**：`CAN_BCM` 由内核定时周期发送，并能监测某个 ID 的内容变化和超时，周期比用户态定时器准；`CAN_ISOTP` 在内核里实现 ISO 15765-2 的分段传输，5.10 进入主线；`CAN_J1939` 用于商用车协议。
- **结构体的版本差异**：5.11 起 `struct can_frame` 的长度成员改名为 `len`，`can_dlc` 作为同一位置的别名保留，老代码仍能编译。

常用的调试命令（接口名和数值为举例）：

```bash
ip link set can0 type can bitrate 500000 sample-point 0.875   # 显式指定采样点
ip link set can0 type can loopback on        # 控制器内部回环，单节点自测
ip link set can0 type can listen-only on     # 只听，不发应答和错误帧
candump -t d can0,0:0,#FFFFFFFF              # 数据帧和错误帧都显示，-t d 打印帧间隔
candump -l can0                              # 记录到 candump-日期.log
canplayer -I candump-xxx.log vcan0=can0      # 把 can0 上录的帧按原时间间隔回放到 vcan0
canbusload can0@500000 -r -b -c              # 按给定波特率统计负载率
cangen vcan0 -g 1 -I 123 -L 8                # 每 1 ms 发一帧，做压力测试
```

带时间戳的接收（示意代码）：

```c
int on = 1;
struct timeval tv;
setsockopt(s, SOL_SOCKET, SO_TIMESTAMP, &on, sizeof(on));

struct can_frame cf;
char ctrl[CMSG_SPACE(sizeof(struct timeval))];
struct iovec iov = { .iov_base = &cf, .iov_len = sizeof(cf) };
struct msghdr msg = { .msg_iov = &iov, .msg_iovlen = 1,
                      .msg_control = ctrl, .msg_controllen = sizeof(ctrl) };

if (recvmsg(s, &msg, 0) == sizeof(cf)) {
    for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c))
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMP)
            memcpy(&tv, CMSG_DATA(c), sizeof(tv));      /* 内核收到这一帧的时刻 */
    if (msg.msg_flags & MSG_DONTROUTE) { /* 本机其它 socket 发出后回环来的帧 */ }
}
```

负载率的估算：`负载率 = Σ(每类帧的位数 × 每秒帧数) / 波特率`。8 字节标准帧含帧间隔是 111 位，位填充最坏再加 24 位，估算时按 130 位取；`canbusload` 做的就是这件事，它按收到的每一帧的长度估位数再除以命令行给的波特率。周期性控制总线一般把平均负载率控制在 30% 到 50% 以下，给突发和重发留余量。

### 项目落点

AIRS 里我在 RK3588 上基于 SocketCAN 开发通信中间件，向上提供指令组包、解包和状态异步回调，ROS 驱动节点在它之上做话题与 CAN 帧的双向转换。帧定义、接口划分和线程结构见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md)。

驱动层面的追问在 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 里分四处：帧语义和时间戳见"SocketCAN 原始套接字与 can_frame"，过滤、错误帧、回环和 ENOBUFS 见"内核过滤 错误帧 回环与发送队列"，线程模型见"epoll 线程模型与回调设计"，can-utils 的用法见"candump cansend 与总线状态"。

### 面试题

**Q：Linux 为什么把 CAN 做成网络设备，不做成字符设备？**

答：因为 CAN 是广播式的报文总线，和网络的模型一致：一帧上线，所有关心它的接收者都应该收到。字符设备是"一个 fd 独占一个字节流"的模型，多个进程要同时收同一接口的帧，就得各家驱动自己造一套分发，接口也各不相同。做成网络设备后，排队、过滤、多 socket 分发、poll 都复用网络协议栈，应用代码与控制器型号无关。

- 追问：它和 TCP/IP 协议栈是什么关系？ → 并列关系。PF_CAN 是独立的协议族，共用 socket 接口层和 net_device、sk_buff 这些基础设施，不经过 IP 层。

**Q：用 SocketCAN 收发一帧的编程流程是什么？** ★

答：五步。`socket(PF_CAN, SOCK_RAW, CAN_RAW)` 创建套接字；用 `ioctl(SIOCGIFINDEX)` 把接口名换成接口索引；填 `sockaddr_can` 后 bind 到这个接口；可选地用 setsockopt 设过滤器；之后对 `struct can_frame` 做 read 和 write。波特率不在代码里设，由 `ip link` 在接口 up 之前配好。

- 追问：扩展帧怎么发？ → `can_id` 里或上 `CAN_EFF_FLAG`，低 29 位放 ID；接收时先判这个标志再用对应的掩码取 ID。
- 追问：总线进入 Bus-Off 怎么处理？ → 链路层用 `restart-ms` 自动重启控制器；应用层订阅错误帧，收到 `CAN_ERR_BUSOFF` 就上报并把相关设备标记离线。自动重启只保证能恢复，根因要查波特率和采样点是否一致、终端电阻、收发器和线束。

**Q：接收是怎么做成异步的，为什么不用一个线程阻塞 read？**

答：把 CAN socket 设成非阻塞交给 epoll，接收线程阻塞在 `epoll_wait` 上，有帧到达才被唤醒，循环 read 到 EAGAIN，再按帧 ID 找到对应的处理函数回调给上层。相比裸的阻塞 read，epoll 可以在同一个线程里同时等多个接口和一个用于通知退出的 eventfd，退出时不用靠关 fd 或发信号去打断 read。我在 AIRS 中间件里的状态异步回调就是这个结构，epoll 本身见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"IO模型与epoll"。

- 追问：回调里能做耗时操作吗？ → 不该做。回调跑在接收线程里，耗时会让后面的帧堆在 socket 接收缓冲区里直到溢出丢帧；重活放到别的线程。
- 追问：怎么知道有没有丢帧？ → `ip -s link show can0` 看 RX dropped 和 overrun；socket 层可以开 `SO_RXQ_OVFL` 拿到本 socket 的丢弃计数；必要时加大 `SO_RCVBUF`。

**Q：write 返回成功到这一帧真正出现在总线上，中间经过了什么？**

答：经过排队、驱动、硬件三个环节。write 把帧交给协议层后进入接口的发送队列就返回了；内核随后调驱动的发送函数，把帧写进控制器的发送邮箱；控制器等总线空闲、参与仲裁、发出并等到应答，才算发送成功，然后产生发送完成中断。驱动在这个中断里更新统计、把回环副本送回协议栈、重新放行队列。所以 write 成功只说明"排上队了"，对方收没收到要靠应用层应答。

- 追问：邮箱满了驱动怎么办？ → 调 `netif_stop_queue()` 让上层暂停往下送，帧留在发送队列里；发送完成中断里再 `netif_wake_queue()`。队列长度是 txqueuelen，CAN 接口默认只有 10。
- 追问：什么情况下会一直发不出去？ → 总线上没有别的节点应答、收发器或线断了、波特率不一致。控制器不断重发同一帧，邮箱不空，队列堵住，应用很快收到 ENOBUFS。只有自己一个节点时错误计数涨到被动错误状态就停住，不会进 bus-off，规则见 [04_通信协议](04_通信协议.md) 的"CAN与CAN FD"。
- 追问：想确认某一帧确实发上了总线怎么做？ → 打开 `CAN_RAW_RECV_OWN_MSGS`，自己发的帧在发送完成后会回到本 socket，`recvmsg` 的 `msg_flags` 带 `MSG_CONFIRM`。它证明帧上了总线并被应答，证明不了对方应用处理了它。

**Q：内核收到一帧之后是怎么分给各个 socket 的，过滤器有什么容易写错的地方？**

答：驱动把帧封装成 skb 上送，af_can 层按接收接口和 `can_id` 查一张接收者表，表里是每个 socket 注册的过滤条件；每个匹配的 socket 得到一份克隆放进自己的接收队列。过滤在这一步完成，不匹配的 socket 不会被唤醒。容易错的是掩码：比较的是整个 32 位 `can_id`，包含扩展帧和远程帧标志位，掩码只写 `0x7FF` 的话，ID 低 11 位相同的扩展帧也能通过。要严格只收某个标准帧，掩码里要带上 `CAN_EFF_FLAG` 和 `CAN_RTR_FLAG`。

- 追问：过滤器和 MCU 上的硬件过滤器有什么不同？ → 位置不同。MCU 的过滤在控制器硬件里，不匹配的帧不进 FIFO、不产生中断；SocketCAN 的过滤是内核里的软件比较，每一帧照样进中断，省掉的只是克隆和唤醒用户线程。
- 追问：两个进程都打开 can0，会不会抢帧？ → 不会。每个匹配的 socket 各得一份，这是做成网络设备的好处之一。
- 追问：怎么收错误帧？ → 用 `CAN_RAW_ERR_FILTER` 设置关心的错误类别掩码，读到的帧 `can_id` 带 `CAN_ERR_FLAG`，类别在 `can_id` 的低位和数据区里。

**Q：想测量一帧从发出到收到应答的延迟，时间戳怎么取才准？**

答：收的一侧用内核时间戳，不在 `read` 返回之后取时间。打开 `SO_TIMESTAMP`，改用 `recvmsg` 收帧，从控制消息里取出内核收到这一帧时打的时间。在用户态 `read` 之后再 `clock_gettime`，得到的时刻里混进了接收线程被唤醒和调度的延迟，系统负载高时能差出毫秒级。发的一侧同理，用 `MSG_CONFIRM` 那一帧的时间戳作为发出时刻，比 `write` 返回的时刻准。

- 追问：这个时间戳是哪个时钟？ → 系统的墙上时钟，会被对时调整。只做差值的话影响不大；要和单调时钟的数据对齐，就在同一时刻各取一次两种时钟算出偏移。
- 追问：还能更准吗？ → 控制器带硬件时间戳的，用 `SO_TIMESTAMPING` 取硬件打的戳，连中断延迟都排除了。精度要求到微秒级才需要。

**Q：没有硬件，或者手上只有一块板，怎么测 CAN 程序？**

答：三种办法。没有硬件时加载 vcan 模块建虚拟接口，程序开在它上面，另一头用脚本、`cangen` 或 `canplayer` 扮演对端；回环默认是开的，同一接口上的 socket 互相能收到。有现场录下来的日志就用 `canplayer` 按原时间间隔回放，做回归测试。只有一块板时把控制器设成 `loopback on`，发出的帧在控制器内部回到接收端，不需要别的节点应答，可以验证从应用到驱动的整条路径。

- 追问：vcan 测不出什么问题？ → 一切和物理层、控制器有关的：仲裁、应答、错误帧、bus-off、发送队列堵塞、波特率和采样点。这些要上真实总线，并且故意制造故障（拔线、短接、改波特率）来测。
- 追问：单节点不开回环直接发会怎样？ → 没有节点应答，每一帧都产生应答错误并自动重发，`ip -s -d link show` 里发送错误计数涨到 128 进入被动错误状态后停住，应用侧表现为发送队列堵满。

**Q：总线负载率怎么算，多少算高？**

答：负载率是总线被帧占用的时间比例，等于每秒发出的总位数除以波特率。先算每帧位数：8 字节标准帧含帧间隔 111 位，加上位填充按 130 位估；再乘以每类帧的发送频率求和。例如 500 kbps 的总线上有 10 个 ID 各以 100 Hz 发 8 字节帧，就是 `10 × 100 × 130 = 130000` 位每秒，负载率 26%。运行中用 `canbusload can0@500000` 直接看。周期性的控制总线，平均负载超过一半就要警惕：低优先级的帧等待时间变长，一有错误重发就更堵。

- 追问：负载率高了怎么降？ → 降低非关键状态帧的频率、把几个小帧合并成一帧、提高波特率，或者把不同功能分到两路总线。
- 追问：负载率不高但偶尔延迟很大，可能是什么？ → 高优先级帧成串出现时低优先级帧要一直让；或者有节点在不断重发错误帧。看 `candump -t d` 的帧间隔和 `ip -s -d` 的错误计数。

**Q：如果让你写一个 CAN 控制器驱动，要实现哪些东西？**

答：按原理掌握，项目里用的是 SDK 现成的控制器驱动，我做的是它之上的中间件。框架是固定的：probe 里映射寄存器、拿时钟和中断，`alloc_candev()` 分配设备并填 `can_priv`（时钟频率、位时序范围、模式回调），设置 `netdev_ops` 后 `register_candev()`。要实现的回调主要是四个：open 里启动控制器并申请中断；stop 里停止；`ndo_start_xmit` 把一帧写进发送邮箱，满了就停队列；`do_set_bittiming` 把内核算好的位时序写进寄存器。中断处理里分三路：接收帧上送、发送完成后唤醒队列、错误状态变化时上报错误报文帧并处理 bus-off。

- 追问：收帧放在硬中断里还是下半部？ → 通常硬中断里只确认中断，真正取帧放在 NAPI 的轮询函数里，高负载时自动从中断驱动变成轮询，避免每帧一次中断。
- 追问：SPI 转 CAN 的芯片有什么不同？ → 寄存器访问变成了 SPI 传输，会睡眠，所以中断必须线程化，发送也要放到工作队列里做；延迟比片上控制器大。

## 8 V4L2与MIPI CSI

### 核心结论

- 应用层的 V4L2 就是对 `/dev/videoX` 的一组 ioctl，核心是缓冲区队列：QBUF 把空缓冲交给驱动，DQBUF 取回填好的那个。mmap 方式下缓冲区由驱动分配并映射到用户空间，取帧只是交换缓冲区的所有权，图像数据不拷贝。
- 内核里分三种对象：`video_device` 是数据流节点，`v4l2_subdev` 对应链路上每个硬件模块，media controller 把它们按 pad 和 link 连成拓扑。
- MIPI CSI-2 是 1 条时钟 lane 加 1–4 条数据 lane；每 lane 速率由分辨率、帧率、位深和 lane 数决定，设备树里的 lane 配置必须和 sensor 寄存器配置一致。

### 原理

应用层采集流程：

```
open("/dev/video0", O_RDWR)
VIDIOC_QUERYCAP         确认是采集设备、支持流式 IO，区分单平面还是多平面接口
VIDIOC_S_FMT            设分辨率和像素格式；驱动可能改成它支持的值，要读回来核对
VIDIOC_REQBUFS          申请 N 个缓冲区，memory 选 V4L2_MEMORY_MMAP，常用 4 个
VIDIOC_QUERYBUF + mmap  逐个查询长度和偏移，映射到用户空间
VIDIOC_QBUF × N         全部入队
VIDIOC_STREAMON         开始出流
  循环：poll 等可读 → VIDIOC_DQBUF 取出一帧（index、bytesused、timestamp、sequence）
        → 处理 → VIDIOC_QBUF 把这个缓冲区还回去
VIDIOC_STREAMOFF → munmap → close
```

- **缓冲区队列**：每个缓冲区在三个位置之间流转：应用手里 → QBUF 进入驱动的输入队列 → 硬件写满一帧后移到输出队列 → DQBUF 回到应用手里，内核侧由 videobuf2 统一实现。应用没及时还回缓冲区时输入队列变空，新来的帧没地方写，驱动只能丢弃，表现为 `sequence` 不连续。
- **多平面与 NV12**：NV12 是 YUV420 的半平面格式，先是 W×H 字节的 Y，再是 W×H/2 字节的 UV 交错数据，一帧共 W×H×1.5 字节，1920×1080 约 3.1 MB。Rockchip 的采集节点使用多平面接口（缓冲类型 `V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE`），长度和偏移要从 `v4l2_buffer.m.planes[]` 里取；`V4L2_PIX_FMT_NV12` 在多平面接口下仍然只有 1 个 plane，`NV12M` 才是 2 个独立 plane。`bytesperline` 可能因对齐而大于图像宽度，取行数据要按它算。
- **Rockchip 的链路**：sensor（I2C 子设备）→ csi2-dphy（D-PHY 接收）→ mipi-csi2（协议解包）→ rkcif（采集控制器）→ rkisp（RAW 转 YUV 与 3A）→ video 节点。每一级都是一个 `v4l2_subdev`，各自独立 probe，再按设备树里 endpoint 的连接关系异步汇合，全部到齐才注册 video 节点；所以 sensor 没 probe 成功时，现象往往是拓扑里少一环。输出 YUV 的 sensor 可以不经 ISP 直接从 rkcif 的节点取图，输出 RAW 的要经过 rkisp 和用户态的 3A 服务才能得到正常的 NV12。
- **MIPI CSI-2**：物理层 D-PHY 每条 lane 是一对差分线，源同步、时钟双沿采样。有两种模式：LP 是 1.2 V 单端信号，用于帧间空闲和模式切换；HS 是约 200 mV 摆幅的差分信号，传图像数据。协议层把数据打包：短包标记帧起始和帧结束，长包带一行像素，包头里有虚拟通道号、数据类型（如 RAW10、YUV422）和 ECC，包尾是 CRC。

| IO 方式 | 缓冲区谁分配 | 每帧拷贝 | 说明 |
|---|---|---|---|
| read | 驱动内部 | 1 次 | 最简单，性能最差，很多驱动不支持 |
| MMAP | 驱动分配，映射给用户 | 0 | 最通用，我在采集中间件里用的方式 |
| USERPTR | 用户分配，把指针交给驱动 | 0 | 驱动要锁住用户页，对内存连续性有要求，支持的平台少 |
| DMABUF | 别的驱动或分配器导出的 fd | 0 | 用于跨设备传递：采集、缩放、编码、显示之间只传 fd |

lane 速率的算法：

```
总码率       = HTS × VTS × 帧率 × 每像素位数           HTS、VTS 是含消隐的总行宽和总行数
每 lane 码率 = 总码率 / 数据 lane 数
link_freq    = 每 lane 码率 / 2                        双沿采样，时钟频率是码率的一半
举例：1080p30 RAW10，HTS × VTS 取 2200 × 1125
      2200 × 1125 × 30 × 10 = 742.5 Mbps；2 lane 时每 lane 约 371 Mbps，link_freq 约 186 MHz
```

设备树用 port 和 endpoint 描述连接，两端的 `remote-endpoint` 必须成对互指（示意，节点名以 SDK 的 dtsi 为准）：

```dts
sensor@1a {                                        /* compatible、reg、clocks、电源、GPIO 见第 3 节 */
    port {
        sensor_out: endpoint {
            remote-endpoint = <&dphy_in>;
            data-lanes = <1 2 3 4>;                /* 数据 lane 编号，0 号是时钟 lane */
        };
    };
};
&csi2_dphy0 {                                      /* 往后 mipi-csi2、rkcif、rkisp 逐级同样连接 */
    status = "okay";
    ports {
        port@0 { dphy_in:  endpoint { remote-endpoint = <&sensor_out>; data-lanes = <1 2 3 4>; }; };
        port@1 { dphy_out: endpoint { remote-endpoint = <&csi2_in>; }; };
    };
};
```

移植一颗 sensor 要改两处：

- 驱动：先看 `drivers/media/i2c/` 有没有现成的；没有就拿同系列的驱动改 chip ID、各分辨率模式的寄存器表、曝光和增益控制、上电时序（电源、MCLK、复位、掉电引脚的先后和延时，按 datasheet 来）、link_freq 和 pixel_rate，然后在 Kconfig、Makefile、defconfig 里打开。
- 设备树：I2C 总线和从地址、MCLK 及其引脚复用、reset 和 pwdn 的 GPIO、三路电源、port/endpoint 与 data-lanes，并把链路上各级节点的 status 置为 okay。

CSI-2 的包结构：

```
短包（4 字节）：| 数据标识：虚拟通道 2 位 + 数据类型 6 位 | 16 位数据（帧号） | ECC 8 位 |
长包：          | 数据标识 | 字节数 WC 16 位 | ECC 8 位 | 载荷 WC 字节 | CRC 16 位 |
一帧的顺序：    帧起始短包 → 第 1 行长包 → 第 2 行长包 → … → 第 N 行长包 → 帧结束短包
```

| 数据类型编码 | 含义 | 数据类型编码 | 含义 |
|---|---|---|---|
| 0x00 / 0x01 | 帧起始 / 帧结束 | 0x2A | RAW8 |
| 0x1E | YUV422 8 位 | 0x2B | RAW10 |
| 0x24 | RGB888 | 0x2C | RAW12 |

- **ECC 与 CRC 的分工**：ECC 保护 4 字节包头里的前 3 个字节，是汉明码，能纠正 1 位错、发现 2 位错。包头里是数据类型和长度，错了整包无法解析，所以给它纠错能力。CRC 保护长包的载荷，只能检错，接收端发现一行数据有错后计数、把这一帧标为出错或丢弃。排查时两者的含义不同：持续的 ECC 错误通常意味着 lane 数或速率配置不对，字节流从头就是乱的；零星的 CRC 错误更像信号质量问题。
- **虚拟通道**：数据标识的高 2 位，一条物理链路上最多区分 4 路数据流，HDR 的长短曝光帧、桥接芯片汇聚的多路 sensor 靠它分开。接收端要按通道号分别路由。
- **RAW10 打包**：每 4 个像素占 5 个字节，前 4 个字节是 4 个像素各自的高 8 位，第 5 个字节装 4 个像素的低 2 位。一行的字节数是 `宽度 × 10 / 8`，1920 像素宽是 2400 字节。接收控制器解包后写进内存时，通常把每个像素展开成 16 位存放，所以内存里的 RAW10 一帧是 `宽 × 高 × 2` 字节，具体看像素格式的定义。
- **多 lane 的分发**：发送端把字节流按字节轮流分到各条数据 lane，接收端按同样的 lane 数合并。两端 lane 数不一致时合并出来的字节流是错位的，包头 ECC 通不过，认不出帧起始。
- **D-PHY 的状态切换**：空闲时数据 lane 停在 LP-11（两根线都是 1.2 V）。进入高速传输要走一个固定序列：LP-11 → LP-01 → LP-00 → 切到 HS 并发一段同步码 → 数据；发完回到 LP-11。接收端要在序列的规定时间窗内打开高速接收器，这个稳定时间按链路速率配置，这就是设备树和驱动里的 link_freq 必须和 sensor 实际输出一致的原因。时钟 lane 有连续和非连续两种模式，非连续模式下时钟 lane 在帧间也回到 LP，两端配置不一致同样锁不上。
- **sensor 的上电时序**：通用顺序是三路电源（模拟、数字内核、接口）→ 主时钟 → 释放复位 → 等待手册规定的时间 → 才能访问 I2C，下电相反。顺序和延时写在驱动的上电函数里，用 regulator、clk、gpiod 三套接口加 `usleep_range()` 实现；设备树只负责指明用哪一路电源、哪个时钟、哪个引脚和极性。四个条件少一个，现象都是读不到 chip ID。
- **sensor 驱动的结构**：它是一个 i2c_driver，probe 里初始化一个 `v4l2_subdev` 并填三组操作：video 操作里的 `s_stream` 负责写开流和停流寄存器；pad 操作里的 `enum_mbus_code`、`get_fmt`、`set_fmt` 报告和设置输出格式；控制项通过 `v4l2_ctrl_handler` 注册，常见的有曝光 `V4L2_CID_EXPOSURE`、模拟增益 `V4L2_CID_ANALOGUE_GAIN`、行消隐 `V4L2_CID_HBLANK`、场消隐 `V4L2_CID_VBLANK`，以及只读的 `V4L2_CID_LINK_FREQ` 和 `V4L2_CID_PIXEL_RATE`，下游的 D-PHY 和 ISP 驱动靠读后两个值配置自己。每个分辨率模式对应一张寄存器表和一组 HTS、VTS。
- **两套格式编码**：链路上子设备之间用媒体总线格式（`MEDIA_BUS_FMT_*`，如 `MEDIA_BUS_FMT_SGBRG10_1X10`），描述总线上的数据排列；video 节点对应用用像素格式（`V4L2_PIX_FMT_*`，如 NV12），描述内存里的排列。Bayer 顺序（RGGB、GBRG 等）写错的现象是颜色错乱。
- **异步注册**：链路上每一级独立 probe，先后不定。sensor 驱动最后调 `v4l2_async_register_subdev()` 把自己登记出去；接收方驱动登记一个通知器，列出它在等的远端 endpoint。内核按设备树的 `remote-endpoint` 关系匹配，每到一个调一次 bound 回调，全部到齐调 complete 回调，在里面创建 media link、注册 video 节点和子设备节点。通知器这组函数的名字在新内核里改过，移植旧驱动时要对着目标内核的头文件改。
- **media controller**：把硬件模块抽象成图。entity 是模块，pad 是它的输入输出口，link 是 pad 之间的连接。`media-ctl -p` 打印整张图和每个 pad 当前的格式；`media-ctl --set-v4l2` 设置某个 pad 的格式，`media-ctl -l` 开关 link。开流时内核沿链路校验相邻两个 pad 的格式和尺寸，不一致则 `VIDIOC_STREAMON` 返回 `EPIPE`。
- **帧率由 sensor 决定**：`帧率 = 像素时钟 / (HTS × VTS)`，HTS 是有效宽度加行消隐，VTS 是有效高度加场消隐。改帧率就是改 VBLANK；曝光时间以行为单位，上限略小于 VTS，所以要更长的曝光必须加大 VTS，帧率随之下降。
- **ISP 与 3A**：RAW 图每个像素只有一种颜色，ISP 依次做黑电平扣除、镜头阴影校正、去马赛克、白平衡、颜色校正、伽马、降噪锐化，输出 YUV。自动曝光和自动白平衡是闭环：ISP 硬件每帧输出亮度和颜色统计，用户态的 3A 服务读统计、跑算法，把新的曝光和增益写给 sensor 子设备、把白平衡等参数写给 ISP。Rockchip 平台上统计和参数各走一个专门的 video 节点，算法在用户态的 rkaiq 里，依赖针对"这颗 sensor 配这个镜头"标定的 IQ 文件。3A 服务不运行时仍然出图，但画面偏绿发暗。

videobuf2 里一个缓冲区的状态流转：

```
应用持有 DEQUEUED ──VIDIOC_QBUF──> 已入队 QUEUED ──buf_queue 回调──> 驱动持有 ACTIVE
      ^                                                               │ 硬件写满一帧
      │                                                               v 帧结束中断里 vb2_buffer_done()
      └──────────VIDIOC_DQBUF────────── 完成队列 DONE 或 ERROR <──────┘
```

- **驱动要实现的 vb2 回调**：`queue_setup` 在 REQBUFS 时回答需要几个缓冲区、每个 plane 多大；`buf_prepare` 检查缓冲区够不够放一帧；`buf_queue` 表示这个缓冲区归驱动了，驱动把它挂到自己的空闲链表上；`start_streaming` 在 STREAMON 且已入队数量达到下限时调用，驱动在里面启动硬件并让上游子设备开流；`stop_streaming` 里停硬件，并把手里所有缓冲区用 `vb2_buffer_done(vb, VB2_BUF_STATE_ERROR)` 交还。帧结束中断里给当前缓冲区填时间戳、序号、有效长度，以 `VB2_BUF_STATE_DONE` 交还并唤醒等待者，再从空闲链表取下一个作为写入目标，取不到就只能丢掉下一帧。
- **vb2 的三种内存后端**：`vb2_dma_contig_memops` 分配物理连续的内存，硬件只接受一个起始地址时用它；`vb2_dma_sg_memops` 用分散的页加散列表，配合 IOMMU；`vb2_vmalloc_memops` 是普通虚拟内存，给由软件填数据的设备用，如 USB 摄像头。
- **DQBUF 拿到的信息**：`sequence` 是驱动维护的帧序号，跳号说明中间丢了帧；`timestamp` 带单调时钟标志，打戳点在帧起始还是帧结束由标志位说明；`flags` 里出现 `V4L2_BUF_FLAG_ERROR` 表示这一帧数据有问题（比如 CRC 错），缓冲区照样返回，应用应该跳过它并继续归还。
- **DMA-BUF**：内核里表示"一块可以跨驱动共享的内存"的对象，用户态看到的是一个 fd。分配内存的一方是导出者，`VIDIOC_EXPBUF` 就是让 V4L2 把一个缓冲区导出成 fd；使用内存的一方是导入者，拿到 fd 后在内核里依次 `dma_buf_get()`、`dma_buf_attach()`、`dma_buf_map_attachment()`，得到这块内存对本设备可用的地址表，然后直接让硬件读写。内存的生命周期由引用计数决定：fd 没关完、导入者没解除关联，内存就不会释放，哪怕导出它的 V4L2 队列已经销毁。fd 可以经 Unix 域套接字传给别的进程。
- **缓存一致性**：硬件读写的是物理内存，CPU 读写经过缓存。CPU 通过 mmap 访问 dma-buf 之前和之后，要用 `DMA_BUF_IOCTL_SYNC` 标出访问区间，由导出者在两端做缓存的回写和失效；纯硬件到硬件的传递不需要。
- **通用分配器**：5.6 起内核提供 dma-heap（`/dev/dma_heap/` 下的 system 堆和 CMA 堆），用户态 ioctl 一次得到一个 dma-buf fd，用来给没有自带缓冲区的硬件模块准备内存，取代了早先 Android 的 ION。
- **RGA 与 NPU 的内核侧**：两者在内核里各有驱动，用户态的 librga 和 RKNN 运行库通过设备节点的 ioctl 提交任务。缓冲区可以按虚拟地址、物理地址或 dma-buf fd 传入：传虚拟地址时驱动要锁住用户页、逐页建映射，开销大且对内存连续性有要求；传 fd 时驱动直接导入，是零拷贝链路的做法。这些驱动依赖内核的内存管理和图形基础设施，裁剪内核时关掉一个看似无关的大项可能把它们一起带走。

用户态导出和同步 dma-buf（示意代码）：

```c
struct v4l2_exportbuffer eb = {
    .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .index = i, .plane = 0,
};
ioctl(vfd, VIDIOC_EXPBUF, &eb);               /* 初始化时每个缓冲区导出一次，fd 在 eb.fd */

struct dma_buf_sync sync = { .flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ };
ioctl(eb.fd, DMA_BUF_IOCTL_SYNC, &sync);      /* CPU 经 mmap 读这块内存之前 */
/* CPU 读像素，例如调试时把一帧存成文件 */
sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
ioctl(eb.fd, DMA_BUF_IOCTL_SYNC, &sync);      /* 读完 */
```

### 项目落点

智能园艺里我修改设备树完成 MIPI CSI 摄像头驱动移植，并基于 V4L2 与 mmap 开发视频采集中间件，在 RK3588 上稳定采集并直接对接 AI 推理流程。sensor 型号、分辨率帧率、缓冲区个数和线程结构见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)；采集之后的预处理和推理见 [09_边缘AI部署](09_边缘AI部署.md) 的"预处理后处理与RGA"。

摄像头链路每一层的追问在 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 里：链路层见"MIPI CSI-2 与 D-PHY lane 数 速率与数据包"，上电见"IMX415 上电时序 时钟 复位 电源"，拓扑见"设备树 endpoint 与 media controller 拓扑"，ISP 见"ISP 与 3A rkaiq 在链路里做什么"，工具见"摄像头调试工具 media-ctl v4l2-ctl 与示波器"；采集侧见"videobuf2 缓冲区状态流转"、"DMA-BUF 的生命周期与缓存一致性"、"帧率 丢帧与时间戳"；RGA 和 NPU 对内存的要求见"RGA 的颜色空间 对齐与句柄导入"和"RKNN 运行时 输入输出内存与 NPU 多核"。

### 面试题

**Q：讲一下 V4L2 采集一帧图像的完整流程。** ★

答：打开设备后先 QUERYCAP 确认能力，S_FMT 设分辨率和像素格式，REQBUFS 申请几个缓冲区，对每个缓冲区 QUERYBUF 拿到长度和偏移后 mmap 到用户空间，再全部 QBUF 入队，STREAMON 开流。之后循环：poll 等到可读，DQBUF 取出一个填好的缓冲区，处理完 QBUF 还回去。结束时 STREAMOFF、munmap、close。

- 追问：为什么说 mmap 方式是零拷贝？ → 硬件通过 DMA 直接把图像写进驱动分配的缓冲区，应用映射的是同一批物理页，DQBUF 和 QBUF 传的只是缓冲区索引。read 方式每帧要拷一次，1080p NV12 每帧 3 MB、30 帧每秒就是 90 多 MB 的拷贝。
- 追问：采集到的帧怎么交给推理？ → DQBUF 之后把映射好的缓冲区地址直接作为预处理的输入，预处理完成再 QBUF 归还，中间不另外拷一份整帧。

**Q：采集过程中丢帧一般是什么原因，怎么处理？**

答：最常见的是应用侧处理慢。缓冲区没及时 QBUF 回去，驱动的输入队列空了，新帧只能丢，从 `sequence` 跳号可以确认。处理办法是把耗时操作移出采集线程：采集线程只负责 DQBUF、交接、QBUF，处理不过来时主动丢旧帧保留最新帧。另一类是链路层原因，MIPI 信号质量差导致 CRC 错误，整帧被接收端丢弃，这种在 dmesg 里有报错。还有系统负载高、采集线程得不到调度。

- 追问：怎么区分是应用慢还是链路问题？ → 用 `v4l2-ctl --stream-mmap` 空跑看帧率：它不做任何处理，帧率正常说明链路没问题，瓶颈在应用。

**Q：摄像头不出图，你怎么排查？**

答：沿着数据流从源头往后查，每一步只确认一件事。

1. sensor 是否 probe：`dmesg` 搜 sensor 名看 chip ID 读到没有，`i2cdetect -y <总线号>` 看地址上有没有应答（显示 UU 表示已被驱动绑定）。读不到就量供电、MCLK、复位时序，核对 I2C 地址和引脚复用。
2. 拓扑是否完整：`media-ctl -p -d /dev/media0`，确认各级 entity 都在、link 为 ENABLED、相连 pad 的格式一致。缺一环多半是 endpoint 没成对或某一级 status 没开。
3. 能否抓到帧：`v4l2-ctl -d /dev/video0 --set-fmt-video=width=1920,height=1080,pixelformat=NV12 --stream-mmap=4 --stream-count=10 --stream-to=out.yuv`，排除应用程序的因素。一直阻塞说明没有数据到达接收端。
4. 链路有无报错：`dmesg` 里 CSI-2 的 CRC、ECC、同步错误或帧尺寸不符，对应 lane 数、link_freq 与 sensor 寄存器表不一致，或者走线和连接器问题。
5. 有帧但画面不对：花屏错位查 stride，偏色查像素格式和 Bayer 顺序，全黑查曝光增益是否生效、RAW 是否经过了 ISP。

- 追问：I2C 能通但就是没有数据，可能是什么？ → sensor 没有真正开始出流（开流的寄存器没写对），或者 lane 数、速率与接收端不匹配导致 D-PHY 锁不上；示波器看时钟 lane 有没有进入 HS 模式最直接。

**Q：一帧图像在 CSI-2 链路上是怎么打包的，包头的 ECC 和包尾的 CRC 各管什么？** ★

答：一帧拆成一串包。开头是一个帧起始短包，然后每行像素一个长包，结尾是帧结束短包。短包 4 字节：数据标识（2 位虚拟通道加 6 位数据类型）、16 位数据、8 位 ECC。长包是 4 字节包头加载荷加 16 位 CRC，包头里的 16 位字段是载荷字节数。ECC 只保护包头，是能纠 1 位、检 2 位的汉明码，因为包头错了后面无从解析；CRC 保护载荷，只检错不纠错，一行像素错几位对图像影响有限，接收端计数或把这帧标成出错。

- 追问：接收端怎么知道一行是什么格式？ → 看数据类型字段，比如 0x2B 是 RAW10、0x1E 是 YUV422 8 位。接收控制器按配置只接收指定类型和虚拟通道的包，sensor 输出的类型和接收端配置不一致时数据被直接丢掉，表现为没有帧但也没有校验错误。
- 追问：dmesg 里持续报 ECC 错和偶尔报 CRC 错，分别怀疑什么？ → 持续的 ECC 错说明字节流整体是乱的，先查 lane 数、lane 顺序、链路速率配置；偶发 CRC 错更像信号完整性问题，查排线、连接器、走线长度和阻抗。
- 追问：虚拟通道有什么用？ → 在一条物理链路上复用多路流，比如 HDR 模式的长曝光帧和短曝光帧，或者一颗桥接芯片后面的多颗 sensor。

**Q：D-PHY 的 LP 和 HS 是什么关系，lane 数或速率配错了会看到什么？**

答：LP 是 1.2 V 单端的低速状态，用于空闲和握手；HS 是两百毫伏级的差分高速状态，用于传数据。每次突发传输前，数据 lane 从停止状态 LP-11 经过 LP-01、LP-00 进入 HS，先发同步码再发数据，结束后回到 LP-11。接收端靠检测这串 LP 序列来打开高速接收器，并等一个与速率有关的稳定时间再开始采样。lane 数配错，字节合并错位，包头校验全错；速率配错，稳定时间不对，采不到同步码。两种情况的共同现象是 I2C 正常、拓扑完整、开流不报错，但一帧都收不到。

- 追问：lane 数要在哪几处保持一致？ → 三处：硬件实际走线、sensor 驱动寄存器表里配的输出 lane 数、设备树两端 endpoint 的 `data-lanes`。
- 追问：没有高速示波器怎么判断 sensor 在不在发？ → 普通示波器看不清 HS 波形，但能看到 LP 的 1.2 V 电平。出流时数据 lane 每帧之间会回到 LP-11，能看到以帧率重复的跳变；一直是静止的高电平说明 sensor 没开始出流。
- 追问：每条 lane 的速率怎么算？ → `HTS × VTS × 帧率 × 每像素位数 / lane 数`，含消隐；link_freq 是它的一半，因为时钟双沿采样。

**Q：sensor 驱动向 V4L2 注册了什么，链路上各级驱动是怎么连起来的？** ★

答：sensor 驱动注册的是一个 `v4l2_subdev`。它提供三类接口：开流停流的 `s_stream`，查询和设置输出格式的 pad 操作，曝光、增益、消隐这些控制项。各级驱动之间靠异步注册汇合：每个子设备 probe 完成后调 `v4l2_async_register_subdev()` 登记自己；下游驱动登记一个通知器，写明在等哪些远端 endpoint；内核按设备树里 `remote-endpoint` 的指向做匹配，全部到齐时回调下游的 complete，在里面建立 media link 并注册 video 节点。所以任何一级没 probe 成功，video 节点都不会出现，或者拓扑里缺一环。

- 追问：应用 STREAMON 之后，sensor 是怎么被通知开流的？ → video 节点所在的驱动在 `start_streaming` 里沿 media 图往上游逐级调用各子设备的 `s_stream(1)`，最后到 sensor，它写开流寄存器。停流反向进行。
- 追问：STREAMON 返回 EPIPE 是什么原因？ → 链路校验失败：相连两个 pad 的媒体总线格式或分辨率不一致。用 `media-ctl -p` 逐个对比，再用 `media-ctl --set-v4l2` 改对。
- 追问：程序里怎么找到正确的 video 节点？ → 不写死编号，节点号取决于注册顺序，裁剪内核或换驱动后会变。遍历 `/sys/class/video4linux/` 下各节点的 `name`，按名字匹配。

**Q：videobuf2 里缓冲区是怎么流转的，驱动要实现哪些回调？**

答：核心是所有权转移，一个缓冲区任一时刻只属于一方。应用 QBUF 后缓冲区进入 vb2 的已入队状态，vb2 调驱动的 `buf_queue` 把它交给驱动；驱动选一个作为当前写入目标，把地址配给硬件；帧结束中断里驱动填好时间戳、序号、有效长度，调 `vb2_buffer_done()` 把它放进完成队列并唤醒等待者；应用 DQBUF 取走。驱动要实现的回调是 `queue_setup`、`buf_prepare`、`buf_queue`、`start_streaming`、`stop_streaming` 五个，其余的排队、映射、poll、DQBUF 阻塞都由 vb2 框架完成。

- 追问：应用正在读一个缓冲区时，驱动会往里写吗？ → 不会。它被 DQBUF 之后不在驱动的任何链表里，硬件的写入地址不可能指向它。会出问题的是应用 QBUF 之后还继续用旧指针去读。
- 追问：stop_streaming 里为什么必须把缓冲区都交还？ → vb2 要求停流后所有缓冲区回到应用一侧，驱动还扣着的话框架会告警，后续 REQBUFS 释放也会出问题。交还时状态用 ERROR，表示里面没有有效帧。
- 追问：缓冲区申请几个合适？ → 下限是硬件正在写的一个、驱动手里待用的一个、应用正在处理的一个，再留一个余量，所以常用 4 个。应用处理时间超过一个帧周期时要么加缓冲区，要么尽早归还。

**Q：帧率是由谁决定的，怎么把 30 帧降到 10 帧？**

答：由 sensor 的时序决定：帧率等于像素时钟除以总行宽乘总行数。ISP 和应用只能接收，不能让它变快。降帧率的正确做法是通过 sensor 子设备的 `V4L2_CID_VBLANK` 控制项加大场消隐，让每帧多出一些空行，sensor、MIPI、ISP 的工作量一起降下来。在应用里每三帧取一帧只是丢弃，前面的硬件仍然按 30 帧工作，不省功耗也不省总线带宽。

- 追问：曝光时间和帧率有什么关系？ → 曝光以行为单位，最长不能超过一帧的总行数。弱光下自动曝光想要更长的曝光，就得加大总行数，帧率跟着降；要保帧率就限制最长曝光，用增益或补光补亮度。
- 追问：怎么确认实际帧率？ → `v4l2-ctl --stream-mmap` 空跑时会打印帧率；程序里统计相邻两帧时间戳的间隔，30 帧应集中在 33.3 ms 附近。

**Q：ISP 和 3A 在链路里做什么，为什么 RAW 输出的 sensor 离不开用户态的服务？**

答：sensor 输出的 RAW 是拜耳阵列，每个像素只有红绿蓝之一的亮度，要经过 ISP 的黑电平、阴影校正、去马赛克、白平衡、颜色校正、伽马、降噪才成为可用的 YUV。其中曝光和白平衡要随场景变化，是一个闭环：ISP 硬件出统计数据，算法根据统计算出新参数再写回 sensor 和 ISP。Rockchip 把算法放在用户态的 3A 服务里，内核驱动只负责收发统计和参数。服务没起来时 ISP 用默认参数，绿色通道没有被白平衡压下来、曝光停在初始值，画面偏绿发暗。

- 追问：输出 YUV 的 sensor 呢？ → 它内部自带 ISP，可以绕过主控的 ISP，直接从采集控制器的 video 节点取图，链路更短，但画质调节余地小。
- 追问：3A 服务中途挂了会怎样？ → 画面不断，ISP 保持最后一组参数。环境光变化后才逐渐过曝或欠曝，不容易被发现，所以它也要被守护。

**Q：DMA-BUF 是什么，零拷贝链路上它的生命周期和缓存一致性怎么保证？** ★

答：DMA-BUF 是内核里跨驱动共享内存的统一对象，用户态用 fd 引用它。采集驱动把缓冲区导出成 fd，图像处理和推理的驱动导入同一个 fd，各自拿到这块物理内存对自己硬件可用的地址，数据在几个硬件模块之间传递时 CPU 不碰像素，只传 fd。生命周期靠引用计数：每个 fd、每个导入者的关联各占一个引用，全部释放后内存才归还，所以导出只在初始化时做一次，fd 存起来重复使用，退出时逐个关闭。缓存一致性分情况：硬件到硬件不需要处理；CPU 要通过映射去读写时，访问前后用同步 ioctl 标出区间，让内核做缓存回写或失效。

- 追问：每帧都 EXPBUF 一次会怎样？ → 每次产生一个新 fd，30 帧每秒，几十秒就到进程的 fd 上限，之后各种 open 都失败。长时间运行后看 `/proc/<pid>/fd` 的数量有没有增长可以验证。
- 追问：MMAP 加 EXPBUF 和纯 DMABUF 导入模式怎么选？ → 前者缓冲区由 V4L2 分配，同时有虚拟地址和 fd，调试时 CPU 能直接读，兼容性最好；后者缓冲区由别的分配器提供，V4L2 用 `V4L2_MEMORY_DMABUF` 在 QBUF 时传入 fd，适合显示或编码一侧对内存有特殊要求的场合。
- 追问：CPU 写过的区域，硬件能马上读到吗？ → 不保证，数据可能还在 CPU 缓存里。写完做一次同步把缓存刷到物理内存；只在初始化时写一次的内容（比如填充边）同步一次即可。

## 9 启动流程与Buildroot

### 核心结论

- 启动链是 BootROM → TPL/SPL → U-Boot → kernel → rootfs → init。每一级只初始化"足够加载下一级"的硬件，再把控制权交出去；U-Boot 交给内核三样东西：内核镜像、dtb、命令行 bootargs。
- Buildroot 用一份 defconfig 生成交叉工具链、内核、根文件系统和最终镜像，产物是一个固件镜像，不带包管理，适合功能固定的小系统。
- 内核裁剪三种手段：不需要的去掉、启动时不需要的做成模块、调试选项关掉。裁之前先测量，裁之后要回归。

### 原理

| 阶段 | 运行位置 | 职责 |
|---|---|---|
| BootROM | 芯片内部掩膜 ROM，用片内 SRAM | 按固定顺序探测启动介质（eMMC、SD、SPI Flash、USB），加载并校验第一级 loader |
| TPL | 片内 SRAM | 初始化 DDR。片内 SRAM 很小，装不下完整的 U-Boot，这是分级的原因 |
| SPL | DDR | 初始化存储，加载 ATF 和 U-Boot。RK3588 上 TPL、SPL 的角色通常由原厂的 DDR 初始化二进制和 loader 承担 |
| ATF BL31 | DDR，EL3 | arm64 的安全固件，常驻，提供 PSCI（多核启动、关机、休眠） |
| U-Boot | DDR | 读环境变量，把内核和 dtb 读进内存，设置 bootargs，跳转到内核 |
| kernel | DDR | 初始化内存管理、调度、中断，展开设备树，按 initcall 级别初始化驱动，挂载根文件系统 |
| init | 用户态 PID 1 | 挂载 /proc、/sys，启动各项服务和应用 |

- **U-Boot 的两个环境变量**：`bootcmd` 是倒计时结束后自动执行的命令序列，内容是"从存储读内核和 dtb，再启动"；`bootargs` 是传给内核的命令行，U-Boot 把它写进 dtb 的 `/chosen` 节点，启动后在 `/proc/cmdline` 能看到。常见参数有 `console=`、`root=`、`rootfstype=`、`rootwait`、`init=`、`quiet`。启动命令随镜像格式不同：arm64 的 Image 用 `booti`，arm32 的 zImage 用 `bootz`，uImage 和 FIT 用 `bootm`。
- **内核启动的内部顺序**：汇编入口建页表、开 MMU → `start_kernel()` 初始化各子系统，`setup_arch()` 里解析 dtb → `rest_init()` 创建 PID 1（kernel_init）和 PID 2（kthreadd）→ `do_initcalls()` 按 0 到 7 级依次调用各驱动的初始化函数 → 挂载根文件系统 → 依次尝试 `/sbin/init`、`/etc/init`、`/bin/init`、`/bin/sh`。
- **根文件系统类型**：ext4 可读写、有日志，eMMC 和 SD 上最通用；squashfs 只读压缩、体积小、掉电安全，配 overlayfs 提供可写层；ubifs 和 jffs2 用于裸 NAND、NOR，自带磨损均衡；initramfs 随内核加载进内存，做早期临时根或直接当最终根；NFS 用于开发阶段。
- **init**：BusyBox init 读 `/etc/inittab`，执行 `/etc/init.d/rcS`，后者按文件名顺序运行 `/etc/init.d/S??*` 脚本，串行、简单、启动快；systemd 按 unit 的依赖关系并行启动，功能全但体积大，见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"systemd与开机自启"。
- **交叉编译**：在 x86 主机上生成 ARM 目标代码。工具链由 binutils、gcc、C 库和内核头文件组成，前缀形如 `aarch64-linux-gnu-`；sysroot 是目标板头文件和库在主机上的副本。编内核是 `make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-`。工具链里的 C 库必须和板子根文件系统里的兼容，否则程序放上去会报找不到解释器或符号版本不符。

Buildroot 的构建流程：

```
make xxx_defconfig → make menuconfig（架构、工具链、内核、软件包、rootfs 格式）→ make
  1 工具链：自己从源码编，或导入现成的外部工具链            → output/host
  2 软件包逐个处理：下载到 dl/ → 解压打补丁 → 配置 → 交叉编译 → 安装到 output/target
  3 内核、dtb，以及可选的 U-Boot                           → output/images
  4 叠加 rootfs overlay，执行 post-build 脚本，strip 掉调试符号
  5 把 output/target 打包成 ext4/squashfs/cpio，post-image 脚本合成整盘镜像 → output/images
```

常用操作：`make linux-menuconfig` 配内核，`make busybox-menuconfig` 配 BusyBox，`make <包名>-rebuild` 单独重编一个包，`make savedefconfig` 把配置存回 defconfig。自己的文件放进 rootfs overlay 目录；自己的程序做成一个包，即 `package/<名字>/` 下的 `Config.in` 加 `<名字>.mk`。

内核裁剪和启动时间：

- 入口：从板子现有的 defconfig 出发，用 menuconfig 修改，改完 savedefconfig 存回，保证可重复。
- 去掉：板上没有的外设和总线驱动（无线、蓝牙、音频、显示、其它平台的支持）、用不到的文件系统和网络协议、调试选项（`DEBUG_INFO`、ftrace、lockdep、各种 `DEBUG_*`）。
- 模块化：启动路径上不需要的驱动改成 `m`，系统起来后按需加载；存储和根文件系统相关的必须是 `y`。
- 依据与风险：`lsmod` 和 dmesg 里实际 probe 的设备说明用到了什么，`initcall_debug` 说明谁耗时，`size vmlinux` 对比体积。Kconfig 的隐含依赖可能让一个看似无关的选项带走需要的功能，所以一次只裁一类，裁完回归启动、存储、网络和业务链路。
- 测量：全程用主机侧打时间戳的串口日志，能看到 loader 和 U-Boot 阶段；内核阶段开 `CONFIG_PRINTK_TIME` 看 dmesg 第一列，bootargs 加 `initcall_debug` 得到每个 initcall 的耗时，可用 `scripts/bootgraph.pl` 画图；用户态在 init 脚本和应用入口读 `/proc/uptime` 打点，用 systemd 的系统直接 `systemd-analyze blame`。
- 手段：U-Boot 把 bootdelay 设为 0、关掉用不到的外设初始化；内核裁小镜像以减少读取和解压时间，加 `quiet` 减少串口打印，耗时驱动模块化；根文件系统用精简的只读镜像，init 用 BusyBox，不需要的服务不启动；业务应用提前、非关键服务延后。串口打印的开销可以算：115200 波特率下每字符 10 位，约 87 us，一行 60 字符约 5 ms，300 行日志就是 1.5 s 量级。

启动链的补充：

- **BootROM**：固化在芯片里，改不了也烧不坏。它按固定顺序在各启动介质上找合法的第一级加载程序，找不到就进入 USB 下载模式等主机烧录，这是板子变砖后的最后一条退路。开启安全启动的产品里，它用芯片 OTP 里的公钥哈希校验加载程序的签名，之后每一级校验下一级，形成信任链。
- **内核镜像格式与解压**：arm64 的 `Image` 是未压缩的，内核自己不带解压代码；要压缩就用 `Image.gz`、`Image.lz4`，由 U-Boot 解压后再跳转，或者打包进 FIT 镜像并声明压缩方式。arm32 的 `zImage` 自带解压头，自己解压自己。FIT 是一个容器，里面放内核、一个或多个 dtb、可选的 ramdisk，每部分带哈希或签名，用配置项选择组合。压缩的取舍是读取时间换解压时间：存储慢、CPU 快时压缩划算，LZ4 解压最快，gzip 压得更小。
- **U-Boot 环境变量**：一组"名字=值"的字符串，存在存储介质的固定区域，可以配成两份互为冗余。命令行下 `printenv` 查看、`setenv` 修改、`saveenv` 写回。除了 `bootcmd` 和 `bootargs`，`bootdelay` 决定倒计时秒数。U-Boot 在跳转前还会修补 dtb：把 bootargs 写进 `/chosen`，按实际探测结果改 `/memory`，填 MAC 地址；`fdt addr`、`fdt print` 可以在 U-Boot 里查看将要传给内核的设备树。
- **常见 bootargs**：`console=` 指定控制台，`earlycon` 让串口在驱动 probe 之前就能打印；`root=` 可以写设备名，也可以写 `PARTUUID=`，后者不受设备枚举顺序影响；`rootfstype=`、`rootwait`、`ro` 或 `rw` 控制挂载；`init=` 换掉默认的 init；`loglevel=`、`quiet`、`initcall_debug` 控制打印；`isolcpus=`、`cma=` 这类是给子系统的参数。
- **设备树在内核里的早期处理**：汇编入口保存 x0 里的 dtb 地址，`setup_arch()` 先做一遍扁平扫描，从 `/chosen` 取命令行、从 `/memory` 取内存范围，这时还没有内存分配器；内存管理起来之后 `unflatten_device_tree()` 才把它展开成节点树供驱动使用。
- **initramfs**：一个 cpio 归档，可以编进内核镜像，也可以由 U-Boot 单独加载。内核启动后把它解包到内存文件系统里，存在 `/init` 就执行它。它的用途是在真正的根文件系统挂载之前做准备：加载存储驱动模块、解密、组装逻辑卷，然后 `switch_root` 切到真正的根。嵌入式上存储驱动都内建时不需要它，省掉解包的时间；另一种用法是整个系统就放在 initramfs 里，全程在内存里跑，不怕掉电，代价是占内存、加载慢。
- **根文件系统挂载失败**：停在 "VFS: Cannot open root device" 或 "Unable to mount root fs on unknown-block(0,0)" 时，日志里会列出内核当时认识的分区。分区列表是空的，是存储控制器驱动没有内建或没 probe；列表里有但名字和 `root=` 对不上，是参数写错；设备对了仍然失败，是对应的文件系统没编进内核或镜像损坏。
- **BusyBox init 的配置**：`/etc/inittab` 每行格式是 `终端::动作:命令`。`sysinit` 在启动时执行一次，`respawn` 的命令退出后会被重新拉起，`askfirst` 在串口上按回车后才起 shell，`shutdown` 在关机时执行。业务程序可以直接写成一条 respawn，由 PID 1 守护。

```
::sysinit:/etc/init.d/rcS                           # 挂载 proc、sysfs，按序执行 S??* 脚本
::respawn:/usr/bin/demoapp                          # 退出后由 init 重新拉起
ttyS2::respawn:/sbin/getty -L ttyS2 1500000 vt100   # 串口登录
::shutdown:/bin/umount -a -r                        # 关机前卸载文件系统
```

| 对比项 | BusyBox init | systemd |
|---|---|---|
| 启动方式 | 脚本按文件名顺序串行执行 | 按 unit 依赖关系并行启动 |
| 进程守护 | inittab 的 respawn，或脚本里自己循环 | `Restart=`、启动频率限制、看门狗集成 |
| 日志 | 写文件或串口，自己管理 | journald 统一收集 |
| 体积和依赖 | 几百 KB，无额外依赖 | 十几 MB 级，依赖 glibc、dbus 等 |
| 适用 | 功能固定的小系统，追求启动快 | 服务多、依赖关系复杂的系统 |

交叉编译与 sysroot：

- **工具链的组成**：binutils（汇编器、链接器）、编译器、C 库、内核头文件四部分，按"目标架构、厂商、系统、ABI"命名，如 `aarch64-linux-gnu-gcc`。C 库是关键：glibc、musl、uClibc-ng 三者的二进制互不兼容，程序用哪种 C 库链接，板子上就必须有同一种且版本不低于编译时的。
- **sysroot**：目标板根文件系统里头文件和库在主机上的一份副本，编译器在里面找 `usr/include` 和 `usr/lib`，用 `--sysroot=` 指定。它必须和板子上实际的根文件系统来自同一次构建，否则链接时看到的库版本和运行时的不一致。CMake 工程通过工具链文件设置 `CMAKE_SYSROOT` 和查找规则，Buildroot 在 `output/host/` 下已经生成好一份，`make sdk` 还能把整套工具链和 sysroot 打成可搬走的包。
- **拷到板子上跑不起来的三种现象**：提示文件不存在但文件明明在，是 ELF 里记录的动态链接器路径在板子上没有，通常是 C 库种类或架构不对，用 `readelf -l` 看 interpreter、`file` 看架构；提示找不到某个 `.so`，用 `readelf -d` 看依赖再到板子上找；提示符号版本不存在（如 `GLIBC_2.34 not found`），是板子上的库比编译时用的旧。

Buildroot 的补充：

- **目录**：`configs/` 放各板的 defconfig，`package/` 放包描述，`board/` 放板级脚本和 overlay，`dl/` 是下载缓存；输出在 `output/` 下，`build/` 是各包的构建目录，`host/` 是主机工具和工具链，`staging/` 是 sysroot，`target/` 是根文件系统的内容，`images/` 是最终镜像。`target/` 目录不能直接当根文件系统用，属主、权限和设备节点是在打包镜像时用 fakeroot 处理的。
- **不跟踪变化**：每个包每完成一步留一个标记文件，下次 make 看到标记就跳过。改了某个包的配置要 `make <包名>-reconfigure` 或 `make <包名>-dirclean` 后重编；从清单里去掉一个包，`target/` 里它装过的文件还在，要 `make clean` 全量重编才真正消失。交付用的镜像要从干净目录构建。
- **外部树**：用 `BR2_EXTERNAL` 指向 Buildroot 源码之外的一个目录，里面放自己的 defconfig、包、板级文件，Buildroot 本身保持原样，升级上游版本时不用合并冲突。
- **定制根文件系统的三个钩子**：`BR2_ROOTFS_OVERLAY` 指定的目录在打包前原样覆盖到 `target/`，放配置文件和脚本；`BR2_ROOTFS_POST_BUILD_SCRIPT` 在打包前执行，用来删文件、改内容；`BR2_ROOTFS_POST_IMAGE_SCRIPT` 在镜像生成后执行，用来拼整盘镜像。
- **看体积和时间**：`make graph-size` 输出每个包在根文件系统里占多少，`make graph-build` 输出每个包的构建耗时，裁剪根文件系统时先看前者。

Buildroot 和 Yocto 的取舍：

| 对比项 | Buildroot | Yocto |
|---|---|---|
| 组织方式 | Kconfig 加 Makefile，一棵源码树 | BitBake 执行 recipe，按 layer 分层叠加 |
| 产物 | 一个固件镜像 | 镜像、带包管理的软件源、可分发的 SDK |
| 增量构建 | 靠标记文件，改全局配置要全量重编 | sstate 缓存，按任务输入的哈希复用结果 |
| 上手成本 | 低，几天能出镜像 | 高，概念多、首次构建慢 |
| 适合 | 单一产品、功能固定的小系统 | 多产品线、长期维护、原厂 BSP 多基于它 |

一个最小的包（示意，名字为举例）：

```make
# package/demoapp/Config.in
config BR2_PACKAGE_DEMOAPP
	bool "demoapp"
	depends on BR2_INSTALL_LIBSTDCPP      # 前提：工具链带 C++ 支持，否则菜单里看不到
	select BR2_PACKAGE_ZLIB               # 选中它就自动把 zlib 带上
	help
	  Demo application.

# package/demoapp/demoapp.mk
DEMOAPP_VERSION = 1.0
DEMOAPP_SITE = $(TOPDIR)/../demoapp
DEMOAPP_SITE_METHOD = local
DEMOAPP_DEPENDENCIES = zlib
$(eval $(cmake-package))
```

内核配置的机制：

- **Kconfig 到代码的路径**：每个选项在 Kconfig 文件里声明类型（bool 是有无，tristate 多一个 m）和依赖；配置结果存在 `.config`；构建时生成头文件，代码里用 `IS_ENABLED(CONFIG_XXX)` 判断，Makefile 里用 `obj-$(CONFIG_XXX) += xxx.o` 决定编进内核、编成模块还是不编。
- **depends on 与 select**：`depends on` 是前提，前提不满足时这一项不可见、不能开。`select` 是强制，开了甲就把乙打开，并且不检查乙自己的前提。两者让"关掉一项"的实际效果超出预期：想关的项可能被别的项 select 回来；关掉的项如果是别人的前提，依赖它的项会跟着消失，而且没有任何提示。
- **配置片段**：把要改的项写成一个片段文件（`# CONFIG_XXX is not set` 或 `CONFIG_YYY=y`），用内核自带的 `merge_config.sh` 叠到基础 defconfig 上，Kconfig 重新求解依赖，脚本会报告哪些项的最终值和片段要求的不一致。片段比直接改 defconfig 好维护：基础配置跟着 SDK 升级，自己的改动集中在一个小文件里。

```bash
ARCH=arm64 ./scripts/kconfig/merge_config.sh arch/arm64/configs/board_defconfig trim.config
grep -E 'CONFIG_DRM=|CONFIG_WLAN=' .config   # 以最终的 .config 为准逐项确认
./scripts/diffconfig .config.old .config     # 对比裁剪前后两份配置
make ARCH=arm64 savedefconfig                # 只保留与默认值不同的项，存回版本库
```

- **其它工具**：menuconfig 里按 `/` 搜符号，能看到它的位置、Depends on 和 Selected by；`make localmodconfig` 按当前 `lsmod` 的结果关掉没加载的模块，适合作为裁剪的起点；`scripts/bloat-o-meter` 对比两个 vmlinux 里每个符号的体积变化。
- **各阶段还能用的启动优化手段**：U-Boot 阶段可以让 SPL 直接加载内核，跳过完整的 U-Boot；内核阶段给耗时的驱动打开异步探测、用 `lpj=` 预置延时校准值、换解压更快的压缩算法；用户态阶段用 devtmpfs 加 mdev 代替完整的 udev 冷插拔、把业务程序排在启动脚本最前面、非关键服务延后或按需启动。每一项都先测量再决定，收益小于几十毫秒的不值得增加复杂度。

### 项目落点

智能园艺里我基于 Buildroot 构建最小化 Linux 系统，并裁剪无关内核模块缩短启动时间，裁剪清单和前后数据见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)。AIRS 的开机初始化用的是 systemd 服务，见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"systemd与开机自启"。

这块板上启动链的五段、我在每一段动过什么、单独烧 boot 分区的做法，见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"RK3588 启动链与固件分区"；包清单和 overlay 见"Buildroot 的包机制 overlay 与增量构建"；配置片段和关一个大项带走 NPU 驱动的教训见"内核配置 Kconfig 依赖与内建和模块的取舍"；启动脚本和进程守护见"BusyBox init 进程守护与硬件看门狗"。

### 面试题

**Q：讲一下嵌入式 Linux 从上电到应用启动的过程。** ★

答：上电后 CPU 先执行芯片内部的 BootROM，它从启动介质读出第一级 loader 到片内 SRAM；TPL 初始化 DDR，SPL 再把 ATF 和 U-Boot 加载到 DDR；U-Boot 把内核镜像和 dtb 读进内存，设置好 bootargs 后跳转。内核初始化内存、调度和中断，展开设备树，按 initcall 顺序初始化驱动，挂载根文件系统，执行 init 成为 PID 1。init 再按配置拉起各项服务和应用。

- 追问：为什么要分 TPL、SPL、U-Boot 这么多级？ → 上电时 DDR 还不能用，只有很小的片内 SRAM，放不下完整的 U-Boot；必须先用一小段代码把 DDR 初始化好，才能加载更大的程序。
- 追问：U-Boot 怎么把参数传给内核？ → 跳转前把 bootargs 写进 dtb 的 `/chosen` 节点，并按约定在 arm64 的 x0 寄存器里放 dtb 的物理地址。
- 追问：内核怎么知道根文件系统在哪？ → bootargs 里的 `root=`。对应的存储驱动和文件系统驱动必须编进内核，否则会停在 "VFS: Unable to mount root fs"。

**Q：Buildroot 的构建流程是怎样的，为什么选它不选 Yocto？**

答：流程是选一个板级 defconfig，menuconfig 调整后直接 make：先准备交叉工具链，再逐个下载、编译软件包并安装到 target 目录，然后编内核和 dtb，把 target 目录打包成根文件系统镜像。选 Buildroot 是因为需求是一个功能固定的最小系统，它基于 Kconfig 和 Makefile，结构简单、上手和构建都快，产物就是一个固件镜像。Yocto 用 BitBake、layer、recipe 组织，能生成带包管理的发行版和 SDK，有 sstate 缓存所以增量构建好，适合多产品线和长期维护，芯片原厂 BSP 多用它，但学习和构建成本对单一产品偏高。

- 追问：怎么把自己的程序放进镜像？ → 临时验证用 rootfs overlay 直接放二进制；正式做法是写成一个 Buildroot 包，让它跟随工具链一起交叉编译。
- 追问：Buildroot 的短板是什么？ → 没有包管理，设备上不能单独升级一个包；依赖跟踪弱，改了工具链或全局选项要 clean 之后全量重编。

**Q：内核是怎么裁剪的，启动时间怎么测、怎么优化？**

答：先分段测量再动手。用带时间戳的串口日志分出 loader、U-Boot、内核、用户态各占多少，内核阶段再用 `initcall_debug` 找出耗时最长的驱动初始化。裁剪从能正常工作的 defconfig 出发逐类处理：板上不存在的硬件驱动、用不到的文件系统和协议、调试选项直接关掉；启动时不需要但运行时可能用的改成模块。判断依据是实际使用情况：哪些驱动 probe 了设备、哪些模块有引用、业务用到了哪些文件系统和协议。每次只动一类，裁完跑一遍启动和业务回归，再保存 defconfig。

- 追问：裁剪为什么能缩短启动时间？ → 镜像小了，从存储读取和解压的时间减少；编进内核的驱动少了，initcall 阶段要执行的初始化和探测也少了。

**Q：Kconfig 里 depends on 和 select 有什么区别，裁剪内核时怎么避免误伤？** ★

答：`depends on` 是前提条件，前提没开，这一项在菜单里不出现也开不了；`select` 是反向的强制，选中甲时自动把乙打开，不管乙自己的依赖满不满足。裁剪时这两种关系都会带来意外：关掉一个大项，所有依赖它的项悄悄跟着消失；想关的项被别的项 select 着，写了也关不掉。避免误伤的办法是三步：关之前在 menuconfig 里搜这个符号，看它被谁依赖、被谁选中；合并之后以最终的 `.config` 为准逐项 grep，不看自己写的片段；每关一组就编译启动一次，对比 dmesg 里的 probe 失败和 `devices_deferred`，再跑一遍业务。

- 追问：配置片段怎么合并？ → 用内核源码里的 `scripts/kconfig/merge_config.sh`，把片段叠到基础 defconfig 上并重新求解依赖，它会列出最终值和片段要求不一致的项。
- 追问：怎么知道一个驱动到底有没有编进去？ → 板子上看 `/proc/config.gz`（内核开了这个选项的话）；或者看 `/sys/bus/<总线>/drivers/` 下有没有它；构建侧看 `.config` 和 `System.map` 里有没有它的符号。
- 追问：裁剪的收益怎么量化？ → 体积看 `size vmlinux` 和镜像文件大小，逐符号对比用 `bloat-o-meter`；时间看 `initcall_debug` 的前后对比和串口时间戳。

**Q：交叉编译工具链由什么组成，程序拷到板子上跑不起来怎么查？** ★

答：四部分：binutils、编译器、C 库、内核头文件。sysroot 是目标板的头文件和库在主机上的副本，编译和链接都对着它做。跑不起来按现象分三种：提示 "not found" 但文件存在，是可执行文件里写的动态链接器在板子上不存在，C 库种类或架构不匹配，`file` 和 `readelf -l` 能看出来；提示缺某个共享库，`readelf -d` 列出依赖后到板子上逐个确认；提示符号版本不存在，是板子上的库比编译用的旧。根因多数是编译用的 sysroot 和板子上的根文件系统不是同一次构建的产物。

- 追问：怎么保证一致？ → 应用就用 Buildroot 输出目录里的工具链和 sysroot 编译，或者把应用写成 Buildroot 的包由它统一构建。
- 追问：预编译的第三方库对工具链有什么约束？ → 它是按某种 C 库和 ABI 编的。厂商提供的推理库、图像处理库依赖 glibc 时，整套系统的 C 库就不能换成 musl。
- 追问：静态链接能绕过这些问题吗？ → 能绕过库版本问题，代价是体积变大、库的修复要重新发布程序；用到 `dlopen` 或名字解析的程序静态链接还有限制。

**Q：arm64 的内核镜像是谁解压的，和 arm32 有什么不同？**

答：arm64 的 `Image` 本身不压缩，也不带自解压代码。要压缩就生成 `Image.gz` 之类，由 U-Boot 读进内存后解压到加载地址再跳转，或者打包进 FIT 镜像由 U-Boot 按里面声明的压缩方式解。arm32 的 `zImage` 前面带一段解压程序，U-Boot 直接跳进去，它自己把后面的压缩内核解开。所以 arm64 上"压不压、用什么算法"是引导程序和打包方式决定的。

- 追问：压缩一定更快吗？ → 不一定。压缩减少了从存储读取的数据量，增加了解压的 CPU 时间。eMMC 读得快、内核不大时差别很小；慢速介质上压缩明显划算。要两种都测一次。
- 追问：FIT 镜像有什么好处？ → 内核、设备树、ramdisk 打在一个文件里，带哈希和签名，可以放多份设备树按板型选择，安全启动的校验也基于它。

**Q：initramfs 是什么，嵌入式产品上需要吗？**

答：initramfs 是一个随内核一起加载的 cpio 归档，内核启动后把它解到内存文件系统里并执行其中的 `/init`。通用发行版用它在挂载真正的根之前加载存储和文件系统的驱动模块，因为发行版内核不可能把所有硬件的驱动都内建。嵌入式产品硬件固定，存储控制器和文件系统驱动直接编进内核，内核自己就能挂根文件系统，不需要 initramfs，还省掉解包时间。需要它的场合是：根文件系统要先解密或校验、要在挂根之前做升级判断，或者干脆让整个系统运行在内存里。

- 追问：initramfs 和 initrd 的区别？ → initrd 是一个块设备镜像，要有文件系统驱动才能挂载，用完还占着一块内存盘；initramfs 是直接解包进内核的内存文件系统，更简单，现在都用后者。
- 追问：整个系统放 initramfs 的利弊？ → 好处是运行期间不依赖存储，掉电不会损坏系统；坏处是镜像全部加载进内存，占内存、启动时读取量大，可写数据仍要另找分区。

**Q：启动时卡在 VFS 挂不上根文件系统，怎么排查？**

答：看报错前后的两样信息：内核命令行里的 `root=` 是什么，以及报错时列出的可用分区。分区列表为空，说明内核没识别到存储设备，查 eMMC 控制器驱动是不是内建、设备树节点是否打开、有没有 probe 失败；列表里有分区但没有 `root=` 指的那个，是参数或分区表不对；分区存在但挂载失败，是文件系统类型没编进内核、`rootfstype` 写错或镜像损坏。存储设备初始化比内核走到挂载这一步慢时，还要加 `rootwait`。

- 追问：为什么这些驱动不能做成模块？ → 模块文件在根文件系统里，根文件系统还没挂上，取不到。除非用 initramfs 先把模块带进来。
- 追问：`root=/dev/mmcblk0p6` 这种写法有什么隐患？ → 设备编号取决于探测顺序，多一个 SD 卡编号就可能变。用 `PARTUUID=` 或 `PARTLABEL=` 按分区标识找更稳。

**Q：Buildroot 里自己的程序和文件怎么进镜像，改了配置不生效是什么原因？**

答：不需要编译的东西（配置文件、启动脚本、模型文件）放 rootfs overlay 目录，打包前原样覆盖到目标目录。需要编译的程序写成一个包：`Config.in` 声明菜单项和依赖，`.mk` 文件声明源码位置并套用现成的构建模板，由 Buildroot 用同一套工具链编译安装，这样别人拿到配置就能从源码构建出同样的镜像。改了不生效的原因是 Buildroot 不跟踪配置变化：每个包按步骤留标记文件，标记在就跳过。改了包的选项要让这个包重新配置和编译；去掉一个包后它装过的文件还留在目标目录里，要清掉输出目录全量重编。

- 追问：公司自己的包和配置放哪？ → 放外部树，用 `BR2_EXTERNAL` 指过去，不改 Buildroot 源码，升级上游时没有冲突。
- 追问：全量构建很慢怎么办？ → 下载缓存目录保留并共享；打开 ccache；日常开发只重编自己的包，交付前再从干净目录全量构建一次。
- 追问：怎么知道根文件系统里什么占了地方？ → `make graph-size` 按包统计占用，先处理排在前面的；再检查是否 strip、是否带了用不到的本地化数据和文档。

**Q：BusyBox init 和 systemd 怎么选？**

答：看系统规模和对启动时间、体积的要求。BusyBox init 只有一个配置文件和一组按文件名排序的脚本，串行执行，体积几百 KB，适合功能固定、服务只有几个的设备，启动快而且行为一目了然。systemd 按依赖并行启动，自带进程守护、重启策略、日志、定时器，服务多且互相有依赖时省心，代价是体积和启动开销大一个量级，还要求 glibc 等一整套依赖。两个项目的选择正好相反：智能园艺的最小化系统用 BusyBox init，AIRS 上跑 ROS 的那台用 systemd 服务做开机初始化。

- 追问：BusyBox init 下怎么守护业务进程？ → inittab 里写一条 respawn，进程退出后 PID 1 重新拉起；或者启动脚本里循环加退避。两者都只能发现进程退出，发现不了卡死，卡死要靠心跳加看门狗，见本文"12 根文件系统与升级"。
- 追问：systemd 的细节在哪？ → 见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"systemd与开机自启"。

## 10 内核内存与DMA

### 核心结论

- 内核里分配内存按三个问题选接口：要不要物理连续、当前上下文能不能睡眠、要多大。小块且要物理连续用 `kmalloc`，大块只要虚拟连续用 `vmalloc`，整页用页分配器，跟设备同生命周期的用 `devm_kzalloc`。
- GFP 标志说的是"这次分配允许内核为我做什么"：`GFP_KERNEL` 允许睡眠去回收内存，只能在进程上下文用；`GFP_ATOMIC` 不睡眠，中断里用，更容易失败。
- 设备寄存器要先 `ioremap` 再用 `readl/writel` 访问；交给硬件做 DMA 的内存必须经过 DMA 接口拿到总线地址，并遵守"映射期间归设备、解除映射后归 CPU"的所有权规则，缓存一致性由接口在映射和解除映射时处理。

### 原理

内核的内存分配分三层：最底下是伙伴系统，以页为单位管理物理内存，一次能分 2 的幂次个连续页，4 KB 页的默认配置下最大 4 MB；中间是 slab 分配器，把页切成固定大小的小对象，`kmalloc` 建立在它上面；旁边是 vmalloc，逐页向伙伴系统要内存，再在专门的虚拟地址区间里建页表把它们拼成连续的一段。

| 接口 | 物理连续 | 能否在原子上下文用 | 大小 | 用在哪 |
|---|---|---|---|---|
| `kmalloc` / `kzalloc` | 是 | 配 `GFP_ATOMIC` 可以 | 几字节到几 MB，越大越容易失败 | 驱动私有结构、收发缓冲 |
| `kmem_cache_alloc` | 是 | 同上 | 固定大小 | 频繁分配释放的同类对象 |
| `__get_free_pages` / `alloc_pages` | 是 | 同上 | 2 的幂次个页 | 要映射给用户态的页、大块缓冲 |
| `vmalloc` / `vzalloc` | 否 | 不可以，会睡眠 | 可以很大 | 大表、固件镜像等只由 CPU 访问的数据 |
| `kvmalloc` | 不一定 | 不可以 | 任意 | 先试 `kmalloc`，失败退到 `vmalloc`，用 `kvfree` 释放 |
| `devm_kzalloc` | 是 | 不可以 | 同 `kmalloc` | probe 里分配，设备解绑时自动释放 |
| `dma_alloc_coherent` | 对设备而言连续 | 一般在 probe 里用 | 页的整数倍 | 硬件长期使用的 DMA 缓冲、描述符环 |

- **kmalloc 的特点**：返回的是线性映射区的地址，虚拟地址和物理地址只差一个固定偏移，所以它的内存可以做 DMA。大小按内部的档位向上取整，申请 1025 字节实际占用 2048 字节。大块连续内存在系统运行久了之后会因为碎片而分配失败，所以大缓冲在 probe 阶段一次分好，不在运行中反复申请。`kzalloc` 多一步清零，要拷给用户态的缓冲必须清零，否则把内核里的旧数据泄露出去。
- **vmalloc 的代价**：要逐页分配并建页表，比 `kmalloc` 慢；用的是 4 KB 小页，访问时 TLB 压力更大；物理上不连续，不能直接交给只接受单个起始地址的硬件。
- **内核地址空间的几个区**：线性映射区覆盖全部物理内存，`kmalloc` 和页分配器返回的地址在这里，`virt_to_phys()` 只对这个区有效；vmalloc 区放 `vmalloc` 和 `ioremap` 建立的映射，`/proc/vmallocinfo` 能看到每一段是谁建的；模块代码有单独的区。

| GFP 标志 | 能否睡眠 | 含义 | 用在哪 |
|---|---|---|---|
| `GFP_KERNEL` | 能 | 内存不够时可以回收、回写、等待 | 进程上下文的常规分配 |
| `GFP_ATOMIC` | 不能 | 不等待，可动用紧急预留 | 中断处理、持自旋锁期间 |
| `GFP_NOWAIT` | 不能 | 不等待，也不动用预留 | 能接受失败的机会性分配 |
| `GFP_NOIO` / `GFP_NOFS` | 能 | 可回收，但不发起 IO 或不进文件系统 | 块设备和文件系统驱动，防止回收时递归进自己 |
| `GFP_DMA` / `GFP_DMA32` | 取决于其它位 | 只从低地址区域分配 | 寻址能力不足的老设备 |
| `__GFP_ZERO` | 取决于其它位 | 返回前清零 | `kzalloc` 就是 `kmalloc` 加它 |

访问寄存器：

- **为什么要 ioremap**：开了 MMU 之后内核里所有访存用的都是虚拟地址，设备树 `reg` 给的是物理地址，必须先建立一段页表映射。`ioremap()` 做的就是这件事，并把这段映射的属性设成设备内存：不缓存、不合并、不乱序。
- **为什么用 readl 和 writel**：返回的指针类型带 `__iomem` 标记，不能直接解引用。`readl/writel` 保证每次调用恰好产生一次指定宽度的总线访问，带必要的屏障，并按小端解释数据；直接用指针读写，编译器可能把两次读合并成一次、把一次 32 位写拆成几次。8、16、64 位分别是 `readb`、`readw`、`readq` 这一组。轮询状态位用 `readl_poll_timeout()`，自带超时，不要手写死循环。
- **资源占用**：`devm_platform_ioremap_resource()` 在映射前先登记占用这段物理地址，两个驱动映射同一段时后者失败，`/proc/iomem` 里能看到每段地址归谁。

DMA 映射：

- **三种地址**：CPU 用虚拟地址访问内存；物理地址是内存在总线上的真实位置；设备发起 DMA 时用的是总线地址，类型是 `dma_addr_t`。没有 IOMMU 时总线地址通常等于物理地址；有 IOMMU 时设备用的是 IOMMU 翻译前的地址，和物理地址无关。所以写进硬件寄存器的地址只能来自 DMA 接口的返回值，不能自己用 `virt_to_phys()` 算。
- **一致性映射**：`dma_alloc_coherent(dev, size, &dma_handle, GFP_KERNEL)` 一次得到 CPU 用的虚拟地址和设备用的总线地址，这块内存 CPU 和设备可以同时访问，不需要显式同步。适合长期存在、双方都频繁访问的区域：描述符环、视频帧缓冲。大块时从 CMA 里分。
- **流式映射**：对一块已有的内存做 `dma_map_single(dev, buf, len, 方向)`，方向是 `DMA_TO_DEVICE`、`DMA_FROM_DEVICE` 或 `DMA_BIDIRECTIONAL`；传输结束后 `dma_unmap_single()`。映射期间这块内存归设备，CPU 不能碰；中途要看数据得先 `dma_sync_single_for_cpu()`，看完再 `dma_sync_single_for_device()` 交回去。适合一次性的收发缓冲。多段不连续的缓冲用散列表和 `dma_map_sg()`。
- **缓存一致性在哪处理**：ARM 上设备读写的是物理内存，CPU 读写经过缓存。流式映射时，发往设备的方向在映射时把缓存里的脏数据写回内存；从设备接收的方向在映射或解除映射时让对应的缓存行失效，CPU 之后读到的才是设备写入的新数据。这和 Cortex-M7 上 DMA 配合 Cache 的问题是同一件事，只是在 Linux 里由 DMA 接口按方向参数代劳，MCU 侧见 [02_ARM与MCU外设](02_ARM与MCU外设.md) 的"DMA"。
- **哪些内存不能做流式映射**：栈上的数组和 `vmalloc` 的内存。前者可能和别的变量共用缓存行，内核栈本身也可能来自 vmalloc 区；后者物理不连续。SPI、I2C 的收发缓冲同样要求用 `kmalloc` 的内存，因为控制器驱动可能拿它做 DMA。
- **寻址宽度**：probe 里用 `dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32))` 告诉内核设备能寻址多少位。内存超出设备寻址范围又没有 IOMMU 时，内核用一块低地址的中转缓冲来回拷贝，功能正常但多一次拷贝。
- **CMA**：启动时预留的一大块连续内存，通过 bootargs 的 `cma=` 或设备树 `reserved-memory` 里的 `shared-dma-pool` 节点指定大小。平时这块内存照常借给可移动的页使用，驱动要大块连续内存时内核把里面的页迁走再整块给出。摄像头帧缓冲、显示缓冲都从这里来，`/proc/meminfo` 的 `CmaTotal` 和 `CmaFree` 能看到余量。

一次流式 DMA 接收（示意代码，寄存器名为举例）：

```c
void *buf = kmalloc(len, GFP_KERNEL);              /* 线性映射区的内存 */
dma_addr_t dma;

dma = dma_map_single(dev, buf, len, DMA_FROM_DEVICE);
if (dma_mapping_error(dev, dma)) {
    kfree(buf);
    return -ENOMEM;
}
writel(lower_32_bits(dma), d->base + REG_DST);     /* 给硬件的是总线地址 */
writel(len, d->base + REG_LEN);
writel(CTRL_START, d->base + REG_CTRL);
if (!wait_for_completion_timeout(&d->done, msecs_to_jiffies(100)))
    ret = -ETIMEDOUT;                              /* 超时后还要让硬件停下来 */
dma_unmap_single(dev, dma, len, DMA_FROM_DEVICE);  /* 解除映射之后 CPU 才能读 buf */
```

内存问题的排查入口：`/proc/meminfo` 看总量、可用量和 CMA；`/proc/slabinfo` 或 `slabtop` 看哪类对象在增长；kmemleak（`CONFIG_DEBUG_KMEMLEAK`）定期扫描，把没有任何指针引用的已分配对象连同分配时的调用栈报告出来；KASAN 在每次访存时查影子内存，能当场抓到越界和释放后使用。后两个开销大，只在开发内核里开。

### 项目落点

- 智能园艺：V4L2 的帧缓冲由 videobuf2 通过 DMA 接口分配，采集、RGA、NPU 之间以 dma-buf 传递，零拷贝链路上每一段的内存来源和同步时机见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"DMA-BUF 的生命周期与缓存一致性"。
- AIRS：状态共享接口的共享页用页分配器分配并清零后映射给用户态，为什么不用 `kmalloc` 和 `vmalloc` 见 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 的"mmap 实现 remap_pfn_range 与 vm_insert_page"。
- 课程层面的虚拟内存、页表和缺页见 [10_操作系统与计算机网络](10_操作系统与计算机网络.md) 的"内存管理"。

### 面试题

**Q：kmalloc 和 vmalloc 有什么区别，各自用在哪？** ★

答：区别在物理上是否连续。`kmalloc` 从 slab 分配，返回线性映射区的地址，物理连续，速度快，配 `GFP_ATOMIC` 可以在中断里用，但能分的大小有限，越大越容易因碎片失败。`vmalloc` 逐页分配再建页表拼成一段连续的虚拟地址，物理上是散的，能分很大，但建页表慢、会睡眠、TLB 开销更大，也不能直接给硬件做 DMA。驱动里的私有结构和收发缓冲用 `kmalloc`；几百 KB 以上、只由 CPU 访问的大表用 `vmalloc`；拿不准大小时用 `kvmalloc`。

- 追问：kmalloc 最大能分多少？ → 取决于页大小和伙伴系统的最大阶，4 KB 页的默认配置是 4 MB。实际上运行一段时间后，几百 KB 的连续内存就可能分不到，所以大缓冲要在启动阶段分配或者走 CMA。
- 追问：kmalloc 的内存一定是清零的吗？ → 不是，要清零用 `kzalloc`。未清零的缓冲拷给用户态会泄露内核数据。
- 追问：要映射给用户态的内存用哪个？ → 用页分配器分整页并清零。`kmalloc` 不保证页对齐，同一页里还有别的对象；`vmalloc` 的要用 `vmalloc_user` 配 `remap_vmalloc_range`。

**Q：GFP_KERNEL 和 GFP_ATOMIC 的区别是什么，中断里分配失败了怎么办？** ★

答：区别在内存紧张时允许内核做什么。`GFP_KERNEL` 允许当前进程睡眠，等内核回收页缓存、回写脏页，所以成功率高，但只能在进程上下文、没持自旋锁时用。`GFP_ATOMIC` 承诺不睡眠，分不到就立刻返回空，为了提高成功率它可以动用一小块紧急预留。中断里只能用后者，而且必须检查返回值。失败时的处理取决于业务：丢弃这一帧并计数，或者把工作推迟到进程上下文再分配。更好的设计是不在中断里分配，在 probe 里预先分好一池缓冲循环使用。

- 追问：在持自旋锁时用了 GFP_KERNEL 会怎样？ → 内存充足时没事，紧张时会睡眠，触发 "sleeping function called from invalid context"。这类 bug 偶发，要靠 `CONFIG_DEBUG_ATOMIC_SLEEP` 提前暴露。
- 追问：内存耗尽时内核怎么办？ → 回收不出内存就触发 OOM 杀手，按得分挑一个用户进程杀掉来腾内存，日志里有 "Out of memory: Killed process"。关键进程可以调低 `oom_score_adj`。

**Q：驱动访问寄存器为什么要先 ioremap，为什么不能直接解引用指针？** ★

答：因为内核运行在虚拟地址空间里，寄存器的物理地址没有映射就访问会触发缺页异常。`ioremap` 为这段物理地址建立页表，并标记为设备内存，保证访问不被缓存、不被合并。拿到的地址也不该直接解引用：`readl/writel` 保证一次调用对应一次确定宽度的总线访问并带屏障，直接用指针的话，编译器优化可能合并相邻的读、拆分一次写，对"读一次清状态""写入顺序有要求"的寄存器是致命的。

- 追问：这和 MCU 上直接写寄存器地址有什么不同？ → MCU 没有 MMU，地址就是物理地址，用 `volatile` 指针保证每次访问都真实发生。Linux 里多了地址映射这一步，`readl/writel` 承担了 `volatile` 的角色。
- 追问：两个驱动映射同一段地址会怎样？ → 用带资源登记的接口时第二个会失败，返回 `-EBUSY`。直接调 `ioremap` 不做登记，两边会互相覆盖配置，这类问题在 `/proc/iomem` 里看归属。
- 追问：等一个状态位怎么写？ → 用 `readl_poll_timeout()`，给出条件、轮询间隔和超时；原子上下文用它的 atomic 版本。手写的 `while` 在硬件异常时会永远卡住。

**Q：DMA 映射有哪两种，缓存一致性是怎么保证的？** ★

答：一致性映射和流式映射。一致性映射用 `dma_alloc_coherent` 分配，CPU 和设备可以随时同时访问，适合描述符环、帧缓冲这种长期存在的内存。流式映射是对已有缓冲做 `dma_map_single`，按方向声明数据流向，映射期间内存归设备，解除映射后归 CPU，适合一次性的收发。缓存一致性就藏在这两个时刻：发往设备时，映射动作把 CPU 缓存里的脏数据写回内存；从设备接收时，让对应的缓存行失效，CPU 之后读到的是设备写进内存的数据。

- 追问：流式映射期间 CPU 偷偷读了缓冲会怎样？ → 可能读到缓存里的旧值，也可能把旧缓存行在之后回写、盖掉设备刚写入的数据。必须先调 `dma_sync_single_for_cpu()`。
- 追问：为什么栈上的缓冲不能做 DMA？ → 它和栈上别的变量共享缓存行，按行做失效或回写会破坏邻居；内核栈还可能来自 vmalloc 区，没有固定的物理地址关系。
- 追问：方向参数填错了会怎样？ → 在缓存不一致的平台上数据会错：该回写的没回写，设备读到旧数据；该失效的没失效，CPU 读到旧数据。开 `CONFIG_DMA_API_DEBUG` 可以查出方向和大小不匹配的用法。

**Q：虚拟地址、物理地址、总线地址是什么关系，IOMMU 起什么作用？**

答：虚拟地址是 CPU 经过 MMU 之前用的地址；物理地址是内存的真实位置；总线地址是设备做 DMA 时发到总线上的地址。IOMMU 是设备一侧的 MMU：设备发出的地址先经它翻译再到物理内存。它带来三个好处：把物理上分散的页拼成设备眼里连续的一段，设备不再要求物理连续的大块内存；寻址只有 32 位的设备能访问高地址内存；设备只能访问被映射给它的页，有隔离作用。因为有这层翻译，驱动必须用 DMA 接口返回的 `dma_addr_t`，不能假设它等于物理地址。

- 追问：没有 IOMMU、设备又只能寻址 32 位怎么办？ → 内核用低地址的一块中转缓冲，数据多拷一次。性能敏感的设备应该让缓冲本身分在低地址区。
- 追问：dma-buf 和这些是什么关系？ → dma-buf 的导入者拿到的就是这块内存针对本设备的总线地址表，每个导入设备各有一份映射。

**Q：CMA 是什么，驱动申请大块连续内存失败怎么查？**

答：CMA 是启动时预留的一块连续物理内存区域。平时它不闲置，内核把可移动的页放在里面；驱动通过 DMA 接口申请大块连续内存时，内核把这些页迁走，整块交给驱动。摄像头和显示的帧缓冲靠它。申请失败先看 `/proc/meminfo` 的 `CmaTotal` 和 `CmaFree`：总量就不够，改 bootargs 的 `cma=` 或设备树里的预留节点；总量够但剩余不足，算一下各个使用者的需求，比如 `缓冲区个数 × 每帧字节数`；剩余够却仍然失败，可能是里面有迁不走的页，日志里会有分配失败的告警。

- 追问：预留多大合适？ → 按最坏情况下同时存在的大缓冲求和再留余量。预留过大不会浪费（可移动页还能用），但会挤占不可移动分配的空间。
- 追问：裁剪内核时和它有什么关系？ → 关掉 CMA 相关配置或删掉预留节点后，依赖大块连续内存的驱动会在申请缓冲时失败，现象是设备能 probe、开流时报内存不足。

**Q：怀疑内核驱动有内存泄漏或越界，怎么查？**

答：先确认现象，再用工具定位。泄漏的现象是 `/proc/meminfo` 里 `Slab` 或 `SUnreclaim` 持续增长，`slabtop` 能看到是哪个大小档位的对象在涨。定位用 kmemleak：它周期扫描内存，把找不到任何引用的已分配块连同分配时的调用栈写到 debugfs 的 `kmemleak` 文件里。越界和释放后使用用 KASAN：它给每段内存维护影子标记，每次访存都检查，出错当场打印访问点、分配点和释放点三个调用栈。两者都要重新编译内核并且明显拖慢系统，只在开发阶段用。

- 追问：没有条件重编内核呢？ → 用压力测试放大现象：反复绑定解绑驱动、反复打开关闭设备，观察内存曲线；配合 `slub_debug` 启动参数给对象加红区和毒化，能抓到一部分越界。
- 追问：devm 分配的内存会泄漏吗？ → 设备解绑时会统一释放，不会永久泄漏。但在一个长期绑定的设备上反复 `devm_kzalloc` 而不释放，内存会一直涨到解绑为止，运行期反复申请的缓冲不该用 devm。

## 11 常用外设子系统

### 核心结论

- 各子系统的形态相同：核心层定义统一接口；控制器驱动作为提供者注册能力；外设驱动作为使用者，通过设备树里的引用和 `devm_xxx_get()` 取用。sensor 驱动 probe 里拿的时钟、电源、GPIO，分别是 clk、regulator、GPIO 三个子系统的使用者接口。
- GPIO 用描述符接口，驱动只操作逻辑值，有效电平写在设备树里；I2C 和 SPI 外设的寄存器访问首选 regmap。
- 每个子系统在 debugfs 或用户态都有观察入口，排查"外设不工作"时先用它们确认时钟开没开、电源上没上、引脚复用对不对，再动示波器。

### 原理

| 子系统 | 使用者接口 | 设备树属性 | 观察入口 |
|---|---|---|---|
| GPIO | `devm_gpiod_get()`、`gpiod_set_value()`、`gpiod_to_irq()` | `xxx-gpios` | `gpioinfo`、`/sys/kernel/debug/gpio` |
| pinctrl | 一般不用写，probe 前自动切到 default 状态 | `pinctrl-names`、`pinctrl-0` | `/sys/kernel/debug/pinctrl/*/pinmux-pins` |
| 时钟 | `devm_clk_get()`、`clk_prepare_enable()`、`clk_set_rate()` | `clocks`、`clock-names`、`assigned-clocks` | `/sys/kernel/debug/clk/clk_summary` |
| 复位 | `devm_reset_control_get()`、`reset_control_assert()`、`reset_control_deassert()` | `resets`、`reset-names` | 无专门入口，看外设状态寄存器 |
| 电源 | `devm_regulator_get()`、`regulator_enable()`、`regulator_set_voltage()` | `xxx-supply` | `/sys/kernel/debug/regulator/regulator_summary` |
| I2C | `i2c_transfer()`、SMBus 辅助函数、regmap | 控制器节点下的子节点，`reg` 为从地址 | `i2cdetect`、`i2cget`、`i2ctransfer` |
| SPI | `spi_sync()`、`spi_write_then_read()`、regmap | 子节点，`reg` 为片选号，`spi-max-frequency` | `spidev` 加测试程序 |
| input | `input_report_key()`、`input_sync()` | 如 `gpio-keys` 节点 | `evtest`、`/dev/input/eventX` |
| PWM | `devm_pwm_get()`、`pwm_apply_state()` | `pwms` | `/sys/class/pwm/` |
| 串口 | 应用经 tty 设备节点和 termios 使用 | 控制器节点、`aliases` 决定编号 | `/proc/tty/driver/` 下的统计 |
| 看门狗 | 应用经 `/dev/watchdog` 使用 | `timeout-sec` | 见本文"12 根文件系统与升级" |

GPIO 与 pinctrl：

- **描述符接口**：`devm_gpiod_get(dev, "reset", GPIOD_OUT_LOW)` 按名字找到设备树里的 `reset-gpios`，同时设好方向和初始值。之后 `gpiod_set_value(desc, 1)` 里的 1 是逻辑上的"有效"，实际输出高还是低由设备树说明符里的 `GPIO_ACTIVE_LOW` 决定，换一块极性相反的板子只改设备树。旧的整数编号接口（`gpio_request` 一类）已经不推荐。
- **cansleep**：SoC 自带的 GPIO 写寄存器就完成，可以在中断里操作；挂在 I2C 扩展芯片上的 GPIO 要经过一次 I2C 传输，会睡眠。驱动不知道引脚接在哪种控制器上时用 `gpiod_set_value_cansleep()`，它只能在进程上下文调。
- **GPIO 中断**：`gpiod_to_irq()` 把引脚换成中断号再申请；纯按键、LED 这类不用写驱动，设备树里写 `gpio-keys`、`gpio-leds` 节点由通用驱动处理。
- **用户态操作**：`/sys/class/gpio` 的导出接口已废弃，现在用 `/dev/gpiochipN` 字符设备和 libgpiod 的 `gpiodetect`、`gpioinfo`、`gpioset`、`gpioget`、`gpiomon`。已经被内核驱动占用的引脚在 `gpioinfo` 里显示使用者名字，用户态再申请会得到 `EBUSY`。
- **pinctrl 的两件事**：引脚复用（这个脚当 GPIO、串口还是时钟输出）和电气配置（上下拉、驱动强度、施密特触发）。一个引脚同一时刻只能属于一个使用者，两个节点争同一个脚时后 probe 的那个失败，dmesg 里有引脚已被占用的报错。设备节点可以定义 default 和 sleep 两个状态，休眠时把引脚切到省电配置。

时钟、复位、电源：

- **时钟树**：通用时钟框架把晶振、PLL、选择器、分频器、门控都抽象成节点连成树。`clk_summary` 里每个时钟一行，能看到使能计数、当前频率和父子关系。
- **prepare 和 enable 为什么分两步**：`clk_enable()` 要求能在原子上下文调用，只做写门控位这种瞬时操作；有些时钟打开时要等 PLL 锁定，或者时钟芯片挂在 I2C 上，这部分可能睡眠的操作放在 `clk_prepare()` 里。驱动通常直接用合在一起的 `clk_prepare_enable()`，只有需要在中断里频繁开关时钟时才拆开，在 probe 里 prepare、在中断里 enable。
- **使能计数与无人使用的时钟**：多个使用者共用一个时钟时按计数管理，最后一个关闭才真正关。内核启动末尾会把没有任何驱动使用的时钟统一关掉，引导程序里开着、但内核里没有驱动认领的外设因此突然停工；调试时可以加 bootargs `clk_ignore_unused` 验证是不是这个原因，正确的修法是让对应驱动去获取并使能时钟。
- **设备树里预置频率**：`assigned-clocks`、`assigned-clock-rates`、`assigned-clock-parents` 让时钟框架在驱动 probe 之前就把频率和父时钟设好，驱动里不用硬编码。
- **复位**：`reset_control_assert()` 让外设进入复位，`deassert` 释放，典型顺序是开时钟、复位、延时、释放。它管的是 SoC 内部的复位线；板级的复位引脚属于 GPIO。
- **电源**：每路电源是一个 regulator，使用者 `regulator_enable()` 增加计数。设备树里带 `regulator-always-on` 的不会被关，`regulator-boot-on` 表示引导阶段已打开。节点里漏写 `xxx-supply` 时内核给一个假的 regulator 并打印 "using dummy regulator"，驱动照常运行，但那路电实际没人管。电源芯片本身是 I2C 设备，所以依赖它的外设驱动常常要延迟探测一两轮。

I2C、regmap 与 SPI：

- **I2C 的四个对象**：`i2c_adapter` 代表一条总线，由控制器驱动注册，里面的 `master_xfer` 负责产生时序；`i2c_client` 代表总线上的一个器件，记录所属 adapter 和从地址；`i2c_driver` 是器件驱动；i2c-core 负责匹配和转发。器件驱动只调 `i2c_transfer()`，不关心底下是哪家的控制器。
- **一次寄存器读**：由两个 `i2c_msg` 组成，第一个写寄存器地址，第二个带 `I2C_M_RD` 读数据，放在同一次 `i2c_transfer()` 里，两段之间是重复起始条件，没有停止位。返回值是成功传输的 msg 个数，器件无应答时是负的错误码。传输会睡眠，不能在硬中断里调。时序本身见 [04_通信协议](04_通信协议.md) 的"I2C"。
- **regmap**：把"按寄存器地址读写"抽象出来，底下可以是 I2C、SPI 或内存映射。`devm_regmap_init_i2c()` 时用 `regmap_config` 说明寄存器地址几位、值几位、最大地址；之后用 `regmap_read()`、`regmap_write()`、`regmap_update_bits()`。它带锁，可选寄存器缓存以减少总线访问，debugfs 的 `regmap/<设备>/registers` 能直接导出全部寄存器值。
- **SPI**：`spi_controller` 对应控制器，`spi_device` 记录片选、模式和最高频率。一次片选有效期间的若干段收发组成一个 `spi_message`，每段是一个 `spi_transfer`；`spi_sync()` 阻塞到完成。简单的"先写命令再读数据"用 `spi_write_then_read()`。收发缓冲要用 `kmalloc` 的内存，控制器可能对它做 DMA。用户态测试用 `spidev`。
- **I2C 调试工具**：`i2cdetect -y N` 扫总线，格子里显示地址表示有应答但没驱动绑定，`UU` 表示地址已被内核驱动占用，`--` 表示无应答。`i2cget`、`i2cset` 读写 8 位寄存器地址的器件；16 位寄存器地址的用 `i2ctransfer -f -y 3 w2@0x1a 0x30 0x08 r1` 这种写法，`-f` 表示即使有驱动绑定也强制访问。

input 与串口：

- **input**：驱动分配 `input_dev`，用 `input_set_capability()` 声明能上报哪些事件（按键、相对位移、绝对坐标），注册后在事件发生时 `input_report_key()` 加 `input_sync()`。应用从 `/dev/input/eventX` 读到定长的 `struct input_event`（时间、类型、编码、值），`evtest` 可以直接看。
- **串口的层次**：应用读写 `/dev/ttyS2` → tty 核心 → 线路规程（负责回显、行缓冲、特殊字符处理）→ 串口核心 → 具体的 UART 驱动。原始模式就是把线路规程的加工全部关掉。RS485 的方向控制可以交给驱动，通过设备树属性或 `TIOCSRS485` 配置。应用侧的用法见 [04_通信协议](04_通信协议.md) 的"UART与RS485"。

读一个 16 位地址的寄存器，两种写法（示意代码）：

```c
static int demo_read_reg(struct i2c_client *client, u16 reg, u8 *val)
{
    u8 addr[2] = { reg >> 8, reg & 0xff };               /* 寄存器地址高字节在前 */
    struct i2c_msg msgs[2] = {
        { .addr = client->addr, .flags = 0,        .len = 2, .buf = addr },
        { .addr = client->addr, .flags = I2C_M_RD, .len = 1, .buf = val  },
    };
    int ret = i2c_transfer(client->adapter, msgs, 2);    /* 两段之间是重复起始 */

    return ret == 2 ? 0 : (ret < 0 ? ret : -EIO);
}

static const struct regmap_config demo_regmap_cfg = {
    .reg_bits = 16, .val_bits = 8, .max_register = 0x3fff,
};
/* probe 里：d->map = devm_regmap_init_i2c(client, &demo_regmap_cfg);
 * 之后：  regmap_read(d->map, 0x3008, &v);
 *         regmap_update_bits(d->map, 0x3000, BIT(0), BIT(0));   只改 bit0，其余位不动 */
```

### 项目落点

- 智能园艺：摄像头 sensor 的上电用到电源、时钟、复位引脚和 pinctrl 四样，主时钟在设备树里写了却量不到波形的问题就是漏了 pinctrl，见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"IMX415 上电时序 时钟 复位 电源"；`i2cdetect`、时钟汇总表、pinctrl 调试节点的用法见"摄像头调试工具 media-ctl v4l2-ctl 与示波器"。同一个项目里 Hi3861 上的 I2C 传感器走的是 MCU SDK 的接口，和这里的内核框架无关。
- 开鸿：插件在用户态通过串口设备节点访问 RS485 设备，用到的是串口这一行的应用侧接口。

### 面试题

**Q：Linux 内核里 I2C 驱动分哪几层，一次寄存器读是怎么发出去的？** ★

答：分控制器驱动和器件驱动两层，中间是 i2c-core。控制器驱动是 platform 驱动，probe 里注册一个 `i2c_adapter`，提供真正操作硬件产生起始、地址、数据、停止的传输函数；器件驱动是 `i2c_driver`，和设备树里控制器节点下的子节点匹配，得到一个 `i2c_client`。读寄存器时器件驱动构造两个 `i2c_msg`：第一个是写方向，内容是寄存器地址；第二个带读标志。两个 msg 交给一次 `i2c_transfer()`，核心层拿总线锁后调控制器的传输函数，线上的时序是起始、写地址、寄存器地址、重复起始、读地址、数据、停止。

- 追问：为什么两段要放在一次 transfer 里？ → 放在一次里，两段之间是重复起始，总线不释放；分两次调用的话中间有停止位，多主或多线程环境下别的传输可能插进来，有些器件在停止位后还会把寄存器指针复位。
- 追问：返回负的错误码一般是什么原因？ → 器件没应答：地址错、没上电、还在复位中、上拉电压不对。先确认电源、时钟和复位，再看波形。
- 追问：能在中断处理函数里读 I2C 吗？ → 硬中断里不能，传输会睡眠等待完成。用线程化中断，在线程函数里读。

**Q：regmap 是什么，为什么推荐用它？**

答：regmap 是内核对"寄存器读写"的统一封装。驱动用一个 `regmap_config` 描述寄存器地址和值的位宽，之后只调 `regmap_read`、`regmap_write`、`regmap_update_bits`，不再自己拼 I2C 或 SPI 报文。好处有四个：同一份器件驱动可以同时支持 I2C 和 SPI 两种接法；自带锁，读改写是原子的；可选缓存，读不常变的寄存器不用上总线，休眠唤醒后还能把缓存整体回写；debugfs 里能直接看全部寄存器的当前值。

- 追问：缓存有什么要注意的？ → 会被硬件自己改变的寄存器（状态位、计数器）要标成易变，不走缓存，否则读到的永远是旧值。
- 追问：`regmap_update_bits` 做了什么？ → 读出当前值，按掩码改掉指定的位，值有变化才写回，整个过程在 regmap 的锁里完成。

**Q：i2cdetect 扫出来的 UU、地址和两个横线分别是什么意思，扫不到就说明硬件坏了吗？**

答：显示地址数字表示这个地址有器件应答、但没有内核驱动绑定；`UU` 表示这个地址已经被内核驱动占用，工具跳过了探测；两个横线表示没有应答。扫不到不能直接下结论说硬件坏了。器件要应答需要电源、时钟、复位同时满足，而这些通常由它的驱动在 probe 或上电回调里控制；驱动 probe 失败后会把电源和复位恢复到下电状态，这时去扫当然没有应答。要么在驱动上电函数后临时加延时，趁上电窗口去扫和测量；要么手动把电源和复位置成工作状态再扫。

- 追问：扫描本身有风险吗？ → 有一点。探测是对每个地址发一次读或写，个别器件会把它当成有效操作，比如 EEPROM 的地址指针被改动。所以工具启动时有警告，生产环境不随便扫。
- 追问：I2C 能通，但器件功能不正常呢？ → I2C 只是控制通路。摄像头的数据走 MIPI，电源芯片的输出要看电压，控制通了只说明前半段没问题。

**Q：驱动里怎么控制一个 GPIO，有效电平怎么处理，用户态又怎么操作？** ★

答：驱动里用描述符接口。`devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH)` 按功能名取设备树里的 `reset-gpios`，并设成输出、初始为"有效"。之后 `gpiod_set_value()` 写的都是逻辑值：1 表示有效，0 表示无效；有效对应高电平还是低电平由设备树里的 `GPIO_ACTIVE_LOW` 或 `GPIO_ACTIVE_HIGH` 决定，驱动代码里不出现电平。用户态用 `/dev/gpiochipN` 字符设备，命令行是 libgpiod 的 `gpioset`、`gpioget`、`gpiomon`，老的 sysfs 导出方式已废弃。

- 追问：极性写反了是什么现象？ → 驱动以为释放了复位，实际一直按着，器件读不到 ID；或者以为拉高了使能，实际是关的。查法是在驱动操作之后量这个引脚的实际电平，和手册对比。
- 追问：用户态想操作一个已经被驱动占用的引脚？ → 申请会失败，返回 `EBUSY`。这是设计如此，避免两边同时控制。调试时可以临时把驱动解绑。
- 追问：输出引脚初始化时怎么避免毛刺？ → 获取时就指定初始输出值，框架会先设好输出锁存值再切换方向。先切成输出再写值，中间会有一小段输出默认电平，对继电器、复位线可能造成一次误动作。

**Q：pinctrl 子系统是做什么的，引脚冲突是什么现象？**

答：它管两件事：引脚复用，决定一个物理引脚接到 SoC 内部哪个功能；电气配置，上下拉、驱动强度等。设备节点里用 `pinctrl-0` 引用一组引脚配置，驱动核心在 probe 之前自动应用。冲突是指两个设备节点要用同一个引脚：先 probe 的拿到，后 probe 的在应用 pinctrl 状态时失败，probe 不被调用，dmesg 里有该引脚已被另一个设备占用的报错。另一种更隐蔽的情况是漏配：外设控制器正常工作、寄存器读写都对，但信号没有复用到引脚上，内核没有任何报错。

- 追问：漏配怎么发现？ → 看 debugfs 里 pinctrl 的 `pinmux-pins`，每个引脚当前属于谁、是什么功能一目了然；再用示波器确认引脚上有没有波形。
- 追问：GPIO 和 pinctrl 是什么关系？ → 申请一个 GPIO 时，GPIO 子系统会通知 pinctrl 把这个脚切到 GPIO 功能；同一个脚已经被复用成别的功能且设为独占时，申请会失败。

**Q：clk_prepare 和 clk_enable 为什么是两个函数？内核起来后外设突然不工作可能和时钟有什么关系？**

答：因为开时钟的动作里有的会睡眠、有的不会。等 PLL 锁定、通过 I2C 配置外部时钟芯片这类操作可能睡眠，放在 prepare 里，只能在进程上下文调；写一个门控位是瞬时的，放在 enable 里，可以在中断或持自旋锁时调。大多数驱动在 probe 里一次调 `clk_prepare_enable()`。外设突然不工作的典型原因是内核启动末尾会关闭所有没人使用的时钟：这个外设在引导程序里被打开过，内核里它的驱动没有获取并使能时钟，前面能用只是沾了引导程序的光。

- 追问：怎么确认是这个原因？ → bootargs 加 `clk_ignore_unused` 再试，现象消失就是它；再到 `clk_summary` 里看这路时钟的使能计数是不是 0。
- 追问：设备树写了 clocks，时钟就一定开了吗？ → 不是。`clocks` 只是让驱动能找到这路时钟，要驱动调用使能才会开；信号要出现在引脚上还得 pinctrl 把引脚复用成时钟输出。这是两个子系统管的两件事。
- 追问：电源上有类似的问题吗？ → 有。没人使用的 regulator 在启动末尾也会被关，除非标了 `regulator-always-on`。设备树漏写 supply 时驱动拿到的是假的 regulator，那路电完全靠引导阶段的状态或硬件默认。

**Q：input 子系统是怎么把一个按键事件送到应用的？**

答：驱动 probe 时分配并注册一个 `input_dev`，声明它会产生哪些事件。按键中断来了，驱动读电平后调 `input_report_key(dev, 键码, 按下或松开)`，再调 `input_sync()` 表示这一组事件结束。input 核心把事件分发给事件处理层，evdev 把它放进每个打开者的缓冲区；应用从 `/dev/input/eventX` 读出 `struct input_event`，里面是时间戳、类型、编码和值。普通的 GPIO 按键不用写驱动，设备树里写一个 `gpio-keys` 节点，通用驱动自带消抖。

- 追问：消抖在哪做？ → `gpio-keys` 节点的 `debounce-interval` 属性，驱动在中断后延时这段时间再读电平；硬件支持的话交给 GPIO 控制器的硬件消抖。
- 追问：应用怎么知道哪个 event 节点是哪个设备？ → 读 `/proc/bus/input/devices`，或者用 `/dev/input/by-path/` 下的稳定链接，不依赖编号。

**Q：SPI 设备驱动怎么写，和 I2C 驱动有什么不同？**

答：按原理掌握，结构和 I2C 驱动同构。写一个 `spi_driver`，probe 里拿到 `spi_device`，设置模式、位宽和最高频率后调 `spi_setup()`；数据收发用 `spi_sync()` 提交一个 `spi_message`，里面可以串多个 `spi_transfer`，整个 message 期间片选保持有效。不同点有三处：SPI 没有地址，靠片选区分器件，设备树里的 `reg` 是片选号；SPI 是全双工，每个 transfer 同时有发和收两个缓冲；速率高，控制器常用 DMA，所以缓冲必须是 `kmalloc` 的内存，不能用栈上数组。

- 追问：一次读寄存器怎么组织？ → 两个 transfer 放一个 message：第一个发命令和地址，第二个收数据，中间片选不抬起。简单情况用 `spi_write_then_read()`，它内部用自己的缓冲，调用方可以传栈上数据。
- 追问：不想写内核驱动行不行？ → 可以，设备树里把器件声明成 `spidev` 支持的类型，用户态通过 `/dev/spidevX.Y` 的 ioctl 收发，适合验证和低速场合。

## 12 根文件系统与升级

### 核心结论

- 根文件系统是让 init 能跑起来的最小集合：BusyBox 提供的命令、C 库和动态链接器、`/etc` 下的配置与启动脚本，再加上 `/dev`、`/proc`、`/sys`、`/tmp` 几个挂载点。
- 随时可能掉电的设备，文件系统按"只读的系统分区、内存里的临时目录、独立的可写数据分区"三块设计；数据分区上更新文件用"写临时文件、fsync、改名"。
- 升级要保证任何时刻掉电都还有一套能启动的系统，标准做法是 A/B 双分区加启动计数回滚。进程卡死靠业务心跳加硬件看门狗兜底。

### 原理

根文件系统的组成：

| 目录 | 内容 | 来源 |
|---|---|---|
| `/bin`、`/sbin`、`/usr/bin` | 命令，绝大多数是指向 BusyBox 的链接 | BusyBox |
| `/lib`、`/usr/lib` | C 库、动态链接器、其它共享库、内核模块（`/lib/modules/`） | 工具链和各软件包 |
| `/etc` | `inittab`、`init.d/`、`fstab`、`passwd`、网络配置 | 骨架文件和 overlay |
| `/dev` | 设备节点 | devtmpfs，启动时由内核挂载 |
| `/proc`、`/sys` | 内核导出的进程信息和设备模型 | 启动脚本挂载 procfs、sysfs |
| `/tmp`、`/run`、`/var` | 运行时的临时文件、pid 文件、日志 | 通常挂 tmpfs |
| `/data` 或 `/userdata` | 需要持久化的配置和业务数据 | 独立的可写分区 |

文件系统类型：

| 类型 | 介质 | 读写 | 压缩 | 掉电表现 | 用在哪 |
|---|---|---|---|---|---|
| ext4 | eMMC、SD 等块设备 | 读写 | 无 | 有日志，元数据一致；正在写的文件内容不保证 | 通用，数据分区首选 |
| squashfs | 块设备 | 只读 | 有 | 没有写操作，不会损坏 | 只读的系统分区 |
| erofs | 块设备 | 只读 | 有 | 同上 | 比 squashfs 随机读更快的只读系统分区 |
| f2fs | eMMC、SD | 读写 | 可选 | 日志结构，针对闪存优化 | 写入频繁的数据分区 |
| ubifs | 裸 NAND，经 MTD 和 UBI | 读写 | 有 | 日志结构，为掉电设计 | 裸 NAND 上的根和数据 |
| jffs2 | 小容量 NOR | 读写 | 有 | 掉电安全，挂载要全盘扫描 | 几十 MB 以内的 NOR |
| tmpfs | 内存 | 读写 | 无 | 掉电即丢 | `/tmp`、`/run`、日志缓冲 |
| overlayfs | 叠在别的文件系统上 | 上层可写 | 取决于下层 | 取决于上层所在的文件系统 | 只读根上叠一层可写 |

- **eMMC 和裸 NAND 的区别**：eMMC 内部自带控制器，坏块管理和磨损均衡在芯片里做完，对外是普通块设备，上面直接放 ext4、squashfs。裸 NAND 没有这一层，内核里要经 MTD 驱动访问，再由 UBI 做坏块管理和磨损均衡，文件系统用 ubifs。在裸 NAND 上直接用 ext4 会很快把固定位置的块写坏。
- **ext4 的日志保证什么**：默认的 ordered 模式只把元数据写日志，并保证文件数据先于相关元数据落盘。掉电后重新挂载时回放日志，目录结构是一致的；但掉电瞬间正在写的那个文件可能是旧内容、半截或零长度。要让数据确实到达介质，应用必须 `fsync()`。
- **只读根怎么处理要写的地方**：`/tmp`、`/run`、`/var/log` 挂 tmpfs；需要持久化的少量文件放数据分区；必须改 `/etc` 的情况，用 overlayfs 把只读的系统分区作为下层、数据分区上的一个目录作为上层，读的时候两层合并，写的时候文件先被复制到上层再改。恢复出厂设置就是清空上层。
- **原子地更新一个文件**：先在同一个目录下写一个临时文件，`fsync` 它，再 `rename` 成目标名，最后对所在目录也 `fsync` 一次。同一文件系统内的改名是原子的元数据操作：掉电发生在改名之前，旧文件原样还在；发生在之后，新文件已经完整。漏掉改名前的 `fsync`，可能出现改名已经生效、数据还没落盘，重启后得到一个零长度的文件。直接打开目标文件截断重写是最危险的写法，掉电窗口里文件是空的。
- **减少写入**：eMMC 有擦写寿命，日志先写内存文件系统再定期成批落盘，状态类数据变化才写；挂载加 `noatime` 避免每次读文件都更新访问时间。数据分区在启动时做一次文件系统检查，修不好就重建并恢复默认配置，保证设备总能起来。

分区与升级：

- **分区**：eMMC 上用 GPT 分区表，典型布局是引导程序、内核与设备树（boot）、根文件系统、用户数据，A/B 方案下 boot 和根文件系统各有两份，再加一个存放启动状态的小分区。内核命令行用分区标识找根文件系统，不依赖设备编号。
- **A/B 升级的流程**：系统运行在 A 槽时，升级程序把新镜像整个写进 B 槽，写完校验哈希或签名；通过后把启动状态改成"下次从 B 启动，剩余尝试次数为 N"并重启。引导程序每次从 B 启动前把次数减一；新系统起来、业务自检通过后把 B 标记为"成功"，次数不再递减。如果新系统起不来或自检不过，次数减到零时引导程序自动切回 A。整个过程中正在运行的那一套从未被改写，任何时刻掉电都有一套完整系统可用。
- **和恢复模式方案比较**：另一种做法是只有一套系统加一个很小的恢复系统，升级时重启进恢复系统，由它改写主系统。它省存储，但升级中途掉电后主系统是坏的，只能回到恢复系统重试，期间设备不可用；A/B 占两倍系统分区，但升级在后台完成、失败可回滚、停机时间只有一次重启。
- **其它要考虑的**：升级包要签名校验，防止刷入非法固件；数据分区的配置格式要带版本号，新系统能读旧格式，回滚后旧系统遇到新格式也不能崩；差分升级能减小下载量，但要求基础版本完全一致。

硬件看门狗：

- **接口**：打开 `/dev/watchdog` 即开始计时，周期性写任意数据或调 `WDIOC_KEEPALIVE` 就是喂狗，超时没喂则整机复位；`WDIOC_SETTIMEOUT` 设超时秒数。关闭设备时默认不停表：只有关闭前写入字符 `V` 才会停止，进程被杀或崩溃时不会写这个字符，看门狗继续走，这正是想要的行为。内核开了 `CONFIG_WATCHDOG_NOWAYOUT` 则一旦启动就无法停止。
- **谁来喂**：喂狗条件要和业务挂钩。让一个独立的守护进程无条件定时喂，只能证明内核和这个守护进程还活着，业务进程死锁时它照喂不误。正确做法是业务主循环确认各工作线程的心跳都在更新才喂。
- **覆盖启动阶段**：看门狗在应用启动后才打开的话，内核启动中途卡死没人管。要求高的产品在引导程序里就启动看门狗，超时设得比正常启动时间长，应用起来后接手。

原子更新文件和喂狗（示意代码，省略部分错误处理）：

```c
int save_atomic(const char *path, const void *buf, size_t len)
{
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);      /* 和目标同目录、同文件系统 */
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    if (write(fd, buf, len) != (ssize_t)len || fsync(fd) != 0) {   /* 数据先落盘 */
        close(fd); unlink(tmp); return -1;
    }
    close(fd);
    return rename(tmp, path);                        /* 原子替换，之后再对目录 fsync 一次 */
}

int wd = open("/dev/watchdog", O_WRONLY);            /* 打开即开始计时 */
int timeout = 15;
ioctl(wd, WDIOC_SETTIMEOUT, &timeout);
while (running) {
    if (capture_alive() && infer_alive())            /* 各线程心跳都在更新才喂 */
        ioctl(wd, WDIOC_KEEPALIVE, 0);
    sleep(5);
}
write(wd, "V", 1);                                   /* 正常退出才写魔术字符停表 */
close(wd);
```

### 项目落点

智能园艺当前的根文件系统是可读写的 ext4，改成只读系统分区加数据分区的方案和理由见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"根文件系统类型与异常掉电"；进程崩溃由启动脚本拉起、卡死要补硬件看门狗，见"BusyBox init 进程守护与硬件看门狗"；固件分区见"RK3588 启动链与固件分区"。MCU 侧的看门狗见 [02_ARM与MCU外设](02_ARM与MCU外设.md) 的"看门狗与低功耗"，开鸿项目所在的 OpenHarmony 标准系统系统分区默认只读，调试时替换动态库要先重新挂载成可写。

### 面试题

**Q：设备随时可能被拔电，根文件系统应该怎么设计？** ★

答：把"不变的"和"会变的"分开。系统和程序放只读分区，用 squashfs 这类只读压缩文件系统，没有写操作就不存在写到一半；运行时的临时文件、pid 文件、日志缓冲放 tmpfs，掉电丢了无所谓；必须持久化的配置和业务数据放一个单独的 ext4 数据分区，写的时候用"临时文件、fsync、改名"保证原子性。这样最坏情况是丢掉最近一次还没落盘的数据，系统本身永远能启动。

- 追问：ext4 有日志，为什么还不放心？ → 日志默认只保证元数据一致，也就是目录结构不坏；掉电瞬间正在写的文件内容没有保证。可读写的根分区上只要有偶然的写入撞上掉电，次数多了总会出问题。
- 追问：程序非要改 /etc 下的文件怎么办？ → 用 overlayfs 在只读根上叠一层放在数据分区的可写层，或者把那个文件做成指向数据分区的软链接。
- 追问：换成只读压缩文件系统对启动时间有什么影响？ → 镜像更小，从存储读得更快；读的时候要解压，多花 CPU。CPU 快、选解压快的算法时一般持平或略快，还省掉了 ext4 挂载时回放日志的时间。要以两种镜像各测一次为准。

**Q：写配置文件时怎么保证掉电后文件不坏？**

答：不直接改原文件。在同一目录下新建一个临时文件写入全部内容，`fsync` 让数据落盘，再 `rename` 成目标文件名。改名在同一个文件系统内是原子的：掉电在改名前，读到的是完整的旧文件；掉电在改名后，读到的是完整的新文件，不会出现半截。要再严格一点，改名后对所在目录也 `fsync`，保证这次改名本身已经落盘。

- 追问：省掉 fsync 会怎样？ → 改名是元数据操作，可能先于文件数据落盘。掉电后目录项已经指向新文件，但数据块还没写，文件是零长度或垃圾。
- 追问：临时文件为什么要在同一个目录？ → 跨文件系统的 `rename` 会失败，退化成拷贝加删除，就不是原子的了。放在 `/tmp` 是常见错误，它通常是另一个文件系统。
- 追问：数据很重要，一份不够呢？ → 存两份带校验和和序号的副本，交替写，读的时候取校验通过且序号新的那份。这和 MCU 上往 Flash 存参数的做法是同一个思路。

**Q：A/B 升级是怎么工作的，和单系统加恢复模式相比好在哪？** ★

答：存储上放两套完整的系统分区，一套在运行，另一套空闲。升级时把新镜像写进空闲的那套并校验，然后修改启动标志让引导程序下次从新的一套启动，同时给它几次尝试机会。新系统成功启动并通过自检后把自己标记为成功；如果连续启动失败，尝试次数耗尽，引导程序自动切回旧的一套。好处是升级过程不动正在运行的系统，写镜像期间设备照常工作，任何时刻掉电都不会变砖，失败能自动回滚。代价是系统分区占两倍空间。

- 追问："启动成功"由谁判断？ → 由业务自己判断。内核起来了不算，要等关键服务都正常，比如采集和推理各完成一次，才去写成功标记。标记写得太早，等于放弃了回滚能力。
- 追问：引导程序怎么知道该启动哪一套？ → 从一个专门的小分区或环境变量里读每个槽的状态：是否可启动、是否已确认成功、剩余尝试次数。每次尝试启动前先把次数减一并写回，再跳转。
- 追问：用户数据怎么办？ → 数据分区只有一份，两套系统共用。所以数据格式要向前向后兼容：新系统能升级旧格式，回滚后旧系统遇到不认识的字段要能忽略。

**Q：Linux 下硬件看门狗怎么用，应该由谁来喂？**

答：通过 `/dev/watchdog` 设备。打开它看门狗就开始计时，之后在超时时间内周期性地写数据或发 `WDIOC_KEEPALIVE`，超时没喂硬件就复位整机。应该由业务进程自己喂，并且喂的条件要和业务心跳挂钩：主循环检查每个工作线程最近是否更新过心跳计数，都正常才喂。这样线程死锁、主循环卡住、进程崩溃、内核死机都会导致停喂而复位。

- 追问：BusyBox 自带的 watchdog 守护进程不行吗？ → 它无条件定时喂，只能发现内核级的死机。业务进程卡死时系统在它看来一切正常。折中做法是由它喂硬件狗，另加一个脚本检查业务心跳文件的时间戳，过期就杀掉重启。
- 追问：进程崩溃了，看门狗会不会跟着停？ → 不会。只有关闭设备前写了魔术字符 `V` 才停表，崩溃的进程来不及写，看门狗继续计时直到复位；配置了不可停止选项的内核连这个字符也不认。
- 追问：超时取多长？ → 比业务最长的合法停顿长出一截，比用户能容忍的无响应时间短。还要大于喂狗周期的两三倍，避免调度抖动误触发。

**Q：一个最小的根文件系统里需要有什么？**

答：五样。一个 init 程序和基本命令，通常全部由 BusyBox 提供；C 库和动态链接器，否则动态链接的程序一个都跑不起来；`/etc` 下的 inittab、启动脚本和 fstab；`/dev`、`/proc`、`/sys`、`/tmp` 几个空目录作为挂载点，其中 `/dev` 由内核的 devtmpfs 自动填充；最后是自己的应用和它依赖的库。用 Buildroot 的话前四样由骨架文件和所选的包自动生成。

- 追问：内核启动最后报 "No working init found" 是什么原因？ → 根文件系统挂上了，但 init 执行不了：文件不存在、没有执行权限、架构不对，或者它依赖的动态链接器和 C 库不在。
- 追问：全部静态链接的 BusyBox 有什么用？ → 不依赖任何共享库，根文件系统里只放它一个文件就能启动到 shell，适合做恢复系统和 initramfs。
- 追问：裸 NAND 的板子上文件系统怎么选？ → 用 UBI 加 ubifs。裸 NAND 没有内置的坏块管理和磨损均衡，这两件事由 UBI 层负责；eMMC 内部已经做了，直接用块设备文件系统。

## 13 OpenHarmony构建与HDF

### 核心结论

- OpenHarmony 标准系统的内核就是 Linux，设备树、驱动模型、`dmesg`、`/proc`、`/sys` 这些全部照用；它在 Linux 之上加了一层 HDF 驱动框架，目的是让一份驱动同时跑在 LiteOS 和 Linux 两种内核上。
- 构建用 GN 生成 Ninja 文件、Ninja 执行，外面包一层 `hb` 或 `build.sh`；代码按"子系统、部件"组织，部件是可以独立裁剪的最小单位。
- HDF 驱动的入口是一个 `HdfDriverEntry` 结构，提供 Bind、Init、Release 三个函数；硬件信息写在 HCS 配置里。对应关系是 Linux 的 platform_driver 加设备树。

### 原理

| 系统类型 | 内核 | 典型硬件 | 驱动怎么写 |
|---|---|---|---|
| 轻量系统 | LiteOS-M | MCU，如 Hi3861 | 直接调芯片 SDK 的外设接口，没有内核态和用户态之分 |
| 小型系统 | LiteOS-A 或 Linux | 带 MMU 的 Cortex-A，内存几十 MB 起 | HDF |
| 标准系统 | Linux | 应用处理器，如 RK3568 | HDF，底层仍可用原生 Linux 驱动 |

构建系统：

- **流程**：选定产品后启动构建，标准系统常用 `./build.sh --product-name <产品名>`，轻量和小型系统常用 `hb set` 加 `hb build`。构建脚本先读产品配置，得到这个产品包含哪些子系统和部件，再让 GN 解析所有相关的 `BUILD.gn` 生成 Ninja 文件，Ninja 按依赖并行编译，最后打包出各分区镜像。日常只改一个库时指定构建目标，Ninja 只重编变化的部分。
- **描述文件**：每个部件有一个 `bundle.json`，声明它属于哪个子系统、依赖哪些部件、对外提供哪些接口；每个目录的 `BUILD.gn` 用 `ohos_shared_library`、`ohos_executable` 这类模板定义目标。同部件内的依赖写在 `deps` 里，跨部件的依赖写在 `external_deps` 里，格式是"部件名:模块名"，只能引用对方声明为对外提供的模块。
- **和 Buildroot 的对应**：产品配置相当于 defconfig；部件相当于包；`BUILD.gn` 加 `bundle.json` 相当于包的 `.mk` 加 `Config.in`；Ninja 相当于 make。不同点是 Buildroot 的包多数是带自己构建系统的上游软件，它负责下载、配置、交叉编译；OpenHarmony 的代码全部在一棵源码树里，用 GN 统一描述，依赖精确到目标，增量构建准确。
- **内核部分**：标准系统的 Linux 内核源码在源码树的内核目录下，按产品叠加补丁和 defconfig，HDF 框架以补丁和外部目录的形式编进内核。板级硬件仍然用设备树描述。

HDF 驱动框架：

- **为什么另做一层**：OpenHarmony 要同时支持 LiteOS 和 Linux，直接写 Linux 驱动的话 LiteOS 上用不了。HDF 用一个操作系统适配层把互斥锁、自旋锁、定时器、内存分配、中断这些内核接口包成统一的函数，驱动只调这一层，换内核不用改驱动代码。
- **组成**：驱动框架负责加载驱动和管理设备；平台接口把 GPIO、I2C、SPI、UART 包成统一的调用；各类外设（显示、输入、传感器、音频、摄像头、WLAN）有各自的驱动模型；HCS 是配置描述语言，编译成二进制后由框架解析；HDI 是驱动对系统服务暴露的接口，用接口描述语言定义。
- **加载过程**：框架启动时解析设备信息配置，里面按"主机、设备、设备节点"三层列出要加载的驱动，每个设备节点写明驱动模块名、服务名、加载优先级和服务发布策略。框架按模块名找到注册过的驱动入口，依次调 Bind 和 Init。标准系统上很多驱动运行在用户态的驱动宿主进程里，由设备管理服务统一管理，崩溃只影响一个宿主进程。
- **和用户态的交互**：驱动在 Bind 里把一个带 `Dispatch` 函数的服务对象绑到设备上并发布出去。使用方按服务名拿到服务，把命令号和序列化后的参数发过来，框架转到驱动的 `Dispatch`，角色相当于 Linux 驱动的 ioctl。

驱动入口（示意代码）：

```c
static int32_t DemoBind(struct HdfDeviceObject *dev)      /* 发布服务，相当于对外提供 ioctl */
{
    static struct IDeviceIoService svc = { .Dispatch = DemoDispatch };

    dev->service = &svc;
    return HDF_SUCCESS;
}
static int32_t DemoInit(struct HdfDeviceObject *dev)      /* 读配置、初始化硬件，相当于 probe */
{
    return HDF_SUCCESS;
}
static void DemoRelease(struct HdfDeviceObject *dev) { }  /* 释放资源，相当于 remove */

struct HdfDriverEntry g_demoEntry = {
    .moduleVersion = 1,
    .moduleName = "demo_driver",      /* 与设备信息配置里的 moduleName 一致才会被加载 */
    .Bind = DemoBind, .Init = DemoInit, .Release = DemoRelease,
};
HDF_INIT(g_demoEntry);
```

| 概念 | Linux 驱动模型 | HDF |
|---|---|---|
| 硬件描述 | 设备树 dts，编译成 dtb | HCS 配置，编译成二进制 |
| 匹配依据 | `compatible` 字符串 | `moduleName` |
| 驱动入口 | `platform_driver` 的 `probe`、`remove` | `HdfDriverEntry` 的 `Bind`、`Init`、`Release` |
| 注册宏 | `module_platform_driver()` | `HDF_INIT()` |
| 读配置 | `of_property_read_*()` | 框架提供的资源读取接口 |
| 加载顺序 | initcall 级别加延迟探测 | 配置里的优先级和预加载策略 |
| 对用户态的接口 | 设备节点加 `file_operations` | 按服务名获取服务，`Dispatch` 分发；上层走 HDI |
| 内核接口 | 直接调内核 API | 经操作系统适配层 |

标准系统上和驱动调试有关的几点：init 进程按配置文件拉起各系统服务并负责守护，角色类似 systemd；调试通过 `hdc` 连到设备，`hdc shell` 进命令行，`hdc file send` 推文件；系统分区默认只读，替换文件前要重新挂载成可写；用户态 C 库是 musl，线程默认栈比 glibc 小，预编译的 glibc 程序不能直接拿来跑；内核日志照样用 `dmesg`，应用日志用 hilog。

### 项目落点

开鸿的设备接入插件运行在 RK3568 上的 OpenHarmony 标准系统里，是系统服务进程加载的用户态动态库，没有写 HDF 驱动，往下用到的是内核提供的串口设备节点、socket 和线程。系统分层和构建的追问：旧简历版见 [开鸿旧版技术深挖](../01_项目/3_开鸿Meta设备接入插件_旧简历版_深挖.md) 的"OpenHarmony 系统分层 子系统与部件"和"构建 GN Ninja 与 hb"，新简历版见 [开鸿新版技术深挖](../01_项目/3_开鸿物联网设备接入插件_新简历版_深挖.md) 的"OpenHarmony 系统分层与标准系统"和"GN 构建 hdc 部署与 hilog"。轻量系统一侧的构建见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"轻量系统的构建与烧录 GN Ninja 与 HiBurn"。

### 面试题

**Q：OpenHarmony 标准系统和普通的嵌入式 Linux 是什么关系，Linux 驱动的知识还适用吗？** ★

答：标准系统的内核就是 Linux，差别在内核之上。内核层面，设备树、platform 总线、字符设备、中断和并发这些机制原样存在，`dmesg`、`/proc/interrupts`、sysfs 照常能用。OpenHarmony 加的是三样：内核里的 HDF 驱动框架，用户态的一整套系统服务和进程间通信机制，以及自己的 init、日志、C 库。我在开鸿项目里写的是用户态的 C++ 插件，用到的是串口节点、socket、线程这些标准接口，和在普通嵌入式 Linux 上写程序没有区别；需要查内核侧问题时，方法也和 Linux 一样。

- 追问：和轻量系统差在哪？ → 轻量系统跑在 MCU 上，内核是 LiteOS-M，没有进程和虚拟内存，驱动就是直接调 SDK 接口；标准系统有完整的内核态和用户态划分。两者共用的是"子系统、部件、GN 构建"这套组织方式。
- 追问：用户态 C 库是 musl 有什么影响？ → 为 glibc 编的预编译库不能直接用；线程默认栈小，递归深或栈上放大数组的代码要显式设置栈大小；个别 glibc 扩展接口没有。
- 追问：标准系统上进程怎么开机自启和守护？ → 由它的 init 按服务配置文件拉起，服务退出后 init 可以按配置重启。思路和 systemd 的 unit 相同，配置格式不同。

**Q：HDF 驱动框架和 Linux 驱动模型怎么对应，为什么要多这一层？**

答：按原理掌握，项目里没有写 HDF 驱动，对应关系是清楚的。HDF 的驱动入口结构相当于 `platform_driver`：Init 对应 probe，Release 对应 remove，Bind 用来发布对外服务。硬件信息写在 HCS 配置里，对应设备树；框架按配置里的模块名找驱动，对应按 `compatible` 匹配。对用户态的接口是按服务名取服务再经 Dispatch 分发命令，对应设备节点加 ioctl。多这一层的原因是 OpenHarmony 要同时支持 LiteOS 和 Linux：驱动只调操作系统适配层和平台接口，同一份代码可以在两种内核上编译运行。

- 追问：在标准系统上能不能直接用原生 Linux 驱动？ → 能。内核就是 Linux，芯片原厂的驱动照常工作。要让 OpenHarmony 的上层服务通过统一接口使用它，再在上面包一层 HDF 适配或 HDI 实现。
- 追问：用户态驱动有什么好处？ → 驱动跑在独立的宿主进程里，崩溃不会带垮内核，可以单独重启；代价是访问硬件要多一次进程间通信或系统调用，对延迟敏感的部分仍然留在内核。
- 追问：这和你做过的内核模块相比呢？ → 思路正相反。我在 AIRS 里把状态共享做成了内核模块，回头看能放用户态的应该先放用户态，内核里只留必须在内核做的那一小块。

**Q：GN 加 Ninja 的构建和 Buildroot 有什么不同？**

答：定位不同。Buildroot 是把一堆各自带构建系统的开源软件组装成固件：它管下载、打补丁、交叉编译和打包，包与包之间的依赖粒度是整个包，也不跟踪配置变化。GN 是元构建系统，面向一棵统一的大源码树：每个目标的源文件、头文件目录、依赖都显式写在 `BUILD.gn` 里，生成 Ninja 文件后由 Ninja 做精确到文件的增量编译。OpenHarmony 再在上面加了部件和 `external_deps` 的约束，保证跨部件依赖是显式声明的，部件可以独立裁剪。

- 追问：改了一个源文件要全量编译吗？ → 不用。指定构建目标后 Ninja 只重编受影响的文件，几十秒出一个动态库，再用 `hdc file send` 推到板子上替换。
- 追问：推上去的库不生效怎么查？ → 确认文件确实被替换（比较大小或校验值）、系统分区已重新挂载成可写、服务进程已重启、加载的是这个路径下的那一份。
- 追问：依赖写错是什么现象？ → 头文件找不到是没声明依赖；链接时符号未定义是漏了实现所在的库；跨部件依赖写成路径形式会被构建系统的检查拒绝。

## 14 内核调试手段

### 核心结论

- 排查顺序是由软到硬、由静到动：先看 `dmesg` 的报错，再从 `/sys`、`/proc`、debugfs 读当前状态，然后用动态调试和 ftrace 看执行过程，最后才上示波器和逻辑分析仪看信号。
- Oops 的读法固定：第一行是错误类型和出错地址，`pc` 行是"函数名加偏移"，下面是调用栈；用带调试信息的 vmlinux 或 .ko 配合 `addr2line`、gdb 反查到源码行。
- 开发内核打开检查选项（原子上下文睡眠检查、lockdep、KASAN、kmemleak）让问题尽早暴露；发布内核关掉它们，保留看门狗和崩溃日志留存。

### 原理

- **dmesg**：读内核环形缓冲区。`dmesg -w` 持续跟随，`-T` 把时间戳换成可读时间，`-l err,warn` 按级别过滤。时间戳是开机以来的秒数，可以直接用来算启动各阶段耗时。缓冲区是环形的，打印太多时早期日志被覆盖，用 bootargs 的 `log_buf_len=` 加大。驱动 probe 之前的日志靠 `earlycon` 输出。用户态往 `/dev/kmsg` 写一行，可以在内核日志里留个标记，方便对齐应用和内核的时间线。
- **动态调试**：`pr_debug()` 和 `dev_dbg()` 默认不输出。内核开了 `CONFIG_DYNAMIC_DEBUG` 后，每个调用点都可以在运行时单独开关，控制文件是 debugfs 下的 `dynamic_debug/control`。按模块、文件、函数、行号选择，`+p` 打开、`-p` 关闭，还可以加标志让每行带上函数名和行号。启动阶段的日志用 bootargs 里的 `dyndbg=` 或 `模块名.dyndbg=+p` 打开。没开这个配置的内核里，这两个函数只有在源文件定义了 `DEBUG` 宏时才编进去。

```bash
mount -t debugfs none /sys/kernel/debug                              # 没挂载时先挂上
echo 'module demo +p'        > /sys/kernel/debug/dynamic_debug/control   # 打开某模块全部调试打印
echo 'file demo_core.c +pfl' > /sys/kernel/debug/dynamic_debug/control   # 某个文件，带函数名和行号
echo 'func demo_write -p'    > /sys/kernel/debug/dynamic_debug/control   # 关掉某个函数里的
grep demo /sys/kernel/debug/dynamic_debug/control                   # 查看各调用点当前状态
```

`/proc` 和 `/sys` 里常用的文件：

| 路径 | 能看到什么 |
|---|---|
| `/proc/interrupts` | 每个中断在各 CPU 上的次数 |
| `/proc/iomem` | 物理地址空间每一段归哪个驱动 |
| `/proc/devices`、`/proc/modules` | 已注册的主设备号；已加载的模块和引用计数 |
| `/proc/meminfo`、`/proc/slabinfo`、`/proc/vmallocinfo` | 内存总览、slab 对象、vmalloc 区的每段映射 |
| `/proc/cmdline`、`/proc/device-tree/` | 实际生效的内核命令行和设备树 |
| `/proc/config.gz` | 运行内核的配置（需要内核开启该选项） |
| `/proc/kallsyms` | 内核和模块的符号地址 |
| `/sys/bus/<总线>/devices/`、`drivers/` | 设备和驱动是否注册、是否绑定 |
| `/sys/class/<类>/` | 按功能分类的设备，如 `video4linux`、`net`、`gpio` |
| `/sys/module/<模块>/parameters/` | 模块参数的当前值 |

debugfs 里常用的节点（挂载点 `/sys/kernel/debug`）：

| 节点 | 能看到什么 |
|---|---|
| `devices_deferred` | 还在等依赖的设备及原因 |
| `clk/clk_summary` | 整棵时钟树：使能计数、频率 |
| `pinctrl/<控制器>/pinmux-pins` | 每个引脚被谁占用、复用成什么功能 |
| `gpio` | 已申请的 GPIO：使用者、方向、电平 |
| `regulator/regulator_summary` | 各路电源的使能计数、电压和使用者 |
| `regmap/<设备>/registers` | 用 regmap 的器件的全部寄存器值 |
| `dynamic_debug/control` | 动态调试的开关 |

- **驱动自己加 debugfs 节点**：`debugfs_create_dir()` 建目录，`debugfs_create_u32()` 直接导出一个变量，复杂内容用 `debugfs_create_file()` 配合 seq_file 输出。它没有"一个文件一个值"的约束，适合放统计计数、寄存器 dump、故障注入开关。产品内核可以不编 debugfs，所以不能把正式功能放在里面。
- **ftrace**：内核自带的跟踪框架，控制文件在 `/sys/kernel/tracing`（老内核在 debugfs 的 `tracing` 目录）。function 跟踪器记录内核函数的调用；function_graph 画出调用树并给出每个函数的耗时；irqsoff 记录关中断最久的一段路径，用来找实时性的元凶；事件跟踪记录预先埋好的跟踪点，如中断进出、调度切换、I2C 传输。数据写进每 CPU 的环形缓冲区，开销远小于 printk。驱动里想加临时打点又怕 printk 改变时序，用 `trace_printk()`，它只写跟踪缓冲区。命令行前端是 `trace-cmd`。

```bash
cd /sys/kernel/tracing
echo demo_read > set_graph_function               # 只跟这个函数和它调用的子函数
echo function_graph > current_tracer
echo 1 > tracing_on; ./test_app; echo 0 > tracing_on
cat trace                                         # 调用树和每个函数的耗时
echo 1 > events/irq/irq_handler_entry/enable      # 事件跟踪：每次进中断处理函数记一条
echo nop > current_tracer                         # 用完恢复
```

Oops 的读法。一段典型的 arm64 空指针 Oops（内容为举例）：

```
Unable to handle kernel NULL pointer dereference at virtual address 0000000000000008
Internal error: Oops: 96000005 [#1] PREEMPT SMP
Modules linked in: demo(O)
CPU: 2 PID: 1234 Comm: test_app Tainted: G           O      5.10.xx
pc : demo_write+0x3c/0x120 [demo]
lr : vfs_write+0xf0/0x2a0
Call trace:
 demo_write+0x3c/0x120 [demo]
 vfs_write+0xf0/0x2a0
 ksys_write+0x6c/0x100
 __arm64_sys_write+0x20/0x30
```

- **逐行的含义**：第一行是错误类型和出错的虚拟地址，地址是 0x8 这种小数值，说明是通过一个空的结构体指针访问偏移 8 处的成员；`[#1]` 是开机以来第几次 Oops，只有第一次可信，后面的可能是连带损坏；`Modules linked in` 里带 `(O)` 的是树外模块；`Comm` 是当时的进程名；`pc` 行说明出错指令在 `demo_write` 函数起始偏移 0x3c 处，函数总长 0x120，属于 demo 模块；`Call trace` 自上而下是从出错点往回的调用链，这里能看出是 write 系统调用进来的。
- **定位到源码行**：需要带调试信息、没有 strip 的 vmlinux 或 .ko。对模块：`gdb demo.ko` 后执行 `list *(demo_write+0x3c)`，或者用内核源码里的 `scripts/faddr2line demo.ko demo_write+0x3c/0x120`。对内核本体：在 `System.map` 里查函数地址加上偏移，再 `aarch64-linux-gnu-addr2line -e vmlinux -f -i <地址>`。整段日志可以交给 `scripts/decode_stacktrace.sh` 一次性把每一行都翻译成文件名和行号。看不出原因时用 `objdump -dS` 对着汇编确认是哪个指针为空。
- **前提**：编译时打开 `CONFIG_DEBUG_INFO`，并保留和板子上二进制完全对应的那份带符号文件。发布镜像可以 strip，符号文件归档。

常见内核报错各说明什么：

| 报错里的关键字 | 含义 | 常见原因 |
|---|---|---|
| `Unable to handle kernel NULL pointer dereference` | 解引用空指针 | 资源获取失败没检查、remove 后仍被调用 |
| `Unable to handle kernel paging request` | 访问了未映射的内核地址 | 野指针、释放后使用、数组越界 |
| `BUG: scheduling while atomic` | 在原子上下文发生了调度 | 持自旋锁或中断里调了会睡眠的函数 |
| `BUG: sleeping function called from invalid context` | 同上，由 `CONFIG_DEBUG_ATOMIC_SLEEP` 提前查出 | 同上，不用等真的睡下去 |
| `possible circular locking dependency` | lockdep 发现锁顺序矛盾 | 两条路径以相反顺序拿两把锁 |
| `BUG: KASAN: use-after-free` 或 `slab-out-of-bounds` | 释放后使用或越界 | 生命周期管理错误、长度没校验 |
| `watchdog: BUG: soft lockup - CPU#N stuck` | 某个 CPU 长时间不调度 | 关抢占的死循环、自旋锁死锁 |
| `rcu: INFO: rcu_sched self-detected stall` | 某 CPU 长时间没经过静止状态 | 关中断或关抢占太久 |
| `INFO: task xxx blocked for more than 120 seconds` | 任务长时间处于不可中断睡眠 | 互斥锁死锁、等一个永远不来的完成量 |
| `irq N: nobody cared` | 中断反复触发却没有处理函数认领 | 电平中断源没清、触发方式配错 |
| `Out of memory: Killed process` | 内存耗尽，OOM 杀手选了一个进程 | 内存泄漏、缓冲配置过大 |

- **检查类配置**：`CONFIG_DEBUG_ATOMIC_SLEEP` 查原子上下文里的睡眠；`CONFIG_PROVE_LOCKING` 即 lockdep，查锁顺序和中断安全性；`CONFIG_KASAN` 查越界和释放后使用；`CONFIG_DEBUG_KMEMLEAK` 查泄漏；`CONFIG_DMA_API_DEBUG` 查 DMA 接口误用。它们让内核明显变大变慢，裁剪内核时属于"发布版要关掉"的那一类。
- **SysRq**：内核开了 `CONFIG_MAGIC_SYSRQ` 时，往 `/proc/sysrq-trigger` 写一个字母触发调试动作：`t` 打印所有任务的栈，`l` 打印各 CPU 当前的栈，`w` 打印处于不可中断睡眠的任务，`m` 打印内存信息，`c` 主动触发崩溃。系统半死不活、串口还能输入时很有用。
- **留住重启前的日志**：现场设备 panic 后重启，内存里的日志就没了。pstore 加 ramoops 在设备树里预留一小块不被清零的内存，内核 panic 时把最后一段日志写进去，重启后在 `/sys/fs/pstore/` 下能读到。配合 `panic_on_oops` 和看门狗，设备能自己恢复，事后还有现场。
- **用户态一侧的配合**：`strace` 看应用对驱动发了哪些系统调用、返回什么错误码，能很快区分是应用用错了还是驱动返回错了。子系统各有专门工具：I2C 用 `i2cdetect`、`i2ctransfer`，摄像头用 `media-ctl`、`v4l2-ctl`，CAN 用 `candump`、`ip -s -d link show`，GPIO 用 `gpioinfo`，输入设备用 `evtest`，寄存器用 `devmem`。

| 现象 | 先看什么 |
|---|---|
| 驱动没 probe | `/proc/device-tree` 节点与 status、设备目录有无 `driver` 链接、`devices_deferred` |
| probe 了但外设不工作 | `clk_summary`、`pinmux-pins`、`regulator_summary`、`/proc/interrupts` |
| 应用调用返回错误 | `strace` 看错误码，`dmesg` 看驱动打印，动态调试打开 `dev_dbg` |
| 偶发卡顿或延迟大 | ftrace 的 irqsoff、事件跟踪，`/proc/interrupts` 看中断分布 |
| 系统挂死 | SysRq 打印各 CPU 和任务的栈，soft lockup 与 hung task 的告警 |
| 现场偶发重启 | pstore 里上一次的内核日志，复位原因寄存器，看门狗是否触发 |

### 项目落点

- AIRS：内核模块的调试靠 `pr_debug` 加动态调试、`dmesg -w`、`strace` 和 Oops 反查，见 [AIRS 技术深挖](../01_项目/1_AIRS球形机器人_深挖.md) 的"模块加载 崩溃后果与调试"和"gdb strace dmesg"。
- 智能园艺：摄像头移植时逐层用的工具见 [智能园艺技术深挖](../01_项目/5_OpenHarmony智能园艺系统_深挖.md) 的"摄像头调试工具 media-ctl v4l2-ctl 与示波器"；裁剪内核后用 `devices_deferred` 和 dmesg 做回归见"设备树匹配 驱动 probe 与延迟探测"。
- 用户态程序的调试（gdb、core dump、perf、ASan）见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"调试与性能分析"。

### 面试题

**Q：拿到一段内核 Oops 日志，你怎么读，怎么定位到出错的源码行？** ★

答：按固定顺序读四处。第一行看错误类型和出错地址：空指针解引用且地址是个很小的数，说明是空的结构体指针加成员偏移。然后看 `pc` 行，格式是"函数名加偏移、斜杠后是函数长度、方括号里是模块名"，这就是出错的指令位置。再看进程名和 Tainted 标志，知道是谁触发的、内核是否已经被污染过。最后看调用栈，自上而下是往回的调用链，能看出是从哪个系统调用或中断进来的。定位源码行需要带调试信息的 vmlinux 或 .ko：用 gdb 执行 `list *(函数名+偏移)`，或者用内核脚本 `faddr2line`，直接得到文件和行号。

- 追问：日志里有好几段 Oops，看哪一段？ → 只看第一段，标着 `[#1]` 的。第一次出错后内核状态可能已经损坏，后面的往往是连带反应。
- 追问：手里的 .ko 被 strip 过了怎么办？ → 用同一份源码、同一份配置和同一套工具链重新编一份带符号的，函数内偏移是一样的。所以发布时要把带符号的文件归档。
- 追问：定位到行了但看不出哪个指针是空的？ → 用 `objdump -dS` 看那条指令在访问哪个寄存器加多少偏移，对照结构体成员的偏移就能确定是哪个指针、哪个成员。

**Q：驱动里的调试打印怎么做到平时不输出、需要时再打开？**

答：用 `dev_dbg()` 或 `pr_debug()` 加内核的动态调试功能。这两个函数的每个调用点在内核里登记了一个开关，默认关闭，关闭时只有一次几乎无开销的判断。需要时往 debugfs 的 `dynamic_debug/control` 写一条规则，按模块、文件、函数或行号打开，不用重新编译也不用重启。启动阶段的打印通过 bootargs 的 `dyndbg` 参数打开。

- 追问：和把 printk 级别调高有什么不同？ → 级别是全局的，调高之后所有驱动的调试信息一起涌出来；动态调试能精确到一个函数甚至一行。
- 追问：内核没开动态调试呢？ → 那 `dev_dbg` 只在源文件定义了 `DEBUG` 宏时才编进去，要改代码重编。临时调试也可以先改成 `dev_info`，查完改回来。
- 追问：高频路径上的打印有什么风险？ → 串口控制台是同步输出，一行几毫秒，会拖慢甚至掩盖时序问题。高频路径用限速打印，或者改用 `trace_printk`。

**Q：printk 会改变时序，这种问题怎么调？ftrace 能做什么？**

答：换成只写内存的记录方式。ftrace 把记录写进每 CPU 的环形缓冲区，不走控制台，单条开销在微秒以下。它能做四件事：用 function_graph 看一个函数内部调了什么、各花多少时间；用事件跟踪记录中断进出、调度切换、唤醒，还原一段时间线；用 irqsoff 这类跟踪器抓关中断或关抢占最久的路径；在自己的驱动里用 `trace_printk()` 打临时点。抓完再从 `trace` 文件里读出来分析，对被测行为的干扰很小。

- 追问：怎么用它查"中断来了、线程却很久才运行"？ → 打开中断处理函数进入、调度唤醒、调度切换三类事件，时间线上能看到中断时刻、线程被唤醒的时刻和真正上 CPU 的时刻，中间被谁占着一目了然。
- 追问：用户态的延迟问题也能看吗？ → 能看到内核一侧的部分：系统调用、调度、中断。用户态函数级的耗时用 perf，见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"调试与性能分析"。

**Q：dmesg 里看到 scheduling while atomic、soft lockup、task blocked for more than 120 seconds，分别说明什么？**

答：三种是不同层面的问题。"scheduling while atomic" 是在不能睡眠的上下文里发生了调度，典型是持自旋锁或在中断里调用了会睡眠的函数，比如带 `GFP_KERNEL` 的分配、`copy_from_user`、互斥锁。"soft lockup" 是某个 CPU 连续二十秒左右没有发生调度，典型是关着抢占的死循环，或者自旋锁死锁在原地空转。"task blocked" 是某个任务在不可中断睡眠里超过了阈值，典型是等一把被死锁的互斥锁，或者等一个硬件永远不会给的完成通知。三者的调用栈都直接指向卡住的位置。

- 追问：前两种怎么在开发阶段就发现？ → 打开 `CONFIG_DEBUG_ATOMIC_SLEEP`，可能睡眠的函数在入口就检查上下文，第一次调用就报；打开 lockdep，锁顺序有矛盾时不用等真的死锁就报。
- 追问：等硬件的代码怎么避免第三种？ → 所有等待都带超时，超时后复位硬件、返回错误，并打印一条带上下文的日志。
- 追问：出现 soft lockup 时机器还能用吗？ → 其它 CPU 还在跑，但被卡住的 CPU 上持有的锁没人释放，系统会逐渐全部卡死。产品上配合 `softlockup_panic` 和看门狗让它重启。

**Q：一个外设驱动 probe 成功了但就是不工作，debugfs 里你会看哪些节点？**

答：按"时钟、电源、引脚、中断"四样逐个确认。`clk/clk_summary` 看这个外设的时钟使能计数是不是大于 0、频率对不对；`regulator/regulator_summary` 看它的电源是否使能、电压多少；`pinctrl` 下的 `pinmux-pins` 看相关引脚当前属于谁、复用成了什么功能；再到 `/proc/interrupts` 看操作外设前后它的中断次数有没有增加。用了 regmap 的器件还可以直接读 `regmap/<设备>/registers`，把寄存器当前值和手册的期望值对比。这几样都是软件状态，对的话再用示波器确认引脚上的实际波形。

- 追问：软件状态都对，引脚上却没有信号，可能是什么？ → 引脚复用配到了同功能的另一组引脚上，或者电平转换芯片、使能电阻这类板级硬件的问题。对照原理图逐级量。
- 追问：debugfs 没挂载或者内核没编怎么办？ → 手动 `mount -t debugfs none /sys/kernel/debug`；没编就只能靠 sysfs、驱动日志和直接读寄存器，或者换成开发配置的内核。

**Q：系统彻底卡死或者现场偶发重启，怎么拿到线索？**

答：分还能交互和不能交互两种。串口还能输入时，用 SysRq 把各 CPU 当前的调用栈和所有任务的栈打出来，看大家都停在哪；内核自己的 soft lockup、RCU stall、hung task 检测也会定期打印卡住的位置。完全无法交互或者无人值守的现场，要靠事先的准备：硬件看门狗保证能自动恢复；`panic_on_oops` 让内核出错就 panic，不带病运行；pstore 加 ramoops 把 panic 前的最后一段日志存在预留内存里，重启后从 `/sys/fs/pstore/` 取出；应用侧把关键状态和复位原因记到数据分区。

- 追问：复位原因从哪知道？ → SoC 或电源芯片里有复位状态寄存器，能区分上电、看门狗、软件重启、过温。启动时读出来记进日志，是判断"掉电还是死机"的第一手依据。
- 追问：问题几天才出现一次，怎么缩短定位周期？ → 提高复现概率和信息量两头下手：加压力（提高负载、缩短周期、多实例并发）、打开开发内核的检查选项长跑，同时保证每次出现都能留下完整日志，不依赖人在现场。

## 高频题速查

| 问题 | 一行答案 |
|---|---|
| insmod 与 modprobe | insmod 只装一个 .ko；modprobe 按 modules.dep 先装依赖 |
| 内核态的限制 | 无 libc、栈 16 KB、原子上下文不能睡眠、出错即 Oops |
| 字符设备注册流程 | alloc_chrdev_region → cdev_init/cdev_add → class_create/device_create，卸载逆序 |
| open 的调用路径 | 路径查找得 inode → chrdev_open 按设备号查 cdev → 替换 f_op → 驱动 open |
| 为什么用 copy_to_user | 校验地址范围、缺页和非法地址可修复、PAN 下内核不能直接碰用户页 |
| 阻塞与 poll | 共用等待队列：wait_event 睡、wake_up 唤醒、poll_wait 只登记 |
| 为什么要设备树 | 板级硬件描述从内核代码分离，一个镜像配不同 dtb 支持不同板子 |
| 驱动没 probe 怎么查 | 节点与 status → 设备是否生成 → 驱动是否注册 → compatible → devices_deferred → dmesg |
| probe defer | 依赖的时钟、电源、GPIO 提供者未就绪，返回 -EPROBE_DEFER 稍后重试 |
| platform 匹配顺序 | driver_override → of_match_table → ACPI → id_table → 名字 |
| probe 里做什么 | 取资源、初始化硬件、向上层子系统注册，注册放在准备工作之后 |
| devm 的好处 | 资源随设备解绑按逆序自动释放，出错路径不用 goto |
| 中断为什么不能睡眠 | 中断处理函数不是可调度实体，睡下去无法被唤醒回来 |
| 下半部怎么选 | 要睡眠用 workqueue 或线程化中断；不睡眠且要快用 tasklet |
| 自旋锁与互斥锁 | 忙等对睡眠；有中断上下文参与或临界区极短用自旋锁，其余用互斥锁 |
| 为什么 irqsave | 防止持锁时被本 CPU 中断打断后中断里再拿同一把锁而死锁 |
| 交互方式怎么选 | 数据流 read/write，控制 ioctl，大块高频 mmap，参数 sysfs，内核通知 netlink |
| mmap 为什么零拷贝 | 用户页表直接指向内核缓冲区的物理页，建立后无系统调用无拷贝 |
| 驱动 mmap 与 shm_open | 同一个系统调用；前者映射驱动的内核内存，后者映射 tmpfs 文件页 |
| CAN 为什么是网络设备 | 广播报文模型，复用协议栈的排队、过滤、多 socket 分发和 epoll |
| SocketCAN 编程流程 | socket → ioctl 取 ifindex → bind → 设过滤器 → read/write can_frame |
| Bus-Off 与 ENOBUFS | restart-ms 自动重启并订阅错误帧上报；发送队列满就加大 txqueuelen、限速重试 |
| V4L2 采集流程 | QUERYCAP → S_FMT → REQBUFS → QUERYBUF + mmap → QBUF → STREAMON → DQBUF/QBUF 循环 |
| 采集丢帧 | 应用没及时 QBUF 导致驱动无空缓冲；看 sequence 是否跳号 |
| 不出图排查 | I2C 探测与上电时序 → media-ctl 看拓扑 → v4l2-ctl 抓帧 → dmesg 看 MIPI 错误 |
| lane 速率 | HTS × VTS × 帧率 × 位深 / lane 数；link_freq 为其一半 |
| 启动流程 | BootROM → TPL/SPL → U-Boot → kernel → rootfs → init |
| Buildroot 与 Yocto | 前者简单、产物是固件；后者有包管理和增量构建，成本高 |
| 内核裁剪与启动时间 | 先用串口时间戳和 initcall_debug 测量；去掉无用项、模块化，小步裁、每步回归 |
| 模块参数 | module_param 声明，加载时赋值，权限非 0 时出现在 /sys/module/<名>/parameters |
| 内核为什么不能用浮点 | 进内核不保存浮点寄存器，用了会破坏用户态现场；用定点，必要时 kernel_neon_begin 包住 |
| 模块崩溃与进程崩溃 | 进程只死自己；内核 Oops 后锁和计数停在中间状态，中断里或开了 panic_on_oops 则整机宕 |
| 内建还是模块 | 挂根文件系统前要用的必须内建；启动用不到的做模块可推迟初始化、方便单独替换 |
| 阻塞读怎么写 | 锁内循环检查条件，放锁后 wait_event_interruptible，被信号打断返回 -ERESTARTSYS |
| poll 回调 | poll_wait 登记等待队列并返回当前掩码；数据到达处必须 wake_up，否则 epoll 永远等不到 |
| copy_from_user 与自旋锁 | 可能缺页睡眠，不能在原子上下文调；先拷到临时缓冲再拿锁；DEBUG_ATOMIC_SLEEP 能提前查出 |
| misc 设备 | 主设备号 10，misc_register 一步完成；单实例简单设备用它 |
| dts 覆盖规则 | &label 合并，同名属性后写的生效；/delete-property/ 和 /delete-node/ 删除 |
| 设备一直不 probe | 看 devices_deferred：依赖的提供者没驱动、被裁掉或自己 probe 失败 |
| sysfs 属性 | DEVICE_ATTR_RW 加 show/store，挂 dev_groups；一个文件一个值，store 要校验 |
| 顺序锁、读写锁、RCU | 读写锁读者要改计数；顺序锁读者只读序号可能重读，数据不能含指针；RCU 读者零开销，写者换指针后等宽限期 |
| IRQF_ONESHOT | 电平中断要等线程里清源，线程返回前保持该线屏蔽，否则硬中断反复进 |
| 完成量 | 等一次性的完成事件；wait_for_completion_timeout 返回 0 是超时；重用前 reinit |
| 原子变量的边界 | 只保证单变量单次操作；先检查后修改要用 cmpxchg 或锁 |
| 四种 mmap 实现 | remap_pfn_range 按页帧一次建完；vm_insert_page 逐页有引用计数；fault 惰性；vmalloc_user 配 remap_vmalloc_range |
| VM_WRITE 与 VM_MAYWRITE | 前者是当前可写，后者是 mprotect 的上限；只读映射两个都要处理；6.3 起用 vm_flags_clear |
| 序号法 | 写前后各加一，读前后各读一次，奇数或不等则重读；要屏障和原子读，先拷贝后校验再使用 |
| ioctl 结构体 | 定长类型、显式填充、不放指针和 long，32 位和 64 位布局一致 |
| write 成功是否已发出 | 只是进了发送队列；邮箱满时驱动停队列，发送完成中断里放行 |
| CAN 过滤器的坑 | 掩码只写 0x7FF 会放过低 11 位相同的扩展帧，要带上 EFF 和 RTR 标志位 |
| CAN 帧时间戳 | SO_TIMESTAMP 加 recvmsg 取内核收帧时刻，不含用户线程调度延迟 |
| 无硬件测 CAN | vcan 加 cangen、canplayer；单板用控制器 loopback 模式 |
| 总线负载率 | 每帧位数 × 帧率求和除以波特率，8 字节标准帧按 130 位估；canbusload 直接看 |
| CSI-2 的 ECC 与 CRC | ECC 保护包头，可纠 1 位检 2 位；CRC 保护载荷，只检错 |
| RAW10 打包 | 4 像素占 5 字节，一行字节数为宽度 × 1.25 |
| lane 配错的现象 | I2C 正常、拓扑完整、开流不报错，但没有一帧，包头 ECC 持续报错 |
| vb2 回调 | queue_setup、buf_prepare、buf_queue、start_streaming、stop_streaming；帧结束中断里 vb2_buffer_done |
| 帧率谁决定 | 像素时钟 /（HTS × VTS）；改 VBLANK 调帧率，曝光上限随 VTS |
| DMA-BUF | 跨驱动共享内存的 fd；导出一次重复用；引用归零才释放；CPU 访问前后做同步 |
| arm64 内核谁解压 | Image 不自解压，由 U-Boot 解 Image.gz 或 FIT；arm32 的 zImage 自解压 |
| initramfs | 挂真正的根之前的内存根；驱动都内建的嵌入式产品不需要 |
| 挂不上根文件系统 | 看 root= 和内核列出的分区：存储驱动没内建、参数不对、文件系统没编进去 |
| 程序拷到板子上跑不起来 | 动态链接器不存在、缺共享库、符号版本旧；根因是 sysroot 与板上根文件系统不一致 |
| depends on 与 select | 前者是前提，后者强制打开且不查依赖；裁剪以合并后的 .config 为准 |
| kmalloc 与 vmalloc | 物理连续、快、可用于 DMA 对虚拟连续、可很大、会睡眠 |
| GFP_KERNEL 与 GFP_ATOMIC | 可睡眠回收对不睡眠易失败；中断和持自旋锁时只能用后者 |
| 为什么 ioremap 和 readl | 寄存器物理地址要先建映射；readl/writel 保证一次确定宽度的访问并带屏障 |
| 两种 DMA 映射 | coherent 长期共享免同步；streaming 按方向映射，映射期间归设备，缓存在映射和解除时处理 |
| CMA | 启动时预留的连续内存，平时借给可移动页；大帧缓冲分配失败先看 CmaFree |
| I2C 驱动分层 | 控制器驱动注册 adapter，器件驱动是 i2c_driver；读寄存器是两个 msg 一次 transfer，中间重复起始 |
| regmap | 统一的寄存器读写封装，带锁和缓存，debugfs 可导出寄存器 |
| i2cdetect 的 UU | 该地址已被内核驱动占用；数字是有应答未绑定；横线是无应答 |
| GPIO 极性 | 驱动只写逻辑值，有效电平在设备树；用户态用 gpiochip 字符设备和 libgpiod |
| clk 的 prepare 与 enable | prepare 可睡眠，enable 可在原子上下文；无人使用的时钟启动末尾被关 |
| 掉电安全的文件系统 | 只读系统分区、tmpfs 临时目录、独立数据分区 |
| 原子写文件 | 同目录写临时文件，fsync，rename，再 fsync 目录 |
| A/B 升级 | 写空闲槽并校验，改启动标志带尝试次数，自检通过才确认，失败自动回滚 |
| Linux 看门狗 | 打开 /dev/watchdog 即计时；喂狗条件挂业务心跳；写 V 才能停 |
| 标准系统与 Linux | 内核就是 Linux，驱动知识全适用；上面多了 HDF、系统服务、自己的 init 和 musl |
| HDF 与 Linux 驱动模型 | HdfDriverEntry 对 platform_driver，HCS 对设备树，moduleName 对 compatible，Dispatch 对 ioctl |
| Oops 怎么读 | 错误类型与地址 → pc 行函数加偏移 → 调用栈；gdb list 或 faddr2line 反查源码行 |
| 动态调试 | dev_dbg 默认关，往 dynamic_debug/control 写规则按模块、文件、函数打开 |
| ftrace 能做什么 | function_graph 看调用树和耗时，事件跟踪还原时间线，irqsoff 抓最长关中断路径 |
| 三种内核告警 | scheduling while atomic 是原子上下文睡眠；soft lockup 是 CPU 不调度；task blocked 是任务久睡不醒 |
| 外设 probe 了不工作 | clk_summary、regulator_summary、pinmux-pins、/proc/interrupts 四样逐个确认 |
| 现场偶发重启 | 看门狗保恢复，panic_on_oops 不带病运行，pstore 留最后的内核日志，读复位原因 |
