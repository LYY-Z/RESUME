---
name: smart-plant-development
description: |
  智慧植物系统开发规范。用于修改 server.py、app.js 等组件；添加 TCP/WebSocket 通信功能；更新 UI 或 API 集成。
  覆盖内容：架构模式、数据流、线程/异步约定、通信协议、样式标准。
---

# 智慧植物系统 - 开发指南

为在 **Smart Plant System** 服务器和 Web 前端上工作的 AI agents 提供的快速参考。详细信息请参见相关文档。

## 1. 项目概述

**智慧植物系统** 是一个 IoT 植物养护平台，由以下部分组成：
- **服务器** (Python)：传感器数据汇聚中心、实时 WebSocket 广播、AI 对话、语音合成
- **Web 前端** (JavaScript)：实时监控仪表板、传感器监测、病虫害检测可视化、AI 聊天界面

详见 [服务器文档](./server/03_服务器开发.md) 和 [前端文档](./web_frontend/04_Web前端开发.md) 了解完整的架构和实现细节。

---

## 2. 服务器 (Python) 开发规范

**技术栈**: Python 3.8+、asyncio、websockets、pygame、requests  
**核心模块**: 查看 [服务器文档](./server/03_服务器开发.md) § 3 了解 Config、DataStore、HuaweiCloudAPI

### 2.1 架构规则

- **多线程 + asyncio 混合模式**: 
  - TCP 服务器线程（阻塞，端口 5000）：接收来自 Hi3861/RK3588 的传感器和检测数据
  - WebSocket 服务器（asyncio 事件循环，端口 8765）：向所有连接的客户端广播数据
  - 音乐播放线程（阻塞）：管理 pygame 音频播放
  - 外部 API 调用：通过 `run_in_executor()` 在线程中同步运行

- **数据流**:
  - Hi3861 传感器 → TCP → DataStore → WebSocket → 前端
  - RK3588 检测（图片 + JSON） → TCP → DataStore → WebSocket → 前端
  - 语音（WebM） → WebSocket → FFmpeg → 华为云 ASR → LLM → 华为云 TTS → WebSocket → 前端

### 2.2 配置与路径管理

- **必须使用绝对路径**: `os.path.join(BASE_DIR, "music")`，禁止使用相对路径
- **配置类**: 在 `Config` 类中集中管理所有硬编码值（API 密钥、主机、端口）
- **环境变量**: 使用 `python-dotenv` 从 `.env` 加载敏感数据
- **目录结构**:
  ```
  server/
  ├── server.py
  ├── requirements.txt
  ├── .env (密钥，不要提交到 git)
  ├── music/
  ├── data/
  │   └── images/
  └── logs/ (如果使用文件日志)
  ```

### 2.3 数据存储与线程安全

- **DataStore 类模式**: 
  - 对所有可变数据访问使用 `threading.Lock()`
  - 最小化锁的持有时间；避免在临界区内进行 I/O 操作
  - 使用 `with self.lock:` 上下文管理器包装访问

- **循环队列设计**: 每种数据类型（传感器/检测/聊天）只保留最近 1000 条记录
  - 防止长运行服务器的内存泄漏
  - 检查 `if len(self.sensor_data) > 1000:` 并截断到最后 1000 条

- **当前状态字段**: `current_sensor`、`current_detection` 存储最新数据以快速 WebSocket 广播

### 2.4 TCP 服务器协议

- **二进制数据包格式**（由 Hi3861、RK3588 使用）:
  ```
  头部: [data_type (uint32_LE)] [length (uint32_LE)]
  数据: JSON 或二进制数据（图片为 JPEG）
  ```
  - 类型 1: 传感器数据（JSON）
  - 类型 2: 检测数据（JPEG 图片头 + JSON）

- **解析方式**:
  - 读取 8 字节头部
  - 为数据内容分配缓冲区
  - 根据类型解析 JSON 或二进制

### 2.5 WebSocket 广播

