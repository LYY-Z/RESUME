# B2 通信协议、Linux 驱动与系统构建
# 一、通信协议
本组覆盖：UART/RS485、I2C、SPI、CAN/CAN FD、Modbus、MQTT、TCP/UDP、协议设计。
## UART 与 RS485（出处：04_通信协议.md "UART与RS485"）
### ★ Q：UART 波特率允许差多少
答：合计约 4%、单边 2%。接收方只在起始位对齐一次，到停止位中点过了 9.5 位，漂移不能超过半位。
- 理论 5.3%，扣过采样对齐误差和余量约 4%；内部 RC 温漂大，串口要用晶振
### Q：TTL、RS232、RS485 区别｜差分为什么抗干扰
答：帧格式相同、电平不同。RS485 差分、半双工、多点、约 1200m，干扰同时耦合两线相减抵消。
- RS232 单端负逻辑约 15m；485 两端各 120Ω 终端，空闲加偏置电阻
### Q：RS485 什么时候切回接收
答：等 TC 置位再拉低 DE。TXE 只表示数据寄存器空，最后一个字节还在移位；太晚又会丢应答首字节。
- DE 和 /RE 并接一个 GPIO
### Q：串口收不定长帧｜空闲中断和帧边界
答：DMA 收数据、IDLE 中断切段，长度=缓冲区大小−DMA 剩余计数。
- 空闲不等于帧边界，仍由帧头、长度、校验确认
### Q：单线半双工总线舵机怎么通信
答：TX、RX 合一根 TTL 信号线，靠 ID 寻址一问一答；发完等 TC 再切接收，回显要关接收或丢弃。
- 帧 FF FF｜ID｜长度｜指令｜参数｜校验（ID 到参数和取反）
- 落点：AIRS 头部半双工串行总线驱动 SC09 舵机；USART 单线模式要开漏加上拉
### Q：DBUS 协议｜遥控器帧
答：100kbps、8 位偶校验、电平反相，18 字节、14ms 一帧，无帧头无校验。
- 4 个 11 位摇杆通道（364–1684，中位 1024）；靠帧间空闲同步，长度和范围校验，持续无合法帧判掉线
- 落点：底盘 DMA 加空闲中断解析；H7 可配 RX 反相，F1/F4 要外接反相器
## I2C 与 SPI（出处：04_通信协议.md "I2C""SPI"）
### ★ Q：I2C 读寄存器完整时序
答：起始、地址+写、应答、寄存器号、应答；重复起始、地址+读、应答、读数据，末字节主机回 NACK，停止。
- SCL 高时 SDA 跳变是起止信号；重复起始不释放总线；7 位地址左移一位加读写位；园艺 AHT20、BH1750 是命令型：发测量命令、等转换、直接读
### Q：I2C 为什么开漏｜上拉电阻怎么选
答：开漏线与，多器件不短路，仲裁、时钟拉伸、应答才可能。下限约 1kΩ，上限 tr/(0.8473×Cb)。
- 常用 100kHz 配 4.7kΩ、400kHz 配 2.2kΩ，总线电容上限 400pF
### Q：I2C 器件不应答｜7 位地址和 8 位地址
答：最常见是地址格式弄错：地址字节是 7 位地址左移一位加读写位。
- 0x38 的写地址 0x70、读地址 0x71；要分清手册和库函数用哪种
### ★ Q：I2C 总线挂死怎么恢复
答：从机输出 0 时被打断一直拉住 SDA。SCL 切 GPIO 打最多 9 个脉冲至 SDA 变高，补停止条件，重新初始化外设。
- 9 个 = 8 位数据加 1 位应答；所有等待带超时
### Q：时钟拉伸和仲裁
答：从机忙时拉低 SCL，主机回读等待；多主机边发边回读，发 1 读到 0 的退出。
- 软件模拟不回读会与拉伸从机错位
### Q：I2C 重复起始｜为什么不用停止再起始
答：重复起始不释放总线，多主机时别人插不进来。
- 有些器件收到停止会复位寄存器指针
### Q：软件模拟还是硬件 I2C
答：低速少量传感器用软件模拟；400kHz、高频读取、不想占 CPU 用硬件配中断或 DMA。
- 软件易出延时不准、被中断打断
### ★ Q：SPI 四种模式｜配错会怎样
答：CPOL 定空闲电平，CPHA 定第几个沿采样；模式 0 空闲低上升沿采样，模式 3 空闲高上升沿采样。
- 配错数据错一位或 ID 读成 0x00/0xFF
### ★ Q：SPI、I2C、UART 怎么选｜IMU 为什么不用 I2C
答：SPI 快、全双工、每从机一片选；I2C 两线多从、低速；UART 异步点对点。IMU 高频采样，I2C 读 6 字节要两百多微秒，SPI 10MHz 几微秒。
- I2C 还有总线挂死风险
### Q：SPI 突发读和片选｜BMI088
答：片选保持低连续给时钟地址自增，一次读完六字节三轴才来自同一次采样；读也要发填充字节。
- BMI088 加速度计、陀螺仪各一片选，加速度计地址后先回一个无效字节；SPI 无应答无校验，靠读芯片 ID 和写后回读确认；底盘用 SPI DMA
## CAN 与 CAN FD（出处：04_通信协议.md "CAN与CAN FD"）
### ★ Q：CAN 仲裁怎么实现｜为什么非破坏性
答：显性 0 覆盖隐性 1，节点边发边回读，发隐性读到显性就退出、空闲后重发；ID 越小优先级越高，赢的帧没损坏。
- 落点：AIRS 三模块统一 CAN 协议；RoboMaster 双路 CAN 板间与电机分开；底盘双路 FDCAN
### Q：CAN ID 相同会怎样｜同 ID 两个节点
答：仲裁段分不出胜负，数据段只要一位不同就触发位错误，双方反复重发。
- 所以一个 ID 只能有一个发送者
### Q：物理层和帧结构｜显性隐性
答：显性 CAN_H 约 3.5V、L 约 1.5V；隐性两线约 2.5V。帧含 SOF、ID、控制、数据 0–8、CRC15、ACK、EOF。
- 任一正确接收节点在 ACK 槽回显性；8 字节标准帧不填充 108 位，最坏加帧间隔 135 位
### Q：位填充是什么｜为什么
答：连续 5 个相同位插一个反相位，保证有跳变沿供再同步；连续 6 个相同位作错误标志。
- CAN 是不归零编码，填充保证最多 5 位就有一次跳变
### ★ Q：CAN 错误检测｜节点一直出错会怎样
答：位、填充、CRC、格式、应答五种。发错误帧丢弃该帧自动重发；TEC/REC 超 127 被动错误，TEC 超 255 Bus-Off。
- 发送错加 8、接收错加 1、成功减 1；单节点总线无应答进被动错误但不会 Bus-Off
追问：Bus-Off 恢复 → 128 次连续 11 个隐性位；我倾向延时恢复、多次失败停发上报
### ★ Q：位时序怎么配｜采样点
答：波特率=时钟/(分频×(1+BS1+BS2))，采样点=(1+BS1)/总 tq，取 75%–87.5%。
- 36MHz 分频 4，1+6+2 得 1Mbps、77.8%；SJW 吸收晶振偏差；全网采样点尽量一致
### ★ Q：终端电阻为什么 120Ω｜不接会怎样
答：匹配双绞线特性阻抗消除反射，并给隐性状态放电回路；不接会振铃、错误帧多。
- 断电量 CAN_H/L：60Ω 正常，120Ω 只接了一端
### Q：过滤器｜收不到数据
答：掩码模式 (ID^过滤ID)&掩码==0 通过，列表模式精确匹配；bxCAN 14 组，FIFO 各深 3。
- 一组都不使能收不到任何帧；HAL 标准 ID 要左移 5 位
### ★ Q：总线负载率怎么算｜多少合适
答：各帧位数×帧频求和除以波特率；8 字节按最坏 135 位，1Mbps 下 1000 帧/秒占 13.5%。平均按不超过 50% 设计。
- 超了降反馈频率、拆总线或换 FD
### Q：CAN ID 怎么规划
答：按优先级和节点分段：控制放低 ID，反馈高一段，每模块一段连续 ID，掩码即可过滤。
- 不用扩展帧：11 位够用，扩展帧每帧多 20 位以上
### ★ Q：CAN FD 和经典 CAN 区别
答：数据段 8 字节扩到 64、数据段可提速（仲裁段不变）、CRC 加长到 17/21 位。
- 新增 FDF、BRS、ESI，取消遥控帧；经典控制器见 FD 帧报错，不能混用
### Q：CAN 和 RS485 对比｜超过 8 字节怎么传
答：CAN 含链路层、多主仲裁和自动重发；RS485 只是电平、主从轮询、距离远。超 8 字节应用层分包或用 ISO-TP。
- ISO-TP：单帧、首帧、连续帧、流控帧
## Modbus 与 MQTT（出处：04_通信协议.md "Modbus""MQTT"）
### ★ Q：Modbus RTU 帧格式｜怎么判帧结束
答：地址、功能码、数据、CRC16（低字节在前），靠 3.5 字符静默分帧；主站可按功能码推出应答长度收齐再校 CRC，加总超时。
- 读 N 个寄存器应答 5+2N 字节；波特率高于 19200 静默固定 1.75ms；异常帧功能码最高位置 1
- 开鸿（旧版简历）：气象站读 13 项参数、地锁升降控制、适配层端口锁；开鸿（新版简历）：断路器条件变量等应答，超时 6s、帧间 50ms
### ★ Q：Modbus RTU 和 TCP 区别
答：功能码和数据相同；RTU 带地址和 CRC、靠静默分帧；TCP 加 7 字节 MBAP 头、无 CRC，按长度分帧、事务号匹配。
- 端口 502；TCP 校验和与以太网 CRC 已保证正确
### Q：功能码和数据区｜32 位字序
答：03 读保持、04 读输入寄存器、01/02 读位，05/06 写单个，0F/10 写多个；40001 对应协议地址 0。
- 寄存器内高字节在前，32 位哪个寄存器在高位由厂家定；温度等有符号量先按 int16 解释；CRC16 初值 0xFFFF、多项式 0xA001
### Q：多从机怎么轮询｜不应答
答：一问一答串行，超时或 CRC 错重试 2–3 次后标离线并降低轮询频率；每串口一把锁全程持有。
- 发前留 3.5 字符静默，应答核对地址功能码防串帧
### ★ Q：MQTT QoS 三级区别
答：0 最多一次；1 至少一次靠 PUBACK，可能重复；2 恰好一次四次握手。传感器用 0，命令告警用 1 加幂等。
- 订阅端实际 QoS 取发布和订阅较小者
### Q：设备掉线怎么知道｜重连后做什么
答：Keep Alive 超 1.5 倍无报文 Broker 断连，遗嘱发 offline，保留消息让新订阅者拿到状态；重连后重订阅全部主题。
- 保留消息不用于命令；回调不做耗时操作
- 开鸿（旧版简历）：MQTT 适配层基于 IOTA 协议栈做订阅和回调分发；开鸿（新版简历）：1~30s 退避重连并恢复订阅
### Q：MQTT 主题和通配符｜Clean Session
答：主题用 / 分层，+ 匹配一层，# 匹配后面所有层且放末尾；Clean Session 为 1 时重连必须重订阅。
- 端口 1883，TLS 8883
## TCP、UDP 与协议设计（出处：04_通信协议.md "TCP与UDP""协议设计通用问题"）
### Q：TCP 和 UDP 区别｜为什么用 UDP
答：TCP 有连接可靠字节流；UDP 无连接数据报、首部 8 字节、支持广播。设备发现要广播，命令是短报文一问一答。
- 开鸿（旧版简历）：libuv UDP 适配层做命令、超时重传、广播发现；开鸿（新版简历）：UDP 序号确认重传与去重
### ★ Q：UDP 上怎么做可靠传输
答：补序号、ACK、超时重传限次、接收方去重；ACK 丢了也会重传，所以去重必须做。
- 超时取几百毫秒；单包不超 1472 字节避免分片
- 开鸿（旧版简历）：message_id、ACK、超时重传；开鸿（新版简历）：500ms 超时最多重传 5 次，接收端保留最近 32 个序号去重
### ★ Q：什么是粘包｜怎么解决
答：TCP 是字节流不保留消息边界，应用层定帧，常用长度前缀，接收端缓冲区循环切帧。
- UDP 保留报文边界，没有粘包，只会丢、重、乱序
### Q：广播、组播和设备发现
答：广播发本网段所有主机、不过路由器；组播只给入组主机。发现时向约定端口广播，设备单播回复，按标识去重。
- 多网卡要分别向各子网广播地址发，探测连发几次
### ★ Q：设计一个串口协议
答：帧头、长度、命令字、序号、数据、CRC16，接收端状态机逐字节解析，长度设上限，失败回去找帧头。
- 数据撞帧头靠长度和 CRC 排除；校验失败从帧头下一字节重找；加字节间超时
- CAN 帧不需帧头和校验；开鸿（新版简历）：音柱自定义帧 0x7E 起 0xEF 止，蓝牙桌牌按 BLE MTU 分包加 AES-128
### Q：和校验与 CRC 选哪个
答：和校验开销小但弱（字节换序查不出）；CRC16 能检出 16 位内突发错误。校验只检错不纠错。
- 短帧可靠链路用和校验，几十到几百字节用 CRC16
### Q：心跳和掉线保护｜重传策略
答：周期帧加接收超时，3–5 个周期判掉线，输出清零进安全状态，恢复后重新满足条件才回正常。
- 命令幂等且限次重传，周期控制量不重传
- 落点：底盘通信中断后切保护模式安全停车
### Q：协议版本扩展和字节序
答：留版本号、新字段只尾部追加、保留字节发 0 收忽略；字节序写死，跨平台移位逐字节组包。
- 不认识的命令回"不支持"，不静默丢弃；字段多且常变用 TLV
# 二、Linux驱动与系统构建
本组覆盖：内核模块、字符设备、设备树、platform、中断并发、用户内核交互、SocketCAN、V4L2/MIPI CSI、启动与 Buildroot。
## 模块与字符设备（出处：05_Linux驱动与系统构建.md "内核模块与驱动模型""字符设备驱动"）
### Q：内核代码和应用代码有何不同｜kmalloc 和 vmalloc
答：无 libc、栈仅 16KB、出错即 Oops、原子上下文不能睡眠。kmalloc 物理连续可用于 DMA，vmalloc 只虚拟连续可分很大。
- GFP_ATOMIC 不睡眠可在中断用
### Q：printk 级别｜内核日志
答：8 个级别 0 到 7，数值小于 console_loglevel 才上控制台，但都进环形缓冲区用 dmesg 看。
- 驱动里优先 dev_info/dev_err，自动带设备名
### Q：insmod 和 modprobe｜模块加载失败
答：insmod 只装一个 .ko；modprobe 按 modules.dep 先装依赖。
- Unknown symbol 先装导出模块；Invalid module format 是 vermagic 不匹配
### Q：总线设备驱动模型｜设备节点怎么生成
答：设备和驱动各注册到总线，match 成功调 probe；device_create 发 uevent，devtmpfs 建 /dev 节点，udev/mdev 设权限。
- 设备分字符、块、网络；CAN 是网络设备，摄像头是字符设备（主号 81）
### ★ Q：字符设备注册流程
答：alloc_chrdev_region 分设备号，cdev_init/cdev_add 登记，class_create/device_create 建节点；卸载逆序，失败 goto 回滚。
- 节点必须在 cdev 登记之后出现，否则 open 可能 -ENXIO
### Q：open 调用路径｜inode、file、private_data｜多设备
答：inode 每节点一份含设备号，file 每次 open 一份；chrdev_open 按设备号查 cdev 换 f_op。多设备用 container_of 找结构体放 private_data。
- 次设备号区分实例；misc 设备主号 10，一个调用注册
### ★ Q：为什么必须用 copy_to_user
答：用户指针不可信且访问可能缺页。它检查地址在用户空间、出错经异常表返回未拷字节数而非 Oops、PAN 下临时放开访问。
- 返回非 0 时返回 -EFAULT；中断里不能调
### Q：阻塞、非阻塞和 poll 怎么实现
答：共用等待队列：无数据时 O_NONBLOCK 返回 -EAGAIN，否则 wait_event_interruptible 睡，数据到 wake_up；poll_wait 只登记不睡。
- wait_event 先入队再查条件，不丢唤醒
### Q：cdev_add 和 device_create 能换顺序吗
答：不该换，节点先出现时应用可能在 cdev 登记前 open，得到 -ENXIO。
- 原则是先准备好再对外可见
## 设备树与 platform（出处：05_Linux驱动与系统构建.md "设备树""platform总线"）
### Q：为什么要设备树｜dts、dtsi、dtb
答：把板级硬件描述和内核代码分离，一个内核配不同 dtb 支持不同板子。dtsi 公共、dts 板级、dtb 是编译产物。
- 常用属性：compatible 匹配驱动、reg 地址、interrupts、clocks、gpios、status
### ★ Q：probe 没被调用怎么排查
答：按节点→设备→驱动→配对→依赖查，多是 compatible 不一致、status 没开、驱动没编进。
- 看 /proc/device-tree、/sys/bus/*/devices 和 drivers、devices_deferred、dmesg；probe defer：依赖提供者未就绪返回 -EPROBE_DEFER 稍后重试
### Q：设备树中断怎么描述｜怎么拿中断号
答：interrupt-parent 指控制器，interrupts 单元数由 #interrupt-cells 定；platform 用 platform_get_irq，I2C 用 client->irq。
- GPIO 中断两单元，GIC 三单元；园艺改设备树移植 MIPI CSI：sensor 的 I2C 地址、时钟、复位、电源、port/endpoint
### Q：platform 总线是什么
答：虚拟总线，让不可枚举的片内外设也走设备-驱动匹配。匹配顺序 driver_override、compatible、ACPI、id_table、名字。
- I2C 控制器是 platform_driver，芯片驱动是 i2c_driver，换 SoC 不用改
### Q：probe 做什么｜remove
答：取资源（寄存器、中断、时钟、GPIO、电源）、初始化硬件读 ID、最后向上层注册；remove 先注销接口再关硬件。
- 摄像头 sensor 是 i2c_driver，probe 上电读 ID 后注册 v4l2_subdev
### Q：devm 系列好处和注意点
答：资源随设备解绑按逆序自动释放，出错直接 return；注意 devm 在 remove 返回后才释放。
- remove 里手工释放中断仍在用的东西有访问已释放内存窗口
### Q：I2C 外设中断里要读寄存器怎么办｜线程化中断
答：i2c_transfer 会睡眠，不能在硬中断调，用 devm_request_threaded_irq 放进中断线程。
- 比 workqueue 好在每中断专属线程，优先级和亲和性可设
## 中断、并发与数据交互（出处：05_Linux驱动与系统构建.md "中断与并发控制""用户态与内核态数据交互"）
### Q：中断上下文为什么不能睡眠
答：中断处理不是可调度实体，睡下没法唤醒回来，且中断线被屏蔽。
- 内存用 GFP_ATOMIC；I2C 读写用线程化中断
### ★ Q：上半部下半部怎么划分｜机制怎么选
答：上半部只清中断、取数据、调度下半部；要睡眠用 workqueue 或线程化中断，不睡眠低延迟用 tasklet。
- 线程化中断每中断一线程、SCHED_FIFO、可调优先级；IRQF_ONESHOT 电平触发必带
### ★ Q：自旋锁和互斥锁
答：自旋锁忙等、持有时不能睡眠，适合短临界区和中断；互斥锁睡眠，只用于进程上下文长临界区。
- 和中断共享数据用 spin_lock_irqsave，否则本 CPU 中断里拿同锁死锁，且能恢复原中断状态
### Q：交互方式有哪些｜ioctl 命令号
答：数据流 read/write，控制 ioctl，大块高频 mmap，参数 sysfs，内核通知 netlink 或 poll。
- 命令号含方向、大小、幻数、序号（_IOR/_IOW），不认识返回 -ENOTTY
### ★ Q：mmap 为什么零拷贝
答：建立映射时把内核缓冲区物理页填进用户页表，之后直接访存，无系统调用、无第二份数据。
- 代价是改页表、同步自己做；一致性用序号法或双缓冲；落点：AIRS 把整帧状态经 mmap 暴露为只读共享内存供多进程读
### Q：驱动 mmap 怎么实现只读
答：file_operations.mmap 里查偏移长度，用 remap_pfn_range 映射；拒绝 VM_WRITE 并清 VM_MAYWRITE，防 mprotect 改可写。
- 缓冲按页分配；shm_open 是 tmpfs 页，读者 O_RDONLY 即可
## SocketCAN（出处：05_Linux驱动与系统构建.md "SocketCAN"）
### Q：CAN 为什么做成网络设备
答：广播报文模型，多进程都要收；复用协议栈的排队、过滤、多 socket 分发和 epoll，应用与控制器无关。
- PF_CAN 是独立协议族，不经 IP 层
### ★ Q：SocketCAN 收发流程
答：socket(PF_CAN,SOCK_RAW,CAN_RAW)、ioctl 取接口索引、bind、可选设过滤器、read/write can_frame；波特率用 ip link 配。
- can_id 高 3 位 EFF/RTR/ERR，扩展帧或 CAN_EFF_FLAG；过滤规则 id&mask 相等
- 落点：AIRS RK3588 中间件做指令组包解包和状态异步回调，ROS 节点做话题与帧转换
### Q：Bus-Off 和 ENOBUFS 怎么处理
答：restart-ms 自动重启并订阅错误帧上报；ENOBUFS 是发送队列满（默认 10），加大 txqueuelen、限速重试。
- 持续出现查总线：波特率采样点、终端电阻、无节点应答
### Q：接收怎么做异步｜回调能耗时吗
答：非阻塞 socket 交给 epoll，读到 EAGAIN 后按帧 ID 回调；回调不做耗时操作。
- 丢帧看 ip -s link 或 SO_RXQ_OVFL；eventfd 通知退出
### Q：发送为什么返回 ENOBUFS｜write 成功代表发出去了吗
答：write 成功只表示帧进了发送队列；队列满时不阻塞，直接返回 ENOBUFS。
- 突发超过总线速度或无节点应答导致一直重发时出现
### Q：CAN FD 和回环测试
答：CAN FD 用 72 字节 canfd_frame，需接口 fd on 和 CAN_RAW_FD_FRAMES；vcan 配回环可无硬件测试。
- 默认本机其他 socket 收得到、自己收不到
## V4L2 与 MIPI CSI（出处：05_Linux驱动与系统构建.md "V4L2与MIPI CSI"）
### ★ Q：V4L2 采集一帧流程
答：QUERYCAP、S_FMT、REQBUFS、QUERYBUF+mmap、QBUF、STREAMON，循环 poll、DQBUF、处理、QBUF，最后 STREAMOFF。
- mmap 零拷贝：硬件 DMA 写缓冲，DQBUF/QBUF 只传索引；园艺中间件直接喂 RK3588 推理；Rockchip 用多平面接口，NV12 仍 1 个 plane，取行按 bytesperline
### Q：采集丢帧怎么办
答：多是没及时 QBUF，驱动无空缓冲，sequence 跳号；采集线程只做取交还，处理不过来丢旧帧保新帧。
- v4l2-ctl --stream-mmap 空跑正常说明链路没问题
### Q：摄像头不出图怎么排查
答：从源头查：dmesg/i2cdetect 看 probe，media-ctl 看拓扑和格式，v4l2-ctl 抓帧，dmesg 看 CSI 错误。
- 花屏查 stride，偏色查格式和 Bayer，全黑查曝光和是否经 ISP
### Q：MIPI CSI 链路和 lane 速率｜移植改哪里
答：1 时钟 lane 加 1–4 数据 lane；每 lane 码率=HTS×VTS×帧率×位深/lane 数，link_freq 是其一半。
- 改驱动（ID、寄存器表、上电时序、link_freq）和设备树（I2C、MCLK、GPIO、电源、endpoint、data-lanes）；链路 sensor→dphy→mipi-csi2→rkcif→rkisp→video
## 启动与 Buildroot（出处：05_Linux驱动与系统构建.md "启动流程与Buildroot"）
### ★ Q：嵌入式 Linux 启动流程
答：BootROM→TPL 初始化 DDR→SPL 加载 ATF 和 U-Boot→U-Boot 装内核、dtb、设 bootargs→内核初始化并挂根文件系统→init。
- 分级因片内 SRAM 太小；arm64 用 x0 传 dtb 地址，bootargs 写进 /chosen；root= 驱动须编进内核
### Q：Buildroot 流程｜和 Yocto 区别
答：defconfig、menuconfig、make 出工具链、软件包、内核、rootfs 镜像。功能固定小系统选它；Yocto 有包管理和增量构建但成本高。
- 短板：无包管理，改全局选项要 clean 重编
### Q：内核裁剪和启动时间优化
答：先测再改：串口时间戳分段、initcall_debug 找耗时驱动；不需要的去掉、非启动项做模块、关调试项，一次一类并回归。
- bootdelay=0、quiet、只读精简 rootfs、BusyBox init
- 落点：园艺用 Buildroot 做最小系统并裁剪模块缩短启动；AIRS 开机初始化用 systemd
