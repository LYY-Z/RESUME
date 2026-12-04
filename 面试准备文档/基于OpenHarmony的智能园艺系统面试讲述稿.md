# 基于 OpenHarmony 的智能园艺系统 - 面试讲述稿

---

## 一、开场介绍（背下来，约 1 分钟）

> 直接念这段话给面试官听：

"这个项目是我实习期间参与开发的一套端-边-云协同的智能园艺系统，基于 OpenHarmony 生态构建，目标是利用 AI 视觉与 IoT 技术实现植物的自动化养护管理。

整个系统分四层：

**感知控制层（Hi3861 / OpenHarmony）**：Hi3861 运行 OpenHarmony LiteOS，通过 I²C 读取 AHT20 温湿度传感器和 BH1750 光照传感器，ADC 采集土壤湿度，当土壤湿度低于阈值时本地自主决策触发继电器控水泵浇水，同时通过 TCP 以 JSON 格式把传感器数据 1Hz 上报到服务器。

**边缘 AI 层（RK3588）**：在 RK3588 的 NPU 上部署经 RKNN 量化（INT8）的 YOLOv5 模型，USB 摄像头采集图像，30+ FPS 实时检测 5 类植物病虫害（白粉病、黑斑病、炭疽病、红蜘蛛、蚜虫），检测结果和带标注的 JPEG 帧通过 TCP 发往服务器。

**服务器层（Python asyncio）**：多线程 + asyncio 架构，TCP Server 汇聚两路数据，WebSocket Server 实时广播给 Web 前端，同时实现基于病虫害检测的智能音乐播放、集成华为云 ASR/TTS 的语音交互，以及智谱 AI GLM-4 的语音对话。

**前端层（Web）**：赛博朋克风格 UI，WebSocket 驱动实时曲线和检测视频流，支持手动控水和完整的语音问答交互。

技术栈：OpenHarmony C + RK3588 C++ + Python asyncio + WebSocket + YOLOv5 + RKNN。"

---

## 二、各模块技术细节（面试官追问时展开）

### 模块 1：Hi3861 感知控制固件（OpenHarmony）

#### 硬件资源

| 传感器/外设 | 引脚 | 接口 | 关键参数 |
|------------|------|------|---------|
| AHT20 温湿度 | GPIO13(SDA)/GPIO14(SCL) | I²C0 | 地址 0x38，400kHz |
| BH1750 光照 | GPIO13/GPIO14 | I²C0（共用） | 地址 0x23 |
| 土壤湿度传感器 | GPIO5 | ADC Channel 2 | 模拟电压 |
| 水泵继电器 | GPIO0 | GPIO 输出 | 低电平触发，0=开，1=关 |

#### 主循环逻辑（1Hz）

```c
while (1) {
    // 1. 读传感器
    AHT20_Read(&temp, &humidity);
    BH1750_Read(&light);
    soil_raw = adcRead(ADC_CH2);
    soil_pct = (soil_raw * 100) / 4096;  // 12位ADC归一化

    // 2. 自动控水（非手动模式下）
    if (!manual_mode) {
        if (soil_pct < WATERING_THRESHOLD) {
            IoTGpioSetOutputVal(PUMP_GPIO, 0); // 低电平开泵
        } else {
            IoTGpioSetOutputVal(PUMP_GPIO, 1); // 高电平关泵
        }
    }

    // 3. 构建 JSON 上报
    char json[256];
    snprintf(json, sizeof(json),
        "{\"temperature\":%.1f,\"humidity\":%.1f,"
        "\"light\":%d,\"soil\":%d,\"pump\":%d}",
        temp, humidity, light, soil_pct, pump_status);

    // 4. TCP 发送
    send(tcp_fd, json, strlen(json), 0);

    // 5. 非阻塞接收服务器指令
    int n = recv(tcp_fd, cmd_buf, sizeof(cmd_buf), MSG_DONTWAIT);
    if (n > 0) {
        if (strstr(cmd_buf, "water_on"))  pump_on();
        if (strstr(cmd_buf, "water_off")) pump_off();
        if (strstr(cmd_buf, "manual_mode_on"))  manual_mode = 1;
        if (strstr(cmd_buf, "manual_mode_off")) manual_mode = 0;
    }

    osDelay(100);  // 1秒
}
```

**关键设计：本地自主 vs. 远程控制分离**
- 浇水决策在 Hi3861 本地执行（不依赖网络），断网时仍能工作；
- 音乐播放（根据病虫害检测）由服务器统一调度，避免 Hi3861 算力不足；
- 两者通过 `manual_mode` 标志位隔离，手动模式下 Hi3861 只执行服务器指令。

