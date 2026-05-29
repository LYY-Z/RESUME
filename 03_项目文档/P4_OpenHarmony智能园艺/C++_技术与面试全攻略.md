# P4 OpenHarmony 智能园艺系统 · C++ 开发岗 · 技术与面试全攻略

> 本文档覆盖：RKNN C++ API 推理 → asyncio 异步架构 → LangGraph 多智能体决策框架 → Docker Compose 编排 → 高频面试问答

---

## 目录

1. [项目背景与 C++ 职责边界](#1-项目背景与-c-职责边界)
2. [RKNN C++ API 推理模块](#2-rknn-c-api-推理模块)
3. [异步 TCP 服务端设计（asyncio）](#3-异步-tcp-服务端设计asyncio)
4. [LangGraph 多智能体决策框架](#4-langgraph-多智能体决策框架)
5. [Docker Compose 服务编排](#5-docker-compose-服务编排)
6. [面试自我介绍模板](#6-面试自我介绍模板)
7. [高频面试问答 50 题](#7-高频面试问答-50-题)

---

## 1. 项目背景与 C++ 职责边界

### 1.1 服务器端架构

```
RK3588 边缘节点（C++）          服务器（Python）
┌────────────────────────┐      ┌──────────────────────────────────┐
│ V4L2 采集              │      │  FastAPI HTTP 服务               │
│ RKNN INT8 推理         │─TCP→│  asyncio.Queue（TCP→LangGraph）  │
│ 推理结果发布（TCP）     │      │  LangGraph 5节点决策DAG          │
└────────────────────────┘      │  MQTT 发布控制指令               │
                                 └──────────────────────────────────┘
Hi3861（C/OpenHarmony）
└─MQTT→服务器 MQTT Broker→FastAPI 订阅
```

C++ 主要工作（RK3588 边缘节点）：
- **推理模块**：封装 RKNN C API，提供面向对象的 `DetectionModel` 类
- **TCP 推送**：推理结果序列化后，通过 TCP 推送到服务器
- **内存管理**：零拷贝的图像缓冲区管理（V4L2 mmap）

### 1.2 代码结构

```
rk3588_detection/
├── CMakeLists.txt
├── include/
│   ├── detection_model.hpp   # RKNN 推理模型封装
│   ├── frame_buffer.hpp      # 图像缓冲区（RAII 管理 V4L2 mmap）
│   └── result_publisher.hpp  # TCP 结果发布
└── src/
    ├── detection_model.cpp
    ├── frame_buffer.cpp
    ├── result_publisher.cpp
    └── main.cpp
```

---

## 2. RKNN C++ API 推理模块

### 2.1 DetectionModel 类设计（RAII）

RAII 原则：资源（rknn_context）在构造时获取，析构时自动释放：

```cpp
// detection_model.hpp
#pragma once
#include "rknn_api.h"
#include <string>
#include <vector>
#include <stdexcept>

struct Detection {
    float x1, y1, x2, y2;  // 边界框（归一化坐标 0~1）
    float score;             // 置信度
    int   class_id;          // 类别 ID
    std::string label;       // 类别名称
};

class DetectionModel {
public:
    // 构造函数：加载模型，RAII 初始化
    explicit DetectionModel(const std::string& model_path);
    
    // 禁止拷贝（rknn_context 不可复制）
    DetectionModel(const DetectionModel&) = delete;
    DetectionModel& operator=(const DetectionModel&) = delete;
    
    // 允许移动（转移所有权）
    DetectionModel(DetectionModel&& other) noexcept;
    DetectionModel& operator=(DetectionModel&& other) noexcept;
    
    // 析构：自动释放 RKNN 上下文
    ~DetectionModel();
    
    // 推理接口
    std::vector<Detection> infer(const uint8_t* rgb_data, int width, int height);
    
    // 获取模型输入尺寸
    int input_width()  const { return input_w_; }
    int input_height() const { return input_h_; }

private:
    rknn_context ctx_ = 0;  // 0 表示未初始化
    int input_w_ = 640, input_h_ = 640;
    int num_classes_ = 80;
    std::vector<std::string> class_names_;
    
    void load_model(const std::string& path);
    std::vector<Detection> post_process(rknn_output* outputs);
};
```

```cpp
// detection_model.cpp
#include "detection_model.hpp"
#include <fstream>
#include <stdexcept>
#include <cstring>

DetectionModel::DetectionModel(const std::string& model_path) {
    load_model(model_path);
}

void DetectionModel::load_model(const std::string& path) {
    // 1. 读取模型文件
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw std::runtime_error("Cannot open model: " + path);
    }
    
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    
    std::vector<char> model_data(size);
    if (!file.read(model_data.data(), size)) {
        throw std::runtime_error("Failed to read model file");
    }
    
    // 2. 初始化 RKNN
    int ret = rknn_init(&ctx_, model_data.data(), size, 0, nullptr);
    if (ret < 0) {
        throw std::runtime_error("rknn_init failed: " + std::to_string(ret));
    }
    
    // 3. 查询模型信息
    rknn_input_output_num io_num;
    rknn_query(ctx_, RKNN_QUERY_IN_OUT_NUM, &io_num, sizeof(io_num));
    
    rknn_tensor_attr input_attr{};
    input_attr.index = 0;
    rknn_query(ctx_, RKNN_QUERY_INPUT_ATTR, &input_attr, sizeof(input_attr));
    
    input_w_ = input_attr.dims[2];  // NHWC 格式，dims[2]=W
    input_h_ = input_attr.dims[1];  // dims[1]=H
}

DetectionModel::~DetectionModel() {
    if (ctx_ != 0) {
        rknn_destroy(ctx_);
        ctx_ = 0;
    }
}

// 移动构造（转移 ctx_，原对象置 0 防止重复释放）
DetectionModel::DetectionModel(DetectionModel&& other) noexcept
    : ctx_(other.ctx_), input_w_(other.input_w_), input_h_(other.input_h_) {
    other.ctx_ = 0;  // 原对象析构时不会释放
}

std::vector<Detection> DetectionModel::infer(const uint8_t* rgb_data, int width, int height) {
    // 1. 设置输入
    rknn_input inputs[1] = {};
    inputs[0].index        = 0;
    inputs[0].type         = RKNN_TENSOR_UINT8;
    inputs[0].size         = input_w_ * input_h_ * 3;
    inputs[0].fmt          = RKNN_TENSOR_NHWC;
    inputs[0].buf          = const_cast<uint8_t*>(rgb_data);  // RKNN API 需要非 const
    inputs[0].pass_through = 0;
    
    int ret = rknn_inputs_set(ctx_, 1, inputs);
    if (ret < 0) throw std::runtime_error("rknn_inputs_set failed");
    
    // 2. 运行推理
    ret = rknn_run(ctx_, nullptr);
    if (ret < 0) throw std::runtime_error("rknn_run failed");
    
    // 3. 获取输出（YOLOv5 有 3 个检测头）
    constexpr int NUM_OUTPUTS = 3;
    std::vector<rknn_output> outputs(NUM_OUTPUTS);
    for (auto& out : outputs) {
        out.want_float = 1;  // 反量化为 float
    }
    rknn_outputs_get(ctx_, NUM_OUTPUTS, outputs.data(), nullptr);
    
    // 4. 后处理（NMS + 解码）
    auto detections = post_process(outputs.data());
    
    rknn_outputs_release(ctx_, NUM_OUTPUTS, outputs.data());
    return detections;  // NRVO（编译器优化，无拷贝）
}
```

### 2.2 图像缓冲区 RAII 管理

```cpp
// frame_buffer.hpp - V4L2 mmap 缓冲区 RAII 管理
#pragma once
#include <cstdint>
#include <vector>
#include <sys/mman.h>

class FrameBuffer {
public:
    // 构造：传入 fd 和 mmap 参数
    FrameBuffer(int fd, size_t length, off_t offset)
        : length_(length) {
        data_ = static_cast<uint8_t*>(
            mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, offset));
        if (data_ == MAP_FAILED) {
            throw std::system_error(errno, std::generic_category(), "mmap failed");
        }
    }
    
    // 禁止拷贝
    FrameBuffer(const FrameBuffer&) = delete;
    FrameBuffer& operator=(const FrameBuffer&) = delete;
    
    // 析构：自动 munmap
    ~FrameBuffer() {
        if (data_ != MAP_FAILED) {
            munmap(data_, length_);
        }
    }
    
    uint8_t* data()   const { return data_; }
    size_t   length() const { return length_; }

private:
    uint8_t* data_   = static_cast<uint8_t*>(MAP_FAILED);
    size_t   length_ = 0;
};
```

---

## 3. 异步 TCP 服务端设计（asyncio）

### 3.1 为什么用 asyncio

服务器端（Python）需要同时处理：
- MQTT 订阅（传感器数据不断涌来）
- TCP 接收（RK3588 推理结果）
- HTTP API（Web 端查询）
- LangGraph 决策（CPU 密集型）

如果用多线程：线程创建销毁开销大，且 LangGraph 调用 LLM API 是 I/O 密集型（等待网络响应），线程大量等待浪费资源。

asyncio 的优势：单线程协程，I/O 等待时切换到其他协程，吞吐量高。

### 3.2 asyncio.Queue 解耦 TCP 接收与处理

```python
# server/inference_server.py
import asyncio
import json
import struct
from typing import Optional

# 消息队列：TCP 接收协程 → LangGraph 决策协程
# maxsize=100：防止 RK3588 推理结果积压太多
inference_queue: asyncio.Queue = asyncio.Queue(maxsize=100)

# ---- TCP 接收端 ----
async def handle_client(reader: asyncio.StreamReader, 
                         writer: asyncio.StreamWriter) -> None:
    """处理来自 RK3588 的 TCP 连接"""
    addr = writer.get_extra_info('peername')
    print(f"Connected from {addr}")
    
    try:
        while True:
            # 读取消息头（4 字节 = 消息长度）
            header = await reader.readexactly(4)
            msg_len = struct.unpack('>I', header)[0]  # 大端序无符号整数
            
            if msg_len > 65536:  # 安全检查：防止超大消息攻击
                print(f"Message too large: {msg_len}, dropping connection")
                break
            
            # 读取消息体
            body = await reader.readexactly(msg_len)
            data = json.loads(body.decode('utf-8'))
            
            # 放入队列（非阻塞：队列满了丢弃最新结果，保证不阻塞 TCP 接收）
            try:
                inference_queue.put_nowait(data)
            except asyncio.QueueFull:
                print("Inference queue full, dropping result")
    
    except (asyncio.IncompleteReadError, ConnectionResetError):
        print(f"Client {addr} disconnected")
    finally:
        writer.close()
        await writer.wait_closed()

async def start_tcp_server(host: str = '0.0.0.0', port: int = 9000) -> None:
    """启动 TCP 服务器"""
    server = await asyncio.start_server(handle_client, host, port)
    print(f"TCP server listening on {host}:{port}")
    async with server:
        await server.serve_forever()

# ---- 消费端（驱动 LangGraph 决策）----
async def decision_loop() -> None:
    """从队列取推理结果，驱动 LangGraph 决策"""
    while True:
        # 阻塞等待，有数据就处理
        result = await inference_queue.get()
        
        try:
            # 调用 LangGraph（可能是 async 协程）
            action = await run_langgraph_decision(result)
            await publish_action(action)  # 通过 MQTT 发布控制指令
        except Exception as e:
            print(f"Decision error: {e}")
        finally:
            inference_queue.task_done()

async def main() -> None:
    """主入口：并发运行 TCP 服务器和决策循环"""
    await asyncio.gather(
        start_tcp_server(),
        decision_loop(),
    )

if __name__ == '__main__':
    asyncio.run(main())
```

### 3.3 RK3588 C++ 发送端

```cpp
// result_publisher.cpp - TCP 发送推理结果（C++）
#include "result_publisher.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <nlohmann/json.hpp>

class ResultPublisher {
public:
    ResultPublisher(const std::string& server_ip, int port) {
        sockfd_ = socket(AF_INET, SOCK_STREAM, 0);
        
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port   = htons(port);
        inet_pton(AF_INET, server_ip.c_str(), &addr.sin_addr);
        
        if (connect(sockfd_, (sockaddr*)&addr, sizeof(addr)) < 0) {
            throw std::system_error(errno, std::generic_category(), "connect failed");
        }
    }
    
    ~ResultPublisher() { close(sockfd_); }
    
    // 发送检测结果（先发 4 字节长度，再发 JSON 内容）
    void publish(const std::vector<Detection>& dets, int64_t timestamp_ms) {
        nlohmann::json j;
        j["timestamp"] = timestamp_ms;
        j["detections"] = nlohmann::json::array();
        
        for (const auto& d : dets) {
            j["detections"].push_back({
                {"x1", d.x1}, {"y1", d.y1}, {"x2", d.x2}, {"y2", d.y2},
                {"score", d.score}, {"label", d.label}
            });
        }
        
        std::string body = j.dump();
        uint32_t len = htonl(static_cast<uint32_t>(body.size()));  // 大端序
        
        // 发送头部
        send(sockfd_, &len, sizeof(len), MSG_MORE);  // MSG_MORE 合并小包
        // 发送体
        send(sockfd_, body.data(), body.size(), 0);
    }

private:
    int sockfd_;
};
```

---

## 4. LangGraph 多智能体决策框架

### 4.1 LangGraph 基础概念

LangGraph 是构建多智能体工作流的框架，基于有向无环图（DAG）：
- **节点（Node）**：执行具体任务的 Python 函数
- **边（Edge）**：节点之间的数据流转关系（无条件边或条件边）
- **状态（State）**：贯穿整个 DAG 的共享数据字典

### 4.2 5 节点 DAG 设计

```
sensing（数据聚合）
    │
    ▼
supervisor（综合分析）
    │
    ├──病害检测到──► alert（告警通知）──► END
    │
    └──正常──────► care（养护建议）──► execution（执行控制）──► END
```

```python
# langgraph_agent.py
from langgraph.graph import StateGraph, END
from typing import TypedDict, List, Optional
import json

# 状态定义（所有节点共享）
class GardenState(TypedDict):
    temperature:    float
    humidity:       float
    soil_moisture:  float
    light_intensity: float
    disease_detections: List[dict]  # RKNN 检测结果
    care_advice:    Optional[str]   # 养护建议
    alert_message:  Optional[str]   # 告警信息
    control_action: Optional[dict]  # 控制指令

# 节点 1：数据聚合（从队列读取传感器+视觉数据）
async def sensing_node(state: GardenState) -> GardenState:
    # 从 MQTT 订阅读取最新传感器数据
    sensor_data = await get_latest_sensor_data()
    
    # 从 TCP 队列读取 RKNN 推理结果
    vision_data = await get_latest_vision_result()
    
    return {
        **state,
        **sensor_data,
        "disease_detections": vision_data.get("detections", [])
    }

# 节点 2：综合分析（决定走哪个分支）
async def supervisor_node(state: GardenState) -> GardenState:
    # 高置信度检测到病害？
    high_conf_diseases = [
        d for d in state["disease_detections"] 
        if d["score"] > 0.7  # 置信度阈值
    ]
    
    if high_conf_diseases:
        state["alert_message"] = f"检测到 {len(high_conf_diseases)} 处病害"
    
    return state

# 路由函数（决定下一个节点）
def route_after_supervisor(state: GardenState) -> str:
    if state.get("alert_message"):
        return "alert"   # 有告警 → 告警节点
    return "care"        # 正常 → 养护节点

# 节点 3：告警
async def alert_node(state: GardenState) -> GardenState:
    # 发送告警（邮件/推送）
    await send_alert(state["alert_message"], state["disease_detections"])
    return state

# 节点 4：养护建议（调用 LLM 或规则引擎）
async def care_node(state: GardenState) -> GardenState:
    advice = generate_care_advice(
        temperature    = state["temperature"],
        humidity       = state["humidity"],
        soil_moisture  = state["soil_moisture"],
        light_intensity= state["light_intensity"],
    )
    return {**state, "care_advice": advice}

# 节点 5：执行控制指令
async def execution_node(state: GardenState) -> GardenState:
    action = {}
    
    # 土壤湿度低 → 浇水
    if state["soil_moisture"] < 30.0:
        action["water_pump"] = "on"
        action["water_duration_s"] = 30
    
    # 光照不足 → 开补光灯
    if state["light_intensity"] < 5000:
        action["grow_light"] = "on"
    
    # 通过 MQTT 发布控制指令
    if action:
        await mqtt_publish("garden/control/action", json.dumps(action))
    
    return {**state, "control_action": action}

# 构建 StateGraph
def build_garden_graph():
    workflow = StateGraph(GardenState)
    
    # 添加节点
    workflow.add_node("sensing",    sensing_node)
    workflow.add_node("supervisor", supervisor_node)
    workflow.add_node("alert",      alert_node)
    workflow.add_node("care",       care_node)
    workflow.add_node("execution",  execution_node)
    
    # 添加边
    workflow.set_entry_point("sensing")
    workflow.add_edge("sensing",    "supervisor")
    
    # 条件边（根据 route 函数决定走 alert 还是 care）
    workflow.add_conditional_edges(
        "supervisor",
        route_after_supervisor,
        {"alert": "alert", "care": "care"}
    )
    
    workflow.add_edge("alert",     END)
    workflow.add_edge("care",      "execution")
    workflow.add_edge("execution", END)
    
    return workflow.compile()

garden_graph = build_garden_graph()

async def run_langgraph_decision(vision_result: dict) -> dict:
    initial_state = GardenState(
        temperature=0, humidity=0, soil_moisture=0, light_intensity=0,
        disease_detections=vision_result.get("detections", []),
        care_advice=None, alert_message=None, control_action=None
    )
    final_state = await garden_graph.ainvoke(initial_state)
    return final_state.get("control_action", {})
```

---

## 5. Docker Compose 服务编排

### 5.1 为什么用 Docker Compose

项目服务器端有多个服务：
- **MQTT Broker（Mosquitto）**：接收 Hi3861 传感器数据
- **FastAPI 应用（Python）**：TCP 接收推理结果 + LangGraph 决策 + HTTP API
- **Redis**：缓存最新传感器状态（FastAPI 无状态化）
- **Nginx**：反向代理，暴露 80/443 端口

用 Docker Compose 统一管理：一条命令启动所有服务，网络自动配置。

### 5.2 docker-compose.yml

```yaml
# docker-compose.yml
version: '3.8'

services:
  # MQTT Broker
  mosquitto:
    image: eclipse-mosquitto:2.0
    ports:
      - "1883:1883"   # MQTT
      - "9001:9001"   # WebSocket（Web 端 MQTT 调试）
    volumes:
      - ./mosquitto/config:/mosquitto/config
      - ./mosquitto/data:/mosquitto/data
    restart: unless-stopped
    networks:
      - garden_net
  
  # 决策服务（FastAPI + LangGraph）
  fastapi:
    build:
      context: ./server
      dockerfile: Dockerfile
    ports:
      - "8000:8000"   # HTTP API
      - "9000:9000"   # TCP 接收 RK3588 推理结果
    environment:
      - MQTT_BROKER=mosquitto:1883
      - REDIS_URL=redis://redis:6379
      - OPENAI_API_KEY=${OPENAI_API_KEY}   # 从 .env 文件读取
    depends_on:
      - mosquitto
      - redis
    restart: unless-stopped
    networks:
      - garden_net
  
  # Redis 缓存
  redis:
    image: redis:7-alpine
    volumes:
      - redis_data:/data
    restart: unless-stopped
    networks:
      - garden_net
  
  # Nginx 反向代理
  nginx:
    image: nginx:alpine
    ports:
      - "80:80"
      - "443:443"
    volumes:
      - ./nginx.conf:/etc/nginx/nginx.conf:ro
      - ./web_frontend/dist:/usr/share/nginx/html:ro  # Vue.js 打包产物
    depends_on:
      - fastapi
    networks:
      - garden_net

networks:
  garden_net:
    driver: bridge  # 所有容器在同一虚拟网络，可通过服务名互相访问

volumes:
  redis_data:
```

---

## 6. 面试自我介绍模板

"智能园艺系统的服务器端，我做了推理模块封装、异步框架设计和多智能体决策三部分。

**C++ 推理封装**。把 RKNN C API 封装成 DetectionModel 类：构造函数加载模型，析构函数自动释放 rknn_context（RAII），禁止拷贝允许移动。V4L2 的 mmap 缓冲区也用 RAII 类管理，析构时自动 munmap，避免内存泄漏。

**异步架构**。服务器用 Python asyncio。RK3588 通过 TCP 把推理结果推过来，TCP 接收协程读数据放进 asyncio.Queue（maxsize=100 防止积压），决策协程从队列取数据驱动 LangGraph。两者异步解耦，TCP 接收不会被决策计算阻塞。

**LangGraph 决策**。设计了 5 节点 DAG：sensing 聚合传感器和视觉数据 → supervisor 判断是否有病害 → 条件边分支到 alert（告警）或 care+execution（养护+控制指令）。控制指令通过 MQTT 下发到执行器。

**部署**。用 Docker Compose 编排 Mosquitto+FastAPI+Redis+Nginx 四个服务，网络用 bridge 模式，服务间通过服务名通信，一条命令拉起整个系统。"

---

## 7. 高频面试问答 50 题

### 第一类：Python 异步与并发

**Q1：Python asyncio 的 event loop 是如何工作的？**

A：event loop（事件循环）是 asyncio 的核心调度器：

1. 维护一个任务队列
2. 运行下一个任务（协程），直到它 `await` 某个 I/O 操作
3. 注册 I/O 等待（epoll/kqueue），让出 CPU
4. I/O 就绪时，把对应协程放回就绪队列
5. 继续运行下一个就绪任务

```python
# 直观理解
async def task_a():
    print("A: start")
    await asyncio.sleep(1)   # 让出 CPU，event loop 切换到 B
    print("A: done")

async def task_b():
    print("B: start")
    await asyncio.sleep(0.5)  # 等 0.5s
    print("B: done")

# 实际运行顺序：A:start → B:start → B:done → A:done
```

---

**Q2：asyncio.Queue 的 put_nowait 和 put 有什么区别？什么时候用哪个？**

A：
- **`put(item)`**：协程，队列满时会等待（await），直到有空位
- **`put_nowait(item)`**：普通函数，队列满时立即抛出 `QueueFull` 异常

```python
# TCP 接收协程（不能阻塞等待队列空位，否则 TCP 缓冲区会溢出）
try:
    queue.put_nowait(data)      # 队列满就丢弃
except asyncio.QueueFull:
    pass  # 丢弃，允许

# 决策结果写入存储（可以等待，不那么时间敏感）
await result_queue.put(result)  # 阻塞等待
```

---

**Q3：Python GIL 是什么？对异步代码有影响吗？**

A：GIL（Global Interpreter Lock）：CPython 的全局锁，同一时刻只有一个线程能执行 Python 字节码。

对 asyncio 的影响：**几乎没有**。asyncio 是单线程，不存在多线程争抢 GIL 的问题。asyncio 解决的是 I/O 并发（等待 I/O 时切换任务），不是 CPU 并行（多核同时计算）。

对多线程的影响：CPU 密集型任务（如图像处理）用多线程无法利用多核，需要用 `multiprocessing`。

本项目中，RKNN 推理在 C++ 代码里，不受 GIL 影响；FastAPI 的 I/O 密集型处理（网络、数据库）用 asyncio，不受 GIL 影响。

---

**Q4：Docker 的 bridge 网络模式下，容器之间如何通信？**

A：在同一 Compose 文件中的容器，默认放在同一个 bridge 网络，可以通过**服务名**作为域名互相访问：

```python
# fastapi 服务连接 mosquitto
MQTT_BROKER = "mosquitto:1883"  # 服务名 "mosquitto" 直接可用

# 等价于在同一局域网内通过主机名访问
# Docker 内部 DNS 解析 "mosquitto" → 容器 IP
```

bridge 网络的本质：Docker 创建虚拟交换机（Linux bridge），每个容器有虚拟网卡和 IP，Docker DNS 服务提供服务名→IP 的解析。

---

**Q5：什么是消息队列的背压（Back Pressure）？本项目如何处理？**

A：背压：生产者（RK3588 推理）速度 > 消费者（LangGraph 决策）速度时，队列积压，内存无限增长，最终 OOM（内存不足）崩溃。

本项目处理方式：
```python
inference_queue: asyncio.Queue = asyncio.Queue(maxsize=100)

try:
    inference_queue.put_nowait(data)  # 有界队列 + 丢弃策略
except asyncio.QueueFull:
    print("Dropping result (queue full)")  # 生产者丢弃最新结果
```

丢弃最新结果（而不是最旧）的合理性：对于实时检测，稍旧的结果仍有参考价值，最新结果来得及下一帧再处理。

---

---

**Q6：Python 的 asyncio 如何和多线程配合使用？`run_in_executor` 的原理是什么？**

A：asyncio 是单线程，遇到 CPU 密集或阻塞 I/O 操作会阻塞整个事件循环。`run_in_executor` 把这类操作提交到线程池：

```python
import asyncio
from concurrent.futures import ThreadPoolExecutor

executor = ThreadPoolExecutor(max_workers=2)

async def infer_plant_disease(img: np.ndarray):
    loop = asyncio.get_event_loop()
    # run_in_executor：在线程池中运行同步函数，返回 awaitable
    result = await loop.run_in_executor(executor, rknn_infer, img)
    return result

# 底层实现：
# 1. 将 (rknn_infer, img) 提交到 ThreadPoolExecutor
# 2. asyncio 通过 Future 关联任务
# 3. 线程完成后，Future 被标记为 done
# 4. 事件循环唤醒 await 点，协程继续执行
```

**注意**：线程池中的函数不能调用 `asyncio` API（`await`/`asyncio.create_task`），因为它运行在工作线程，不在事件循环线程。如果需要通知事件循环，用 `asyncio.run_coroutine_threadsafe`。

---

**Q7：C++ 的 RAII 机制在 OpenHarmony C 代码中如何模拟？**

A：OpenHarmony Hi3861 用 C 语言开发，没有 C++ RAII，但可以用以下方式模拟：

**方式 1：cleanup 宏（GCC/Clang 扩展）**：
```c
// __attribute__((cleanup(fn)))：变量离开作用域时自动调用 fn
static void close_fd_cleanup(int *fd) {
    if (*fd >= 0) { close(*fd); *fd = -1; }
}

void process_file(const char *path) {
    int fd __attribute__((cleanup(close_fd_cleanup))) = open(path, O_RDONLY);
    if (fd < 0) return;
    // ... 使用 fd ...
    // 函数返回时，cleanup 自动调用 close_fd_cleanup(&fd)
}
```

**方式 2：goto 统一资源释放**（Linux 内核风格）：
```c
int sensor_init(void) {
    int ret = -1;
    I2cHandle *handle = HalI2cInit(...);
    if (!handle) goto err_i2c;
    
    GpioHandle *gpio = HalGpioInit(...);
    if (!gpio) goto err_gpio;
    
    ret = 0;
    return ret;
    
err_gpio:
    HalI2cDeinit(handle);
err_i2c:
    return ret;
}
```

**方式 3：在 C++ RAII 类中封装 C 资源**（RK3588 侧）：
```cpp
class V4L2Camera {
public:
    V4L2Camera(const char *dev) : fd_(open(dev, O_RDWR)) {}
    ~V4L2Camera() { if (fd_ >= 0) close(fd_); }
    V4L2Camera(const V4L2Camera&) = delete;
private:
    int fd_;
};
```

---

**Q8：Python 的 dataclass 和 C++ 的结构体（struct）在用法上有哪些相似点和不同点？**

A：

```python
# Python dataclass（Python 3.7+）
from dataclasses import dataclass, field

@dataclass
class SensorData:
    temperature: float
    humidity: float
    timestamp: int = field(default_factory=lambda: int(time.time()))
    
    def __post_init__(self):
        if not -50 <= self.temperature <= 85:
            raise ValueError(f"Temperature {self.temperature} out of range")

# 自动生成：__init__, __repr__, __eq__（可选 __hash__, __order__）
d1 = SensorData(25.5, 60.0)
d2 = SensorData(25.5, 60.0)
print(d1 == d2)  # True（自动生成 __eq__）
```

**对比 C++ struct**：

| 特性 | C++ struct | Python dataclass |
|---|---|---|
| 自动生成构造函数 | 是（default）| 是（`__init__`）|
| 相等比较 | 需手动 `operator==` | 自动生成 `__eq__` |
| 默认值 | 支持（成员初始值）| 支持（`field(default=...)`）|
| 内存布局 | 确定（POD，可 memcpy）| Python 对象（不可 memcpy）|
| 继承 | 支持 | 支持（但 dataclass 继承有坑）|

---

**Q9：Python 的类型注解（Type Hints）和 C++ 的类型系统有什么根本区别？**

A：

**C++ 类型系统**：静态类型，编译期强制检查，错误在编译时报告：
```cpp
float pid_compute(float error, float dt);  // 类型是接口契约
pid_compute("error", 0.1f);  // 编译错误
```

**Python 类型注解**：动态类型，注解是**可选的元数据**，运行时不强制：
```python
def pid_compute(error: float, dt: float) -> float:
    return error * 1.5  # 运行时 error 可以是任何类型，注解不阻止

pid_compute("error", 0.1)  # 运行时不报错！注解只供 mypy/IDE 使用
```

**类型检查工具**：
- `mypy`：静态类型检查（类似 C++ 编译器类型检查）
- `pydantic`：运行时类型验证（FastAPI 用于请求/响应校验）

```python
from pydantic import BaseModel

class SensorRequest(BaseModel):
    temperature: float  # Pydantic 在 __init__ 时验证并转换类型
    humidity: float     # 传入 "25.5" 会自动转为 float(25.5)
```

---

**Q10：什么是 Python 的 `__slots__`？在嵌入式系统的 Python 服务中有什么用？**

A：默认情况下，Python 对象把属性存在 `__dict__`（一个字典），内存开销大。`__slots__` 改为固定数组存储：

```python
# 普通类：每个实例有 __dict__（约 200-300 字节 overhead）
class SensorData:
    def __init__(self, temp, humi):
        self.temperature = temp
        self.humidity = humi

# __slots__：固定内存布局，无 __dict__（约 50% 内存节省）
class SensorData:
    __slots__ = ('temperature', 'humidity', 'timestamp')
    
    def __init__(self, temp, humi):
        self.temperature = temp
        self.humidity = humi
```

**性能对比**：
- 内存：约减少 40~60%（对于有大量实例的情况）
- 属性访问：稍快（直接偏移量访问 vs 字典查找）

**本项目应用**：传感器数据对象每 5 分钟创建一次，影响不大；但对于推理结果（高频创建/销毁），用 `__slots__` 减少 GC 压力。

---

**Q11：Python 的 `with` 语句和 C++ RAII 的对比？如何实现自定义 Context Manager？**

A：

```python
# Python with 语句（Context Manager）
with open("data.txt", "r") as f:
    data = f.read()
# 离开 with 块，自动调用 f.__exit__（等价 C++ 析构）

# 自定义 Context Manager（类实现）
class MqttConnection:
    def __init__(self, host, port):
        self.client = mqtt.Client()
        self.host = host
        self.port = port
    
    def __enter__(self):
        self.client.connect(self.host, self.port)
        return self.client  # as 语句的值
    
    def __exit__(self, exc_type, exc_val, exc_tb):
        self.client.disconnect()  # 无论是否异常，都断开连接
        return False  # False = 不吞掉异常，继续传播

with MqttConnection("broker.local", 1883) as client:
    client.publish("topic", "data")

# 函数实现（contextlib.contextmanager 装饰器）
from contextlib import contextmanager

@contextmanager
def mqtt_session(host, port):
    client = mqtt.Client()
    client.connect(host, port)
    try:
        yield client  # yield 点 = with 块内部
    finally:
        client.disconnect()  # 确保清理
```

**和 C++ RAII 的等价性**：`__enter__` ≈ 构造函数，`__exit__` ≈ 析构函数，`finally` 块 ≈ `noexcept` 析构。

---

**Q12：C++ 的 std::shared_ptr 和 Python 的引用计数有什么相似之处？循环引用如何解决？**

A：

**相似点**：
- C++ `shared_ptr`：原子引用计数（`use_count`），归零时自动销毁
- Python 对象：`ob_refcnt` 引用计数，归零时立即释放

**循环引用问题**：

```python
# Python 循环引用
class Node:
    def __init__(self):
        self.next = None
        self.data = [0] * 10000  # 大对象

a = Node()
b = Node()
a.next = b   # a.ref_count = 1
b.next = a   # b.ref_count = 1
del a, del b  # 两者 ref_count 均降到 1（非 0），不释放！

# 解决：weakref（不增加引用计数）
import weakref
b.next = weakref.ref(a)  # b 对 a 是弱引用，a 可以正常释放
```

```cpp
// C++ 循环引用
struct Node {
    std::shared_ptr<Node> next;
    std::vector<float> data;
};
auto a = std::make_shared<Node>();
auto b = std::make_shared<Node>();
a->next = b;  // b.use_count = 2
b->next = a;  // a.use_count = 2
// 离开作用域：a.use_count = 1, b.use_count = 1 → 泄漏！

// 解决：weak_ptr
struct Node { std::weak_ptr<Node> next; };  // 弱引用
```

---

**Q13：如何在 Python 中实现线程安全的单例模式？**

A：

```python
import threading

class RKNNModelSingleton:
    _instance = None
    _lock = threading.Lock()
    
    def __new__(cls):
        # 双重检查锁定（DCLP）
        if cls._instance is None:
            with cls._lock:
                if cls._instance is None:  # 二次检查（锁内）
                    cls._instance = super().__new__(cls)
                    cls._instance._rknn = RKNNLite()
                    cls._instance._rknn.load_rknn('./model.rknn')
                    cls._instance._rknn.init_runtime()
        return cls._instance

# 使用
model = RKNNModelSingleton()

# Python 更简洁的单例（模块级变量）
# rknn_model.py
_rknn = RKNNLite()
_rknn.load_rknn('./model.rknn')
_rknn.init_runtime()

def get_model():
    return _rknn  # 模块只初始化一次，天然单例
```

---

**Q14：Python 协程的 `async for` 和 `async with` 是什么？如何实现异步迭代器？**

A：

```python
# async with：异步 Context Manager
class AsyncMqttSession:
    async def __aenter__(self):
        await asyncio.sleep(0)  # 异步连接
        self.client = await connect_mqtt()
        return self.client
    
    async def __aexit__(self, exc_type, exc_val, exc_tb):
        await self.client.disconnect()  # 异步断开

async def main():
    async with AsyncMqttSession() as client:
        await client.publish("topic", "data")

# async for：异步迭代器
class SensorStream:
    def __aiter__(self):
        return self
    
    async def __anext__(self):
        data = await read_next_sensor_data()
        if data is None:
            raise StopAsyncIteration
        return data

async def process_stream():
    async for sensor_data in SensorStream():
        await process(sensor_data)

# 用 async generator 简化
async def sensor_stream():
    while True:
        data = await mqtt_queue.get()
        if data is None:
            return
        yield data  # async generator 的 yield

async def main():
    async for data in sensor_stream():
        await process(data)
```

---

**Q15：什么是 Python 的 `__init_subclass__` 和元类（Metaclass）？在插件系统中如何应用？**

A：

```python
# __init_subclass__（Python 3.6+）：子类被定义时自动调用
class ControlPlugin:
    _registry = {}
    
    def __init_subclass__(cls, plugin_name: str, **kwargs):
        super().__init_subclass__(**kwargs)
        ControlPlugin._registry[plugin_name] = cls  # 自动注册

# 定义插件（自动注册，无需手动调用 register()）
class WaterPlugin(ControlPlugin, plugin_name="watering"):
    async def execute(self, amount_ml: int): ...

class FertilizerPlugin(ControlPlugin, plugin_name="fertilizer"):
    async def execute(self, amount_g: int): ...

# 使用
plugin_cls = ControlPlugin._registry["watering"]
plugin = plugin_cls()
await plugin.execute(200)
```

**和 C++ pluginlib 的对比**：pluginlib 通过 XML + `PLUGINLIB_EXPORT_CLASS` 宏注册，运行时 `dlopen` 加载；Python `__init_subclass__` 在类定义时自动注册，更简洁，无需外部文件。

---

**Q16：Python 的 `typing.Protocol` 如何实现结构化子类型（Duck Typing + 静态检查）？**

A：

```python
from typing import Protocol, runtime_checkable

# Protocol：定义接口（不需要继承）
@runtime_checkable
class Actuator(Protocol):
    async def execute(self, value: float) -> bool: ...
    def is_available(self) -> bool: ...

# 实现类（无需显式继承 Actuator）
class WaterPump:
    async def execute(self, value: float) -> bool:
        return await self._pump.run(value)
    def is_available(self) -> bool:
        return self._pump.status == "ready"

# mypy 会检查 WaterPump 是否满足 Actuator Protocol
def control_device(actuator: Actuator, value: float):  # 类型注解接受任何满足协议的类型
    if actuator.is_available():
        asyncio.create_task(actuator.execute(value))

pump = WaterPump()
control_device(pump, 200.0)  # OK：WaterPump 满足 Actuator Protocol

# 运行时检查
isinstance(pump, Actuator)  # True（@runtime_checkable 才支持）
```

**等价于 C++ 概念（Concepts）**：C++20 Concepts 约束模板参数，Protocol 约束函数参数类型。

---

**Q17：如何用 Python 实现一个简单的 HTTP 长轮询（Long Polling）端点？**

A：

```python
from fastapi import FastAPI
import asyncio

app = FastAPI()
_latest_detection: dict = {}
_detection_event = asyncio.Event()

@app.get("/api/detection/latest")
async def get_latest_detection(timeout: float = 30.0):
    """长轮询：有新检测结果时立即返回，否则等待最多 30s"""
    try:
        await asyncio.wait_for(_detection_event.wait(), timeout=timeout)
        _detection_event.clear()  # 重置事件，下次需要重新触发
        return _latest_detection
    except asyncio.TimeoutError:
        return {"status": "no_update", "timeout": True}

# RKNN 推理完成后触发
async def on_detection_result(result: dict):
    global _latest_detection
    _latest_detection = result
    _detection_event.set()  # 唤醒所有等待的长轮询请求
```

**长轮询 vs WebSocket**：长轮询用标准 HTTP，兼容性好，但每次都重建连接；WebSocket 持久连接，延迟更低，复杂性更高。

---

**Q18：什么是 pydantic 的数据验证？在 FastAPI 中如何防止注入攻击？**

A：

```python
from pydantic import BaseModel, Field, validator
from typing import Literal

class SensorDataRequest(BaseModel):
    device_id: str = Field(..., regex=r'^[a-zA-Z0-9_-]{1,32}$')  # 限制字符集
    temperature: float = Field(..., ge=-50.0, le=85.0)  # 范围限制
    humidity: float = Field(..., ge=0.0, le=100.0)
    sensor_type: Literal["AHT20", "DHT22", "SHT31"]  # 枚举限制
    
    @validator('device_id')
    def validate_device_id(cls, v):
        # 额外检查：不允许 SQL 关键字
        forbidden = ['select', 'insert', 'drop', 'delete', '--', ';']
        if any(kw in v.lower() for kw in forbidden):
            raise ValueError('Invalid device_id')
        return v

@app.post("/api/sensor")
async def receive_sensor_data(data: SensorDataRequest):
    # data 已经过 Pydantic 验证，device_id 不含注入字符
    await db.insert(device_id=data.device_id, temp=data.temperature)
```

**防止 SQL 注入**：使用参数化查询（`await db.execute("SELECT * WHERE id = $1", [data.device_id])`），不拼接 SQL 字符串。

---

**Q19：什么是 Python 的 `asyncio.gather` 和 `asyncio.wait`？如何用于并发推理？**

A：

```python
# asyncio.gather：并发运行多个协程，等待全部完成，返回结果列表
results = await asyncio.gather(
    infer_disease(frame_0),
    infer_growth(frame_0),
    read_sensor_data(),
)
# results = [disease_result, growth_result, sensor_data]

# 错误处理：默认任一协程异常，gather 立即抛出
# return_exceptions=True：把异常作为结果返回，不中断其他协程
results = await asyncio.gather(
    infer_disease(frame), read_sensor_data(),
    return_exceptions=True  # 异常不传播
)
for r in results:
    if isinstance(r, Exception):
        logger.error(f"Task failed: {r}")

# asyncio.wait：更细粒度控制
tasks = {asyncio.create_task(coro) for coro in coros}
done, pending = await asyncio.wait(tasks, timeout=5.0)
# done：5s内完成的任务集合；pending：未完成的任务集合
for task in pending:
    task.cancel()  # 超时的任务取消
```

---

**Q20：什么是 Python 的 `functools.lru_cache`？在哪些场景会用到？**

A：`lru_cache` 是函数记忆化（Memoization）装饰器，把函数结果缓存到字典：

```python
import functools

@functools.lru_cache(maxsize=128)  # 最多缓存 128 个不同输入的结果
def load_rknn_model(model_path: str):
    """加载 RKNN 模型（慢操作，缓存结果）"""
    rknn = RKNNLite()
    rknn.load_rknn(model_path)
    rknn.init_runtime()
    return rknn

# 第一次调用：真正加载（耗时）
m1 = load_rknn_model('./yolov5s.rknn')
# 第二次调用相同路径：直接返回缓存结果（瞬间）
m2 = load_rknn_model('./yolov5s.rknn')
assert m1 is m2  # True，同一对象

# cache_info() 查看缓存统计
print(load_rknn_model.cache_info())  # CacheInfo(hits=1, misses=1, maxsize=128, currsize=1)
```

**注意**：缓存的键是函数的所有参数，要求参数**可哈希**（可以用作字典键）。列表、字典等不可哈希，不能作为 `lru_cache` 的参数。

---

**Q21：如何在 Python 中实现类型安全的配置加载？**

A：

```python
# config.py
from pydantic import BaseSettings, Field
import os

class AppConfig(BaseSettings):
    mqtt_broker_host: str = Field("localhost", env="MQTT_BROKER_HOST")
    mqtt_broker_port: int = Field(1883, env="MQTT_BROKER_PORT")
    rknn_model_path: str = Field("./model.rknn", env="RKNN_MODEL_PATH")
    inference_confidence: float = Field(0.5, ge=0.0, le=1.0)
    log_level: str = Field("INFO", regex="^(DEBUG|INFO|WARN|ERROR)$")
    
    class Config:
        env_file = ".env"  # 从 .env 文件加载（开发环境）
        # 生产环境通过环境变量覆盖

# 使用（单例）
config = AppConfig()

# docker-compose.yml 中传入配置
# environment:
#   - MQTT_BROKER_HOST=mosquitto
#   - RKNN_MODEL_PATH=/models/yolov5s_int8.rknn
```

**和 C++ 配置加载的对比**：C++ 通常用 yaml-cpp 解析 YAML，需要手动类型转换；Pydantic BaseSettings 自动从环境变量读取并进行类型转换和验证，更安全。

---

**Q22：Python 的 `__repr__` 和 `__str__` 有什么区别？调试嵌入式问题时如何利用？**

A：

```python
class SensorData:
    def __init__(self, temp, humi, ts):
        self.temperature = temp
        self.humidity = humi
        self.timestamp = ts
    
    def __repr__(self):
        # repr：供开发者看，应该是可以重建对象的表达式
        return f"SensorData(temperature={self.temperature!r}, humidity={self.humidity!r}, timestamp={self.timestamp!r})"
    
    def __str__(self):
        # str：供用户看，可读性优先
        return f"T={self.temperature:.1f}°C H={self.humidity:.1f}% @ {self.timestamp}"

d = SensorData(25.5, 60.3, 1700000000)
repr(d)  # "SensorData(temperature=25.5, humidity=60.3, timestamp=1700000000)"
str(d)   # "T=25.5°C H=60.3% @ 1700000000"
print(d) # 调用 __str__
[d]      # 列表中的元素显示调用 __repr__
```

**调试应用**：在 FastAPI 日志中，异常追踪会打印对象的 `repr`，确保 `repr` 包含足够的调试信息（如时间戳、设备 ID）。

---

**Q23：Python 的生成器（Generator）和 asyncio 有什么关系？**

A：Python 协程是基于生成器实现的：

```python
# 普通生成器（同步）
def count_up():
    yield 1
    yield 2
    yield 3

gen = count_up()
next(gen)  # 1（暂停在 yield 1）
next(gen)  # 2（暂停在 yield 2）

# 协程（异步生成器）
async def read_sensor_stream():
    while True:
        data = await mqtt_queue.get()  # 暂停点（类似 yield）
        yield data                      # 产出数据

# CPython 内部：
# 1. async def 创建"协程对象"（本质是特殊生成器）
# 2. await 等价于 yield（把控制权交给事件循环）
# 3. asyncio 调用 coroutine.send(result) 恢复协程
```

**历史背景**：Python 3.4 的 asyncio 用 `@asyncio.coroutine` + `yield from`；Python 3.5 引入 `async/await` 语法糖，底层机制相同。

---

**Q24：什么是 Python 的 `weakref`？在本项目哪些地方适合使用？**

A：`weakref.ref(obj)` 创建弱引用，不增加引用计数，当对象被正常删除后，弱引用返回 `None`：

```python
import weakref

class InferenceSession:
    def __init__(self, rknn_model):
        self._model_ref = weakref.ref(rknn_model)  # 弱引用，不阻止 model 被释放
    
    def infer(self, img):
        model = self._model_ref()  # 取出引用（可能为 None）
        if model is None:
            raise RuntimeError("RKNN model has been released")
        return model.inference([img])

# 解决循环引用：
# MqttClient 持有 SensorProcessor 的引用
# SensorProcessor 反过来持有 MqttClient 的弱引用 → 无循环
class SensorProcessor:
    def __init__(self, mqtt_client):
        self._mqtt = weakref.ref(mqtt_client)  # 弱引用打破循环

# weakref.WeakValueDictionary：值是弱引用，key 存在但 value 已 GC 时自动移除
model_cache = weakref.WeakValueDictionary()
model_cache['yolov5s'] = rknn_model
# 当 rknn_model 没有强引用时，自动从 cache 中移除
```

---

**Q25：FastAPI 的依赖注入（Dependency Injection）是什么？如何复用数据库连接？**

A：

```python
from fastapi import FastAPI, Depends
import asyncpg

app = FastAPI()

# 全局连接池（应用启动时创建）
_pool: asyncpg.Pool = None

@app.on_event("startup")
async def startup():
    global _pool
    _pool = await asyncpg.create_pool(dsn="postgresql://user:pass@db/garden")

@app.on_event("shutdown")
async def shutdown():
    await _pool.close()

# 依赖：每个请求从连接池取一个连接，请求结束自动归还
async def get_db_conn() -> asyncpg.Connection:
    async with _pool.acquire() as conn:
        yield conn  # yield = 请求处理函数执行完毕后，才归还连接

# 路由：自动注入数据库连接
@app.get("/api/sensors/{device_id}")
async def get_sensor_history(
    device_id: str,
    conn: asyncpg.Connection = Depends(get_db_conn)  # 自动注入
):
    rows = await conn.fetch("SELECT * FROM sensors WHERE device_id = $1", device_id)
    return rows
```

---

**Q26：什么是 Python 的 `contextlib.AsyncExitStack`？在复杂资源管理中有什么用？**

A：`AsyncExitStack` 动态管理任意数量的异步上下文管理器：

```python
from contextlib import AsyncExitStack

class GardenSystem:
    async def startup(self):
        async with AsyncExitStack() as stack:
            # 动态注册任意数量的资源
            self.mqtt = await stack.enter_async_context(AsyncMqttSession("broker", 1883))
            self.db   = await stack.enter_async_context(AsyncDatabase("postgresql://..."))
            self.rknn = await stack.enter_async_context(AsyncRKNNSession("model.rknn"))
            
            # 注册普通清理函数
            stack.callback(self.close_v4l2)
            
            # 把 ExitStack 的控制权转移到 self（延长生命周期）
            self._stack = stack.pop_all()
    
    async def shutdown(self):
        await self._stack.aclose()  # 按注册逆序关闭所有资源（LIFO）
```

**应用价值**：当资源数量在运行时确定（如根据配置动态加载插件），或需要统一处理多个资源的异常，`AsyncExitStack` 比嵌套 `async with` 更简洁。

---

**Q27：Python 的 `abc.ABC` 抽象基类如何强制子类实现接口？**

A：

```python
from abc import ABC, abstractmethod

class SensorDriver(ABC):
    """传感器驱动抽象基类"""
    
    @abstractmethod
    async def read(self) -> dict:
        """读取传感器数据，子类必须实现"""
        ...
    
    @abstractmethod
    def get_device_id(self) -> str:
        """返回设备唯一标识"""
        ...
    
    # 非抽象方法（子类可以继承或重写）
    async def read_with_retry(self, retries: int = 3) -> dict:
        for i in range(retries):
            try:
                return await self.read()
            except IOError as e:
                if i == retries - 1:
                    raise
                await asyncio.sleep(0.1)

# 未实现抽象方法 → 实例化时 TypeError
class AHT20Driver(SensorDriver):
    async def read(self) -> dict:  # 必须实现
        return {"temp": 25.0, "humi": 60.0}
    
    def get_device_id(self) -> str:  # 必须实现
        return "aht20_001"

# SensorDriver()  # TypeError: Can't instantiate abstract class
AHT20Driver()      # OK
```

**和 C++ 纯虚函数的对比**：`@abstractmethod` ≈ C++ 的 `= 0`（纯虚函数）。Python 是运行时检查，C++ 是编译时检查。

---

**Q28：什么是 Python 的描述符（Descriptor）协议？`property` 是如何实现的？**

A：描述符：实现了 `__get__`/`__set__`/`__delete__` 的类：

```python
# property 的原理：就是一个描述符
class temperature_property:
    def __get__(self, obj, objtype=None):
        return obj._temperature
    
    def __set__(self, obj, value):
        if not -50 <= value <= 85:
            raise ValueError(f"Temperature {value} out of range [-50, 85]")
        obj._temperature = value

class SensorData:
    temperature = temperature_property()  # 类级别的描述符
    
    def __init__(self, temp):
        self.temperature = temp  # 触发 __set__

# 等价的 @property 写法
class SensorData:
    @property
    def temperature(self) -> float:  # __get__
        return self._temperature
    
    @temperature.setter
    def temperature(self, value: float):  # __set__
        if not -50 <= value <= 85:
            raise ValueError(...)
        self._temperature = value
```

**和 C++ 的对比**：C++ 通过私有成员 + getter/setter 函数（`get_temperature()`/`set_temperature(v)`）实现相同功能，Python `@property` 让调用语法更自然（`d.temperature = 25.0` 而不是 `d.set_temperature(25.0)`）。

---

**Q29：如何用 Python 实现一个简单的事件总线（Event Bus）用于模块解耦？**

A：

```python
import asyncio
from collections import defaultdict
from typing import Callable, Any

class AsyncEventBus:
    def __init__(self):
        self._handlers: dict[str, list[Callable]] = defaultdict(list)
    
    def subscribe(self, event: str, handler: Callable):
        """订阅事件"""
        self._handlers[event].append(handler)
    
    async def publish(self, event: str, data: Any = None):
        """发布事件，并发调用所有订阅者"""
        handlers = self._handlers.get(event, [])
        if handlers:
            await asyncio.gather(*[h(data) for h in handlers])

# 使用（模块间解耦）
bus = AsyncEventBus()

# RKNN 推理服务订阅摄像头帧事件
bus.subscribe("camera.frame", async lambda frame: await infer_disease(frame))

# 数据记录器订阅检测结果事件
bus.subscribe("detection.result", async lambda r: await db.save(r))

# MQTT 服务订阅检测结果事件
bus.subscribe("detection.result", async lambda r: await mqtt.publish("garden/detection", r))

# 发布事件（解耦：摄像头模块不知道谁在监听）
await bus.publish("camera.frame", new_frame)
await bus.publish("detection.result", {"class": "powdery_mildew", "confidence": 0.92})
```

---

**Q30：Python 的 `logging` 模块如何配置结构化日志？和 print 调试有什么区别？**

A：

```python
import logging
import json
from datetime import datetime

# 自定义 JSON 格式 Handler（结构化日志，方便 ELK/Grafana 等工具解析）
class JsonFormatter(logging.Formatter):
    def format(self, record: logging.LogRecord) -> str:
        return json.dumps({
            "timestamp": datetime.utcnow().isoformat(),
            "level": record.levelname,
            "module": record.module,
            "message": record.getMessage(),
            "extra": getattr(record, 'extra', {})
        })

# 配置
logger = logging.getLogger("garden_system")
handler = logging.StreamHandler()
handler.setFormatter(JsonFormatter())
logger.addHandler(handler)
logger.setLevel(logging.INFO)

# 使用
logger.info("Inference completed",
            extra={"latency_ms": 35, "class": "healthy", "confidence": 0.92})
# 输出：{"timestamp": "2024-01-01T00:00:00", "level": "INFO", ...}
```

**print vs logging**：
- `print`：无时间戳、无级别、无模块信息、不能按级别过滤、不能重定向到文件
- `logging`：结构化、可配置级别过滤、可同时输出到多个目标（控制台+文件+远程）

---

**Q31：Python 的 `asyncio.Semaphore` 如何限制并发推理数量？**

A：`asyncio.Semaphore` 限制同时运行的协程数量（非线程）：

```python
# 限制并发推理：同时最多 2 个推理任务（NPU 资源有限）
_infer_semaphore = asyncio.Semaphore(2)

async def infer_with_limit(img: np.ndarray):
    async with _infer_semaphore:  # 获取信号量（超过 2 个时等待）
        result = await loop.run_in_executor(executor, rknn_infer, img)
    return result

# 测试并发限制
tasks = [infer_with_limit(img) for img in images]
results = await asyncio.gather(*tasks)  # 最多 2 个同时推理，其余等待

# Semaphore vs Mutex（asyncio.Lock）：
# Lock = Semaphore(1)，Lock 只允许 1 个协程进入
# Semaphore(n) 允许 n 个协程同时进入
```

---

**Q32：Docker 多阶段构建（Multi-stage Build）如何减少镜像体积？**

A：

```dockerfile
# 阶段1：构建环境（包含编译工具，体积大）
FROM python:3.11-slim AS builder
WORKDIR /app

# 安装编译依赖
RUN apt-get install -y gcc libffi-dev
COPY requirements.txt .
# 把依赖安装到指定目录
RUN pip install --target=/app/deps -r requirements.txt

# 阶段2：运行环境（只包含运行时，体积小）
FROM python:3.11-slim AS runtime
WORKDIR /app

# 只从 builder 阶段复制编译产物（不复制工具链）
COPY --from=builder /app/deps /app/deps
COPY . .

ENV PYTHONPATH=/app/deps
CMD ["python", "main.py"]
```

**体积对比**：
- 单阶段（包含 gcc/libffi 等构建工具）：约 800MB
- 多阶段（只有运行时）：约 200MB

**本项目价值**：RKNN SDK 的 Python wheel 需要编译，多阶段构建避免把 gcc 等打包进生产镜像。

---

**Q33：什么是 OpenTelemetry？如何在本项目的 FastAPI 服务中集成链路追踪？**

A：OpenTelemetry：开源可观测性框架，标准化收集 Traces/Metrics/Logs：

```python
from opentelemetry import trace
from opentelemetry.sdk.trace import TracerProvider
from opentelemetry.instrumentation.fastapi import FastAPIInstrumentor

# 初始化追踪
provider = TracerProvider()
trace.set_tracer_provider(provider)

# 自动 instrumentation：FastAPI 每个请求自动创建 Span
FastAPIInstrumentor.instrument_app(app)

tracer = trace.get_tracer("garden_system")

@app.get("/api/detect")
async def detect_plant():
    # 手动创建子 Span（追踪推理耗时）
    with tracer.start_as_current_span("rknn_inference") as span:
        span.set_attribute("model", "yolov5s_int8")
        result = await infer_async(frame)
        span.set_attribute("latency_ms", result.latency)
    return result
```

**本项目价值**：监控端到端延迟（MQTT 消息接收 → V4L2 采集 → RKNN 推理 → 结果发布），快速定位性能瓶颈。

---

**Q34：C/C++ 的 `volatile` 关键字在 Python 中有什么等价物？**

A：`volatile` 在 C/C++ 中告诉编译器"每次都从内存读取，不要缓存到寄存器"，用于硬件寄存器访问或多线程共享变量。

**Python 中没有 volatile 的必要**：
- Python 的 GIL 确保对象引用的原子性（赋值操作在字节码层面是原子的）
- Python 对象没有"寄存器缓存"问题（Python 运行在虚拟机上，不直接映射到 CPU 寄存器）

**Python 多线程共享变量的正确做法**：
```python
import threading

_sensor_value = 0.0
_lock = threading.Lock()

def update_sensor(v: float):
    global _sensor_value
    with _lock:
        _sensor_value = v  # 互斥锁保护，而非 volatile

# asyncio 中更简单：单线程，无竞争，直接赋值
_latest_frame = None  # asyncio 协程中直接读写，天然安全（单线程）
```

---

**Q35：Python 的 `__enter__`/`__exit__` 与异步的 `__aenter__`/`__aexit__` 在本项目的具体应用？**

A：

```python
# RKNN 推理 Session：同步 Context Manager（RKNN init/release 是同步的）
class RKNNSession:
    def __init__(self, model_path: str):
        self.model_path = model_path
        self.rknn = None
    
    def __enter__(self) -> 'RKNNSession':
        self.rknn = RKNNLite()
        self.rknn.load_rknn(self.model_path)
        self.rknn.init_runtime(core_mask=RKNNLite.NPU_CORE_0)
        return self
    
    def __exit__(self, exc_type, exc_val, exc_tb):
        if self.rknn:
            self.rknn.release()
        return False  # 不吞掉异常

# 数据库连接：异步 Context Manager（asyncpg 是异步的）
class DatabaseSession:
    async def __aenter__(self):
        self.conn = await asyncpg.connect("postgresql://...")
        return self.conn
    
    async def __aexit__(self, exc_type, exc_val, exc_tb):
        if exc_type:
            await self.conn.execute("ROLLBACK")
        await self.conn.close()
        return False

# 使用
with RKNNSession("./model.rknn") as session:
    result = session.rknn.inference([img])

async def save_detection():
    async with DatabaseSession() as db:
        await db.execute("INSERT INTO detections ...")
```

---

**Q36：Python 的 `enum.Enum` 和 C++ 的 `enum class` 有什么异同？**

A：

```python
# Python Enum
from enum import Enum, IntEnum

class PlantStatus(Enum):
    HEALTHY   = "healthy"
    DISEASED  = "diseased"
    UNKNOWN   = "unknown"

class ControlCommand(IntEnum):  # IntEnum：可以和 int 比较
    WATER     = 1
    FERTILIZE = 2
    STOP      = 3

# 访问
PlantStatus.HEALTHY.value    # "healthy"
PlantStatus.HEALTHY.name     # "HEALTHY"
PlantStatus("healthy")       # PlantStatus.HEALTHY（反向查找）
list(PlantStatus)            # [HEALTHY, DISEASED, UNKNOWN]（可迭代）

ControlCommand.WATER == 1    # True（IntEnum 可与 int 比较）
```

```cpp
// C++ enum class
enum class PlantStatus { HEALTHY, DISEASED, UNKNOWN };
enum class ControlCmd : uint8_t { WATER = 1, FERTILIZE = 2, STOP = 3 };

// 不能隐式转换为 int（需要 static_cast）
static_cast<uint8_t>(ControlCmd::WATER) == 1  // true
// ControlCmd::WATER == 1  // 编译错误（类型安全）
```

**主要差异**：Python Enum 可以有方法（`def`），值可以是任意类型（字符串、元组等）；C++ `enum class` 值只能是整型，但类型检查更严格。

---

**Q37：Python 的 `typing.NamedTuple` 和 `dataclass` 的区别是什么？**

A：

```python
from typing import NamedTuple
from dataclasses import dataclass

# NamedTuple：不可变（继承自 tuple），可解包，有索引访问
class DetectionResult(NamedTuple):
    class_name: str
    confidence: float
    bbox: tuple[int, int, int, int]

r = DetectionResult("powdery_mildew", 0.92, (100, 100, 200, 200))
r.class_name          # "powdery_mildew"
name, conf, box = r   # 元组解包
r[0]                  # "powdery_mildew"（索引访问）
r.confidence = 0.95   # AttributeError！不可变

# dataclass：可变（除非 frozen=True），不支持索引访问
@dataclass
class DetectionResult:
    class_name: str
    confidence: float
    bbox: tuple

r = DetectionResult("powdery_mildew", 0.92, (100, 100, 200, 200))
r.confidence = 0.95   # OK，可修改
```

**本项目选择**：检测结果在处理管道中传递，不需要修改，用 `NamedTuple` 确保数据不被意外修改，且可以直接解包。

---

**Q38：如何用 Python 实现带超时的缓存（TTL Cache）？**

A：

```python
import time
from functools import wraps
from typing import Any

class TTLCache:
    """带过期时间的缓存"""
    def __init__(self, ttl_seconds: float = 60.0, max_size: int = 100):
        self._cache: dict[str, tuple[Any, float]] = {}
        self._ttl = ttl_seconds
        self._max_size = max_size
    
    def get(self, key: str) -> Any | None:
        if key in self._cache:
            value, expire_at = self._cache[key]
            if time.monotonic() < expire_at:
                return value
            del self._cache[key]  # 过期删除
        return None
    
    def set(self, key: str, value: Any):
        if len(self._cache) >= self._max_size:
            # 简单清理：删除最早过期的条目
            oldest = min(self._cache.items(), key=lambda x: x[1][1])
            del self._cache[oldest[0]]
        self._cache[key] = (value, time.monotonic() + self._ttl)

# 本项目应用：缓存传感器数据（避免数据库频繁查询）
sensor_cache = TTLCache(ttl_seconds=30.0)  # 30s 内同一设备不重复查询数据库

async def get_sensor_data(device_id: str):
    if cached := sensor_cache.get(device_id):
        return cached
    data = await db.fetch("SELECT * FROM sensors WHERE device_id = $1", device_id)
    sensor_cache.set(device_id, data)
    return data
```

---

**Q39：Python 的 `inspect` 模块有什么用途？FastAPI 如何用它实现依赖注入？**

A：`inspect` 模块允许在运行时检查对象的源代码、参数签名等：

```python
import inspect

async def get_db(): ...
async def get_user(db = Depends(get_db)): ...

# FastAPI 内部原理：检查函数签名，发现依赖
sig = inspect.signature(get_user)
for name, param in sig.parameters.items():
    if isinstance(param.default, Depends):
        dep_fn = param.default.dependency
        # 递归解析依赖，构建依赖树
        dep_result = await resolve(dep_fn)
        kwargs[name] = dep_result

# 其他应用
import inspect

def auto_log(func):
    """装饰器：自动记录函数调用的参数"""
    @wraps(func)
    async def wrapper(*args, **kwargs):
        sig = inspect.signature(func)
        bound = sig.bind(*args, **kwargs)
        logger.info(f"Calling {func.__name__} with {bound.arguments}")
        return await func(*args, **kwargs)
    return wrapper
```

---

**Q40：如何在 Python 服务中实现优雅退出（Graceful Shutdown）？**

A：

```python
import asyncio
import signal

class GardenServer:
    def __init__(self):
        self._shutdown = asyncio.Event()
        self._tasks: list[asyncio.Task] = []
    
    async def start(self):
        # 注册信号处理（SIGTERM = Docker/K8s 停止信号，SIGINT = Ctrl+C）
        loop = asyncio.get_event_loop()
        loop.add_signal_handler(signal.SIGTERM, self._handle_shutdown)
        loop.add_signal_handler(signal.SIGINT,  self._handle_shutdown)
        
        # 启动后台任务
        self._tasks = [
            asyncio.create_task(self.mqtt_listener()),
            asyncio.create_task(self.inference_worker()),
            asyncio.create_task(self.data_saver()),
        ]
        
        # 等待停止信号
        await self._shutdown.wait()
        
        # 优雅停止：给任务最多 10s 完成当前工作
        for task in self._tasks:
            task.cancel()
        await asyncio.gather(*self._tasks, return_exceptions=True)
        
        # 清理资源
        await self.rknn_session.release()
        await self.db_pool.close()
        logger.info("Server shutdown complete")
    
    def _handle_shutdown(self):
        logger.info("Shutdown signal received")
        self._shutdown.set()
```

---

**Q41：Python 的 `asyncio.shield` 有什么用？如何防止任务被取消？**

A：

```python
# 问题：inference 任务被取消时，RKNN 推理可能处于中间状态（NPU 资源未释放）
async def unsafe_infer():
    result = await asyncio.wait_for(infer_async(img), timeout=5.0)
    # 如果 wait_for 超时 → 取消 infer_async → RKNN 状态异常！

# asyncio.shield：保护关键操作不被取消
async def safe_infer():
    try:
        # shield 让 infer_async 继续运行，即使外层 wait_for 超时
        result = await asyncio.wait_for(
            asyncio.shield(infer_async(img)),  # shield 保护内部
            timeout=5.0
        )
        return result
    except asyncio.TimeoutError:
        # infer_async 仍在运行（只是外层超时了），等待它完成
        logger.warning("Inference timeout, waiting for completion...")
        result = await infer_async_task  # 等待真正完成
        return result
```

---

**Q42：如何用 Python 的 `subprocess` 模块安全地调用外部命令？**

A：

```python
import subprocess
import shlex

# 不安全：shell=True + 用户输入（命令注入风险）
device_id = user_input  # 可能是 "cam0; rm -rf /"
subprocess.run(f"v4l2-ctl -d /dev/{device_id} --list-formats", shell=True)  # 危险！

# 安全：参数列表 + 不用 shell=True
def get_camera_formats(device: str) -> str:
    # 验证 device 格式（只允许 video0~video9 格式）
    import re
    if not re.match(r'^video\d+$', device):
        raise ValueError(f"Invalid device name: {device}")
    
    result = subprocess.run(
        ["v4l2-ctl", "-d", f"/dev/{device}", "--list-formats"],
        capture_output=True,    # 捕获 stdout/stderr
        text=True,              # 输出为字符串
        timeout=5,              # 超时保护
        check=True              # 非 0 返回码抛出 CalledProcessError
    )
    return result.stdout

# 或用 shlex.split 解析命令字符串（不用 shell=True）
cmd = "v4l2-ctl -d /dev/video0 --list-formats"
subprocess.run(shlex.split(cmd))  # shlex 正确处理引号和空格
```

---

**Q43：什么是 Python 的 `__future__` 模块？`annotations` 导入有什么用？**

A：

```python
# 不导入 __future__.annotations（Python 3.9 前）
class Node:
    def next(self) -> 'Node':  # 前向引用必须用字符串
        ...

# 导入 from __future__ import annotations（Python 3.10 前的方法）
from __future__ import annotations

class Node:
    def next(self) -> Node:  # 不需要引号（延迟求值）
        ...
    
    def data(self) -> list[int]:  # Python 3.10+ 才支持，3.7+ 有 __future__.annotations 也可用
        ...

# Python 3.10+：natively 支持，不需要 __future__
```

**`from __future__ import annotations` 的原理**：把所有注解变为字符串（延迟求值，不在定义时求值），解决前向引用和类型循环依赖问题。Python 3.11+ 计划默认行为，3.12 回退（争议）。

---

**Q44：Python 的 `contextlib.suppress` 和异常处理有什么区别？**

A：

```python
from contextlib import suppress

# 传统方式：try/except 捕获并忽略特定异常
try:
    mqtt_client.disconnect()
except Exception:
    pass  # 不关心异常

# suppress：语义更清晰，明确表示"预期这些异常可能发生，忽略它们"
with suppress(ConnectionError, TimeoutError):
    await mqtt_client.disconnect()

# 等价但更清晰的意图

# 数据库清理时忽略"记录不存在"错误
with suppress(asyncpg.exceptions.NoDataFoundError):
    await db.execute("DELETE FROM temp_data WHERE created_at < $1", cutoff)
```

**注意**：`suppress` 不应过度使用，容易隐藏真正的错误。只在**确实预期且可以安全忽略**的异常上使用。

---

**Q45：什么是 Python 的 `__all__`？在模块设计中有什么作用？**

A：`__all__` 控制 `from module import *` 时导出的名称列表：

```python
# garden_system/sensor.py
__all__ = ['AHT20Driver', 'SensorData', 'read_sensor']  # 公开接口

class AHT20Driver:  # 公开（在 __all__ 中）
    ...

class _I2CHelper:   # 私有（不在 __all__ 中，以 _ 开头）
    ...

def read_sensor():  # 公开
    ...

def _raw_read():    # 私有（不在 __all__ 中）
    ...

# 用户
from garden_system.sensor import *
# 只导入 AHT20Driver, SensorData, read_sensor（忽略 _I2CHelper, _raw_read）
```

**和 C++ 的对比**：C++ 用 `private`/`protected` 关键字（编译器强制）；Python 用命名约定（`_` 前缀）+ `__all__`（文档化约定，非强制）。IDE 和 linter 通常遵守但不强制。

---

**Q46：如何用 Python 的 `struct` 模块解析二进制协议（如 MQTT 消息中的传感器数据帧）？**

A：

```python
import struct

# Hi3861 发送的二进制 MQTT payload（自定义协议节省带宽）
# 格式：[device_id(4B uint32)] [temperature(4B float)] [humidity(4B float)] [timestamp(8B uint64)]
# 总计：20 字节（对比 JSON "{"temp":25.5,"humi":60.0}" 约 25 字节）

PAYLOAD_FORMAT = '>IffQ'  # > = big-endian, I = uint32, f = float, f = float, Q = uint64
PAYLOAD_SIZE = struct.calcsize(PAYLOAD_FORMAT)  # 20

def parse_sensor_payload(data: bytes) -> dict:
    if len(data) < PAYLOAD_SIZE:
        raise ValueError(f"Payload too short: {len(data)} < {PAYLOAD_SIZE}")
    device_id, temperature, humidity, timestamp = struct.unpack(PAYLOAD_FORMAT, data[:PAYLOAD_SIZE])
    return {
        "device_id": f"hi3861_{device_id:04d}",
        "temperature": round(temperature, 2),
        "humidity": round(humidity, 2),
        "timestamp": timestamp
    }

# Hi3861 C 代码打包（对应）
# float temp = 25.5f; float humi = 60.0f; uint32_t id = 1; uint64_t ts = time(NULL);
# uint8_t payload[20];
# uint32_t id_be = htonl(id);
# memcpy(payload, &id_be, 4); ...
```

---

**Q47：什么是 Python 的 `__init__.py`？现代 Python 的 namespace packages 有什么变化？**

A：

```
garden_system/
    __init__.py          # 标记为 Python 包（package）
    sensor/
        __init__.py      # 子包
        aht20.py
        v4l2.py
    inference/
        __init__.py
        rknn_infer.py
```

**`__init__.py` 的作用**：
1. 标识目录为 Python 包（Python 3.3 前必须有）
2. 包级别的初始化代码
3. 控制 `from package import *` 的行为（设置 `__all__`）
4. 简化导入路径（在 `__init__.py` 中 re-export）

**Namespace Packages（Python 3.3+）**：
- 允许没有 `__init__.py` 的包（隐式命名空间包）
- 同一包可以分布在多个目录（如 `google.cloud.storage` 和 `google.cloud.compute` 分属不同库）

**本项目建议**：保留 `__init__.py`（明确包结构），在其中做常用子模块的 re-export：
```python
# garden_system/__init__.py
from .sensor.aht20 import AHT20Driver  # 简化调用方的导入路径
from .inference.rknn_infer import RKNNInferenceService
```

---

**Q48：如何在 Docker 容器中安全地管理敏感配置（API Key、数据库密码）？**

A：

**不安全的方式**：
```dockerfile
ENV DATABASE_PASSWORD=secret123  # 危险：会出现在镜像层历史中
```
```yaml
environment:
  - MQTT_PASSWORD=secret123  # 危险：明文出现在 docker-compose.yml（可能提交 Git）
```

**安全方式 1：Docker Secrets（Swarm/K8s）**：
```yaml
services:
  backend:
    secrets:
      - db_password
secrets:
  db_password:
    file: ./secrets/db_password.txt  # 只在 Swarm manager 节点上
```

**安全方式 2：`.env` 文件（开发环境，加入 .gitignore）**：
```bash
# .env（不提交 Git）
DATABASE_PASSWORD=secret123
MQTT_PASSWORD=garden_secret
```
```yaml
# docker-compose.yml
services:
  backend:
    env_file:
      - .env  # 从文件加载，不明文出现在 YAML 中
```

**安全方式 3：环境变量从外部注入（CI/CD 系统管理）**：
```bash
export DATABASE_PASSWORD=$(vault kv get -field=password secret/garden)
docker-compose up
```

---

**Q49：Python 的 `asyncio.TaskGroup`（Python 3.11）和 `gather` 有什么区别？**

A：

```python
# asyncio.gather（旧方式）：一个任务失败，默认立即传播异常，其他任务继续运行（可能浪费资源）
results = await asyncio.gather(
    task1(), task2(), task3(),
    return_exceptions=True  # 防止异常传播，但需要手动检查
)

# asyncio.TaskGroup（Python 3.11+，推荐）：结构化并发
async def process_all():
    async with asyncio.TaskGroup() as tg:
        t1 = tg.create_task(infer_disease(frame))
        t2 = tg.create_task(read_sensor_data())
        t3 = tg.create_task(check_actuator_status())
    # 退出 TaskGroup：等待所有任务完成
    # 如果任何任务抛出异常 → ExceptionGroup（取消其他任务，然后传播所有异常）

results = [t1.result(), t2.result(), t3.result()]
```

**TaskGroup 的优势**：
1. **结构化并发**：任务的生命周期与 `async with` 块绑定
2. **错误聚合**：收集所有任务的异常（`ExceptionGroup`），不会丢失其他任务的异常
3. **自动取消**：任一任务失败，立即取消其他任务（防止资源泄漏）

---

**Q50：如何系统地测试 Python asyncio 服务？pytest-asyncio 有什么特别之处？**

A：

```python
import pytest
import asyncio
from unittest.mock import AsyncMock, patch

# pytest-asyncio：让 pytest 支持 async 测试函数
@pytest.mark.asyncio
async def test_inference_pipeline():
    # Mock RKNN（避免真正加载模型）
    with patch('garden_system.inference.RKNNLite') as mock_rknn_cls:
        mock_rknn = AsyncMock()
        mock_rknn.inference.return_value = [[np.zeros((1, 25200, 11))]]
        mock_rknn_cls.return_value = mock_rknn
        
        service = InferenceService()
        result = await service.infer_async(np.zeros((640, 640, 3), dtype=np.uint8))
        
        assert result is not None
        mock_rknn.inference.assert_called_once()

# 测试 MQTT 消息处理
@pytest.mark.asyncio
async def test_sensor_data_processing():
    server = PlantMonitorServer()
    
    # 发布测试数据
    test_payload = json.dumps({"device_id": "test_001", "temperature": 25.5, "humidity": 60.0})
    await server.on_mqtt_message("garden/sensor/aht20", test_payload.encode())
    
    # 给事件循环一个机会处理
    await asyncio.sleep(0)
    
    # 验证队列中有数据
    assert not server.sensor_queue.empty()
    data = server.sensor_queue.get_nowait()
    assert data["temperature"] == 25.5

# conftest.py（共享 fixtures）
@pytest.fixture
async def mock_mqtt_client():
    client = AsyncMock()
    client.publish = AsyncMock()
    yield client
```
