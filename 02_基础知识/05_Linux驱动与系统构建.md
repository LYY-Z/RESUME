# Linux驱动与系统构建

> 对应简历：技能栏"嵌入式 Linux 开发：掌握字符设备驱动与设备树配置；掌握 SocketCAN 与 V4L2 框架；熟悉 Buildroot 系统构建与内核裁剪"。
> 用到的项目：AIRS 球形机器人（RK3588 上基于 SocketCAN 的通信中间件、mmap 只读共享内存）；OpenHarmony 智能园艺系统（Buildroot 最小化系统与内核裁剪、改设备树移植 MIPI CSI 摄像头、V4L2 与 mmap 视频采集中间件）。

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
- [高频题速查](#高频题速查)

## 知识地图

| 知识块 | 要能讲清的内容 | 项目挂钩 | 考频 |
|---|---|---|---|
| 1 内核模块与驱动模型 | 模块加载、内核态限制、总线-设备-驱动、节点自动创建 | 智能园艺的内核裁剪与模块化 | 高 |
| 2 字符设备驱动 | 注册流程、open 调用路径、copy_to_user、阻塞与 poll | 技能栏"掌握字符设备驱动"；`/dev/videoX` 就是字符设备 | 必考 |
| 3 设备树 | 语法与常用属性、节点怎么变成设备、probe 不进的排查 | 智能园艺改设备树移植摄像头 | 必考 |
| 4 platform总线 | 匹配顺序、probe 做什么、devm、I2C 驱动同构 | 摄像头 sensor 驱动是 I2C 设备驱动 | 高 |
| 5 中断与并发控制 | 上下半部、自旋锁与互斥锁的选择 | 所有驱动的共同基础 | 必考 |
| 6 用户态与内核态数据交互 | ioctl 命令号、mmap 零拷贝 | AIRS 的 mmap 只读共享内存；V4L2 缓冲区映射 | 必考 |
| 7 SocketCAN | 架构、编程流程、过滤器、Bus-Off、epoll | AIRS 的 CAN 通信中间件 | 必考 |
| 8 V4L2与MIPI CSI | 采集流程、缓冲区队列、链路拓扑、不出图排查 | 智能园艺的视频采集中间件 | 必考 |
| 9 启动流程与Buildroot | 启动各阶段、Buildroot 流程、裁剪、启动时间 | 智能园艺的最小化系统 | 高 |

一条主线把九块串起来：应用调 `open/ioctl/mmap/socket` → 系统调用进内核 → VFS 或 socket 层 → 子系统（V4L2、CAN）→ 具体驱动 → 硬件；驱动由设备树节点触发 probe，整套东西由 Buildroot 构建并经 U-Boot 引导起来。文中接口以 5.10 内核为参考，新内核有差异的地方单独注明。

## 1 内核模块与驱动模型

### 核心结论

- 模块（.ko）是运行时链接进内核的可重定位 ELF 文件：`module_init` 指定入口，`module_exit` 指定出口，init 中途失败必须按相反顺序回滚已申请的资源。
- 内核态没有 libc，栈只有 16 KB（arm64），原子上下文不能睡眠，访问非法地址是 Oops 而不是只杀一个进程。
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

### 项目落点

智能园艺里裁剪内核时，启动路径不需要的驱动要么去掉、要么改成模块，依据就是这一节的模块机制，见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md) 和本文"9 启动流程与Buildroot"。

### 面试题

**Q：写内核代码和写应用程序有什么不同？**

答：四点。没有 libc，只能用内核提供的接口；内核栈固定且很小，arm64 是 16 KB，大缓冲必须 `kmalloc`；出错没有隔离，空指针直接 Oops；要时刻清楚自己在什么上下文，中断上下文和持自旋锁时不能调用任何可能睡眠的函数。另外内核代码天然可重入，多核、抢占、中断都会带来并发，共享数据必须加保护。

- 追问：kmalloc 和 vmalloc 的区别？ → kmalloc 物理连续，来自 slab，可用于 DMA，`GFP_ATOMIC` 下能在中断里用；vmalloc 只保证虚拟连续，逐页分配再建页表，能分很大但更慢、可能睡眠。

**Q：insmod 和 modprobe 有什么区别？**

答：insmod 只加载命令行给的那一个 .ko，不处理依赖；modprobe 按模块名到 `/lib/modules/<内核版本>/` 下找文件，并根据 modules.dep 先加载依赖。调试单个驱动用 insmod，正式部署用 modprobe。

- 追问：insmod 报 Unknown symbol 怎么办？ → `dmesg` 看缺哪个符号，先装导出它的模块；符号在内核里但没有 `EXPORT_SYMBOL` 的话模块用不了。
- 追问：报 Invalid module format 呢？ → vermagic 不匹配，模块不是用板子上这份内核的源码和配置编出来的，要用同一棵内核树重编。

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