#### ADC 土壤湿度采集

```c
// Hi3861 ADC 初始化
hi_adc_init();

// 读取 12 位 ADC（0-4095），映射为 0-100%
uint16_t adc_val;
hi_adc_read(HI_ADC_CH_2, &adc_val, HI_ADC_EQU_MODEL_4, HI_ADC_CUR_BAIS_DEFAULT, 0);
int soil_pct = (int)((float)adc_val / 4095.0f * 100);
```

土壤湿度电容传感器：干燥时电容小→电压高→ADC 值大；湿润时相反。项目中以 ADC 值 > 2000 为干燥阈值触发浇水。

---

### 模块 2：RK3588 边缘 AI 推理（C++）

#### 推理流水线

```
USB摄像头(V4L2) → OpenCV bgr2rgb resize(640×640)
    → rknn_inputs_set → rknn_run（NPU）
    → rknn_outputs_get（三个输出头）
    → Decode + NMS → 绘制检测框
    → JPEG编码 → TCP发到服务器
```

#### RKNN 模型加载与推理

```cpp
// 1. 加载模型
rknn_context ctx;
rknn_init(&ctx, model_data, model_size, 0, nullptr);

// 2. 设置输入（归一化到 0~1，float32 或 int8）
rknn_input inputs[1];
inputs[0].index = 0;
inputs[0].type  = RKNN_TENSOR_UINT8;
inputs[0].size  = 640 * 640 * 3;
inputs[0].fmt   = RKNN_TENSOR_NHWC;
inputs[0].buf   = img_resized.data;
rknn_inputs_set(ctx, 1, inputs);

// 3. 运行推理
rknn_run(ctx, nullptr);

// 4. 获取三个输出头（YOLOv5 三尺度检测层）
rknn_output outputs[3];
for (int i = 0; i < 3; i++) { outputs[i].want_float = 1; }
rknn_outputs_get(ctx, 3, outputs, nullptr);

// 5. 解码 + NMS
// 三个输出头对应 80×80、40×40、20×20 特征图
// 每个格点输出：[cx, cy, w, h, conf, class0...class4]
```

#### NMS 后处理

```cpp
struct Detection { float x1,y1,x2,y2,conf; int class_id; };

float iou(const Detection& a, const Detection& b) {
    float inter_x1 = max(a.x1, b.x1), inter_y1 = max(a.y1, b.y1);
    float inter_x2 = min(a.x2, b.x2), inter_y2 = min(a.y2, b.y2);
    float inter = max(0.f, inter_x2-inter_x1) * max(0.f, inter_y2-inter_y1);
    float area_a = (a.x2-a.x1)*(a.y2-a.y1);
    float area_b = (b.x2-b.x1)*(b.y2-b.y1);
    return inter / (area_a + area_b - inter);
}

// NMS：按置信度排序，IoU > 0.45 的检测框合并
std::sort(dets.begin(), dets.end(),
    [](auto& a, auto& b){ return a.conf > b.conf; });
// 遍历保留高分框，抑制 IoU 重叠大的候选
```

#### TCP 数据传输协议

```
[4字节 JSON长度][JSON字符串][4字节 JPEG长度][JPEG二进制]
```

使用定长头部避免 TCP 粘包：服务器先读 4 字节确定长度，再读对应字节数的数据体。

---

### 模块 3：Python 服务器（asyncio + 多线程）

#### 并发架构设计

```
主线程
├─ TCP Server Thread（Port 5000）
│   ├─ Hi3861 连接处理（接收传感器JSON，发送控制指令）
│   └─ RK3588 连接处理（接收 Header+JPEG+JSON）
├─ asyncio 事件循环线程（WebSocket，Port 8765）
│   ├─ 广播传感器数据给所有连接的 Web 客户端
│   ├─ 广播检测图像（Base64 JPEG）
│   └─ 接收 Web 端指令（转发给 Hi3861）
└─ MusicPlayer 线程（pygame.mixer）
    └─ 病虫害检测 → 智能选曲播放
```

**线程间通信**：TCP 接收数据 → 放入 `asyncio.Queue` → 事件循环线程安全地广播。直接从普通线程调用 `websockets` 的协程会引发事件循环冲突，用 `loop.call_soon_threadsafe(loop.create_task, coro)` 跨线程投递。

#### 智能音乐播放逻辑

