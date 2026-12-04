# 基于 OpenHarmony 的智能园艺系统 - 技术细节复习文档

> 目标：从代码与系统架构层级，把整套 IoT + 边缘 AI 系统的技术细节重新吃透。

---

## 目录

- [基于 OpenHarmony 的智能园艺系统 - 技术细节复习文档](#基于-openharmony-的智能园艺系统---技术细节复习文档)
  - [目录](#目录)
  - [一、系统架构全貌](#一系统架构全貌)
    - [1.1 四层架构](#11-四层架构)
    - [1.2 关键数据流](#12-关键数据流)
  - [二、Hi3861 固件开发（OpenHarmony LiteOS）](#二hi3861-固件开发openharmony-liteos)
    - [2.1 OpenHarmony LiteOS 内核特点](#21-openharmony-liteos-内核特点)
    - [2.2 传感器驱动详解](#22-传感器驱动详解)
      - [I²C 总线（AHT20 + BH1750 共用）](#ic-总线aht20--bh1750-共用)
      - [AHT20 温湿度传感器驱动原理](#aht20-温湿度传感器驱动原理)
      - [BH1750 光照传感器](#bh1750-光照传感器)
      - [ADC 土壤湿度采集](#adc-土壤湿度采集)
    - [2.3 WiFi 连接与 TCP 通信](#23-wifi-连接与-tcp-通信)
    - [2.4 自动控水逻辑](#24-自动控水逻辑)
  - [三、RK3588 边缘 AI 推理（C++）](#三rk3588-边缘-ai-推理c)
    - [3.1 RK3588 硬件加速资源](#31-rk3588-硬件加速资源)
    - [3.2 V4L2 摄像头采集](#32-v4l2-摄像头采集)
    - [3.3 YOLOv5 推理全流程](#33-yolov5-推理全流程)
      - [预处理](#预处理)
      - [RKNN 推理接口](#rknn-推理接口)
      - [三输出头解码](#三输出头解码)
      - [NMS（非极大值抑制）](#nms非极大值抑制)
    - [3.4 TCP 粘包处理](#34-tcp-粘包处理)
  - [四、Python 服务器（asyncio 架构）](#四python-服务器asyncio-架构)
    - [4.1 asyncio 事件循环与线程安全](#41-asyncio-事件循环与线程安全)
    - [4.2 WebSocket 多客户端广播](#42-websocket-多客户端广播)
    - [4.3 TCP 接收多路复用](#43-tcp-接收多路复用)
    - [4.4 华为云 ASR/TTS 集成](#44-华为云-asrtts-集成)
  - [五、YOLOv5 目标检测原理](#五yolov5-目标检测原理)
    - [5.1 YOLOv5 网络结构](#51-yolov5-网络结构)
    - [5.2 Anchor 机制](#52-anchor-机制)
    - [5.3 损失函数](#53-损失函数)
    - [5.4 RKNN INT8 量化原理](#54-rknn-int8-量化原理)
  - [六、IoT 系统设计关键知识点](#六iot-系统设计关键知识点)
    - [6.1 边缘计算 vs. 云计算](#61-边缘计算-vs-云计算)
    - [6.2 TCP vs. WebSocket](#62-tcp-vs-websocket)
    - [6.3 JSON 在嵌入式中的处理](#63-json-在嵌入式中的处理)
    - [6.4 消息队列（asyncio.Queue）线程安全实践](#64-消息队列asyncioqueue线程安全实践)
  - [七、面试追问深度答案](#七面试追问深度答案)
    - [Q1: 边缘 AI 部署的整体流程是什么？](#q1-边缘-ai-部署的整体流程是什么)
    - [Q2: YOLOv5 和 YOLOv8 有什么区别？](#q2-yolov5-和-yolov8-有什么区别)
    - [Q3: 如果检测精度不好，如何排查？](#q3-如果检测精度不好如何排查)
    - [Q4: OpenHarmony LiteOS 和 FreeRTOS 有什么区别？](#q4-openharmony-liteos-和-freertos-有什么区别)

---

## 一、系统架构全貌

### 1.1 四层架构

```
┌─────────────────────────────────────────────────────┐
│  用户层  Web 前端（浏览器，WebSocket 客户端）           │
│         赛博朋克风格 UI，实时曲线 + 视频流 + 语音交互   │
└──────────────────────┬──────────────────────────────┘
                       │ WebSocket (Port 8765)
┌──────────────────────▼──────────────────────────────┐
│  服务层  Python 服务器（asyncio + 多线程）             │
│         数据汇聚 / 业务仲裁 / 语音 AI / 音乐播放       │
└────────┬─────────────────────────┬──────────────────┘
         │ TCP (Port 5000)         │ TCP (Port 5000)
┌────────▼────────┐       ┌────────▼─────────────────┐
│  感知控制层      │       │  边缘 AI 层               │
│  Hi3861         │       │  RK3588                   │
│  OpenHarmony    │       │  YOLOv5 NPU 推理           │
│  传感器 + 水泵  │       │  USB 摄像头 检测病虫害      │
└─────────────────┘       └──────────────────────────┘
```

### 1.2 关键数据流

| 数据链路 | 频率 | 格式 |
|---------|------|------|
| Hi3861 → Server | 1 Hz | JSON（温度/湿度/光照/土壤/水泵状态） |
| RK3588 → Server | ~30 FPS | 4字节Header + JSON结果 + 4字节Header + JPEG |
| Server → Web | 实时推送 | WebSocket JSON / Base64 JPEG |
| Server → Hi3861 | 按需 | TCP 字符串指令（water_on/off, manual_mode_on/off） |

---

## 二、Hi3861 固件开发（OpenHarmony LiteOS）

### 2.1 OpenHarmony LiteOS 内核特点

Hi3861 运行 OpenHarmony 的 LiteOS-M 内核（轻量级 RTOS）：
- 任务调度：抢占式优先级调度，支持时间片轮转；
- 内存模型：静态内存池 + 少量动态堆（几十 KB），不支持虚拟内存；
- 驱动框架：通过 HDF（Hardware Driver Foundation）注册驱动，与内核解耦；
- 编译系统：GN + Ninja，通过 `BUILD.gn` 声明模块依赖。

### 2.2 传感器驱动详解

#### I²C 总线（AHT20 + BH1750 共用）

```c
// I²C 初始化，400kHz 快速模式
hi_io_set_func(HI_IO_NAME_GPIO_13, HI_IO_FUNC_GPIO_13_I2C0_SDA);
hi_io_set_func(HI_IO_NAME_GPIO_14, HI_IO_FUNC_GPIO_14_I2C0_SCL);
hi_i2c_init(HI_I2C_IDX_0, 400000);
```

**I²C 总线共用**：AHT20（地址 0x38）和 BH1750（地址 0x23）挂在同一总线上，通过不同 7 位地址区分。每次发起通信前先发送地址帧（含读/写位），只有目标设备响应 ACK。

#### AHT20 温湿度传感器驱动原理

```c
// AHT20 读取流程：
// 1. 发送初始化命令 0xBE（若未初始化）
// 2. 发送测量触发命令：[0xAC, 0x33, 0x00]
// 3. 等待 80ms（测量时间）
// 4. 读取 6 字节: [status, hum_H, hum_M, hum_L, temp_H, temp_L]
// 5. 解析：
//    humidity    = ((raw_hum / 2^20) * 100) %
//    temperature = ((raw_temp / 2^20) * 200) - 50  ℃

uint32_t raw_humidity = ((uint32_t)buf[1] << 12) |
                        ((uint32_t)buf[2] << 4)  |
                        (buf[3] >> 4);
uint32_t raw_temp     = ((uint32_t)(buf[3] & 0x0F) << 16) |
                        ((uint32_t)buf[4] << 8)  |
                        buf[5];

*humidity    = (float)raw_humidity    / 1048576.0f * 100.0f;
*temperature = (float)raw_temp        / 1048576.0f * 200.0f - 50.0f;
```

#### BH1750 光照传感器

```c
// BH1750 工作模式：连续高分辨率（1 lux 精度，120ms 测量时间）
uint8_t cmd = 0x10;  // Continuously H-Resolution Mode
hi_i2c_write(HI_I2C_IDX_0, BH1750_ADDR, &cmd, 1);
osDelay(15);  // 等待至少 120ms
// 读 2 字节
uint8_t data[2];
hi_i2c_read(HI_I2C_IDX_0, BH1750_ADDR, data, 2);
uint16_t raw = ((uint16_t)data[0] << 8) | data[1];
float lux = raw / 1.2f;  // 单位 lux
```

#### ADC 土壤湿度采集

```c
// 12 位 ADC，参考电压 3.3V
// 电容式土壤传感器：干燥→高电压→大ADC值；湿润→小ADC值
uint16_t adc_val;
hi_adc_read(HI_ADC_CH_2, &adc_val,
            HI_ADC_EQU_MODEL_4,          // 4次均值，抗抖动
            HI_ADC_CUR_BAIS_DEFAULT, 0);
int soil_pct = 100 - (int)((float)adc_val / 4095.0f * 100);
// 取反：ADC大=干燥=低湿度，取反后大值=高湿度
```

### 2.3 WiFi 连接与 TCP 通信

```c
// WiFi 连接（阻塞直到成功）
WifiConnect("SSID", "PASSWORD");

// 创建 TCP Socket 并连接服务器
int fd = socket(AF_INET, SOCK_STREAM, 0);
struct sockaddr_in addr;
addr.sin_family = AF_INET;
addr.sin_port   = htons(SERVER_PORT);
inet_pton(AF_INET, SERVER_IP, &addr.sin_addr);
connect(fd, (struct sockaddr*)&addr, sizeof(addr));

// 非阻塞接收（不阻塞主循环）
fcntl(fd, F_SETFL, O_NONBLOCK);
int n = recv(fd, buf, sizeof(buf), 0);
// n == -1 且 errno == EAGAIN/EWOULDBLOCK → 无数据，正常继续
```

**TCP 断线重连**：`send()` 返回 -1 时标记 `need_reconnect = true`，下次主循环开头尝试重新 `connect()`。

### 2.4 自动控水逻辑

```
┌─────────────────────────────────────────────────────┐
│                    控水决策树                         │
├─────────────────────────────────────────────────────┤
│  manual_mode == true                                │
│      └─ 只执行服务器指令（water_on / water_off）     │
│                                                     │
│  manual_mode == false（自动模式）                    │
│      ├─ soil_pct < 40%  →  开泵（GPIO0 低电平）     │
│      └─ soil_pct >= 40% →  关泵（GPIO0 高电平）     │
└─────────────────────────────────────────────────────┘
```

**为何阈值 40%？** 植物通常在土壤相对湿度 40%~60% 最健康。Hi3861 的 ADC 精度和传感器个体差异需要现场标定，可通过调整 `net_params.h` 中的宏修改。

---

## 三、RK3588 边缘 AI 推理（C++）

### 3.1 RK3588 硬件加速资源

| 硬件 | 规格 | 用途 |
|------|------|------|
| CPU | 4×A76(2.4GHz)+4×A55(1.8GHz) | 图像预处理/后处理 |
| NPU | 6 TOPS（INT8） | YOLOv5 推理 |
| Mali-G610 GPU | 支持 OpenGL/Vulkan | （本项目不用） |
| 内存带宽 | LPDDR4X 64bit | 大图像传输 |

### 3.2 V4L2 摄像头采集

```cpp
// V4L2（Video4Linux2）：Linux 标准视频采集接口
int fd = open("/dev/video21", O_RDWR);

// 设置格式
struct v4l2_format fmt;
fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
fmt.fmt.pix.width  = 640;
fmt.fmt.pix.height = 480;
fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;  // YUYV格式
ioctl(fd, VIDIOC_S_FMT, &fmt);

// 请求 mmap 缓冲区（避免数据拷贝）
struct v4l2_requestbuffers req;
req.count = 4; req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
req.memory = V4L2_MEMORY_MMAP;
ioctl(fd, VIDIOC_REQBUFS, &req);

// 读取一帧图像
ioctl(fd, VIDIOC_DQBUF, &buf);   // 取出已填充的缓冲区
// ... 处理图像 ...
ioctl(fd, VIDIOC_QBUF, &buf);   // 归还缓冲区
```

**YUYV → BGR 转换**：V4L2 常见输出格式 YUYV（YUV 4:2:2），需用 OpenCV 转换：
```cpp
cv::Mat yuv(height, width, CV_8UC2, buf_data);
cv::Mat bgr;
cv::cvtColor(yuv, bgr, cv::COLOR_YUV2BGR_YUYV);
```

### 3.3 YOLOv5 推理全流程

#### 预处理

```cpp
// 1. 等比例缩放到 640×640，保留比例（letterbox）
int new_w = (int)(img.cols * scale);
int new_h = (int)(img.rows * scale);
int pad_x = (640 - new_w) / 2;
int pad_y = (640 - new_h) / 2;

cv::Mat resized;
cv::resize(img, resized, cv::Size(new_w, new_h));
cv::copyMakeBorder(resized, resized,
    pad_y, 640-new_h-pad_y, pad_x, 640-new_w-pad_x,
    cv::BORDER_CONSTANT, cv::Scalar(114, 114, 114));

// 2. BGR → RGB（RKNN 期望 RGB 格式）
cv::cvtColor(resized, rgb, cv::COLOR_BGR2RGB);
```

> **Letterbox（等比例填充）很重要**：直接 resize 会拉伸图像，影响检测精度，尤其对细长目标（蚜虫、红蜘蛛）影响显著。

#### RKNN 推理接口

```cpp
// 加载
rknn_context ctx;
int model_size = load_model("plant_disease.rknn", &model_data);
rknn_init(&ctx, model_data, model_size, 0, nullptr);

// 查询输入输出信息
rknn_input_output_num io_num;
rknn_query(ctx, RKNN_QUERY_IN_OUT_NUM, &io_num, sizeof(io_num));
// YOLOv5s 三输出头：io_num.n_output == 3

// 设置输入
rknn_input input[1];
input[0] = {0, RKNN_TENSOR_UINT8, 640*640*3, RKNN_TENSOR_NHWC,
            rgb.data, 0};
rknn_inputs_set(ctx, 1, input);

// 推理
rknn_run(ctx, nullptr);

// 获取输出（三个特征图）
rknn_output outputs[3];
for (auto& o : outputs) o.want_float = 1;
rknn_outputs_get(ctx, 3, outputs, nullptr);
```

#### 三输出头解码

YOLOv5 三个检测头对应不同感受野大小：

| 输出头 | 特征图尺寸 | Stride | 适合检测 |
|--------|----------|--------|---------|
| 输出 0 | 80×80 | 8 | 小目标（蚜虫、红蜘蛛） |
| 输出 1 | 40×40 | 16 | 中目标（黑斑病） |
| 输出 2 | 20×20 | 32 | 大目标（白粉病大面积斑块） |

每个格点输出 `3 × (5 + num_class)` 个值（3 个 anchor，每个 anchor：x,y,w,h,conf + 5 个类别置信度）：

```cpp
// 对每个输出头 n，每个格点 (gy, gx)，每个 anchor k
float cx = (sigmoid(pred[0]) * 2 - 0.5 + gx) * stride;
float cy = (sigmoid(pred[1]) * 2 - 0.5 + gy) * stride;
float w  = powf(sigmoid(pred[2]) * 2, 2) * anchor_w;
float h  = powf(sigmoid(pred[3]) * 2, 2) * anchor_h;
float obj_conf = sigmoid(pred[4]);
int   class_id = argmax(pred[5..9]);
float cls_conf = sigmoid(pred[5 + class_id]);
float confidence = obj_conf * cls_conf;

if (confidence > CONF_THRESH) {  // 0.5
    // 加入候选检测框列表
}
```

#### NMS（非极大值抑制）

```
问题：同一目标可能被多个格点"检测到"，产生大量重叠候选框。
解决：NMS 保留最高置信度的框，抑制与其 IoU > 阈值的框。

算法：
1. 按置信度从高到低排序
2. 取最高分框 A 加入结果
3. 遍历剩余框 B：
   - 若与 A 同类别 且 IoU(A,B) > 0.45 → 抑制 B（删除）
4. 对剩余框重复步骤 2-3
```

**IoU 公式**：$IoU = \frac{|A \cap B|}{|A \cup B|} = \frac{交集面积}{并集面积}$

### 3.4 TCP 粘包处理

TCP 是字节流协议，不保证报文边界。解决方法：**TLV（Type-Length-Value）/ 定长 Header**。

```cpp
// 发送端：先发 4 字节长度，再发数据体
void send_with_header(int fd, const void* data, uint32_t len) {
    uint32_t net_len = htonl(len);  // 网络字节序
    send(fd, &net_len, 4, 0);
    send(fd, data, len, 0);
}

// 接收端：先读 4 字节，再按长度读满数据
bool recv_exact(int fd, void* buf, size_t n) {
    size_t received = 0;
    while (received < n) {
        ssize_t r = recv(fd, (char*)buf + received, n - received, 0);
        if (r <= 0) return false;  // 断连
        received += r;
    }
    return true;
}

uint32_t len;
recv_exact(fd, &len, 4);
len = ntohl(len);
recv_exact(fd, buffer, len);
```

---

## 四、Python 服务器（asyncio 架构）

### 4.1 asyncio 事件循环与线程安全

Python asyncio 是单线程事件循环模型，所有协程运行在同一线程。多线程中调用异步接口需格外注意：

```python
import asyncio

# ✅ 正确：从普通线程向事件循环投递任务
loop = asyncio.get_event_loop()
future = asyncio.run_coroutine_threadsafe(broadcast(data), loop)

# ❌ 错误：在普通线程直接 await
async def bad():
    await broadcast(data)
threading.Thread(target=lambda: asyncio.run(bad())).start()
# 会创建新的事件循环，与已运行的 WebSocket 服务器冲突
```

### 4.2 WebSocket 多客户端广播

```python
connected_clients = set()

async def websocket_handler(ws, path):
    connected_clients.add(ws)
    try:
        async for msg in ws:
            await handle_command(msg)  # 处理前端指令
    finally:
        connected_clients.remove(ws)

async def broadcast(data: dict):
    if not connected_clients:
        return
    msg = json.dumps(data)
    # 并发发送给所有已连接客户端，任一失败不影响其他
    await asyncio.gather(
        *[ws.send(msg) for ws in connected_clients],
        return_exceptions=True
    )
```

### 4.3 TCP 接收多路复用

服务器同时接受 Hi3861（传感器数据）和 RK3588（检测图像）两路 TCP 连接，用线程标识区分：

```python
def handle_client(conn, addr):
    # 读取第一条消息判断来源
    header = conn.recv(1)
    if header == b'S':    # Sensor
        handle_hi3861(conn)
    elif header == b'D':  # Detection
        handle_rk3588(conn)
```

实际项目用端口号区分（Hi3861→5000，RK3588→5001）或通过首包协议头判断。

### 4.4 华为云 ASR/TTS 集成

```python
# ASR（语音识别）
def huawei_asr(wav_bytes: bytes) -> str:
    token = get_huawei_token()  # IAM 接口获取 Token
    headers = {"X-Auth-Token": token, "Content-Type": "application/json"}
    body = {
        "config": {"encoding": "LINEAR16", "sample_rate": 16000,
                   "digit_norm": True, "punc": True},
        "data": base64.b64encode(wav_bytes).decode()
    }
    resp = requests.post(SIS_URL, json=body, headers=headers)
    return resp.json()["result"]["text"]

# TTS（语音合成）
def huawei_tts(text: str) -> bytes:
    body = {"text": text, "config": {"audio_format": "wav",
             "sample_rate": "16000", "speak_speed": 0, "volume": 50}}
    resp = requests.post(TTS_URL, json=body, headers=headers)
    return base64.b64decode(resp.json()["result"]["data"])
```

**WebM → WAV 转换**：浏览器 `MediaRecorder` 录音输出 WebM/Opus 格式，Azure/华为云 ASR 要求 PCM WAV：
```python
import subprocess
proc = subprocess.run(
    ["ffmpeg", "-i", "pipe:0", "-ar", "16000", "-ac", "1",
     "-f", "wav", "pipe:1"],
    input=webm_bytes, capture_output=True
)
wav_bytes = proc.stdout
```

---

## 五、YOLOv5 目标检测原理

### 5.1 YOLOv5 网络结构

```
输入 (640×640×3)
    ↓
Backbone（CSP-Darknet53）
    提取多尺度特征：C1(80×80)、C2(40×40)、C3(20×20)
    ↓
Neck（PANet 特征金字塔）
    自顶向下 + 自底向上双向特征融合
    P3(80×80) ← P4(40×40) ← P5(20×20)
    ↓
Head（三个检测层）
    P3 → 检测小目标（stride=8）
    P4 → 检测中目标（stride=16）
    P5 → 检测大目标（stride=32）
```

### 5.2 Anchor 机制

每个检测层有 3 个预设 Anchor（预定义宽高比）：

| 层 | Anchors（w×h，原图尺度） |
|----|----------------------|
| P3（大特征图） | (10,13), (16,30), (33,23) |
| P4（中特征图） | (30,61), (62,45), (59,119) |
| P5（小特征图） | (116,90), (156,198), (373,326) |

网络预测的是相对 Anchor 的**偏移量**而非绝对坐标，这让训练更稳定。

### 5.3 损失函数

$$L = \lambda_{box} L_{box} + \lambda_{obj} L_{obj} + \lambda_{cls} L_{cls}$$

- $L_{box}$：CIoU Loss（考虑中心距离、面积比、长宽比的综合 IoU 损失）
- $L_{obj}$：BCE Loss（是否含目标的二分类）
- $L_{cls}$：BCE Loss（各类别的多标签分类）

### 5.4 RKNN INT8 量化原理

```
FP32 权重 → 统计每层激活值分布(最大/最小值) → 计算量化scale/zeropoint
浮点值 x → 量化值 q = round(x / scale + zeropoint)
推理时全程用 INT8 乘加，最后反量化得到浮点输出

优点：
    内存：×0.25（32bit→8bit）
    速度：NPU INT8 算力 >> FP32
缺点：
    精度损失（通常 mAP 下降 0.5%~2%）
    需要代表性校准数据集（100~500张）

校准数据集要求：覆盖所有类别、各种光照/角度，避免模型量化后
对某些场景精度骤降（如夜间弱光下蚜虫检测）
```

---

## 六、IoT 系统设计关键知识点

### 6.1 边缘计算 vs. 云计算

| 维度 | 边缘计算（RK3588） | 云计算 |
|------|-----------------|--------|
| 时延 | 毫秒级本地推理 | 网络 RTT + 推理（秒级） |
| 隐私 | 数据不出局域网 | 上传到云端 |
| 鲁棒性 | 断网仍能工作 | 依赖网络 |
| 算力成本 | 一次性硬件投入 | 按量付费 |
| 适用场景 | 实时性强、隐私敏感 | 复杂模型、低频请求 |

### 6.2 TCP vs. WebSocket

| | TCP | WebSocket |
|--|-----|-----------|
| 层次 | 传输层 | 应用层（基于 HTTP/TCP） |
| 连接方式 | 直接套接字 | HTTP 握手升级 |
| 浏览器支持 | 不支持（需后端中转） | 原生支持 |
| 消息边界 | 无（字节流，需自定义协议） | 有（帧封装） |
| 本项目用法 | Hi3861/RK3588 ↔ 服务器 | 服务器 ↔ 浏览器 |

### 6.3 JSON 在嵌入式中的处理

Hi3861 端用 `snprintf` 手动拼接 JSON（无 cJSON 库资源充裕时可引入）：
```c
// 轻量 JSON 构造（手动拼接）
snprintf(buf, sizeof(buf),
    "{\"t\":%.1f,\"h\":%.1f,\"l\":%d,\"s\":%d,\"p\":%d}",
    temp, humi, light, soil, pump);
```
服务器 Python 端用标准库 `json.loads()` 解析，无需第三方依赖。

### 6.4 消息队列（asyncio.Queue）线程安全实践

```python
# 服务器中 TCP 线程 → asyncio 事件循环线程的数据传递
data_queue = asyncio.Queue()

# TCP 线程（普通线程）
def tcp_thread():
    while True:
        data = recv_sensor_data()
        # 线程安全地向事件循环投递
        loop.call_soon_threadsafe(data_queue.put_nowait, data)

# asyncio 协程（事件循环线程）
async def process_data():
    while True:
        data = await data_queue.get()
        await broadcast(data)
```

---

## 七、面试追问深度答案

### Q1: 边缘 AI 部署的整体流程是什么？

```
1. 数据采集与标注（Roboflow/LabelImg，YOLO格式）
2. 本地或云端训练（airockchip/yolov5，GPU）
3. 模型评估（mAP@0.5，混淆矩阵）
4. ONNX导出（--rknpu参数，3输出头）
5. RKNN转换（rknn_toolkit2，INT8量化，校准数据集）
6. 板端部署（rknn_runtime C++ API，NPU推理）
7. 性能测试（帧率、精度对比FP32基线）
```

### Q2: YOLOv5 和 YOLOv8 有什么区别？

| 差异 | YOLOv5 | YOLOv8 |
|------|--------|--------|
| 检测头 | Anchor-based | Anchor-free |
| NMS | 标准 NMS | 标准 NMS |
| Backbone | CSP-Darknet | C2f 模块 |
| 精度 | YOLOv5s mAP≈37.4% | YOLOv8s mAP≈44.9% |
| 速度 | 快 | 稍慢 |
| RKNN支持 | 成熟（airockchip版） | 较新，需较新RKNN版本 |

本项目选 YOLOv5 因为 airockchip 有专门优化版本，RK3588 部署工具链最成熟。

### Q3: 如果检测精度不好，如何排查？

```
1. 数据质量：标注是否准确？类别是否均衡？
2. 数据量：每类至少200-500张，增加数据增强
3. 预处理：letterbox是否正确？归一化方式与训练时一致？
4. Anchor：是否用kmeans重新聚类anchor（yolov5自动）
5. 量化精度损失：对比FP32和INT8的mAP，若差距大，
   增加校准数据集或用混合精度（部分层FP16）
6. 后处理：conf阈值是否合适（太高漏检，太低误检）
```

### Q4: OpenHarmony LiteOS 和 FreeRTOS 有什么区别？

| | OpenHarmony LiteOS-M | FreeRTOS |
|--|---------------------|----------|
| 来源 | 华为（开源） | Amazon（开源） |
| 内核 | 微内核，可裁剪 | 微内核 |
| 组件 | 内建 HDF 驱动框架、IoTLink、AI组件 | 纯内核，生态靠移植 |
| 编译系统 | GN + Ninja | CMake / IDE |
| 目标场景 | IoT 设备，OpenHarmony 生态 | 广泛嵌入式 |
| 本项目优势 | Hi3861 官方支持，WiFi/TCP 封装完善 | — |