### 项目落点

简历技能栏的"掌握字符设备驱动"对应这一节。项目里的直接体现是 V4L2：`/dev/videoX` 是主设备号 81 的字符设备，智能园艺采集中间件的 `open/ioctl/mmap/poll` 走的就是上面这条 VFS 路径，见本文"8 V4L2与MIPI CSI"。

### 面试题

**Q：讲一下字符设备驱动的注册流程。** ★

答：三步。`alloc_chrdev_region()` 动态申请设备号；`cdev_init()` 把 cdev 和 file_operations 绑定，`cdev_add()` 按设备号登记进内核的 cdev_map，此后驱动就能被调用；`class_create()` 加 `device_create()` 在 sysfs 里生成设备，`/dev` 节点随之出现。卸载按相反顺序释放，init 中途失败用 goto 逐级回滚。

- 追问：cdev_add 和 device_create 能不能调换顺序？ → 不该换。节点先出现的话，应用可能在 cdev 登记前 open，得到 -ENXIO；原则是先准备好再对外可见。

**Q：inode、file、private_data 各是什么，一个驱动怎么支持多个设备？**

答：inode 一个节点一份，描述这个文件是什么，里面有设备号；file 每次 open 一份，记录这次打开的读写位置、标志和 private_data，两个进程打开同一节点是一个 inode、两个 file。多设备的写法是每个设备一个结构体，内嵌 cdev、各占一个次设备号，open 时用 container_of 从 `inode->i_cdev` 找到对应结构体放进 private_data，全程不用全局变量。


**Q：为什么必须用 copy_to_user 和 copy_from_user，不能直接 memcpy？** ★

答：因为用户指针不可信，而且访问它可能出错。这两个函数做了三件 memcpy 不做的事：`access_ok` 检查地址范围确实落在用户空间，防止应用传一个内核地址骗驱动改写内核；访问过程中缺页或地址非法时通过异常表修复，返回"没拷完的字节数"而不是 Oops；在开了 PAN 的 ARMv8.1 以上 CPU 上，内核默认被硬件禁止直接访问用户页，只有这组函数会临时放开。

- 追问：返回值怎么判断？ → 返回未拷贝的字节数，0 表示成功，非 0 时驱动返回 -EFAULT。
- 追问：中断处理函数里能调吗？ → 不能。它可能触发缺页而睡眠，而且中断里的 current 并不是发起请求的那个进程。

## 3 设备树

### 核心结论

- 设备树把"板子上有什么硬件、怎么连接"从内核 C 代码里拿出来变成一份数据，同一个内核镜像配不同的 dtb 就能跑不同的板子。
- `compatible` 决定匹配哪个驱动，`reg` 给地址，`status` 是开关，其余属性由驱动在 probe 里用 `of_*` 或 `devm_*` 接口读取。
- 改板级硬件基本只动 dts：在板级文件里用 `&label { ... }` 追加或覆盖 dtsi 里的节点。

### 原理

dtsi 放 SoC 级公共描述（各控制器节点，默认 `status = "disabled"`），板级 dts 把它 include 进来并打开用到的外设；dtc 把 dts 编译成二进制 dtb；U-Boot 把 dtb 装进内存，arm64 通过 x0 把地址传给内核。内核启动时 `unflatten_device_tree()` 把它展开成 `device_node` 树，再由 `of_platform_default_populate()` 把根节点下带 compatible 的节点（以及 simple-bus 的子节点）转成 platform_device。I2C、SPI 控制器下面的子节点不在这一步处理，而是等控制器驱动 probe、注册 adapter 时由总线核心转成 `i2c_client`、`spi_device`。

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

### 项目落点

智能园艺里"修改设备树完成 MIPI CSI 摄像头驱动移植"，改的就是 sensor 节点的 I2C 地址、时钟、复位引脚、电源，以及各级 port/endpoint 的互连，见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)；摄像头链路特有的属性放在本文"8 V4L2与MIPI CSI"。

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

### 项目落点

