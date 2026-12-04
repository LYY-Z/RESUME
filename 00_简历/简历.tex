\documentclass[11pt, a4paper]{article}
\usepackage[UTF8]{ctex}
\usepackage[top=0.6cm, bottom=0.8cm, left=1.5cm, right=1.5cm]{geometry}
\usepackage{xcolor}
\usepackage{hyperref}
\usepackage{enumitem}
\usepackage{titlesec}
\usepackage{fontawesome5}
\usepackage{graphicx}

% 颜色定义
\definecolor{darkblue}{RGB}{25, 58, 118}
\definecolor{subtext}{RGB}{90, 90, 90}

% 页面设置
\pagestyle{empty}
\setlength{\parindent}{0pt}
\setlength{\parskip}{0pt}
\renewcommand{\baselinestretch}{1.0}

% 列表设置
\setlist[itemize]{leftmargin=1.5em, itemsep=3pt, topsep=5.5pt, parsep=0pt}

% 标题格式
\titleformat{\section}
    {\large\bfseries\color{darkblue}}
    {}{0em}
    {}
    [\vspace{-3pt}\color{darkblue}\rule{\linewidth}{3pt}\vspace{0.1pt}]
\titlespacing*{\section}{0pt}{10pt}{0pt}

% 自定义命令 - 照片现在按比例缩放（仅设置宽度，保持宽高比）
\newcommand{\resumeheader}[3]{
    \parbox[c]{0.75\textwidth}{
        \noindent{\Huge\bfseries\color{darkblue} #1}\\[10pt]
        \noindent\faPhone\ \textbf{电话：}#2 \quad \faEnvelope\ \textbf{邮箱：}#3
    }
    \hfill
    \parbox[c]{0.2\textwidth}{
        \raggedleft
        \raisebox{-8mm}{\includegraphics[width=35mm, keepaspectratio]{photo.jpg}}
    }
    \vspace{-18pt}
}

\newcommand{\threecolentry}[3]{
    \noindent\makebox[\textwidth][s]{\textbf{#1} \hfill #2 \hfill {\color{subtext}#3}}\\
}

\newcommand{\fouredueentry}[4]{
    \noindent\makebox[\textwidth][s]{\textbf{#1} \hfill #2 \hfill #3 \hfill #4}\\
}

\begin{document}

% ========== 头部 ==========
\resumeheader{赖咏怡}{15819628332}{laiyongyi2023@outlook.com}

\vspace{12pt}

% ========== 教育背景 ==========
\section{教育背景}
\fouredueentry{深圳技术大学}{本科}{计算机科学与技术 \quad (2023.09 - 至今)}{GPA: 3.87/4.5 (Top 5\%)}
\noindent{英语能力：}\textbf{雅思 6.5、CET-4、CET-6}

\noindent{主修课程：}操作系统、数据结构、计算机组成原理、算法设计与分析、计算机网络


% ========== 实习经历 ==========
\section{实习经历}

\threecolentry{深圳市人工智能与机器人研究院}{嵌入式软件开发}{2025.09 - 2026.03}

\vspace{-8pt}
\noindent 参与球形机器人嵌入式软件开发，涵盖灵巧手、头部、灯光三套子系统从 MCU 固件到 Linux 驱动的开发。
\begin{itemize}
    \item \textbf{MCU 固件开发：}基于 STM32F103 与 FreeRTOS 完成灵巧手、头部、灯光三模块固件，按采集、控制、通信分层设计；灵巧手通过 CAN 总线驱动五指 PWM 舵机，头部通过半双工串行总线驱动 SC09 舵机，灯光通过 DMA 驱动 70 颗 WS2812 LED 支持五种灯效，响应延迟 < 10ms
    \item \textbf{通信协议设计：}为三模块设计统一 CAN 通信协议，定义控制指令帧与状态反馈帧；在 RK3588 平台基于 SocketCAN 开发通信中间件，实现指令组包/解包与状态异步回调；开发 ROS 驱动节点完成话题与 CAN 帧双向转换
    \item \textbf{状态数据共享接口：}在 RK3588 平台实现机器人状态数据的零拷贝共享接口，将用户态融合后的整帧状态经 mmap 暴露为只读共享内存供多进程访问；通过 systemd 服务实现开机初始化
    \item \textbf{平衡控制联调：}参与六轴平衡 PID 控制系统联调，将 Mahony 互补滤波 IMU 姿态解算接入控制环路，支持 ROS 动态参数服务在线整定 PID 参数
\end{itemize}

\vspace{12pt}

\threecolentry{深圳市未来动力有限公司}{嵌入式软件开发}{2026.03 - 2026.05}

\vspace{-8pt}
\noindent 参与机器人底层软件开发，涵盖二轮移动底盘嵌入式控制与机械臂遥操作两个方向。
\begin{itemize}
    \item \textbf{底盘嵌入式控制：}基于 STM32H7 开发双路 FDCAN 总线底盘控制系统；通过 SPI DMA 驱动 BMI088 六轴 IMU，基于 CMSIS-DSP 实现 2 阶卡尔曼滤波融合车身姿态；通过 DMA 加空闲中断解析 DBUS 遥控器数据帧，实现双轮 PID 速度闭环，定位误差 < 2\% 累计里程
    \item \textbf{轻量任务调度：}设计基于 SysTick 的协作式任务调度器，支持 8 个周期任务，底盘控制周期精确 3ms；实现保护、遥控、键盘、自主四模式状态机，通信中断后自动切换保护模式并安全停车
    \item \textbf{机械臂遥操作系统：}协助开发七自由度主从机械臂同步控制软件，基于 Orocos KDL 实现重力、科氏力、摩擦力前馈补偿；通过 FDCAN 总线读取多路关节状态，经最小抖动轨迹插值同步主从参考轨迹
    \item \textbf{VR 链路集成优化：}构建 VR 手柄到七轴机械臂的控制链路，整合手眼坐标变换标定、基于 SVD 阻尼最小二乘法的逆运动学求解与 ROS2 实时发布；基于 MuJoCo 搭建仿真环境验证算法正确性；对逆运动学热点进行查表预计算优化
\end{itemize}

\vspace{12pt}

\threecolentry{深圳开鸿数字产业发展有限公司}{嵌入式软件开发}{2026.06 - 2026.11}

\vspace{-8pt}
\noindent 参与开鸿 Meta 超级设备管理平台的设备接入插件开发，涵盖底层通信协议适配与上层业务插件的联调。
\begin{itemize}
    \item \textbf{设备接入插件开发：}基于插件框架开发智慧农业插件，通过 Snap7 适配器以 S7 协议与西门子 PLC 通信；实现 JSON 配置文件驱动的动态点位映射，支持多数据类型自动解析与量程缩放；实现后台连接监控与断线自动重连机制
    \item \textbf{Modbus 协议设备适配：}开发气象站插件，通过 Modbus RTU 读取超声波气象站 13 项环境参数，完成 16 位寄存器标度解析与照度双寄存器数据拼接；开发地锁插件，实现 Modbus RTU 升降控制、状态轮询与事件上报
    \item \textbf{通信适配层开发：}参与封装 Modbus RTU/TCP 通用适配层，通过互斥锁数组实现端口级并发控制；参与 MQTT 适配层开发，基于 Kaihong IOTA 协议栈封装主题订阅与消息回调分发；基于 libuv 异步 I/O 开发 UDP 通信适配层，实现命令发送、超时重传与局域网广播发现
\end{itemize}

\vspace{30pt}

% ========== 项目经历 ==========
\section{项目经历}

\threecolentry{RoboMaster 英雄机器人电控系统}{嵌入式软件开发}{2024.09 - 2025.05}

\vspace{-8pt}
\noindent 参与云台控制板软件开发，基于 STM32F407 与 FreeRTOS，涵盖云台控制、发射机构、整车通信与多任务调度。
\begin{itemize}
    \item \textbf{云台控制系统：}设计俯仰、偏航双轴串级 PID 控制，融合 IMU 陀螺仪与 Mahony 互补滤波实现绝对角度惯性导航，使云台与底盘运动完全解耦；结合低通滤波降噪与卡尔曼滤波目标轨迹预测，有效提升自动瞄准命中率
    \item \textbf{发射机构控制：}完成三路摩擦轮与拨盘双环 PID 速度控制；针对弹速不稳定问题，将控制算法从基础 PID 迭代至基于饱和函数的滑模控制，弹速稳定性从 ±3m/s 提升至 ±0.5m/s；设计堵弹检测与自动反转恢复机制，比赛期间堵弹故障率降为零
    \item \textbf{整车 CAN 通信：}设计双路 CAN 总线协议，板间通信与电机驱动独立承载，通过编译宏分离上下板固件便于独立维护
    \item \textbf{FreeRTOS 多任务调度：}构建 11 任务实时系统，按实时性需求分层配置任务优先级；基于 USB 虚拟串口设计调试协议，支持 PID 参数在线整定与实时波形显示，无需重新烧录显著缩短调参周期
\end{itemize}

\vspace{12pt}

\threecolentry{基于 OpenHarmony 的智能园艺系统}{系统架构、软件开发、边缘 AI}{2025.09 - 2025.12}

\vspace{-8pt}
\noindent 端-边-云全栈开发，覆盖嵌入式传感器驱动、Linux 驱动移植、边缘 AI 推理到多智能体决策服务端。
\begin{itemize}
    \item \textbf{传感器驱动开发：}基于 Hi3861 OpenHarmony 平台开发温湿度传感器 AHT20、光照传感器 BH1750 与土壤湿度传感器等外设驱动，实现定时、阈值、手动三种灌溉策略；基于 CMSIS-RTOSv2 创建采集、通信、控制三任务架构，通过互斥锁与事件标志实现任务间同步
    \item \textbf{Linux 驱动移植与视频采集：}基于 Buildroot 构建最小化 Linux 系统，裁剪无关内核模块缩短启动时间；修改设备树完成 MIPI CSI 摄像头驱动移植；基于 V4L2 框架与 mmap 开发视频采集中间件，在 RK3588 上实现稳定采集并直接对接 AI 推理流程
    \item \textbf{边缘 AI 部署：}对自训练 YOLOv5s 模型进行 INT8 量化并部署至 RK3588 NPU，实现 5 类植物病害检测，推理延迟从 120ms 降至 35ms，mAP 损失小于 1.2\%；利用 Rockchip RGA 硬件加速图像预处理
    \item \textbf{多智能体决策与部署：}基于 LangGraph 构建五节点多智能体决策链路，涵盖感知检测、路由分发、养护建议生成、病害告警评估与指令执行全流程；基于 PostgreSQL 与 pgvector 构建四层记忆系统，结合嵌入模型与余弦相似度检索实现 RAG 知识增强；Docker Compose 三容器一键部署
\end{itemize}

\vspace{12pt}

\threecolentry{智能车自主导航系统}{ROS开发}{2025.06 - 2025.08}

\vspace{-8pt}
\noindent 基于 ROS2 与 Gazebo 开发智能车导航系统仿真平台，实现锥桶场地 B 字形路径的全自主导航算法验证。
\begin{itemize}
    \item \textbf{运动规划：}设计局部规划器接入 ROS2 导航框架，实现动态路径跟踪与避障算法
    \item \textbf{控制算法：}开发双环 PID 速度控制器，在仿真中验证路径跟踪精度与系统稳定性
    \item \textbf{仿真验证：}搭建完整 Gazebo 仿真环境，完成 SLAM 建图、路径规划与控制算法的闭环验证
\end{itemize}

% ========== 获奖情况 ==========
\section{获奖情况}
\begin{itemize}
    \item 深圳技术大学 2024-2025 学年“学习之星”、“科创之星”二等奖
    \item RoboMaster 2025 超级对抗赛全国三等奖、南部赛区二等奖
    \item 华为 ICT 大赛编程赛深圳赛区一等奖、全国三等奖
\end{itemize}

% ========== 个人技能 ==========
\section{个人技能}
\begin{itemize}
    \item \textbf{嵌入式 MCU 开发：}熟练使用 C/C++ 与 STM32 开发；掌握 FreeRTOS 与 CMSIS-RTOSv2 实时系统；掌握 CAN、SPI、I2C、UART 等外设驱动；熟悉 ARM Cortex-M 体系结构
    \item \textbf{嵌入式 Linux 开发：}掌握字符设备驱动与设备树配置；掌握 SocketCAN 与 V4L2 框架；熟悉 Buildroot 系统构建与内核裁剪；了解 Linux 多线程与实时调度
    \item \textbf{通信协议与平台：}熟悉 CAN、Modbus、MQTT 等工业协议；了解 OpenHarmony 设备接入与插件化开发；掌握 ROS/ROS2；了解 TCP/UDP 网络编程
    \item \textbf{控制算法：}掌握 PID、串级 PID、前馈与滑模控制及参数整定；熟悉卡尔曼滤波与 Mahony 互补滤波；了解运动学库与逆运动学求解
    \item \textbf{开发工具：}熟练使用 Git、CMake/Makefile、GN 构建系统与 Linux Shell；熟练使用 STM32CubeMX、Keil MDK、GDB/J-Link；了解 Bootloader、Docker 与 CI/CD
\end{itemize}

\end{document}