```python
def check_music_trigger(self, detection_result):
    pest_count = detection_result.get("total_count", 0)
    soil = self.data_store.latest_sensor.get("soil", 100)

    if pest_count > 0:
        # 有病虫害 → 播放驱虫警告音
        self.music_player.play("warning.mp3")
    elif soil < 30:
        # 土壤干燥 → 播放舒缓音乐
        self.music_player.play(random.choice(calm_list))
    else:
        # 正常状态 → 随机播放背景音乐
        self.music_player.play(random.choice(bg_list))
```

#### 语音交互链路

```
Web 前端录音(WebM格式)
    → WebSocket 发送 Binary
    → FFmpeg 转换 WebM → WAV (16kHz, 单声道)
    → 华为云 SIS ASR API → 识别文本
    → 智谱 GLM-4 Chat API（携带植物状态上下文）→ 回复文本
    → 华为云 TTS API → WAV 音频 (Base64)
    → WebSocket 发回 Web 前端播放
```

---

### 模块 4：YOLOv5 模型训练与 RKNN 转换

#### 数据集准备

- 5 类病虫害：白粉病（powdery_mildew）、黑斑病（black_spot）、炭疽病（anthracnose）、红蜘蛛（spider_mite）、蚜虫（aphid）。
- 使用 Roboflow 平台标注（YOLO 格式），数据增强：随机翻转、色调偏移、亮度调整。
- 训练集/验证集/测试集 = 8:1:1。

#### 训练要点

```bash
# airockchip/yolov5 v7.0（必须用瑞芯微优化版，支持3输出头ONNX导出）
python train.py --data plant_disease.yaml \
    --weights yolov5s.pt \
    --epochs 100 --batch-size 16 --img 640 \
    --project runs/train --name plant_v1
```

**为什么用 airockchip 版而不是官方版？**  
官方 Ultralytics 导出的 ONNX 包含 `Detect` 层（集成三输出头），RKNN-Toolkit2 可以转换但后处理较复杂。airockchip 版用 `--rknpu` 参数导出三分离输出头，RKNN Runtime 直接获取三组特征图，后处理更灵活。

#### ONNX → RKNN 转换

```python
from rknn.api import RKNN

rknn = RKNN(verbose=True)
rknn.config(
    mean_values=[[0, 0, 0]],     # RGB均值（已在预处理做归一化，此处0）
    std_values=[[255, 255, 255]], # 标准差
    target_platform='rk3588',
    quantization_alg='normal'
)
rknn.load_onnx(model='yolov5s_rknpu.onnx', inputs=['images'],
               input_size_list=[[1, 3, 640, 640]])
rknn.build(do_quantization=True, dataset='calib_data.txt')  # INT8量化
rknn.export_rknn('plant_disease.rknn')
```

**INT8 量化的影响**：模型大小从 FP32 的 ~28MB 压缩到 ~7MB，NPU 推理速度从 ~5ms 降到 ~2ms/帧（640×640），精度损失通常 < 1% mAP（校准数据集需覆盖各类病虫害样本）。

---

## 三、常见追问与答案

| 追问 | 核心答点 |
|------|---------|
| Hi3861 和 RK3588 为什么不直接通信？ | 通过服务器中转解耦：RK3588 只做 AI 推理，Hi3861 只做传感器控制，服务器做业务逻辑仲裁，各层职责清晰；且日后替换任一层不影响其他层 |
| TCP 粘包如何处理？ | 定长 Header 协议（4字节记录后续数据长度），接收端 `recv` 循环读满指定字节后再处理 |
| RKNN INT8 量化精度损失怎么控制？ | 校准数据集（100~500张）尽量覆盖所有类别、不同光照场景；量化后跑验证集对比 mAP，若下降 > 2% 考虑混合精度（部分层保留 FP16） |
| YOLOv5 三个输出头分别检测什么？ | 小目标（80×80，stride=8）、中目标（40×40，stride=16）、大目标（20×20，stride=32）；蚜虫/红蜘蛛小，白粉病斑块大，三尺度保证都能检测到 |
| asyncio 和多线程混用会有什么问题？ | asyncio 事件循环不是线程安全的，不能在普通线程中直接 call 协程；需用 `loop.call_soon_threadsafe` 或 `asyncio.run_coroutine_threadsafe` 跨线程投递任务 |
| 为什么浇水控制放在 Hi3861 本地而不是服务器决策？ | 网络故障时仍然能保证基本浇水功能；Hi3861 的实时性比通过服务器绕一圈更高；体现"边缘自治"设计原则 |