- **消息格式**（全部基于文本的 JSON）:
  ```json
  {"type": "state_update", "data": {...}}
  {"type": "sensor_update", "data": {...}}
  {"type": "detection_update", "data": {...}}
  {"type": "chat_message", "data": {"user": "...", "ai": "..."}}
  {"type": "voice_recognized", "text": "..."}
  {"type": "music_status", "data": {...}}
  {"type": "agent_skip", "data": {"reason": "..."}}
  {"type": "system_status", "data": {"agent_enabled": true, "agent_mode": "langgraph", "db_connected": true}}
  ```

- **广播模式**:
  ```python
  async def broadcast(self, msg_dict):
      msg = json.dumps(msg_dict)
      await asyncio.gather(*[ws.send(msg) for ws in self.clients], return_exceptions=True)
  ```

- **二进制音频**: 通过 `ws.send(audio_bytes)` 发送前先包装为 Blob

### 2.6 外部 API 集成

- **华为云 API**（ASR、TTS、Token 管理）:
  - Token 刷新逻辑：每次请求前检查过期时间
  - 错误处理：记录日志并使用指数退避重试
  - 详见 [服务器文档 § 3.4](./server/03_服务器开发.md) 了解 Token/ASR/TTS 实现

- **智谱 AI（LLM 对话）**:
  - 在执行器中运行以避免阻塞事件循环：`await run_in_executor(None, func, args)`
  - 维持聊天历史上下文（通常最后 10 条消息）
  - 系统提示：植物拟人化（如"你是一个关心用户的植物，回应用户消息"）

### 2.7 日志记录

- **使用 `logging` 模块**（不要用 print）:
  ```python
  logger.info(f"包含上下文的消息")
  logger.error(f"错误: {e}")
  ```
- **日志格式**: 时间戳、级别、消息；流式输出到控制台（禁用文件日志以防止触发 Live Server 刷新）
- **避免记录敏感数据**（API 密钥、包含 PII 的用户消息）

### 2.8 常见陷阱

- ❌ Config 中使用相对路径 → 工作目录改变时文件找不到
- ❌ 缺少 `threading.Lock()` → 多线程代码中的竞态条件
- ❌ 在 asyncio 事件循环中长时间 I/O → 阻塞其他 WebSocket 客户端
- ❌ 列表无限增长 → 内存泄漏；始终截断到固定大小
- ❌ 代码中硬编码密钥 → 安全风险；使用 .env 代替

---

## 3. Web 前端 (JavaScript) 开发规范

**技术栈**: 原生 JavaScript（ES6+）、HTML5、CSS3、WebSocket API  
**核心文件**: [index.html](./web_frontend/index.html)、[app.js](./web_frontend/app.js)、[styles.css](./web_frontend/styles.css)

### 3.1 UI 设计语言

- **美学**: 赛博朋克霓虹主题（青色、电蓝色在深海蓝背景上）
- **CSS 变量**（定义在 `:root` 中）:
  ```css
  --primary-color: #00f3ff;       /* 亮青色 */
  --secondary-color: #0066ff;     /* 电蓝色 */
  --bg-color: #050a14;            /* 深海蓝 */
  --warning-color: #ff3333;       /* 红色警告 */
  --success-color: #33ff33;       /* 绿色成功 */
  ```
- **效果**: 扫描线、网格背景、发光文字阴影、动画进度条
- **响应式**: Flex 布局；移动优先媒体查询

### 3.2 DOM 结构与元素管理

- **集中式元素缓存**（在 `els` 对象中）:
  ```javascript
  const els = {
      temp: document.getElementById('temp'),
      moisture: document.getElementById('moisture'),
      chatHistory: document.getElementById('chat-history'),
      // ... 所有 UI 元素
  };
  ```
- **优点**: 避免重复的 DOM 查询；使用前 null 检查
- **模式**: `if (els.detectionImage) { ... }` 处理可选元素

### 3.3 WebSocket 通信