智能园艺移植的摄像头 sensor 驱动属于上表的 I2C 一列，probe 的结构和本节一致，只是注册的上层对象是 V4L2 子设备，见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)。I2C 协议本身见 [04_通信协议](04_通信协议.md) 的"I2C"。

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
| `atomic_t`、位操作 | 无等待 | 能 | — | 计数器、标志位 |
| 自旋锁 | 忙等 | 能 | 不能 | 短临界区、与中断共享的数据 |
| 互斥锁 | 睡眠 | 不能 | 能 | 进程上下文的长临界区，如串行化 ioctl |
| 信号量 | 睡眠 | `down` 不能，`up` 能 | 能 | 计数型资源；纯互斥已被 mutex 取代 |
| 读写锁 `rwlock` `rw_semaphore` | 忙等或睡眠 | rwlock 能 | rwsem 能 | 读多写少 |
| 顺序锁 | 写者不等读者，读者发现序号变了就重读 | 能 | 不能 | 读多写少的小块数据，如系统时间 |
| RCU | 读者不加锁；写者拷贝、修改、替换指针，等宽限期过后释放旧数据 | 读侧能 | 读侧不能 | 读远多于写的链表，如路由表 |

- **为什么要 irqsave**：进程上下文拿着自旋锁时被本 CPU 的中断打断，中断处理函数再去拿同一把锁，就是自己等自己，永远等不到。所以和中断共享的数据，进程上下文一侧必须用 `spin_lock_irqsave()` 在持锁期间关掉本地中断。用 irqsave 而不是 `spin_lock_irq`，是因为进入时中断可能本来就是关的，解锁时应恢复原状态而不是无条件打开。只和软中断共享时用 `spin_lock_bh`。
- **定时与延时**：`timer_list`（`timer_setup` 加 `mod_timer`）以 jiffies 为单位，回调在软中断上下文，不能睡眠；`hrtimer` 是纳秒级高精度定时器；要在定时回调里睡眠就用 `delayed_work`。`udelay/mdelay` 是忙等，原子上下文可用但只适合很短的时间；进程上下文里 10 us 到 20 ms 用 `usleep_range`，更长用 `msleep`。

### 项目落点

这一节没有单独对应的简历条目，是读驱动和排查问题的基础：sensor 驱动上电时序里的延时、CAN 控制器驱动的收帧中断都落在这里。MCU 侧的同类问题见 [03_RTOS](03_RTOS.md) 的"中断与临界区"，用户态的线程同步见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"线程同步"。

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

驱动里的 mmap（示意代码，带只读限制）：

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

`remap_pfn_range()` 把一段物理页帧一次性映射进 vma。映射以页为单位，所以缓冲区要按页分配（`__get_free_pages` 或 `dma_alloc_coherent`），长度不足一页也占一整页；`vmalloc` 的内存物理不连续，要用 `remap_vmalloc_range`；映射设备寄存器还要加 `pgprot_noncached`。

驱动 mmap 和用户态共享内存用的是同一个 mmap 系统调用，差别在页从哪来：前者映射驱动分配的内核内存或设备内存，内核和硬件也能写入，只读要在驱动里检查 `vm_flags`；后者映射 tmpfs（`/dev/shm`）里的文件页，只有用户进程能写，只读靠读者以 `O_RDONLY` 打开。用户态共享内存的 API 见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"共享内存与mmap"。

### 项目落点

- AIRS：状态数据共享接口把整帧状态经 mmap 暴露为只读共享内存，多个进程各自映射后直接读，读取不产生拷贝和系统调用。帧布局与一致性方案见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md)。
- 智能园艺：V4L2 采集用 mmap 方式拿帧，原理相同，见本文"8 V4L2与MIPI CSI"。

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
- **发送队列与 ENOBUFS**：write 的路径是 socket → 接口的发送队列（长度 txqueuelen）→ 驱动 → 硬件邮箱。以 1 Mbps 为例，8 字节标准帧连同位填充约 130 位，每秒最多发 7000 多帧；应用突发写入超过总线速度，或者总线上没有节点应答导致帧一直重发，默认只有 10 帧的队列马上堆满，此时 write 不阻塞而是立即返回 ENOBUFS。对策：加大 txqueuelen 吸收突发，应用层限速并有限次重试；持续出现就去查总线为什么发不出去。
- **回环与测试**：`CAN_RAW_LOOPBACK` 默认开启，本机发出的帧会回送给同一接口上的其它 socket，本机多个进程之间也像在同一条总线上；`CAN_RAW_RECV_OWN_MSGS` 默认关闭，发送者自己收不到自己的帧。vcan 是纯软件接口，配合回环可以在没有硬件的机器上跑通整套收发逻辑。

### 项目落点

AIRS 里我在 RK3588 上基于 SocketCAN 开发通信中间件，向上提供指令组包、解包和状态异步回调，ROS 驱动节点在它之上做话题与 CAN 帧的双向转换。帧定义、接口划分和线程结构见 [1_AIRS球形机器人](../01_项目/1_AIRS球形机器人.md)。

### 面试题

**Q：Linux 为什么把 CAN 做成网络设备，而不是字符设备？**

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

### 项目落点

