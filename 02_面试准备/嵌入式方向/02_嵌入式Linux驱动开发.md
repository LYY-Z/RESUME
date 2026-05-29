# 嵌入式方向 · 02 · 嵌入式 Linux 驱动开发

> **覆盖简历条目**：AIRS Linux 字符设备驱动、SocketCAN 驱动、udev 规则、智能园艺 V4L2 摄像头 + HDF 驱动
> **难度**：⭐⭐⭐ 区分度最高的考点，掌握后与其他候选人拉开差距

---

## 目录

- [一、Linux 驱动开发基础概念](#一linux-驱动开发基础概念)
- [二、字符设备驱动——从零写一个](#二字符设备驱动从零写一个)
- [三、file_operations 与 ioctl](#三file_operations-与-ioctl)
- [四、内核与用户空间数据交换](#四内核与用户空间数据交换)
- [五、中断处理与工作队列](#五中断处理与工作队列)
- [六、udev 规则详解](#六udev-规则详解)
- [七、SocketCAN——Linux CAN 子系统](#七socketcanlinux-can-子系统)
- [八、V4L2 摄像头驱动](#八v4l2-摄像头驱动)
- [九、设备树（Device Tree）](#九设备树device-tree)
- [十、OpenHarmony HDF 驱动框架](#十openharmony-hdf-驱动框架)
- [十一、内核模块编写完整流程](#十一内核模块编写完整流程)
- [十二、面试高频问答](#十二面试高频问答)

---

## 一、Linux 驱动开发基础概念

### 1.1 用户空间与内核空间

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

### 1.2 Linux 驱动的三种类型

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

### 1.3 驱动开发的基本流程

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

## 二、字符设备驱动——从零写一个

### 2.1 驱动框架（必须背）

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

### 2.2 Makefile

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

## 三、file_operations 与 ioctl

### 3.1 ioctl——设备特定控制接口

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

### 3.2 用户空间调用 ioctl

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

## 四、内核与用户空间数据交换

### 4.1 copy_to_user / copy_from_user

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

### 4.2 内核内存分配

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

## 五、中断处理与工作队列

### 5.1 顶半部与底半部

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

## 六、udev 规则详解

### 6.1 什么是 udev？

udev 是 Linux 的设备管理守护进程，负责：
- 当设备插入时，在 `/dev` 下自动创建设备节点
- 可以根据设备属性（VID/PID/序列号）创建**固定名字**的节点
- 可以设置权限、运行脚本

### 6.2 你在 AIRS 项目中的 udev 应用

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

### 6.3 udev 规则语法说明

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

## 七、SocketCAN——Linux CAN 子系统

### 7.1 SocketCAN 架构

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

### 7.2 CAN 接口配置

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

### 7.3 SocketCAN 编程（C API）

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

### 7.4 CAN 过滤器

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

## 八、V4L2 摄像头驱动

### 8.1 V4L2 是什么？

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

### 8.2 V4L2 采集流程（MMAP 零拷贝方案）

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

## 九、设备树（Device Tree）

### 9.1 什么是设备树？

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

### 9.2 设备树语法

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

### 9.3 驱动如何使用设备树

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

## 十、OpenHarmony HDF 驱动框架

这是你智能园艺项目在 Hi3861 上用的框架，很多面试官没听说过，讲出来是亮点。

### 10.1 HDF 基础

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

## 十一、内核模块编写完整流程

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

## 十二、面试高频问答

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

---

## 推荐学习资源

| 资料 | 类型 | 说明 |
|---|---|---|
| 宋宝华《Linux设备驱动开发详解》第3版 | 书籍 | 国内最权威，强烈推荐 |
| 《Linux设备驱动程序》（LDD3）| 英文书籍 | 经典，可配合宋宝华的看 |
| B站"韦东山嵌入式Linux驱动" | 视频 | 系统完整，手把手 |
| kernel.org Documentation/driver-api | 官方文档 | 权威，英文 |
| elixir.bootlin.com | 网站 | 在线搜索内核源码 |
| GitHub: torvalds/linux | 源码 | 看内核驱动实现 |