- **连接**:
  ```javascript
  const wsUrl = `ws://${wsHost}:${wsPort}`;
  ws = new WebSocket(wsUrl);
  ```
  - 断开时自动重连：`setTimeout(connectWebSocket, 3000)`
  - 处理二进制 Blob（音频）：`if (event.data instanceof Blob) { ... }`
  - 处理 JSON 文本：`JSON.parse(event.data)`

- **消息路由**（在 `handleMessage(msg)` 中）:
  - 按 `msg.type` 路由：`case 'sensor_update'`、`case 'detection_update'` 等
  - 根据类型更新相应的 UI 元素

- **发送**:
  ```javascript
  ws.send(JSON.stringify({type: 'chat', text: userInput}));
  ws.send(audioBlob);  // 二进制音频数据
  ```

### 3.4 实时数据更新

- **传感器数据显示**:
  - 解析 `msg.data`（温度、湿度、空气湿度、光照）
  - 更新文本：`els.temp.textContent = data.air_temp || '--'`
  - 更新进度条：`els.tempBar.style.width = '${Math.min(value * 2, 100)}%'`
  - 优雅地处理缺失数据：`|| '--'`

- **检测图片**:
  - 将最后的图片存储在 `lastImageBase64` 中以避免冗余的 DOM 更新
  - 仅在 `data.image_base64 !== lastImageBase64` 时更新 DOM
  - 显示为：`els.detectionImage.src = 'data:image/jpeg;base64,' + base64_string`

- **聊天历史**:
  - 将消息附加为 `<div class="message user">` 或 `<div class="message ai">`
  - 自动滚动到底部：`els.chatHistory.scrollTop = els.chatHistory.scrollHeight`
  - 限制可见历史（如仅显示最后 50 条消息）以避免 DOM 臃肿

### 3.5 语音交互

- **录音**:
  - 使用 `MediaRecorder` API 从麦克风捕获音频
  - 转换为 WebM blob：`new Blob(audioChunks, {type: 'audio/webm'})`
  - 通过 WebSocket 发送

- **播放**:
  - 从服务器接收音频 blob
  - 创建对象 URL：`const audioUrl = URL.createObjectURL(blob)`
  - 用 `<audio>` 元素播放：`const audio = new Audio(audioUrl); audio.play()`

### 3.6 事件处理

- **按钮点击**: 在 `setupEventListeners()` 中附加集中式事件监听器
  ```javascript
  els.sendBtn.addEventListener('click', () => { ws.send(...); });
  els.recordBtn.addEventListener('click', () => { startRecording(); });
  ```

- **输入验证**: 
  - 发送前检查 `els.chatInput.value.trim() !== ''`
  - 根据状态禁用/启用按钮（例如正在录音）

### 3.7 通用模式

- **状态更新**:
  ```javascript
  function updateStatus(isConnected) {
      els.status.textContent = isConnected ? '系统在线' : '系统离线';
      els.status.classList.toggle('online', isConnected);
  }
  ```

- **记录到终端**:
  ```javascript
  function log(msg) {
      const entry = document.createElement('div');
      entry.textContent = `[${new Date().toLocaleTimeString()}] ${msg}`;
      els.logTerminal.appendChild(entry);
  }
  ```

- **空值安全更新**:
  ```javascript
  if (els.lightBar) els.lightBar.style.width = '...';  // 检查存在性
  ```

### 3.8 常见陷阱

- ❌ 重复调用 `document.getElementById()` → 使用 `els` 缓存
- ❌ 没有 null 检查 → 可选元素上出错
- ❌ 孤立 WebSocket 的内存泄漏 → 页面卸载时关闭
- ❌ 无限增长的聊天历史 DOM → 截断到最近 N 条消息
- ❌ 大图片更新阻塞渲染 → 检查 `image_base64 !== lastImageBase64`
- ❌ 硬编码 IP/端口 → 使用 `window.location.hostname`

---

## 4. 组件间通信契约

### 4.1 传感器数据格式

**数据来源**: Hi3861 设备 → TCP → 服务器  
**中转**: 服务器 → WebSocket → 前端

```json
{
  "type": "sensor_update",
  "data": {
    "air_temp": 25.3,           // °C
    "air_humidity": 58.5,       // %
    "soil_moisture": 45.2,      // %
    "light_intensity": 520,     // Lux
    "watering": false,          // 水泵状态
    "timestamp": 1234567890.5   // Unix 时间戳
  }
}
```

### 4.2 检测数据格式

**数据来源**: RK3588 模型 → TCP → 服务器  
**中转**: 服务器 → WebSocket → 前端

```json
{
  "type": "detection_update",
  "data": {
    "detections": [
      {
        "class": "powdery_mildew",
        "confidence": 0.85,
        "bbox": [100, 150, 200, 250]
      }
    ],
    "image_base64": "iVBORw0KGgoAAAANS...",
    "timestamp": 1234567890.5
  }
}
```

### 4.3 聊天消息格式

```json
{
  "type": "chat_message",
  "data": {
    "user": "我的植物健康吗？",
    "ai": "你的植物看起来很棒！...",
    "timestamp": 1234567890.5
  }
}
```

---

## 5. 开发工作流

### 5.1 本地测试

**启动服务器**:
```bash
cd server
pip install -r requirements.txt
python server.py
```

**启动前端**（VS Code 中的 Live Server 或简单的 HTTP 服务器）:
```bash
cd web_frontend
python -m http.server 8000
```

**模拟设备**（不需要硬件的情况下进行测试）:
```bash
python simulate_device.py  # 向 TCP 服务器发送测试传感器数据
```

### 5.2 环境设置

**服务器依赖**（在 `requirements.txt` 中）:
- `websockets==11.0` — WebSocket 服务器
- `pygame==2.5.2` — 音频播放
- `requests==2.31.0` — HTTP API 调用
- `python-dotenv==1.0.0` — 加载 .env 密钥

**前端依赖**:
- 无（原生 JavaScript + 浏览器 API）
- 浏览器支持：现代浏览器（Chrome、Firefox、Edge，支持 WebSocket API）

### 5.3 调试技巧

- **服务器**: 检查日志中的"TCP Client connected"、"WebSocket client ..."、API 错误消息
- **前端**: 打开 DevTools Console 检查 WebSocket 事件、JSON 解析错误、DOM 问题
- **通信**: 验证消息格式符合 [通信契约 § 4](#4-组件间通信契约)
- **线程**: 使用带有线程上下文的 `logger.info()` 跟踪多线程执行

---

## 6. 文件组织

```
smart_plant_system2/
├── AGENTS.md                      # 本文件
├── .github/
│   ├── instructions/
│   │   ├── server.py.instructions.md
│   │   └── app.js.instructions.md
│   └── skills/
│       └── smart-plant-deploy/
│           └── SKILL.md
├── server/
│   ├── server.py                  # 主服务器逻辑
│   ├── simulate_device.py         # 测试数据生成器
│   ├── requirements.txt
│   ├── .env.example               # 模板（复制到 .env）
│   ├── 03_服务器开发.md           # 完整服务器文档
│   ├── music/                     # 播放用音频文件
│   ├── data/
│   │   └── images/                # 保存的检测图片
│   └── logs/ (可选)
├── web_frontend/
│   ├── index.html
│   ├── app.js
│   ├── styles.css
│   └── 04_Web前端开发.md           # 完整前端文档
└── docs/                          # 项目文档
    ├── design.md
    ├── vision.md
    └── ...