智能园艺里我修改设备树完成 MIPI CSI 摄像头驱动移植，并基于 V4L2 与 mmap 开发视频采集中间件，在 RK3588 上稳定采集并直接对接 AI 推理流程。sensor 型号、分辨率帧率、缓冲区个数和线程结构见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)；采集之后的预处理和推理见 [09_边缘AI部署](09_边缘AI部署.md) 的"预处理后处理与RGA"。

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

## 9 启动流程与Buildroot

### 核心结论

- 启动链是 BootROM → TPL/SPL → U-Boot → kernel → rootfs → init。每一级只初始化"足够加载下一级"的硬件，再把控制权交出去；U-Boot 交给内核三样东西：内核镜像、dtb、命令行 bootargs。
- Buildroot 用一份 defconfig 生成交叉工具链、内核、根文件系统和最终镜像，产物是固件而不是发行版，适合功能固定的小系统。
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

### 项目落点

智能园艺里我基于 Buildroot 构建最小化 Linux 系统，并裁剪无关内核模块缩短启动时间，裁剪清单和前后数据见 [5_OpenHarmony智能园艺系统](../01_项目/5_OpenHarmony智能园艺系统.md)。AIRS 的开机初始化用的是 systemd 服务，见 [06_Linux应用与系统编程](06_Linux应用与系统编程.md) 的"systemd与开机自启"。

### 面试题

**Q：讲一下嵌入式 Linux 从上电到应用启动的过程。** ★

答：上电后 CPU 先执行芯片内部的 BootROM，它从启动介质读出第一级 loader 到片内 SRAM；TPL 初始化 DDR，SPL 再把 ATF 和 U-Boot 加载到 DDR；U-Boot 把内核镜像和 dtb 读进内存，设置好 bootargs 后跳转。内核初始化内存、调度和中断，展开设备树，按 initcall 顺序初始化驱动，挂载根文件系统，执行 init 成为 PID 1。init 再按配置拉起各项服务和应用。

- 追问：为什么要分 TPL、SPL、U-Boot 这么多级？ → 上电时 DDR 还不能用，只有很小的片内 SRAM，放不下完整的 U-Boot；必须先用一小段代码把 DDR 初始化好，才能加载更大的程序。
- 追问：U-Boot 怎么把参数传给内核？ → 跳转前把 bootargs 写进 dtb 的 `/chosen` 节点，并按约定在 arm64 的 x0 寄存器里放 dtb 的物理地址。
- 追问：内核怎么知道根文件系统在哪？ → bootargs 里的 `root=`。对应的存储驱动和文件系统驱动必须编进内核，否则会停在 "VFS: Unable to mount root fs"。

**Q：Buildroot 的构建流程是怎样的，为什么选它而不是 Yocto？**

答：流程是选一个板级 defconfig，menuconfig 调整后直接 make：先准备交叉工具链，再逐个下载、编译软件包并安装到 target 目录，然后编内核和 dtb，把 target 目录打包成根文件系统镜像。选 Buildroot 是因为需求是一个功能固定的最小系统，它基于 Kconfig 和 Makefile，结构简单、上手和构建都快，产物就是一个固件镜像。Yocto 用 BitBake、layer、recipe 组织，能生成带包管理的发行版和 SDK，有 sstate 缓存所以增量构建好，适合多产品线和长期维护，芯片原厂 BSP 多用它，但学习和构建成本对单一产品偏高。

- 追问：怎么把自己的程序放进镜像？ → 临时验证用 rootfs overlay 直接放二进制；正式做法是写成一个 Buildroot 包，让它跟随工具链一起交叉编译。
- 追问：Buildroot 的短板是什么？ → 没有包管理，设备上不能单独升级一个包；依赖跟踪弱，改了工具链或全局选项要 clean 之后全量重编。

**Q：内核是怎么裁剪的，启动时间怎么测、怎么优化？**

答：先分段测量再动手。用带时间戳的串口日志分出 loader、U-Boot、内核、用户态各占多少，内核阶段再用 `initcall_debug` 找出耗时最长的驱动初始化。裁剪从能正常工作的 defconfig 出发逐类处理：板上不存在的硬件驱动、用不到的文件系统和协议、调试选项直接关掉；启动时不需要但运行时可能用的改成模块。判断依据是实际使用情况：哪些驱动 probe 了设备、哪些模块有引用、业务用到了哪些文件系统和协议。每次只动一类，裁完跑一遍启动和业务回归，再保存 defconfig。

- 追问：裁剪为什么能缩短启动时间？ → 镜像小了，从存储读取和解压的时间减少；编进内核的驱动少了，initcall 阶段要执行的初始化和探测也少了。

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
