# 嵌入式方向 · 02 · 嵌入式 Linux 驱动开发

> **覆盖简历条目**：AIRS Linux 字符设备驱动、SocketCAN 驱动、udev 规则、智能园艺 V4L2 摄像头 + HDF 驱动
> **难度**：⭐⭐⭐ 区分度最高的考点，掌握后与其他候选人拉开差距

---

## 目录

- [目录](#目录)
- [一、Linux 驱动开发基础概念](#一linux驱动开发基础概念)
- [二、Linux 内核基础（进程 / 调度 / 内存）](#二linux内核基础进程调度内存)
- [三、Linux 设备驱动框架总览](#三linux设备驱动框架总览)
- [四、内核模块编写完整流程](#四内核模块编写完整流程)
- [五、字符设备驱动——从零写一个](#五字符设备驱动从零写一个)
- [六、file_operations 与 ioctl](#六fileoperations与ioctl)
- [七、内核与用户空间数据交换](#七内核与用户空间数据交换)
- [八、内存映射与 mmap 驱动实现](#八内存映射与mmap驱动实现)
- [九、中断处理与工作队列](#九中断处理与工作队列)
- [十、内核同步机制深度](#十内核同步机制深度)
- [十一、DMA 驱动编程](#十一dma驱动编程)
- [十二、电源管理与 Runtime PM](#十二电源管理与runtimepm)
- [十三、设备树（Device Tree）](#十三设备树devicetree)
- [十四、udev 规则详解](#十四udev规则详解)
- [十五、SocketCAN——Linux CAN 子系统](#十五socketcanlinuxcan子系统)
- [十六、V4L2 摄像头驱动](#十六v4l2摄像头驱动)
- [十七、OpenHarmony HDF 驱动框架](#十七openharmonyhdf驱动框架)
- [十八、设备驱动高级专题](#十八设备驱动高级专题)
- [十九、U-Boot 与 Linux 内核移植](#十九uboot与linux内核移植)
- [二十、内核调试工具实战](#二十内核调试工具实战)
- [二十一、面试高频问答（综合）](#二十一面试高频问答综合)
- [附录、推荐学习资源](#附录推荐学习资源)

---

## 一、Linux 驱动开发基础概念

### 用户空间与内核空间

```
Linux 地址空间分层（32位系统，64位类似）：

用户空间（0x0000_0000 ~ 0xBFFF_FFFF，3GB）：
  - 应用程序运行在这里
  - 无法直接访问硬件
  - 通过"系统调用"进入内核

内核空间（0xC000_0000 ~ 0xFFFF_FFFF，1GB）：
  - 内核代码、驱动程序在这里运行
  - 可以直接访问硬件
  - 可以访问全部物理内存

为什么分开？
安全隔离：一个进程崩了不影响整个系统
稳定性：用户代码 bug 不会直接破坏内核
```

### Linux 驱动的三种类型

```
字符设备（Character Device）：
  - 按字节流顺序读写，不支持随机访问
  - 例：串口 /dev/ttyS0、GPIO、自定义传感器
  - 你用的最多，AIRS 项目中写的就是字符设备驱动

块设备（Block Device）：
  - 固定块大小，支持随机读写
  - 例：硬盘 /dev/sda、U盘、eMMC
  - 不需要掌握细节，知道概念即可

网络设备（Network Device）：
  - 面向数据包，不通过 /dev 节点，用 socket 接口
  - 例：eth0、wlan0、can0（CAN 总线！）
  - SocketCAN 就是网络设备驱动
```

### 驱动开发的基本流程

```
应用层 read(fd, buf, len)
         ↓
VFS（虚拟文件系统）：根据 fd 找到对应的 file_operations
         ↓
驱动层 .read() 回调函数
         ↓
硬件操作（读取寄存器/DMA）
         ↓
数据通过 copy_to_user() 返回给用户

整条链：用户空间 → 系统调用 → VFS → 驱动 → 硬件
```

---

## 二、Linux 内核基础（进程 / 调度 / 内存）

### Linux 内核架构

```
Linux 内核主要子系统：

用户空间（User Space）
─────────────── 系统调用接口（System Call Interface）──────────────
│  进程管理    │  内存管理   │  文件系统   │  网络栈    │  设备驱动  │
│  fork/exec   │  mmap/brk   │  VFS        │  TCP/IP    │  字符/块/网 │
│  调度器      │  页表管理   │  ext4/FAT   │  Socket    │  驱动模型  │
│─────────────────────────────────────────────────────────────────│
│              硬件抽象（Architecture-specific Layer）             │
└─────────────────────────────────────────────────────────────────┘
                           硬件（CPU/内存/外设）

嵌入式 Linux 与桌面 Linux 区别：
  相同：内核主体完全一样
  不同：
  - 嵌入式通常裁剪内核（去掉用不到的驱动、文件系统、协议）
  - 交叉编译（在 x86 PC 上编译 ARM 代码）
  - 设备树描述硬件（而非 BIOS/UEFI）
  - 通常用 uClibc 或 musl 而非 glibc（更小）
  - Busybox 替代大量工具（一个二进制集成 ls/cat/cp/sh 等）
```

### 进程与线程（深度）

```
进程（Process）：
  独立的地址空间（虚拟内存）
  拥有：代码段、数据段、堆、栈
  创建：fork()（复制父进程，COW写时复制）+ exec()（加载新程序）
  进程控制块：task_struct（内核中每个进程/线程一个）

线程（Thread）：
  共享地址空间的轻量级进程
  Linux 中线程也用 task_struct（clone()实现）
  共享：虚拟地址空间、文件描述符、信号处理
  独有：栈、寄存器、线程局部存储（TLS）

fork/exec 典型用法：
  pid_t pid = fork();
  if (pid == 0) {           // 子进程
      execl("/bin/ls", "ls", "-l", NULL);  // 替换为 ls 程序
  } else {                  // 父进程
      waitpid(pid, &status, 0);  // 等待子进程
  }

在 RK3588 ROS 程序中：
  roslaunch 就是 fork 出多个 ros node 进程
  每个 node 是独立进程，通过 ROS Topic（底层是 POSIX 消息或 TCP）通信

进程状态（Linux task_struct.state）：
  TASK_RUNNING       : 可运行（就绪）或正在运行
  TASK_INTERRUPTIBLE : 可中断睡眠（等待事件，可被信号唤醒）
  TASK_UNINTERRUPTIBLE: 不可中断睡眠（等待硬件I/O，信号不能唤醒）
                         使用 D 状态（进程 D 状态意味着 I/O 卡住）
  TASK_STOPPED       : 停止（SIGSTOP/SIGTSTP）
  TASK_ZOMBIE        : 僵尸（已退出，等父进程 wait()）
```

### Linux 调度器（CFS 与 SCHED_FIFO）

```
完全公平调度器（CFS，Completely Fair Scheduler）：
  目标：所有进程公平分配 CPU 时间
  机制：用"虚拟运行时间"（vruntime）代替固定时间片
        vruntime 越小 → 下次运行
  红黑树组织就绪进程（按 vruntime 排序，最左节点就是下一个运行的）
  
实时调度（SCHED_FIFO / SCHED_RR）：
  SCHED_FIFO：先进先出，同优先级按到达顺序，高优先级抢占低优先级
  SCHED_RR：轮转（RR），同优先级有时间片
  优先级范围：1~99（99最高）
  
  设置实时优先级（需要 root 或 CAP_SYS_NICE 权限）：
  struct sched_param param = {.sched_priority = 80};
  sched_setscheduler(0, SCHED_FIFO, &param);  // 0 = 当前进程

AIRS项目实时控制线程：
  控制线程设为 SCHED_FIFO，优先级 80
  ROS 普通话题线程默认 CFS，优先级低
  结果：控制循环永远能抢占话题处理，不会因 ROS 消息处理而延迟

CPU 亲和性绑定：
  cpu_set_t cpuset;
  CPU_ZERO(&cpuset);
  CPU_SET(2, &cpuset);  // 只在 CPU 核2上运行
  sched_setaffinity(0, sizeof(cpu_set_t), &cpuset);
  
  RK3588 有 4 个 A76（大核，高性能）+ 4 个 A55（小核，低功耗）
  控制线程绑定到 CPU2（A76 大核），获得最高计算性能
```

---

## 三、Linux 设备驱动框架总览

### 设备驱动分类

```
Linux 设备驱动三大类：

字符设备驱动（Character Device）：
  特点：按字节流访问，有顺序，无缓冲区（或自定义缓冲）
  例子：串口（/dev/ttyS0）、I2C（/dev/i2c-0）、GPIO（/dev/gpiochip0）
  访问：open/read/write/ioctl/close
  标识：major:minor 设备号（ls -l /dev/ttyS0 → 4:64）

块设备驱动（Block Device）：
  特点：以块为单位访问（通常 512B 或 4KB），有缓存
  例子：SD 卡（/dev/mmcblk0）、eMMC、SSD
  访问：通过文件系统（ext4 等）或直接 dd

网络设备驱动（Network Device）：
  特点：面向数据包，没有 /dev 节点
  例子：以太网（eth0）、Wi-Fi（wlan0）、CAN（can0）
  访问：通过 socket 接口，不能用 open/read

SocketCAN（CAN 网络设备）：
  CAN 驱动注册为网络设备（而非字符设备）
  can0 就是 CAN 网络接口，类似 eth0
  用户态通过 socket(AF_CAN, SOCK_RAW, CAN_RAW) 访问
  这也是为什么 AIRS 项目里用 SocketCAN：可以用 Linux 网络工具
  （candump can0 就能实时监控 CAN 报文）
```

### 设备驱动模型（Driver Model）

```
Linux 设备驱动模型核心概念：

Bus（总线）：
  设备和驱动都注册到某个总线上
  总线负责匹配（match）设备和驱动
  常见总线：Platform Bus, I2C Bus, SPI Bus, PCI Bus, USB Bus

Device（设备）：
  硬件设备的软件表示（struct device）
  Platform 设备：通过设备树或代码注册的虚拟总线设备
  I2C 设备：挂在 I2C 总线上（struct i2c_client）
  SPI 设备：挂在 SPI 总线上（struct spi_device）

Driver（驱动）：
  实现 probe/remove 等操作
  通过 compatible 字符串（设备树）或 ID 表匹配到设备

匹配过程：
  设备注册到总线 → 总线遍历已注册驱动找匹配 → 调用驱动 probe()
  驱动注册到总线 → 总线遍历已注册设备找匹配 → 调用驱动 probe()
  （先有设备还是先有驱动都行）

设备树匹配（最常用）：
  设备树节点：compatible = "invensense,mpu6050";
  驱动匹配表：{ .compatible = "invensense,mpu6050" }
  总线（I2C bus）用字符串比对，找到匹配就调用 probe()
```

### 平台设备（Platform Device）详解

```c
/* Platform Device/Driver 是处理无总线设备的通用框架 */
/* （GPIO、Timer、CAN 控制器等，没有 I2C/SPI 这样的发现机制）*/

/* 设备树定义（DTS）→ 内核自动创建 platform_device */
/*
can1: can@40006400 {
    compatible = "st,stm32h7-fdcan";  ← 匹配字符串
    reg = <0x40006400 0x400>;         ← 寄存器基地址
    clocks = <&rcc CK_BUS_FDCAN>;    ← 时钟依赖
    interrupts = <19 0>, <20 0>;      ← 中断号
};
*/

/* Platform Driver 实现 */
static int stm32_fdcan_probe(struct platform_device *pdev)
{
    struct resource *res;
    void __iomem *base;
    
    /* 从设备树获取寄存器基地址（内核已完成地址映射）*/
    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    base = devm_ioremap_resource(&pdev->dev, res);
    /* devm_ioremap：自动管理生命周期，设备移除时自动释放 */
    
    /* 从设备树获取中断号 */
    int irq = platform_get_irq(pdev, 0);
    
    /* 注册中断处理函数 */
    devm_request_irq(&pdev->dev, irq, fdcan_interrupt_handler,
                      IRQF_SHARED, pdev->name, priv);
    
    /* 注册网络设备（CAN 是网络设备）*/
    /* register_candev(dev); */
    
    return 0;
}

static const struct of_device_id stm32_fdcan_of_match[] = {
    { .compatible = "st,stm32h7-fdcan" },
    {}
};

static struct platform_driver stm32_fdcan_driver = {
    .driver = {
        .name = "stm32_fdcan",
        .of_match_table = stm32_fdcan_of_match,
    },
    .probe  = stm32_fdcan_probe,
    .remove = stm32_fdcan_remove,
};
module_platform_driver(stm32_fdcan_driver);  /* 一行注册 init/exit */
```

---

## 四、内核模块编写完整流程

（综合练习，建议动手做一遍）

```bash
# 1. 搭建开发环境（在 Ubuntu 20.04 / 22.04 上）
sudo apt install build-essential linux-headers-$(uname -r)

# 2. 编写驱动代码 myled.c 和 Makefile（参考上面的框架）

# 3. 编译
make
# 成功后生成 myled.ko

# 4. 加载模块
sudo insmod myled.ko

# 5. 查看内核日志
dmesg | tail -20   # 看最后20行

# 6. 查看加载的模块
lsmod | grep myled

# 7. 测试（如果驱动创建了 /dev/myled）
echo "hello" > /dev/myled    # 写数据
cat /dev/myled               # 读数据

# 8. 卸载模块
sudo rmmod myled
dmesg | tail -5  # 确认卸载成功
```

---

## 五、字符设备驱动——从零写一个

### 驱动框架（必须背）

```c
// 最小可运行的字符设备驱动框架
#include <linux/module.h>      // MODULE_LICENSE 等宏
#include <linux/fs.h>          // file_operations、register_chrdev_region
#include <linux/cdev.h>        // struct cdev
#include <linux/device.h>      // class_create、device_create（自动创建/dev节点）
#include <linux/uaccess.h>     // copy_to_user、copy_from_user

// 1. 定义设备结构体
struct my_device {
    struct cdev cdev;        // 内核字符设备对象
    dev_t devno;             // 设备号（主设备号+次设备号）
    struct class *class;     // 设备类（udev自动创建/dev节点用）
    struct device *device;   // 设备对象
    // 你自己的数据...
    uint8_t data_buf[256];
    int data_len;
};

static struct my_device mydev;

// 2. 实现 file_operations 回调

static int my_open(struct inode *inode, struct file *filp) {
    // 通过 cdev 找到我们的设备结构体（container_of 宏）
    struct my_device *dev = container_of(inode->i_cdev, struct my_device, cdev);
    filp->private_data = dev;  // 保存，后续 read/write 会用到
    printk(KERN_INFO "mydev: opened\n");
    return 0;
}

static int my_release(struct inode *inode, struct file *filp) {
    printk(KERN_INFO "mydev: closed\n");
    return 0;
}

static ssize_t my_read(struct file *filp, char __user *buf, size_t count, loff_t *pos) {
    struct my_device *dev = filp->private_data;
    int ret;
    
    if (count > dev->data_len)
        count = dev->data_len;
    
    // 不能直接 memcpy！必须用 copy_to_user
    ret = copy_to_user(buf, dev->data_buf, count);
    if (ret != 0) {
        return -EFAULT;  // ret 是未能复制的字节数，非0说明失败
    }
    
    return count;  // 返回实际读取的字节数
}

static ssize_t my_write(struct file *filp, const char __user *buf, size_t count, loff_t *pos) {
    struct my_device *dev = filp->private_data;
    int ret;
    
    if (count > sizeof(dev->data_buf))
        count = sizeof(dev->data_buf);
    
    ret = copy_from_user(dev->data_buf, buf, count);
    if (ret != 0)
        return -EFAULT;
    
    dev->data_len = count;
    return count;
}

// 3. 注册 file_operations
static const struct file_operations my_fops = {
    .owner   = THIS_MODULE,
    .open    = my_open,
    .release = my_release,
    .read    = my_read,
    .write   = my_write,
    // .unlocked_ioctl = my_ioctl,  // 后面讲
};

// 4. 模块加载函数（相当于 main）
static int __init mydev_init(void) {
    int ret;
    
    // 4.1 动态申请设备号（推荐！比静态指定更灵活）
    ret = alloc_chrdev_region(&mydev.devno, 0, 1, "mydev");
    if (ret < 0) {
        printk(KERN_ERR "mydev: alloc_chrdev_region failed\n");
        return ret;
    }
    printk(KERN_INFO "mydev: major=%d, minor=%d\n",
           MAJOR(mydev.devno), MINOR(mydev.devno));
    
    // 4.2 初始化并注册 cdev
    cdev_init(&mydev.cdev, &my_fops);
    mydev.cdev.owner = THIS_MODULE;
    ret = cdev_add(&mydev.cdev, mydev.devno, 1);
    if (ret < 0) {
        unregister_chrdev_region(mydev.devno, 1);
        return ret;
    }
    
    // 4.3 创建设备类（让 udev 自动创建 /dev/mydev 节点）
    mydev.class = class_create(THIS_MODULE, "mydev_class");
    if (IS_ERR(mydev.class)) {
        cdev_del(&mydev.cdev);
        unregister_chrdev_region(mydev.devno, 1);
        return PTR_ERR(mydev.class);
    }
    
    // 4.4 创建设备文件
    mydev.device = device_create(mydev.class, NULL, mydev.devno, NULL, "mydev");
    if (IS_ERR(mydev.device)) {
        class_destroy(mydev.class);
        cdev_del(&mydev.cdev);
        unregister_chrdev_region(mydev.devno, 1);
        return PTR_ERR(mydev.device);
    }
    
    printk(KERN_INFO "mydev: driver loaded successfully\n");
    return 0;
}

// 5. 模块卸载函数（必须与 init 中的操作逆序）
static void __exit mydev_exit(void) {
    device_destroy(mydev.class, mydev.devno);   // 先销毁设备
    class_destroy(mydev.class);                  // 再销毁类
    cdev_del(&mydev.cdev);                       // 从内核注销 cdev
    unregister_chrdev_region(mydev.devno, 1);    // 释放设备号
    printk(KERN_INFO "mydev: driver unloaded\n");
}

module_init(mydev_init);   // 声明入口
module_exit(mydev_exit);   // 声明出口

MODULE_LICENSE("GPL");            // 必须声明，否则内核警告
MODULE_AUTHOR("赖咏怡");
MODULE_DESCRIPTION("My simple char device driver");
```

### Makefile

```makefile
# 编译内核模块的标准 Makefile
# KERNELDIR：你的内核源码目录或 /lib/modules/$(uname -r)/build

KERNELDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

obj-m := mydev.o          # 要编译的模块，去掉.c后缀，加 .o

all:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) clean
	rm -f *.o *.ko *.mod.c *.mod .*.cmd

# 使用方法：
# make         → 编译生成 mydev.ko
# sudo insmod mydev.ko  → 加载模块
# sudo rmmod mydev      → 卸载模块
# dmesg                 → 查看内核日志
# ls -la /dev/mydev     → 确认设备节点创建成功
```

---

## 六、file_operations 与 ioctl

### ioctl——设备特定控制接口

`ioctl` 用于执行无法用 read/write 表达的设备特定操作，比如："设置波特率"、"获取设备状态"、"触发校准"。

```c
// ioctl 命令编码规范（必须用宏！不能自己随便写数字）
// _IOC(dir, type, nr, size) 生成唯一命令码
// dir：_IOC_NONE/_IOC_READ/_IOC_WRITE/_IOC_RDWR
// type：魔数（你定义，用字母）
// nr：命令序号
// size：传递数据的大小

#define MYDEV_IOC_MAGIC  'M'   // 魔数：选一个不太常用的字符

// 无数据传输命令
#define MYDEV_IOC_RESET     _IO(MYDEV_IOC_MAGIC, 0)

// 从内核读数据（用户空间读，内核写）
#define MYDEV_IOC_GET_STATUS _IOR(MYDEV_IOC_MAGIC, 1, struct mydev_status)

// 向内核写数据（用户空间写，内核读）
#define MYDEV_IOC_SET_CONFIG _IOW(MYDEV_IOC_MAGIC, 2, struct mydev_config)

// 双向数据传输
#define MYDEV_IOC_RDWR      _IOWR(MYDEV_IOC_MAGIC, 3, struct mydev_data)

// 数据结构定义（需要在用户空间头文件中同步）
struct mydev_status {
    int error_count;
    uint32_t rx_bytes;
    uint32_t tx_bytes;
};

struct mydev_config {
    uint32_t baud_rate;
    uint8_t  data_bits;
    uint8_t  stop_bits;
};

// 驱动中实现 ioctl
static long my_ioctl(struct file *filp, unsigned int cmd, unsigned long arg) {
    struct my_device *dev = filp->private_data;
    struct mydev_status status;
    struct mydev_config config;
    int ret = 0;
    
    // 验证命令合法性（魔数匹配）
    if (_IOC_TYPE(cmd) != MYDEV_IOC_MAGIC)
        return -ENOTTY;  // 不是这个设备的命令
    
    // 验证用户空间指针可访问
    if (_IOC_DIR(cmd) & _IOC_READ)
        ret = !access_ok((void __user *)arg, _IOC_SIZE(cmd));
    if (_IOC_DIR(cmd) & _IOC_WRITE)
        ret |= !access_ok((void __user *)arg, _IOC_SIZE(cmd));
    if (ret) return -EFAULT;
    
    switch (cmd) {
    case MYDEV_IOC_RESET:
        // 复位设备
        dev->data_len = 0;
        memset(dev->data_buf, 0, sizeof(dev->data_buf));
        break;
        
    case MYDEV_IOC_GET_STATUS:
        // 填充状态结构体，复制给用户空间
        status.error_count = dev->error_count;
        status.rx_bytes    = dev->rx_bytes;
        status.tx_bytes    = dev->tx_bytes;
        if (copy_to_user((void __user *)arg, &status, sizeof(status)))
            return -EFAULT;
        break;
        
    case MYDEV_IOC_SET_CONFIG:
        // 从用户空间读取配置
        if (copy_from_user(&config, (void __user *)arg, sizeof(config)))
            return -EFAULT;
        dev->baud_rate = config.baud_rate;
        // 应用配置到硬件...
        break;
        
    default:
        return -EINVAL;
    }
    
    return ret;
}
```

### 用户空间调用 ioctl

```c
// 用户空间程序
#include <sys/ioctl.h>
#include <fcntl.h>
#include "mydev.h"  // 包含上面定义的结构体和命令宏

int main(void) {
    int fd = open("/dev/mydev", O_RDWR);
    if (fd < 0) {
        perror("open");
        return -1;
    }
    
    // 获取状态
    struct mydev_status status;
    if (ioctl(fd, MYDEV_IOC_GET_STATUS, &status) < 0) {
        perror("ioctl GET_STATUS");
        close(fd);
        return -1;
    }
    printf("Error count: %d, RX bytes: %u\n", status.error_count, status.rx_bytes);
    
    // 设置配置
    struct mydev_config config = {
        .baud_rate = 115200,
        .data_bits = 8,
        .stop_bits = 1,
    };
    if (ioctl(fd, MYDEV_IOC_SET_CONFIG, &config) < 0) {
        perror("ioctl SET_CONFIG");
    }
    
    close(fd);
    return 0;
}
```

---

## 七、内核与用户空间数据交换

### copy_to_user / copy_from_user

```c
// 为什么不能直接 memcpy？
// 内核空间和用户空间的地址映射不同，直接用指针访问用户空间地址会崩溃
// copy_to_user / copy_from_user 做了：
// 1. 地址合法性检查（防止用户传坏地址）
// 2. 跨页拷贝（用户内存可能不连续）
// 3. 缺页处理（透明触发缺页中断）

// 原型：
unsigned long copy_to_user(void __user *to, const void *from, unsigned long n);
unsigned long copy_from_user(void *to, const void __user *from, unsigned long n);
// 返回值：0 = 成功，非0 = 未能复制的字节数

// 对单字节/单变量，可以用更简单的：
put_user(val, (type __user *)ptr);   // 写单个值到用户空间
get_user(val, (type __user *)ptr);   // 从用户空间读单个值
```

### 内核内存分配

```c
// 内核中内存分配函数（不能用 malloc！）

// kmalloc：分配物理连续内存（推荐，速度快，适合小块 <128KB）
void *ptr = kmalloc(size, GFP_KERNEL);  // 可睡眠（在进程上下文）
void *ptr = kmalloc(size, GFP_ATOMIC);  // 不可睡眠（在中断上下文）
kfree(ptr);  // 释放

// vmalloc：虚拟连续但物理不连续（适合大块内存）
void *ptr = vmalloc(size);
vfree(ptr);

// kzalloc：kmalloc + 清零（推荐，避免使用未初始化内存）
void *ptr = kzalloc(size, GFP_KERNEL);

// 注意事项：
// 中断处理函数（ISR）中只能用 GFP_ATOMIC（不可睡眠）
// 其他地方尽量用 GFP_KERNEL（可以睡眠，成功率更高）
```

---

## 八、内存映射与 mmap 驱动实现

### mmap 基本原理

```
mmap（内存映射）：
  将文件或设备映射到进程的虚拟地址空间
  用户态程序直接通过指针访问设备内存（无需 read/write 系统调用）
  
应用场景：
  1. 内存共享（进程间共享内存：mmap + MAP_SHARED）
  2. 访问 GPU/FPGA/显卡 framebuffer（零拷贝）
  3. 大文件映射（比 read 快，OS 管理页换入换出）
  4. RK3588 NPU 用户态访问：通过 mmap 直接操作 NPU 寄存器

用户态 mmap：
  void *addr = mmap(NULL,                    // 内核选择地址
                     length,                  // 映射长度
                     PROT_READ | PROT_WRITE,  // 可读可写
                     MAP_SHARED,              // 共享映射（写入生效）
                     fd,                      // 设备文件描述符
                     0);                      // 偏移量
  if (addr == MAP_FAILED) { perror("mmap"); }
  
  // 直接通过指针访问
  uint32_t *regs = (uint32_t*)addr;
  regs[0] = 0x1234;  // 直接写寄存器！
  
  munmap(addr, length);  // 取消映射
```

### 驱动侧 mmap 实现

```c
/* 驱动实现 mmap（以 LED 控制器寄存器为例）*/

// file_operations 中注册 mmap
static const struct file_operations led_fops = {
    .owner  = THIS_MODULE,
    .open   = led_open,
    .mmap   = led_mmap,    // ← mmap 回调
    .release = led_release,
};

/* mmap 回调函数 */
static int led_mmap(struct file *filp, struct vm_area_struct *vma) {
    struct led_priv *priv = filp->private_data;
    unsigned long size = vma->vm_end - vma->vm_start;
    
    // 检查映射大小
    if (size > priv->reg_size) {
        return -EINVAL;
    }
    
    // 设置 VMA 标志（对于寄存器：禁止 Cache，禁止预取）
    vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot);
    // pgprot_noncached：写穿，无Cache，确保每次都读写真实寄存器
    
    // 建立物理页→虚拟地址的映射
    if (io_remap_pfn_range(vma,
                            vma->vm_start,                    // 用户态起始地址
                            priv->phys_addr >> PAGE_SHIFT,    // 物理页帧号
                            size,
                            vma->vm_page_prot)) {
        return -EAGAIN;
    }
    
    return 0;
}

/* 对于普通内存（dma_alloc_coherent 分配的）*/
static int dma_buf_mmap(struct file *filp, struct vm_area_struct *vma) {
    struct my_priv *priv = filp->private_data;
    
    // 建立 DMA 缓冲区的映射
    return remap_pfn_range(vma,
                            vma->vm_start,
                            virt_to_phys(priv->dma_buf) >> PAGE_SHIFT,
                            vma->vm_end - vma->vm_start,
                            vma->vm_page_prot);
}
```

---

## 九、中断处理与工作队列

### 顶半部与底半部

```
Linux 中断处理的黄金原则：
中断处理函数（ISR）必须快进快出！
- 关中断期间不能做耗时操作
- 不能睡眠
- 不能访问用户空间
- 不能做 I/O 阻塞操作

怎么做耗时处理？→ 上半部 / 下半部机制：
上半部（Top Half / 顶半部）：ISR 本身，立即执行，超快，只做紧急操作
下半部（Bottom Half / 底半部）：延后执行，做耗时处理

下半部三种实现：
1. tasklet：软中断上下文，原子，不可睡眠（适合短任务）
2. workqueue（工作队列）：进程上下文，可以睡眠（适合需要等待的任务）
3. threaded IRQ：把ISR整个放到内核线程（最现代，推荐）
```

```c
// 工作队列示例（你的驱动中用来处理 CAN 数据解析）
#include <linux/workqueue.h>

struct my_device {
    struct cdev cdev;
    struct work_struct can_rx_work;  // 工作项
    uint8_t rx_buf[64];
    int rx_len;
};

// 工作队列处理函数（在进程上下文执行，可以睡眠）
static void can_rx_work_handler(struct work_struct *work) {
    struct my_device *dev = container_of(work, struct my_device, can_rx_work);
    // 在这里处理 CAN 数据，可以申请内存、访问慢速外设等
    process_can_data(dev->rx_buf, dev->rx_len);
}

// ISR（顶半部）
static irqreturn_t my_can_isr(int irq, void *dev_id) {
    struct my_device *dev = dev_id;
    // 只做必要操作：读取中断状态和数据
    read_rx_data(dev->rx_buf, &dev->rx_len);
    clear_interrupt_flag();
    // 调度工作队列（不立即执行）
    schedule_work(&dev->can_rx_work);
    return IRQ_HANDLED;
}

// 初始化
static int __init mydev_init(void) {
    INIT_WORK(&mydev.can_rx_work, can_rx_work_handler);
    // 注册中断
    request_irq(MY_IRQ_NUM, my_can_isr, IRQF_SHARED, "my_can", &mydev);
    // ...
}

// 卸载时记得注销中断和取消工作
static void __exit mydev_exit(void) {
    cancel_work_sync(&mydev.can_rx_work);  // 等待工作完成
    free_irq(MY_IRQ_NUM, &mydev);
    // ...
}
```

---

## 十、内核同步机制深度

### 竞态条件与临界区

```
竞态条件（Race Condition）定义：
  多个执行路径并发访问共享数据，结果依赖执行顺序

Linux 内核中的并发来源：
  1. 多核（SMP）：真正同时运行，CPU之间竞争
  2. 中断：中断可以打断任何内核代码
  3. 内核抢占（Preemption）：高优先级任务抢占当前任务
  4. 软中断/Tasklet：下半部机制，并发执行

临界区（Critical Section）：
  访问共享数据的代码段
  必须用同步机制保护
```

### 自旋锁（Spinlock）

```c
/* 自旋锁：等待时忙等（spin），不睡眠
   适合：保护时间极短的临界区（中断上下文、多核）
   不适合：持锁时间长（浪费CPU），不能睡眠 */

#include <linux/spinlock.h>

// 静态初始化
DEFINE_SPINLOCK(my_lock);

// 或动态初始化
spinlock_t my_lock;
spin_lock_init(&my_lock);

/* 普通（非中断安全）*/
spin_lock(&my_lock);
// 临界区（不能睡眠，不能调用可能睡眠的函数）
critical_section();
spin_unlock(&my_lock);

/* 中断安全版本（驱动中常用！）*/
/* 如果中断和进程上下文都访问共享数据，必须用这个 */
unsigned long flags;
spin_lock_irqsave(&my_lock, flags);    // 关中断+加锁
critical_section();                     // 中断不会打断这里
spin_unlock_irqrestore(&my_lock, flags); // 开中断+解锁

/* spin_lock_irqsave vs spin_lock_irq：
   irqsave：保存中断状态后关中断（若中断本来已关，不会重新开）
   irq：直接关中断（若已关，会重开，有 BUG 风险）
   推荐：总是使用 irqsave 版本 */

/* 自旋锁在中断中使用 */
irqreturn_t my_irq_handler(int irq, void *dev_id) {
    spin_lock(&my_lock);  // 中断中用普通版本（中断已禁止重入）
    // 访问共享数据
    spin_unlock(&my_lock);
    return IRQ_HANDLED;
}
```

### 互斥量（Mutex）

```c
/* Mutex：可睡眠的互斥量
   适合：持锁时间长，允许睡眠（进程上下文）
   不适合：中断上下文（中断不能睡眠）

   Linux 内核 Mutex vs 用户态 Mutex：
   用户态（pthread_mutex）：可递归（同一线程可多次加锁）
   内核 Mutex：不可递归！同一进程重复加锁 → 死锁 */

#include <linux/mutex.h>

DEFINE_MUTEX(my_mutex);  // 静态初始化

// 或动态初始化
struct mutex my_mutex;
mutex_init(&my_mutex);

mutex_lock(&my_mutex);   // 加锁（若已锁则睡眠等待）
critical_section();
mutex_unlock(&my_mutex); // 解锁

/* 可中断加锁（推荐，允许被信号中断）*/
if (mutex_lock_interruptible(&my_mutex)) {
    return -ERESTARTSYS;  // 被信号打断，返回让VFS重试
}
// ...
mutex_unlock(&my_mutex);

/* 尝试加锁（非阻塞）*/
if (mutex_trylock(&my_mutex)) {
    // 成功获得锁
    mutex_unlock(&my_mutex);
} else {
    // 获取失败（已被其他人持有）
    pr_info("Lock busy\n");
}
```

### RCU（读-复制-更新，最高性能同步）

```c
/* RCU（Read-Copy-Update）：
   核心思想：读者不加锁，写者创建副本
   特性：
   - 读操作零开销（无锁）
   - 写操作相对复杂（创建副本，等旧读者退出，释放旧数据）
   - 适合：读多写少（10:1 以上）的数据结构
   
   典型应用：
   - Linux 路由表（routing table）
   - 进程列表（task_struct）
   - ROS 话题订阅列表 */

/* RCU 读侧：几乎零开销 */
rcu_read_lock();  // 标记读侧临界区开始（禁止抢占）
struct my_data *ptr = rcu_dereference(global_ptr);  // 安全读指针
if (ptr) {
    use_data(ptr->value);  // 读数据
}
rcu_read_unlock();  // 结束，允许抢占

/* RCU 写侧：复制-修改-替换 */
void update_data(int new_value) {
    struct my_data *old_ptr, *new_ptr;
    
    new_ptr = kmalloc(sizeof(*new_ptr), GFP_KERNEL);
    // 复制旧数据，修改新值
    old_ptr = rcu_dereference(global_ptr);
    *new_ptr = *old_ptr;
    new_ptr->value = new_value;
    
    // 原子替换指针（读者立刻能看到新值）
    rcu_assign_pointer(global_ptr, new_ptr);
    
    // 等待所有旧读者退出（宽限期）
    synchronize_rcu();
    
    // 现在没有人在读旧数据了，安全释放
    kfree(old_ptr);
}
```

### 同步机制对比与选择

```
同步机制汇总：

┌─────────────────┬──────────┬──────────┬──────────┬──────────┐
│     机制        │ 适合上下 │ 能否睡眠 │ 读写分离 │  性能    │
├─────────────────┼──────────┼──────────┼──────────┼──────────┤
│ spinlock        │ 中断/进程│    否    │    否    │  最高    │
│ spinlock_irqsave│ 中断+进程│    否    │    否    │  高      │
│ mutex           │ 进程上下文│   是    │    否    │  中      │
│ semaphore       │ 进程上下文│   是    │    否    │  中      │
│ rwlock（读写锁）│ 进程上下文│   否    │    是    │  高      │
│ rw_semaphore    │ 进程上下文│   是    │    是    │  中      │
│ RCU             │ 所有    │ 读不睡眠 │  是（高性能读）│ 极高│
│ atomic操作      │ 所有    │    否    │    否    │  最高    │
└─────────────────┴──────────┴──────────┴──────────┴──────────┘

选择指南：
  中断中：spinlock（spinlock_irqsave）
  进程上下文，短临界区：spinlock 或 mutex
  进程上下文，可能睡眠：mutex
  读远多于写：RCU 或 rw_semaphore
  单个变量计数：atomic_t
```

---

## 十一、DMA 驱动编程

### DMA Engine API（通用 DMA 接口）

```c
// Linux DMA Engine：统一的 DMA 操作接口（不依赖具体硬件）

struct dma_chan *chan;
struct dma_async_tx_descriptor *tx;
dma_addr_t src_dma, dst_dma;
dma_cookie_t cookie;
DECLARE_COMPLETION_ONSTACK(cmp);

// 获取 DMA 通道（从设备树）
chan = dma_request_chan(&pdev->dev, "rx");  // 设备树中 dmas = <...>

// 准备 DMA 描述符（内存到内存传输）
tx = dmaengine_prep_dma_memcpy(chan, dst_dma, src_dma, len,
                                DMA_PREP_INTERRUPT | DMA_CTRL_ACK);

// 设置完成回调
tx->callback = dma_completion_callback;
tx->callback_param = &cmp;

// 提交并启动
cookie = dmaengine_submit(tx);
dma_async_issue_pending(chan);

// 等待完成
wait_for_completion(&cmp);  // 阻塞等待
// 或非阻塞：dma_async_is_tx_complete(chan, cookie, ...)
```

### DMA 与 dmaengine 框架

#### DMA 基本概念回顾

```
DMA（Direct Memory Access）：
  硬件控制器直接在内存与外设之间传输数据
  CPU 不参与数据传输（只需配置启动，完成后收通知）
  大数据传输时CPU使用率 ≈ 0%（while轮询时CPU = 100%）

物理内存 vs 虚拟内存（DMA重要！）：
  DMA 控制器使用物理地址（总线地址）
  CPU 使用虚拟地址
  必须将虚拟地址转换为物理地址才能给 DMA 用

DMA 相关地址类型（Linux）：
  虚拟地址（void*）：CPU 看到的地址
  物理地址（phys_addr_t）：真实的 DRAM 地址
  总线地址（dma_addr_t）：DMA 控制器使用的地址
  
  在大多数嵌入式 SoC：物理地址 = 总线地址（无 IOMMU）
  在带 IOMMU 的系统：需要 IOMMU 转换
```

#### DMA 内存分配与映射

```c
/* 方法1：一致性 DMA 内存（CPU 和 DMA 都能看到最新数据）
   特点：CPU 端关了 Cache，直接读写物理内存
   适合：大块缓冲区，不频繁 CPU 访问 */

dma_addr_t dma_handle;
void *cpu_addr;

// 分配（缓存对齐，一致性内存）
cpu_addr = dma_alloc_coherent(dev, size, &dma_handle, GFP_KERNEL);
// cpu_addr：CPU 访问用的虚拟地址（不带 Cache）
// dma_handle：DMA 控制器用的物理地址

// 使用
memcpy(cpu_addr, src, size);  // CPU 写数据
dma_to_device();               // 启动 DMA 传输（dma_handle 已经是最新数据）

// 释放
dma_free_coherent(dev, size, cpu_addr, dma_handle);

/* 方法2：流式 DMA 映射（临时，性能更高）
   特点：CPU 先写缓冲区（带 Cache），映射时内核刷 Cache
   适合：一次性传输，CPU 频繁访问的缓冲区 */

// 映射（刷 Cache，让 DMA 能看到最新数据）
dma_addr_t dma_handle = dma_map_single(dev, buf, size, DMA_TO_DEVICE);
// DMA_TO_DEVICE：CPU 写→DMA 读（先刷 Cache 写入内存）
// DMA_FROM_DEVICE：DMA 写→CPU 读（先使 Cache 无效，读时去内存读）
// DMA_BIDIRECTIONAL：双向

if (dma_mapping_error(dev, dma_handle)) {
    // 映射失败处理
}

// 传输完成后，取消映射（恢复 Cache 使能）
dma_unmap_single(dev, dma_handle, size, DMA_TO_DEVICE);

// 现在可以 CPU 读取结果
process_result(buf);
```

#### dmaengine API（通用 DMA 引擎框架）

```c
/* dmaengine：Linux 通用 DMA 子系统
   硬件无关的 DMA 操作接口 */

#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>

/* 1. 获取 DMA 通道 */
struct dma_chan *chan;
dma_cap_mask_t mask;
dma_cap_zero(mask);
dma_cap_set(DMA_MEMCPY, mask);  // 内存拷贝能力
chan = dma_request_channel(mask, NULL, NULL);
if (!chan) {
    pr_err("No DMA channel available\n");
}

/* 2. 准备 DMA 事务 */
// 内存拷贝（src → dst）
struct dma_async_tx_descriptor *tx;
tx = dmaengine_prep_dma_memcpy(chan, 
                                dst_dma_addr,    // 目标物理地址
                                src_dma_addr,    // 源物理地址  
                                len,             // 长度
                                DMA_PREP_INTERRUPT | DMA_CTRL_ACK);

/* 3. 设置完成回调 */
tx->callback = dma_complete_callback;
tx->callback_param = my_data;

static void dma_complete_callback(void *param) {
    struct my_priv *priv = param;
    // DMA 传输完成
    complete(&priv->dma_done);  // 唤醒等待的进程
}

/* 4. 提交并启动 */
dma_cookie_t cookie = dmaengine_submit(tx);
dma_async_issue_pending(chan);  // 启动 DMA 传输

/* 5. 等待完成（两种方式）*/
// 方式A：等待 completion（进程睡眠，不占CPU）
wait_for_completion(&priv->dma_done);

// 方式B：轮询状态
enum dma_status status;
do {
    status = dma_async_is_tx_complete(chan, cookie, NULL, NULL);
} while (status != DMA_COMPLETE);

/* 6. 释放通道 */
dma_release_channel(chan);
```

---

## 十二、电源管理与 Runtime PM

### Linux 电源管理框架

```
Linux 电源管理层次：

系统级（System PM）：
  Suspend to RAM（S3）：关闭外设，CPU 低功耗
  Suspend to Disk（S4/Hibernate）：内存写到磁盘，完全关机
  
  触发：echo mem > /sys/power/state

设备级（Runtime PM）：
  设备空闲时自动关闭，有使用时自动开启
  驱动注册 pm_ops 回调
  框架自动调用（无需应用干预）

AIRS 项目 RK3588 电源管理：
  摄像头不使用时：pm_runtime_put_autosuspend（延迟关闭，避免频繁开关）
  NPU 空闲时：CPUFreq 降低频率，Runtime PM 关闭 NPU 电源域
```

### Runtime PM 驱动实现

```c
#include <linux/pm_runtime.h>
#include <linux/pm.h>

/* 驱动的电源管理操作 */
static int my_driver_suspend(struct device *dev) {
    struct my_priv *priv = dev_get_drvdata(dev);
    
    // 保存设备状态
    priv->saved_reg = readl(priv->base + REG_CTRL);
    
    // 关闭时钟（节省功耗）
    clk_disable_unprepare(priv->clk);
    
    pr_info("Device suspended\n");
    return 0;
}

static int my_driver_resume(struct device *dev) {
    struct my_priv *priv = dev_get_drvdata(dev);
    
    // 恢复时钟
    clk_prepare_enable(priv->clk);
    
    // 恢复设备状态
    writel(priv->saved_reg, priv->base + REG_CTRL);
    
    pr_info("Device resumed\n");
    return 0;
}

/* 注册电源管理操作（同时支持系统suspend和runtime PM）*/
static const struct dev_pm_ops my_pm_ops = {
    SET_SYSTEM_SLEEP_PM_OPS(my_driver_suspend, my_driver_resume)  // 系统级
    SET_RUNTIME_PM_OPS(my_driver_suspend, my_driver_resume, NULL)  // 设备级
};

static struct platform_driver my_driver = {
    .driver = {
        .name = "my_driver",
        .pm   = &my_pm_ops,  // ← 注册 PM 操作
    },
};

/* probe 中启用 Runtime PM */
static int my_driver_probe(struct platform_device *pdev) {
    // ...
    pm_runtime_enable(&pdev->dev);         // 启用 Runtime PM
    pm_runtime_set_autosuspend_delay(&pdev->dev, 5000);  // 5秒无操作后自动 suspend
    pm_runtime_use_autosuspend(&pdev->dev);
    
    return 0;
}

/* 使用设备时：*/
pm_runtime_get_sync(dev);   // 确保设备上电（会调用 resume）
do_work_with_device();
pm_runtime_put_autosuspend(dev);  // 标记使用结束（5秒后自动 suspend）
```

---

## 十三、设备树（Device Tree）

### 什么是设备树？

设备树（Device Tree，DT）是一种描述硬件配置的数据结构，让硬件描述与内核代码分离。

```
没有设备树的时代（ARM Linux 古早年代）：
每块板子的硬件配置（内存地址、中断号、外设信息）都硬编码在内核里
→ 10 块不同板子需要 10 份内核代码 → 维护噩梦

有设备树后：
硬件信息写在 .dts 文件里，编译成 .dtb 二进制，Bootloader 传给内核
内核读取 DTB，按其中描述初始化驱动
→ 同一份内核代码支持不同硬件，只换 DTB 就行
```

### 设备树语法

```dts
// 基本语法示例：描述一个 I2C 温度传感器
/dts-v1/;

/ {    // 根节点
    compatible = "my-board";
    
    cpus {
        cpu@0 {
            compatible = "arm,cortex-a55";
            reg = <0>;    // CPU编号
        };
    };
    
    memory@80000000 {
        device_type = "memory";
        reg = <0x80000000 0x80000000>;  // 起始地址 2GB大小
    };
    
    // I2C 控制器
    i2c1: i2c@fe5b0000 {
        compatible = "rockchip,rk3588-i2c";
        reg = <0x0 0xfe5b0000 0x0 0x1000>;  // 寄存器地址
        interrupts = <GIC_SPI 47 IRQ_TYPE_LEVEL_HIGH>;
        clock-frequency = <400000>;  // I2C 频率 400kHz
        status = "okay";
        
        // 挂在 I2C 总线上的传感器
        bmp280@76 {    // @76 是 I2C 地址（0x76）
            compatible = "bosch,bmp280";  // 驱动匹配字符串
            reg = <0x76>;
            status = "okay";
        };
    };
    
    // 你项目中的 CAN 总线设备树描述
    can0: can@fe570000 {
        compatible = "rockchip,rk3568-canfd";
        reg = <0x0 0xfe570000 0x0 0x1000>;
        interrupts = <GIC_SPI 1 IRQ_TYPE_LEVEL_HIGH>;
        clocks = <&cru CLK_CAN0>;
        clock-names = "baudclk";
        pinctrl-names = "default";
        pinctrl-0 = <&can0m0_pins>;  // 引脚复用
        status = "okay";
    };
};
```

### 驱动如何使用设备树

```c
// 驱动读取设备树节点信息
#include <linux/of.h>
#include <linux/of_device.h>

// compatible 字段表：内核用这个匹配驱动和设备
static const struct of_device_id my_sensor_of_match[] = {
    { .compatible = "mycompany,my-sensor" },
    { /* 空结尾 */ }
};
MODULE_DEVICE_TABLE(of, my_sensor_of_match);

static int my_sensor_probe(struct platform_device *pdev) {
    struct device_node *np = pdev->dev.of_node;
    
    // 从设备树读取属性
    u32 clk_freq;
    of_property_read_u32(np, "clock-frequency", &clk_freq);
    
    // 读取字符串属性
    const char *name;
    of_property_read_string(np, "sensor-name", &name);
    
    // 获取中断号（从设备树 interrupts 属性解析）
    int irq = platform_get_irq(pdev, 0);
    
    // 获取寄存器地址（从 reg 属性解析，并 ioremap）
    struct resource *res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    void __iomem *base = devm_ioremap_resource(&pdev->dev, res);
    
    pr_info("Sensor probed: clk=%u Hz, irq=%d\n", clk_freq, irq);
    return 0;
}
```

---

## 十四、udev 规则详解

### 什么是 udev？

udev 是 Linux 的设备管理守护进程，负责：
- 当设备插入时，在 `/dev` 下自动创建设备节点
- 可以根据设备属性（VID/PID/序列号）创建**固定名字**的节点
- 可以设置权限、运行脚本

### 你在 AIRS 项目中的 udev 应用

**问题**：3 个 CANable USB-CAN 适配器（Hand / Head / Led 各一个），插入后名字是 `can0` `can1` `can2`，但顺序不固定，换个 USB 口就乱了！

**解决方案**：用 udev 规则，根据 USB 序列号绑定固定名字。

```bash
# 第一步：查询 CANable 设备的序列号
udevadm info --attribute-walk --name=/dev/ttyACM0 | grep serial

# 输出示例：
# ATTRS{serial}=="CANABLE_HAND_001"
# ATTRS{idVendor}=="1d50"
# ATTRS{idProduct}=="606f"

# 第二步：编写 udev 规则文件
# 文件路径：/etc/udev/rules.d/99-airs-can.rules
# （序号越大，优先级越高，99 保证最后执行）
```

```udev
# /etc/udev/rules.d/99-airs-can.rules
# 根据 USB 序列号绑定 CAN 设备名

# 手部 CAN 适配器（灵巧手）
SUBSYSTEM=="net", ACTION=="add", \
    ATTRS{idVendor}=="1d50", ATTRS{idProduct}=="606f", \
    ATTRS{serial}=="CANABLE_HAND_001", \
    NAME="can_hand"

# 头部 CAN 适配器（头部舵机 + 触控）
SUBSYSTEM=="net", ACTION=="add", \
    ATTRS{idVendor}=="1d50", ATTRS{idProduct}=="606f", \
    ATTRS{serial}=="CANABLE_HEAD_001", \
    NAME="can_head"

# 灯光 CAN 适配器
SUBSYSTEM=="net", ACTION=="add", \
    ATTRS{idVendor}=="1d50", ATTRS{idProduct}=="606f", \
    ATTRS{serial}=="CANABLE_LED_001", \
    NAME="can_led"
```

```bash
# 第三步：重新加载 udev 规则并触发
sudo udevadm control --reload-rules
sudo udevadm trigger

# 验证
ip link show can_hand   # 应该能看到 can_hand 接口
ip link show can_head
ip link show can_led
```

```bash
# slcan systemd 服务（自动启动 CAN 接口）
# /etc/systemd/system/slcan-hand.service
[Unit]
Description=AIRS Hand CAN interface
After=network.target

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/bin/slcand -o -c -f -s8 /dev/ttyACM0 can_hand
ExecStart=/sbin/ip link set up can_hand
ExecStop=/sbin/ip link set down can_hand
ExecStop=/bin/killall slcand

[Install]
WantedBy=multi-user.target
```

### udev 规则语法说明

```
udev 规则由"匹配键"和"赋值键"组成，每行一条规则：

匹配键（==）：必须全部匹配才执行赋值
  SUBSYSTEM：设备子系统（net/block/usb/tty...）
  ACTION：事件类型（add/remove/change）
  ATTRS{xxx}：设备属性（serial/idVendor/idProduct）
  KERNEL：内核设备名（如 sd?/ttyACM*）
  DRIVER：驱动名

赋值键（=）：执行的操作
  NAME：重命名网络接口
  SYMLINK：创建符号链接（如 /dev/my_sensor -> /dev/ttyUSB0）
  OWNER/GROUP/MODE：设置权限
  RUN：执行脚本

常用的 SYMLINK 例子：
SUBSYSTEM=="tty", ATTRS{serial}=="MY_SERIAL_001", \
    SYMLINK+="my_sensor"
# 效果：/dev/my_sensor → /dev/ttyUSB0
# 这样代码里用 /dev/my_sensor 打开，不受插拔顺序影响
```

---

## 十五、SocketCAN——Linux CAN 子系统

### SocketCAN 架构

```
应用层                用户程序（ROS节点/Python脚本）
                         ↓  ↑
套接字接口          socket(AF_CAN, SOCK_RAW, CAN_RAW)
                         ↓  ↑
CAN 协议层            内核 CAN 协议栈
                         ↓  ↑
网络接口层            can0 / can_hand（网络设备）
                         ↓  ↑
驱动层            slcan（USB-CAN虚拟）/ 片上CAN驱动
                         ↓  ↑
硬件               CANable USB适配器 / 片上CAN控制器
```

### CAN 接口配置

```bash
# 方法1：使用 slcan（USB-CAN 适配器，你的项目用这个）
sudo modprobe slcan                            # 加载 slcan 内核模块
sudo slcand -o -c -f -s8 /dev/ttyACM0 slcan0  # 创建虚拟 CAN 接口
# -s8 = 波特率 1Mbps（s0=10k s4=125k s6=500k s8=1M）
sudo ip link set up slcan0                     # 启动接口

# 方法2：片上 CAN（RK3588 等）
sudo ip link set can0 type can bitrate 1000000   # 配置波特率
sudo ip link set can0 up

# 监控 CAN 总线
candump can0             # 打印所有帧（调试神器）
cansend can0 123#DEADBEEF  # 发送测试帧（ID=0x123，数据DEADBEEF）
```

### SocketCAN 编程（C API）

```c
// 用 SocketCAN 发送和接收 CAN 帧
#include <linux/can.h>
#include <linux/can/raw.h>
#include <sys/socket.h>
#include <net/if.h>
#include <sys/ioctl.h>

int can_socket_init(const char *ifname) {
    int sock_fd;
    struct sockaddr_can addr;
    struct ifreq ifr;
    
    // 1. 创建 CAN socket
    sock_fd = socket(AF_CAN, SOCK_RAW, CAN_RAW);
    if (sock_fd < 0) {
        perror("socket");
        return -1;
    }
    
    // 2. 获取接口索引（通过接口名，如 "can0"/"can_hand"）
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    ioctl(sock_fd, SIOCGIFINDEX, &ifr);
    
    // 3. 绑定到 CAN 接口
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;
    if (bind(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(sock_fd);
        return -1;
    }
    
    return sock_fd;
}

// 发送 CAN 帧
int can_send(int sock_fd, uint32_t can_id, uint8_t *data, uint8_t len) {
    struct can_frame frame;
    frame.can_id  = can_id;   // 11位标准帧 or 29位扩展帧（加 CAN_EFF_FLAG）
    frame.can_dlc = len;      // 数据长度（0-8）
    memcpy(frame.data, data, len);
    
    ssize_t nbytes = write(sock_fd, &frame, sizeof(frame));
    if (nbytes != sizeof(frame)) {
        perror("write");
        return -1;
    }
    return 0;
}

// 接收 CAN 帧
int can_recv(int sock_fd, struct can_frame *frame) {
    ssize_t nbytes = read(sock_fd, frame, sizeof(*frame));
    if (nbytes < 0) {
        perror("read");
        return -1;
    }
    if (nbytes < sizeof(*frame)) {
        fprintf(stderr, "Incomplete CAN frame\n");
        return -1;
    }
    return 0;
}

// 使用示例
int main(void) {
    int fd = can_socket_init("can_hand");
    
    // 发送控制帧（电机ID=1，目标位置）
    uint8_t data[8] = {0x01, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00};
    can_send(fd, 0x141, data, 8);  // 灵巧手电机1控制帧
    
    // 循环接收反馈
    struct can_frame frame;
    while (can_recv(fd, &frame) == 0) {
        printf("ID: 0x%03X DLC: %d Data:", frame.can_id, frame.can_dlc);
        for (int i = 0; i < frame.can_dlc; i++)
            printf(" %02X", frame.data[i]);
        printf("\n");
    }
    
    close(fd);
    return 0;
}
```

### CAN 过滤器

```c
// 不想接收所有 CAN 帧，只接收特定 ID？用过滤器！
struct can_filter filter[2];

// 只接收 ID 0x141 ~ 0x148（电机反馈帧）
filter[0].can_id   = 0x141;
filter[0].can_mask = 0x7F8;  // 掩码：最高位匹配，最低3位任意
// 判断逻辑：(received_id & mask) == (filter_id & mask)

// 只接收 ID 0x700（心跳帧）
filter[1].can_id   = 0x700;
filter[1].can_mask = 0x7FF;  // 精确匹配

setsockopt(sock_fd, SOL_CAN_RAW, CAN_RAW_FILTER, filter, sizeof(filter));
```

---

## 十六、V4L2 摄像头驱动

### V4L2 是什么？

V4L2（Video for Linux 2）是 Linux 摄像头和视频设备的标准驱动框架。在智能园艺项目中，你用它控制摄像头采集图像，然后送给 RKNN 推理。

```
应用层：OpenCV / GStreamer / 自定义程序
         ↓
V4L2 API：/dev/video0（标准接口）
         ↓
V4L2 驱动框架（内核）
         ↓
具体摄像头驱动（USB: UVC驱动 / MIPI: sensor驱动）
         ↓
硬件摄像头
```

### V4L2 采集流程（MMAP 零拷贝方案）

```c
// V4L2 完整采集流程（最高效的 MMAP 方式）
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>

#define VIDEO_DEV "/dev/video0"
#define BUF_COUNT 4  // 缓冲区数量（推荐 3-4 个，流水线不断帧）

struct buffer {
    void *start;  // mmap 映射地址
    size_t length;
};

// Step 1: 打开设备
int fd = open(VIDEO_DEV, O_RDWR);

// Step 2: 查询设备能力
struct v4l2_capability cap;
ioctl(fd, VIDIOC_QUERYCAP, &cap);
// 检查 cap.capabilities 是否有 V4L2_CAP_VIDEO_CAPTURE
// 和 V4L2_CAP_STREAMING（支持流式传输，即 MMAP 模式）

// Step 3: 设置图像格式
struct v4l2_format fmt = {0};
fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
fmt.fmt.pix.width  = 1920;
fmt.fmt.pix.height = 1080;
fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;  // 或 MJPEG / NV12
fmt.fmt.pix.field = V4L2_FIELD_INTERLACED;
ioctl(fd, VIDIOC_S_FMT, &fmt);
// 读回确认实际设置的格式（驱动可能调整）
ioctl(fd, VIDIOC_G_FMT, &fmt);

// Step 4: 申请内核缓冲区
struct v4l2_requestbuffers req = {0};
req.count  = BUF_COUNT;
req.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
req.memory = V4L2_MEMORY_MMAP;
ioctl(fd, VIDIOC_REQBUFS, &req);

// Step 5: mmap 映射缓冲区到用户空间
struct buffer buffers[BUF_COUNT];
for (int i = 0; i < BUF_COUNT; i++) {
    struct v4l2_buffer buf = {0};
    buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index  = i;
    ioctl(fd, VIDIOC_QUERYBUF, &buf);  // 查询缓冲区位置和大小
    
    // mmap：把内核缓冲区映射到用户空间地址（零拷贝！）
    buffers[i].length = buf.length;
    buffers[i].start  = mmap(NULL, buf.length, PROT_READ | PROT_WRITE,
                             MAP_SHARED, fd, buf.m.offset);
}

// Step 6: 将缓冲区入队（告诉驱动可以往里写）
for (int i = 0; i < BUF_COUNT; i++) {
    struct v4l2_buffer buf = {0};
    buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index  = i;
    ioctl(fd, VIDIOC_QBUF, &buf);  // 入队
}

// Step 7: 启动视频流
enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
ioctl(fd, VIDIOC_STREAMON, &type);

// Step 8: 循环采集
while (1) {
    struct v4l2_buffer buf = {0};
    buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    
    // 出队（等待一帧准备好）
    ioctl(fd, VIDIOC_DQBUF, &buf);
    
    // buffers[buf.index].start 就是图像数据，直接使用！
    // 这里调用 RKNN 推理
    rknn_inference(buffers[buf.index].start, buf.bytesused);
    
    // 重新入队（告诉驱动这个缓冲区可以再用了）
    ioctl(fd, VIDIOC_QBUF, &buf);
}

// Step 9: 停止并清理
ioctl(fd, VIDIOC_STREAMOFF, &type);
for (int i = 0; i < BUF_COUNT; i++)
    munmap(buffers[i].start, buffers[i].length);
close(fd);
```

**面试话术（MMAP 零拷贝优势）：**
> "V4L2 的 MMAP 模式是零拷贝的：内核缓冲区被直接映射到用户空间的虚拟地址，应用程序可以直接访问，不需要 read() 系统调用来拷贝数据。在 1080p 30fps 下，如果用 read() 模式，每帧要拷贝 6MB 数据，CPU 占用很高；用 MMAP 模式的话，只需要做 DQBUF/QBUF 的 ioctl 切换，CPU 占用大幅下降，也减少了内存带宽消耗。"

---

## 十七、OpenHarmony HDF 驱动框架

这是你智能园艺项目在 Hi3861 上用的框架，很多面试官没听说过，讲出来是亮点。

### HDF 基础

```
HDF（Hardware Driver Foundation）是 OpenHarmony 的驱动框架：

设计目标：
- 统一 API：同一套接口支持 LiteOS-M（MCU）和 Linux（A核）
- 插件化：驱动以模块形式加载，不影响系统其他部分
- 声明式配置：硬件配置写在 .hcs 文件里（类似设备树）

与 Linux 驱动的对比：
Linux 驱动：file_operations + /dev 节点
HDF 驱动：HdfDriverEntry + IoService（通过消息机制调用）

HDF 驱动三要素：
1. 驱动入口：struct HdfDriverEntry（Bind/Init/Release 三个回调）
2. 驱动配置：.hcs 文件（描述设备信息，类似设备树）
3. 服务接口：IoService，提供给上层应用调用的命令
```

```c
// HDF 驱动示例：Hi3861 上的土壤湿度传感器驱动
#include "hdf_device_desc.h"
#include "hdf_log.h"
#include "osal_mem.h"

// 驱动私有数据
struct SoilSensor {
    struct IDeviceIoService ioService;  // 必须是第一个成员！
    uint32_t gpio_pin;     // ADC/GPIO 引脚
    uint16_t threshold;    // 湿度报警阈值
};

// 处理来自应用层的命令（类比 ioctl）
static int32_t SoilSensorDispatch(struct HdfDeviceIoClient *client,
                                   int cmdId,
                                   struct HdfSBuf *data,   // 输入数据
                                   struct HdfSBuf *reply)  // 输出数据
{
    struct SoilSensor *sensor = (struct SoilSensor *)client->device->service;
    
    switch (cmdId) {
    case 0:  // CMD_GET_MOISTURE
        // 读取 ADC 值，转换为湿度百分比
        uint16_t moisture = read_adc(sensor->gpio_pin);
        uint16_t percent = (uint16_t)((4095 - moisture) * 100 / 4095);
        // 将结果写入 reply 缓冲区
        HdfSbufWriteUint16(reply, percent);
        HDF_LOGI("Soil moisture: %u%%", percent);
        return HDF_SUCCESS;
    
    case 1:  // CMD_SET_THRESHOLD
        HdfSbufReadUint16(data, &sensor->threshold);
        return HDF_SUCCESS;
    
    default:
        return HDF_ERR_INVALID_PARAM;
    }
}

// Bind：绑定 IoService（固定写法）
static int32_t SoilSensorBind(struct HdfDeviceObject *device) {
    struct SoilSensor *sensor = OsalMemCalloc(sizeof(*sensor));
    sensor->ioService.Dispatch = SoilSensorDispatch;
    device->service = &sensor->ioService;
    return HDF_SUCCESS;
}

// Init：硬件初始化
static int32_t SoilSensorInit(struct HdfDeviceObject *device) {
    struct SoilSensor *sensor = (struct SoilSensor *)device->service;
    // 从 .hcs 配置文件读取参数
    const struct DeviceResourceIface *res = DeviceResourceGetIfaceInstance(HDF_CONFIG_SOURCE);
    res->GetUint32(device->property, "gpio_pin", &sensor->gpio_pin, 0);
    res->GetUint16(device->property, "threshold", &sensor->threshold, 60);
    // 初始化 ADC 外设...
    HDF_LOGI("SoilSensor init OK, pin=%u", sensor->gpio_pin);
    return HDF_SUCCESS;
}

// Release：资源释放
static void SoilSensorRelease(struct HdfDeviceObject *device) {
    OsalMemFree(device->service);
}

// 驱动入口（HDF 加载驱动时调用这里）
struct HdfDriverEntry g_soilSensorEntry = {
    .moduleVersion = 1,
    .moduleName = "SOIL_SENSOR",
    .Bind = SoilSensorBind,
    .Init = SoilSensorInit,
    .Release = SoilSensorRelease,
};
// 注册驱动入口
HDF_INIT(g_soilSensorEntry);
```

---

## 十八、设备驱动高级专题

### 平台总线模型详解

```
Linux 设备驱动模型（总线-设备-驱动 三元组）：

/sys/bus/
├── platform/
│   ├── devices/          ← 已注册的 platform 设备
│   │   ├── fff80000.uart ← UART 设备（从设备树解析）
│   │   └── fe100000.spi  ← SPI 设备
│   └── drivers/          ← 已注册的 platform 驱动
│       ├── omap-uart     ← UART 驱动（compatible 匹配）
│       └── spi-rockchip  ← SPI 驱动
├── i2c/
├── spi/
└── ...

匹配过程（以 platform 总线为例）：
1. 内核启动，解析设备树
2. 为每个 DT 节点创建 platform_device（添加到设备列表）
3. 驱动加载时 platform_driver_register() 触发 bus->match()
4. match 成功 → bus->probe() → 调用驱动的 probe 函数
5. probe 中：申请资源、初始化硬件、注册字符设备
```

### 字符设备完整实现

```c
// 完整的字符设备驱动（以 GPIO 蜂鸣器为例）
#include <linux/module.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/gpio/consumer.h>

#define DEVICE_NAME "buzzer"

struct buzzer_dev {
    struct cdev cdev;
    struct gpio_desc *gpio;  // 蜂鸣器 GPIO
    dev_t devno;
};

static struct buzzer_dev buzzer;
static struct class *buzzer_class;

// ioctl 命令定义
#define BUZZER_MAGIC 'B'
#define BUZZER_ON  _IOW(BUZZER_MAGIC, 0, int)
#define BUZZER_OFF _IOW(BUZZER_MAGIC, 1, int)

// 文件操作实现
static long buzzer_ioctl(struct file *file, unsigned int cmd, unsigned long arg) {
    switch (cmd) {
    case BUZZER_ON:
        gpiod_set_value(buzzer.gpio, 1);
        return 0;
    case BUZZER_OFF:
        gpiod_set_value(buzzer.gpio, 0);
        return 0;
    default:
        return -ENOTTY;  // 不认识的命令
    }
}

static struct file_operations buzzer_fops = {
    .owner = THIS_MODULE,
    .unlocked_ioctl = buzzer_ioctl,
};

// 平台驱动 probe 函数
static int buzzer_probe(struct platform_device *pdev) {
    int ret;
    
    // 从设备树获取 GPIO
    buzzer.gpio = devm_gpiod_get(&pdev->dev, "buzzer", GPIOD_OUT_LOW);
    if (IS_ERR(buzzer.gpio)) return PTR_ERR(buzzer.gpio);
    
    // 动态分配设备号
    ret = alloc_chrdev_region(&buzzer.devno, 0, 1, DEVICE_NAME);
    if (ret) return ret;
    
    // 注册字符设备
    cdev_init(&buzzer.cdev, &buzzer_fops);
    cdev_add(&buzzer.cdev, buzzer.devno, 1);
    
    // 创建设备节点（/dev/buzzer）
    device_create(buzzer_class, NULL, buzzer.devno, NULL, DEVICE_NAME);
    
    dev_info(&pdev->dev, "buzzer driver probed\n");
    return 0;
}

static const struct of_device_id buzzer_dt_ids[] = {
    { .compatible = "myboard,buzzer-gpio" },  // 匹配设备树 compatible
    { /* sentinel */ }
};

static struct platform_driver buzzer_driver = {
    .probe  = buzzer_probe,
    .remove = buzzer_remove,
    .driver = {
        .name = DEVICE_NAME,
        .of_match_table = buzzer_dt_ids,
    },
};
module_platform_driver(buzzer_driver);  // 宏展开 module_init/exit
MODULE_LICENSE("GPL");
```

### 中断子系统深度

```c
// Linux 中断：硬件 IRQ → GIC → CPU → 软件 IRQ handler

// 申请中断（platform 驱动中）
int irq = platform_get_irq(pdev, 0);  // 从设备树获取 IRQ 号
ret = devm_request_irq(&pdev->dev, irq, imu_irq_handler,
                        IRQF_TRIGGER_RISING, "imu_irq", dev_data);

// 中断处理函数（上半部：快速，关中断执行）
irqreturn_t imu_irq_handler(int irq, void *dev_id) {
    struct imu_data *dev = dev_id;
    
    // 只做最少工作：标记数据就绪，唤醒等待者
    dev->data_ready = true;
    wake_up_interruptible(&dev->wait_queue);  // 唤醒阻塞的 read() 调用
    
    return IRQ_HANDLED;
}

// 或使用 tasklet（下半部，软中断上下文，不能睡眠）
struct tasklet_struct imu_tasklet;
void imu_tasklet_func(unsigned long data) {
    struct imu_data *dev = (struct imu_data*)data;
    // 读取 SPI 数据（比 ISR 慢但不影响中断响应时间）
    spi_read_imu_data(dev);
}

// 在 probe 中初始化 tasklet
tasklet_init(&imu_tasklet, imu_tasklet_func, (unsigned long)dev_data);

// 在 ISR 中调度 tasklet
irqreturn_t imu_irq_handler(int irq, void *dev_id) {
    tasklet_schedule(&imu_tasklet);  // 延迟执行
    return IRQ_HANDLED;
}
```

---

## 十九、U-Boot 与 Linux 内核移植

### 嵌入式 Linux 启动全流程

```
上电到 Shell 完整过程（以 RK3588 为例）：

阶段1：BootROM（固化在芯片内部，不可修改）
  地址：0xFFFF_0000（只读ROM）
  作用：初始化基本时钟，从 eMMC/SD/USB 等加载下一阶段
  加载：将 U-Boot SPL 加载到内部 SRAM（通常 64KB）

阶段2：U-Boot SPL（Secondary Program Loader）
  大小：<64KB（受 SRAM 大小限制）
  作用：初始化 DDR 内存控制器，加载完整 U-Boot 到 DDR
  
阶段3：U-Boot（完整）
  作用：
  - 初始化所有外设（以太网/USB/eMMC/HDMI）
  - 解析 uEnv.txt / boot.scr 脚本
  - 加载 Linux kernel（uImage/Image/zImage）到 DDR
  - 加载 DTB（设备树二进制）到 DDR
  - 启动内核（通过寄存器传递参数）

阶段4：Linux 内核启动
  arch/arm64/boot/head.S：
  - 建立早期页表（MMU 开启前）
  - 调用 start_kernel()

  start_kernel()（kernel/main.c）：
  - 调度器初始化（sched_init）
  - 内存管理初始化（mm_init）
  - 中断初始化（trap_init）
  - ...
  - 挂载根文件系统（mount_root）
  - 启动 /sbin/init（pid=1）

阶段5：Init 进程（pid=1）
  systemd（现代Linux）或 busybox init（嵌入式）
  解析 /etc/inittab 或 systemd unit 文件
  启动各服务（网络、SSH、ROS...）
  最终显示 Shell 或启动应用程序

关键文件位置（RK3588 Ubuntu/Buildroot）：
  /boot/Image           ← 内核镜像（解压版，无 uImage 头）
  /boot/rk3588.dtb      ← 设备树二进制
  /boot/boot.scr        ← U-Boot 启动脚本
  /etc/fstab            ← 文件系统挂载表
```

### Buildroot 构建系统

```
Buildroot：构建嵌入式 Linux 发行版的框架

Buildroot 生成的产物：
  output/images/
  ├── sdcard.img     ← 可直接烧录的SD卡镜像
  ├── zImage         ← 内核镜像（压缩）
  ├── rootfs.tar.gz  ← 根文件系统压缩包
  └── dtb/           ← 设备树文件

最小 Linux 系统裁剪（P4 智能园艺项目做过）：
  make raspberrypi4_defconfig     # 选择目标板配置
  make menuconfig                 # 交互式配置菜单
  
  关键裁剪选项：
  Target packages → 去掉 X11、GTK、Qt（桌面不需要）
  Kernel → 只选需要的驱动（去掉声卡/蓝牙/多余网卡）
  Filesystem → 只选 ext4（去掉 NTFS/NFS等）
  
  编译：make -j$(nproc)  # 用全部CPU核心并行编译
  
  编译输出：约 40-200MB 的最小系统（vs Ubuntu 2GB+）

设备树编译：
  dtc -I dts -O dtb -o output.dtb input.dts  # 编译
  dtc -I dtb -O dts -o output.dts input.dtb  # 反编译（调试用）
```

---

## 二十、内核调试工具实战

### printk 与动态调试

```c
/* printk 日志级别（0=最高，7=最低）*/
#define KERN_EMERG   "0"   /* 系统不可用 */
#define KERN_ALERT   "1"   /* 必须立即行动 */
#define KERN_CRIT    "2"   /* 严重错误 */
#define KERN_ERR     "3"   /* 错误 */
#define KERN_WARNING "4"   /* 警告（dmesg 默认显示到这里）*/
#define KERN_NOTICE  "5"   /* 正常但重要 */
#define KERN_INFO    "6"   /* 信息 */
#define KERN_DEBUG   "7"   /* 调试（默认不显示）*/

/* 推荐使用宏（自动带模块名前缀）*/
pr_err("Failed to init: %d\n", ret);
pr_info("Device probed: %s\n", pdev->name);
pr_debug("Register value: 0x%08x\n", val);

dev_err(&pdev->dev, "IRQ request failed\n");   // 带设备信息
dev_info(&pdev->dev, "Probe successful\n");

/* 动态调试（Dynamic Debug）：不重新编译就开关 pr_debug */
// 开启特定文件的调试输出：
// echo "file my_driver.c +p" > /sys/kernel/debug/dynamic_debug/control

/* 查看内核日志 */
// dmesg -w       ← 实时查看（-w 持续刷新）
// dmesg | tail -50  ← 最近50条
// journalctl -k  ← systemd 系统
// cat /proc/kmsg ← 直接读取

/* 关闭特定驱动的日志（减少噪音）*/
// dmesg -n 3      ← 只显示 KERN_ERR 及以上
```

### ftrace 函数追踪

```bash
# ftrace：内核内置的函数追踪器，零代码修改
# 调试目录：/sys/kernel/debug/tracing/

# 1. 查看可用的追踪器
cat /sys/kernel/debug/tracing/available_tracers
# nop function function_graph blk sched irqsoff...

# 2. 函数图追踪（直观显示函数调用关系）
echo function_graph > /sys/kernel/debug/tracing/current_tracer

# 3. 只追踪特定函数
echo my_driver_probe > /sys/kernel/debug/tracing/set_graph_function

# 4. 开始追踪
echo 1 > /sys/kernel/debug/tracing/tracing_on

# 触发要追踪的操作（如 insmod 加载驱动）
insmod my_driver.ko

# 5. 停止并查看结果
echo 0 > /sys/kernel/debug/tracing/tracing_on
cat /sys/kernel/debug/tracing/trace

# 输出示例（函数图模式）：
# | my_driver_probe() {
# |   platform_get_resource() {0.452 us}
# |   devm_ioremap_resource() {
# |     ioremap() {5.123 us}
# |   } 12.456 us
# | } 156.789 us

# 6. 追踪中断延迟（irqsoff tracer）
echo irqsoff > /sys/kernel/debug/tracing/current_tracer
# 自动记录最长关中断时间（超过阈值报告）
cat /sys/kernel/debug/tracing/trace
```

### /proc 与 /sys 驱动调试接口

```c
/* proc 文件系统：驱动暴露调试信息 */

#include <linux/proc_fs.h>
#include <linux/seq_file.h>

/* 创建 /proc/my_driver/status */
static int status_show(struct seq_file *m, void *v) {
    struct my_priv *priv = m->private;
    
    seq_printf(m, "Device: %s\n", priv->name);
    seq_printf(m, "TX packets: %llu\n", priv->tx_count);
    seq_printf(m, "RX packets: %llu\n", priv->rx_count);
    seq_printf(m, "Errors: %u\n", priv->error_count);
    return 0;
}
DEFINE_SHOW_ATTRIBUTE(status);  // 自动实现 open/read/llseek

static int my_driver_probe(struct platform_device *pdev) {
    struct proc_dir_entry *proc_dir, *proc_entry;
    
    proc_dir = proc_mkdir("my_driver", NULL);  // 创建目录
    proc_entry = proc_create_data("status", 0444, proc_dir,
                                   &status_fops, priv);  // 创建文件
    // 权限 0444：所有用户只读
    return 0;
}

/* sysfs 接口（struct device 的标准接口）*/
// /sys/bus/platform/devices/my_device/my_attr

static ssize_t my_attr_show(struct device *dev,
                              struct device_attribute *attr, char *buf) {
    struct my_priv *priv = dev_get_drvdata(dev);
    return sprintf(buf, "%d\n", priv->value);
}

static ssize_t my_attr_store(struct device *dev,
                               struct device_attribute *attr,
                               const char *buf, size_t count) {
    struct my_priv *priv = dev_get_drvdata(dev);
    int val;
    sscanf(buf, "%d", &val);
    priv->value = val;
    return count;
}

static DEVICE_ATTR(my_attr, 0644, my_attr_show, my_attr_store);
// 注册：device_create_file(&pdev->dev, &dev_attr_my_attr);
// 使用：echo "42" > /sys/bus/platform/devices/my_device/my_attr
//       cat /sys/bus/platform/devices/my_device/my_attr
```

---

## 二十一、面试高频问答（综合）

---

**Q1：字符设备驱动和块设备驱动有什么区别？**

A：字符设备按字节流顺序访问，例如串口、GPIO 这类设备，通过 `file_operations` 结构体的 read/write/ioctl 接口操作。块设备以固定大小的"块"（通常512字节或4KB）为单位，支持随机访问，例如硬盘、eMMC，通过 `block_device_operations` 接口操作。网络设备则是第三类，不通过 `/dev` 文件节点，而是通过 Socket 接口访问，CAN 就是用 SocketCAN 这个网络设备驱动框架。

---

**Q2：copy_to_user 和直接 memcpy 有什么区别？**

A：不能直接 memcpy 原因有三：1. 内核空间和用户空间的地址映射不同，用户传来的指针在内核中不能直接解引用；2. 用户传来的地址可能是非法地址（如 NULL 或超出范围），直接访问会导致内核崩溃；3. 用户空间内存可能没有映射，需要触发缺页中断。`copy_to_user/copy_from_user` 会先用 `access_ok()` 检查地址合法性，然后用安全的内存访问方式进行复制，处理跨页情况。

---

**Q3：ioctl 的命令码为什么要用宏来定义，不能直接用数字？**

A：`_IO/_IOR/_IOW/_IOWR` 宏按照标准格式编码，把方向（读/写）、魔数（设备类型）、命令序号、数据大小编码进一个 32 位整数。这样不同驱动的命令码就不会冲突，即便一个进程误用了另一个设备的命令码，内核也能检测出来（魔数不匹配返回 ENOTTY）。直接用 0/1/2 这种数字，不同驱动很容易重复，调用错了驱动还以为成功了，排查非常困难。

---

**Q4：udev 规则中怎么让设备不管插哪个 USB 口都是同一个名字？**

A：关键是匹配设备的内在属性，而不是它插在哪里。USB 设备通常有唯一的序列号（`ATTRS{serial}`），这不会因为换 USB 口而改变。通过在 udev 规则里同时匹配 VID、PID 和 serial，就能精确绑定特定物理设备到固定名字。在我的 AIRS 项目里，三个 CANable 适配器的序列号不同，我给它们贴上了标签，用 udev 规则把它们分别命名为 `can_hand`、`can_head`、`can_led`，这样 ROS 启动脚本里用固定名字，不受插拔顺序影响。

---

**Q5：SocketCAN 是字符设备驱动吗？**

A：不是，SocketCAN 是网络设备驱动。它遵循 Linux 的网络驱动接口（`net_device` 结构体，`net_device_ops` 操作集），CAN 总线被抽象成一个网络接口（如 can0、can_hand）。用户空间通过标准 Socket API 访问：`socket(AF_CAN, SOCK_RAW, CAN_RAW)` 创建 CAN socket，`bind()` 绑定到特定接口，`read()/write()` 收发 CAN 帧。这样的好处是可以用标准网络工具（如 ip、tcpdump 类的 candump）操作，也便于多进程共享同一 CAN 接口。

---

**Q6：V4L2 的 MMAP 模式相比 read 模式有什么优势？**

A：read 模式每次需要把数据从内核缓冲区复制到用户空间，对于 1080p 帧（约 6MB YUYV 格式），每次 read 都有 6MB 的内存拷贝，CPU 和内存带宽压力很大，30fps 下就是 180MB/s 拷贝量。MMAP 模式通过 mmap 把内核缓冲区直接映射到用户地址空间，用户程序拿到指针就能直接读取，完全不需要拷贝。在智能园艺项目里，我用 MMAP 模式采集帧后直接把 `buffers[i].start` 指针传给 RKNN 的推理 API，整个数据路径是真正的零拷贝。

---

**Q7：设备树和传统板级支持包（BSP）相比有什么优势？**

A：传统 BSP 把每块板子的硬件信息（内存布局、外设基地址、中断号等）硬编码在 C 代码里，不同板子就是不同的内核配置，维护成本极高。设备树把硬件描述从内核代码中剥离出来，写成 `.dts` 文本文件，编译成 `.dtb` 二进制由 Bootloader 传给内核。这样同一份内核支持不同硬件变体，新增硬件只需写一个 dts 文件，不需要改内核代码。对于机器人这类多硬件版本迭代的产品来说，维护成本大大降低。

### 面试高频追问

---

**Q：devm_ 系列函数和普通申请函数的区别？**

A：
`devm_` 前缀函数（Device Managed）：
- 资源与设备绑定，设备注销时自动释放（不需要在 remove() 里手动释放）
- 实现原理：维护一个 devres 链表，注销时按序释放
- 优点：防止资源泄漏（特别是错误路径上的泄漏）

对比：
```c
// 普通方式（需要在 remove 中手动释放）
irq_data = kmalloc(sizeof(*irq_data), GFP_KERNEL);
request_irq(irq, handler, 0, "name", irq_data);

// remove():
kfree(irq_data);
free_irq(irq, irq_data);

// devm 方式（probe 失败或 remove 时自动释放）
irq_data = devm_kmalloc(&pdev->dev, sizeof(*irq_data), GFP_KERNEL);
devm_request_irq(&pdev->dev, irq, handler, 0, "name", irq_data);
// remove() 里不需要任何释放代码！
```

---

**Q：为什么驱动里不能用浮点运算？**

A：
内核不保存/恢复浮点寄存器（FPU 状态）：
- 中断上下文保存的是通用寄存器（r0-r12 等），不保存 FPU 寄存器（s0-s31）
- 如果驱动用了浮点指令，中断前后 FPU 状态不一致，导致用户程序浮点计算错误

解决方案：
1. 驱动里用整数定点运算（× 1000 模拟小数）
2. 如果必须用，`kernel_fpu_begin() / kernel_fpu_end()` 手动保存/恢复（x86 特有，ARM 另有机制）
3. 更好：把浮点计算移到用户态

### 补充问答

**Q：字符设备驱动 open 时，内核如何找到对应的 file_operations？**

```
内核查找 file_operations 的过程：

1. 用户调用 open("/dev/mydev", ...)
2. VFS 根据路径找到 inode（/dev/mydev 的 inode）
3. inode 中有 i_rdev（主设备号 + 次设备号）
4. 内核在 chrdevs 数组中查找主设备号对应的 file_operations
   （这个数组在 register_chrdev 或 cdev_add 时注册）
5. 将 file_operations 赋给 file->f_op
6. 调用 file->f_op->open（即驱动的 open 函数）

关键数据结构关系：
  应用打开  →  file（每次open一个）→  f_op（指向驱动操作表）
              file  →  inode（文件本身，唯一）→  i_cdev（指向cdev）
              cdev  →  ops（file_operations）
```

**Q：devm_xxx 函数（devm_ioremap, devm_request_irq 等）和普通函数有什么区别？**

```
devm_xxx（Device Resource Managed）：
  通过 devres（device resource）框架管理资源生命周期
  当 struct device 的 probe 失败或 remove 被调用时，自动释放所有通过 devm_xxx 分配的资源

优势：
  1. 避免资源泄漏（忘记在 remove 或 probe 失败时释放）
  2. 代码更简洁（不需要配对的释放代码）
  3. 出错处理更简单（goto error_label + 一堆手动释放 → 直接 return ret）

示例对比：

/* 传统方式（容易忘记释放）*/
static int my_probe(struct platform_device *pdev) {
    res  = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    base = ioremap(res->start, resource_size(res));  // 手动映射
    irq  = platform_get_irq(pdev, 0);
    request_irq(irq, handler, 0, "dev", priv);      // 手动注册
    // ...
}
static int my_remove(struct platform_device *pdev) {
    iounmap(base);       // ← 容易忘记
    free_irq(irq, priv); // ← 容易忘记
}

/* devm 方式（自动管理）*/
static int my_probe(struct platform_device *pdev) {
    base = devm_ioremap_resource(&pdev->dev, res);   // 自动释放
    devm_request_irq(&pdev->dev, irq, handler, ...); // 自动释放
    // probe 返回错误时，以上自动释放，不会泄漏
}
static int my_remove(struct platform_device *pdev) {
    // 什么都不用写，devm 自动处理
}
```

**Q：中断上半部和下半部是什么？为什么需要区分？**

```
中断上半部（Top Half）：
  ISR（中断服务程序）本身
  特点：必须快速完成（几十微秒内）
  禁止：不能睡眠，不能调用可能睡眠的函数
  只做：清除中断标志、读取关键状态、唤醒下半部

中断下半部（Bottom Half）：
  延迟执行的中断处理工作
  可以睡眠（取决于机制）

为什么需要区分：
  如果 ISR 时间太长（如执行耗时的数据处理）：
  - 中断被禁止时间长，其他中断被延迟 → 影响实时性
  - 不能执行需要睡眠的操作（如分配内存、等待IO）
  
  方案：ISR 只做必要操作，把耗时工作移到下半部

三种下半部机制：
  1. 软中断（SoftIRQ）：最快，但不能动态添加，只有固定几种（如 NET_RX）
  
  2. Tasklet（基于软中断）：
     DECLARE_TASKLET(my_tasklet, tasklet_func, data);
     // 在 ISR 中：
     tasklet_schedule(&my_tasklet);  // 调度执行
     // tasklet_func 在软中断上下文执行（不能睡眠）
  
  3. 工作队列（Workqueue）：★最灵活，可以睡眠★
     DECLARE_WORK(my_work, work_func);
     // 在 ISR 中：
     schedule_work(&my_work);  // 调度到内核线程执行
     // work_func 在内核线程中执行（可以睡眠，可以用mutex）
```

---

> 文档版本：v3.0 | 更新日期：2026-06-01  
> 新增：§15 内核同步机制（spinlock/mutex/RCU对比） | §16 DMA驱动与dmaengine框架 | §17 mmap驱动实现 | §18 调试工具（ftrace/proc/sysfs） | §19 Runtime PM电源管理 | §20 高频面试Q&A补充

---

## 附录、推荐学习资源

| 资料 | 类型 | 说明 |
|---|---|---|
| 宋宝华《Linux设备驱动开发详解》第3版 | 书籍 | 国内最权威，强烈推荐 |
| 《Linux设备驱动程序》（LDD3）| 英文书籍 | 经典，可配合宋宝华的看 |
| B站"韦东山嵌入式Linux驱动" | 视频 | 系统完整，手把手 |
| kernel.org Documentation/driver-api | 官方文档 | 权威，英文 |
| elixir.bootlin.com | 网站 | 在线搜索内核源码 |
| GitHub: torvalds/linux | 源码 | 看内核驱动实现 |

---

## mmap 零拷贝字符设备驱动（新版简历新增）

> 📌 **新版简历**：AIRS 项目在 RK3588 平台开发机器人状态字符设备驱动，通过 mmap 将关节角度、IMU 姿态等数据以共享内存暴露到用户空间，支持多进程零拷贝并发读取。结合 udev 与 systemd 实现设备节点自动创建与开机初始化。

### read/write vs mmap 数据路径对比

```
read() 路径（有拷贝）：
  内核缓冲区 ──copy_to_user()──→ 用户缓冲区
  每次 read 都要拷贝一次，10 个进程 × 100Hz × 200 bytes = 200KB/s 拷贝开销

mmap() 路径（零拷贝）：
  内核物理页 ──页表映射──→ 用户虚拟地址
  用户直接通过指针访问，无系统调用、无拷贝
  初始化时 mmap 一次，后续读操作 = 普通内存访问
```

### 为什么用 mmap 而不是 read

本项目的数据是**高频持续写入、多进程只读**的场景——实时控制线程每毫秒更新一次关节角度和 IMU 数据，多个监控/可视化进程需要同时读取。read() 的问题不是速度慢，而是**每进程每次读都要拷贝一遍**。mmap 让所有进程共享同一块物理内存页，读取零开销。

### 驱动侧 mmap 实现

```c
static int robot_state_mmap(struct file *filp, struct vm_area_struct *vma) {
    struct robot_state_dev *dev = filp->private_data;
    unsigned long pfn = virt_to_phys(dev->shared_buf) >> PAGE_SHIFT;
    unsigned long size = vma->vm_end - vma->vm_start;
    
    // 将内核物理内存映射到用户虚拟地址空间
    if (remap_pfn_range(vma, vma->vm_start, pfn, size, vma->vm_page_prot))
        return -EAGAIN;
    
    return 0;
}

static const struct file_operations robot_state_fops = {
    .owner = THIS_MODULE,
    .open  = robot_state_open,
    .mmap  = robot_state_mmap,  // 核心：提供 mmap 能力
};
```

### 用户侧使用

```c
int fd = open("/dev/robot_state", O_RDONLY);
// 映射内核共享内存（只读），大小 = 一页 4096 bytes
RobotState* state = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
// 此后直接读，零拷贝
printf("Pitch: %.2f, Roll: %.2f\n", state->pitch, state->roll);
```

### 多进程并发读的安全性

每个进程独立 mmap → 各自独立的虚拟地址 → 指向同一块物理页。进程 A 读不影响进程 B，因为所有进程都是只读。数据一致性由控制线程的写入保证——写入是原子的（单次 `memcpy` 或结构体赋值），读者要么读到完整旧数据，要么读到完整新数据，不会读到"半新旧"的撕裂值。

---

## udev + systemd 设备节点自动创建与开机初始化（新版简历新增）

> 📌 **新版简历 AIRS 使用 udev + systemd 实现驱动加载后自动创建设备节点并开机启动**。

### 完整自动初始化流程

```
开机上电
  → udev 检测到 CAN 控制器硬件（platform device）
  → udev 自动加载 can_ctrl_driver.ko（匹配 MODALIAS）
  → 驱动加载 → class_create + device_create → 自动创建 /dev/robot_state
  → udev 触发规则 → 设置设备权限 0666
  → systemd 启动 can-ctrl.service → 启动控制线程 + 开始 mmap
```

### udev 规则

```bash
# /etc/udev/rules.d/99-robot-state.rules
SUBSYSTEM=="robot", KERNEL=="robot_state", MODE="0666"
```

### systemd 服务

```ini
# /etc/systemd/system/can-ctrl.service
[Unit]
Description=Robot State CAN Controller
After=multi-user.target

[Service]
Type=simple
ExecStart=/usr/local/bin/can_ctrl_daemon
Restart=on-failure

[Install]
WantedBy=multi-user.target
```

### 为什么用 udev+systemd 而不是启动脚本

启动脚本需要在 `/etc/rc.local` 里写死设备路径，设备插拔后路径可能变化。udev 按设备属性匹配（不依赖路径），设备热插拔时自动重加载。systemd 提供依赖管理（等 udev 创建完节点再启动服务）和自动重启（进程崩溃自动拉起）。