```

---

## 7. AI Agents 后续步骤

在处理这个项目时：

1. **首先阅读完整文档**:
   - [服务器指南](./server/03_服务器开发.md) 了解 Python 开发
   - [前端指南](./web_frontend/04_Web前端开发.md) 了解 JavaScript 开发

2. **确定范围** — 你在修改哪些组件？
   - TCP/WebSocket 服务器 → 使用 [服务器规范 § 2](#2-服务器-python-开发规范)
   - 前端 UI/聊天 → 使用 [前端规范 § 3](#3-web-前端-javascript-开发规范)
   - 跨组件 → 验证 [通信契约 § 4](#4-组件间通信契约)

3. **遵循既定模式**:
   - 尊重现有架构（线程模型、消息类型、DOM 结构）
   - 使用现有工具（Config 类、DataStore、元素缓存）
   - 保持样式一致性（CSS 变量、赛博朋克主题）

4. **部署到硬件前使用 `simulate_device.py` 进行本地测试**

---

## 8. 建议的后续行动（优先级）

### 🔴 **高优先级** — 必须完成

1. **创建测试脚本** (`.github/skills/smart-plant-deploy/scripts/`)
   - `test-tcp-connection.py` — 验证 TCP 协议和数据解析
   - `test-websocket.py` — 验证 WebSocket 消息传输
   - `test-frontend-ui.py` — 使用 Selenium/Playwright 验证前端
   - `generate-report.py` — 生成综合测试报告

   **预期产出**: 自动化集成测试，CI/CD 管道可用

2. **创建部署配置** (`.github/skills/smart-plant-deploy/configs/`)
   - `smart-plant-server.service` — systemd 服务配置
   - `nginx.conf` — Nginx 反向代理配置
   - `docker-compose.yml` — Docker 容器编排（可选）

   **预期产出**: 一键部署到生产环境

3. **完成 API 文档** (`docs/API.md`)
   - TCP 协议详细规范
   - WebSocket 消息类型完整列表
   - RESTful API 端点（如果添加）

   **预期产出**: 硬件端和前端开发人员的集成指南

### 🟡 **中优先级** — 建议完成

4. **性能基准和监控**
   - 添加性能指标收集（延迟、吞吐量、内存）
   - 创建 Prometheus 指标暴露端点
   - 配置 Grafana 仪表板

   **预期产出**: 生产环境实时监控

5. **错误恢复和故障转移**
   - 实现服务健康检查
   - 添加自动重启机制
   - 配置日志轮转和备份

   **预期产出**: 更稳健的生产系统

6. **安全加固**
   - HTTPS/WSS 配置
   - API 认证（JWT/Token）
   - 速率限制和 DDoS 防护

   **预期产出**: 生产就绪的安全系统

### 🟢 **低优先级** — 可选优化

7. **开发人员体验**
   - 创建 `start-dev.py` 一键启动脚本
   - 添加热重载支持（服务器和前端）
   - 创建 VS Code 任务和调试配置

   **预期产出**: 更快的开发周期

8. **代码质量**
   - 配置 ESLint + Prettier（前端）
   - 配置 Flake8 + Black（服务器）
   - 添加 pre-commit hooks

   **预期产出**: 一致的代码风格

9. **文档改进**
   - 添加架构图（Mermaid）
   - 创建部署指南视频
   - 添加常见问题 FAQ

   **预期产出**: 更容易上手的新开发者

---

## 9. 立即可用的快速参考

### 常用命令

```bash
# 开发环境
cd server && python server.py                    # 启动服务器
cd web_frontend && python -m http.server 8000   # 启动前端
cd server && python simulate_device.py           # 模拟设备

# 测试
python .github/skills/smart-plant-deploy/scripts/test-tcp-connection.py
python .github/skills/smart-plant-deploy/scripts/test-websocket.py
python .github/skills/smart-plant-deploy/scripts/generate-report.py

# 查看文件指令
cat .github/instructions/server.py.instructions.md
cat .github/instructions/app.js.instructions.md

# 查看部署技能
cat .github/skills/smart-plant-deploy/SKILL.md
```

### 关键文件位置

| 文件 | 用途 |
|------|------|
| [server/server.py](./server/server.py) | 主服务器逻辑 |
| [web_frontend/app.js](./web_frontend/app.js) | 前端主逻辑 |
| [.github/instructions/server.py.instructions.md](./.github/instructions/server.py.instructions.md) | Server 实现规范 |
| [.github/instructions/app.js.instructions.md](./.github/instructions/app.js.instructions.md) | 前端实现规范 |
| [.github/skills/smart-plant-deploy/SKILL.md](./.github/skills/smart-plant-deploy/SKILL.md) | 部署工作流 |

---

**最后更新**: 2026-04-28  
**维护者**: 智慧植物系统开发团队
