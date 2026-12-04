# Technical Doc — 智慧植物多智能体系统

> **版本**: v2.0 | **任务**: task-20260429-1500 | **最后更新**: 2026-04-30  
> ⚠️ 所有敏感凭据已脱敏，请通过 `server/.env` 注入真实值（参考 `.env.example`）。

---

## 一、项目概述

**智慧植物养护系统**是一个 IoT + AI 平台，核心特点：
- **感知层**：Hi3861（温湿度/土壤/光照传感器） + RK3588（YOLOv5 病虫害视觉检测），通过 TCP 5000 端口上报
- **推理层**：LangGraph 5 节点 StateGraph（Sensing → Supervisor → Care/Alert/Execution）
- **记忆层**：PostgreSQL + pgvector 四层记忆（工作/情景/语义/程序）
- **行动层**：WebSocket 8765 实时广播 + TCP 硬件指令回发（水泵控制）
- **交互层**：赛博朋克风格 Web 仪表板 + 华为云语音对话（ASR/TTS）

---

## 二、架构设计

### 2.1 整体数据流

```mermaid
graph TD
    HI["Hi3861<br/>传感器"] -->|TCP 5000| TCP["TCPServer"]
    RK["RK3588<br/>YOLO检测"] -->|TCP 5000| TCP
    TCP --> DS["DataStore<br/>线程安全"]
    DS --> WS["WebSocketServer<br/>asyncio 8765"]
    DS -->|publish_event_threadsafe| BQ["event_queue<br/>asyncio.Queue"]
    DS -->|insert_sensor_record| MS["MemoryStore<br/>PostgreSQL"]
    BQ --> PAS["PlantAgentSystem"]
    PAS --> SN["Sensing Node<br/>纯规则"]
    SN -->|fast_path| EX["Execution Node"]
    SN -->|supervisor| SV["Supervisor Node<br/>GLM-4-flash"]
    SV -->|care| CA["Care Node<br/>GLM-4-flash"]
    SV -->|alert| AL["Alert Node<br/>GLM-4-flash"]
    CA --> RQ["result_queue"]
    AL --> RQ
    EX --> RQ
    RQ --> WS
    WS -->|WebSocket JSON| FE["Web 前端"]
    MS -->|load_care_rules| PAS
    MS -->|search_knowledge RAG| PAS
```

### 2.2 多智能体 StateGraph

```mermaid
graph LR
    START --> sensing
    sensing -->|fast_path=True| execution
    sensing -->|fast_path=False| supervisor
    supervisor -->|route=care| care
    supervisor -->|route=alert| alert
    supervisor -->|route=skip| skip
    care --> END
    alert --> END
    execution --> END
    skip --> END
```

### 2.3 记忆系统层次

```
┌─────────────────────────────────┐
│  工作记忆 (E3-1)                │  LangGraph Checkpoint → agent_checkpoints 表
│  当前推理状态，服务重启恢复       │
├─────────────────────────────────┤
│  情景记忆 (E3-2)                │  sensor_records 表，时序传感器历史
│  "植物过去30天的湿度变化"        │
├─────────────────────────────────┤
│  语义记忆 (E3-3)                │  plant_knowledge 表 + pgvector
│  "白粉病如何处置" RAG 检索       │
├─────────────────────────────────┤
│  程序记忆 (E3-4)                │  care_rules 表，软性阈值（可学习更新）
│  "这株植物湿度低于25%才浇水"     │
└─────────────────────────────────┘
```

---

## 三、代码模块结构（v2.0 模块化）

### 3.1 server/ 目录文件一览

| 文件 | 行数 | 职责 |
|------|------|------|
| `server.py` | ~1240 | 主进程：TCP Server + WebSocket Server + DataStore + 各 API |
| `agent_bridge.py` | ~174 | **AgentBridge 桥接层**（消息队列管理，re-export 其他模块） |
| `plant_graph.py` | ~320 | **LangGraph 主图**：PlantSystemState + 5 个 Node + PlantAgentSystem |
| `memory_store.py` | ~240 | **MemoryStore**：PostgreSQL + 四层记忆读写 + BGE Embedding |
| `memory_agents.py` | ~240 | **MemoryAgent**（情景增强）+ **LearningAgent**（阈值自优化） |
| `llm_client.py` | ~110 | **call_zhipu()**：GLM-4-flash HTTP 调用 + LangSmith 可选追踪 |
| `rule_engine.py` | ~120 | **RuleEngine**：硬性保护阈值 + 软性阈值 + LLM 指令白名单 |
| `db_init.sql` | ~80 | PostgreSQL 建表 + 初始数据（5 张表） |
| `embed_knowledge.py` | ~60 | 离线批量生成 BGE Embedding 脚本 |
| `simulate_device.py` | ~50 | 设备模拟器（开发测试用） |
| `requirements.txt` | — | Python 依赖列表 |
| `.env.example` | — | 环境变量模板（已脱敏） |

### 3.2 模块依赖关系

```
server.py
  └── agent_bridge.py          ← 导入入口（re-export 其他模块）
        ├── plant_graph.py     ← LangGraph 图 + PlantAgentSystem
        │     ├── llm_client.py      （call_zhipu + LangSmith）
        │     ├── rule_engine.py     （RuleEngine）
        │     └── memory_agents.MemoryAgent
        ├── memory_store.py    ← PostgreSQL + BGE Embedding
        └── memory_agents.py   ← MemoryAgent + LearningAgent
              └── llm_client.py
```

> **关键**：`server.py` 只需导入 `agent_bridge`，`agent_bridge` 通过 re-export 把其他模块透明提供：
> ```python
> # server.py（第33行）
> from agent_bridge import AgentBridge, PlantAgentSystem, MemoryStore, LearningAgent
> ```

### 3.3 完整目录结构

```
smart_plant_system2/
├── server/
│   ├── server.py          # 主服务器：TCP(5000) + WebSocket(8765)
│   ├── agent_bridge.py    # 薄桥接层（AgentBridge + re-export）
│   ├── plant_graph.py     # LangGraph 图定义 + PlantAgentSystem
│   ├── memory_store.py    # MemoryStore（PostgreSQL + pgvector）
│   ├── memory_agents.py   # MemoryAgent + LearningAgent
│   ├── llm_client.py      # call_zhipu() + LangSmith 追踪
│   ├── rule_engine.py     # 安全规则引擎
│   ├── db_init.sql        # PostgreSQL 初始化脚本
│   ├── embed_knowledge.py # 知识库向量化脚本（首次部署执行一次）
│   ├── simulate_device.py # 设备模拟器（测试用）
│   ├── requirements.txt   # Python 依赖
│   ├── .env.example       # 环境变量模板
│   └── music/             # 音频文件
│   └── experiments/
│       ├── compare_rule_vs_agent.py   # E7-1 对比实验
│       └── analyze_memory_effect.py   # E7-2 记忆效果分析
├── web_frontend/
│   ├── index.html         # 主页（含 Agent 决策面板 + 确认 Modal）
│   ├── app.js             # 前端逻辑（WebSocket + Agent 消息处理）
│   └── styles.css         # 赛博朋克主题样式
├── docker-compose.yml     # Docker 三服务（db/server/frontend）
├── nginx.conf             # Nginx 前端配置
└── docs_task/
    └── task-20260429-1500/
        ├── process-log.md
        ├── technical-doc.md  # 本文件
        └── learning-doc.md
```

---

## 四、完整部署与运行步骤

### 4.1 前置依赖

| 软件 | 版本要求 | 说明 |
|------|---------|------|
| Python | 3.10+ | 必须 |
| pip 包 | 见 requirements.txt | 必须 |
| PostgreSQL | 16（含 pgvector 扩展） | **可选**，不设置则内存降级 |
| Docker + Compose | 最新版 | 可选，推荐生产部署 |
| FFmpeg | 任意版本 | 仅语音对话功能需要 |

### 4.2 方式一：本地直接运行

```bash
# 1. 进入 server 目录
cd f:\smart_plant\smart_plant_system2\server

# 2. 安装 Python 依赖
pip install -r requirements.txt
# 多智能体核心：langgraph langchain-core
# 记忆系统：asyncpg FlagEmbedding
# 服务器：websockets pygame requests python-dotenv

# 3. 创建 .env 文件（必须）
copy .env.example .env
# 用编辑器打开 .env，至少填入 ZHIPU_API_KEY

# .env 最小配置示例：
# ZHIPU_API_KEY=your_api_key_here
# ENABLE_SIMULATION=true   ← 无硬件时启用内置模拟器

4.【可选】初始化 PostgreSQL
:: 先安装 PostgreSQL 16 + pgvector 扩展，然后：

psql -U postgres -p 5433; （启动进入psql）(端口5433)
超级密码：6

CREATE DATABASE smart_plant;

\q  退出psql

psql -U postgres -d smart_plant -f db_init.sql -p 5433

5.【可选】生成知识库向量（仅首次，约 5-10 分钟）

:: 进入 server 目录
cd F:\smart_plant\smart_plant_system2\server

:: 设置数据库连接（根据你的实际密码修改）
set DATABASE_URL=postgresql://postgres:你的密码@localhost:5433/smart_plant

:: 运行向量生成脚本
python embed_knowledge.py


# 6. 启动服务器
python server.py
# 成功标志：
#   [TCPServer] TCP Server started on 0.0.0.0:5000
#   [WebSocketServer] WebSocket Server started on ws://0.0.0.0:8765
#   [PlantAgentSystem] Initialized in LangGraph multi-agent mode
#   [MemoryStore] Connected to PostgreSQL  （有 DB 时）
#   [MemoryStore] Running in memory-only mode  （无 DB 时，正常降级）

# 7. 访问前端（另开终端）
cd ..\web_frontend
python -m http.server 8000
# 浏览器打开 http://localhost:8000

# 8.【可选】模拟设备发送数据（另开终端）
cd ..\server
python simulate_device.py
```

### 4.3 方式二：Docker Compose（推荐生产）

```bash
# 1. 进入项目根目录
cd f:\smart_plant\smart_plant_system2

# 2. 创建 .env
copy server\.env.example server\.env
# 编辑 server\.env，填入 ZHIPU_API_KEY
# 注意：DATABASE_URL 在 docker-compose.yml 中已自动覆盖为 db 容器名

# 3. 启动全部服务（PostgreSQL + Python服务 + Nginx前端）
docker-compose up -d

# 4. 查看启动日志
docker-compose logs -f server

# 5. 初始化知识库向量（首次部署，仅需一次）
docker-compose exec server python embed_knowledge.py

# 访问地址：
#   前端：http://localhost:8080
#   WebSocket：ws://localhost:8765
#   PostgreSQL：localhost:5432 (smart_plant / smart_plant123)
```

### 4.4 环境变量参考

创建 `server/.env`（参考 `.env.example`）：

```env
# ── 核心（必填）──
ZHIPU_API_KEY=your_zhipu_api_key

# ── 华为云语音（可选）──
HUAWEI_USERNAME=your_username
HUAWEI_PASSWORD=your_password
HUAWEI_DOMAIN_NAME=your_domain
HUAWEI_PROJECT_ID=your_project_id

# ── PostgreSQL（可选，不填则内存降级）──
DATABASE_URL=postgresql://smart_plant:smart_plant123@localhost:5432/smart_plant

# ── BGE 嵌入模型（可选，默认 bge-large-zh）──
BGE_MODEL_NAME=BAAI/bge-large-zh-v1.5

# ── LangSmith 追踪（可选）──
LANGCHAIN_TRACING_V2=true
LANGCHAIN_API_KEY=your_langsmith_key

# ── 开发调试 ──
ENABLE_SIMULATION=false   # true = 启动内置设备模拟器
```

---

## 五、关键模块详解

### 5.1 `rule_engine.py` — 安全规则引擎

**模块级常量**：
```python
HARD_LIMITS = {
    "soil_moisture_min": 10.0,   # 低于立即浇水
    "soil_moisture_max": 90.0,   # 高于立即停泵
    "air_temp_critical": 45.0,   # 高于紧急告警
    "sensor_timeout_sec": 300,
}
SOFT_DEFAULTS = {
    "soil_moisture_low": 30.0,         # 触发 Care Agent
    "soil_moisture_high": 80.0,
    "detection_confidence_min": 0.7,   # 触发 Alert Agent
    "air_temp_warn": 35.0,
}
ALLOWED_DEVICES = {"water_pump"}   # LLM 只能控制此白名单内设备
ALLOWED_ACTIONS = {"start", "stop"}
WATER_PUMP_MAX_DURATION = 60       # 秒
```

**公开方法**：

| 方法 | 说明 |
|------|------|
| `check_fast_path(sensor)` | 检查硬性阈值，触发则返回立即执行指令 dict，否则返回 `None` |
| `validate_llm_commands(cmds)` | 设备白名单 + 动作白名单 + 时长上限三重过滤，安全后才执行 |
| `check_soft_thresholds(sensor, rules)` | 用 `rules`（来自 DB）覆盖 SOFT_DEFAULTS，返回 `{trigger_care, trigger_alert, reasons}` |
| `filter_detections(dets, rules)` | 按 `detection_confidence_min` 过滤低置信度的检测结果 |

### 5.2 `llm_client.py` — LLM 调用层

```python
from llm_client import call_zhipu

result = call_zhipu(
    messages=[{"role": "user", "content": "你好"}],
    api_key="your_key",
    model="glm-4-flash",         # 默认
    run_name="supervisor",       # LangSmith 追踪名称
)
# 返回: str（成功）或 ""（失败，不抛出异常）
```

**关键实现细节**：
- 同步函数，在 `asyncio.run_in_executor(None, ...)` 中调用，不阻塞事件循环
- `proxies={"http": None, "https": None}` 绕过系统代理（解决中国网络环境问题）
- 可选 LangSmith 追踪：设置 `LANGCHAIN_TRACING_V2=true` + `LANGCHAIN_API_KEY` 即自动启用
- 失败时返回 `""` 而非抛出异常，调用方需检查返回是否为空

### 5.3 `memory_store.py` — 四层记忆存储

```python
from memory_store import MemoryStore

store = MemoryStore()           # 从 DATABASE_URL 环境变量读取 DSN，或传入 dsn 参数
await store.connect()           # 返回 True（PG 连接成功）或 False（内存降级）
store.is_connected              # bool 属性

# 情景记忆（E3-2）：传感器历史
await store.insert_sensor_record("default", {
    "air_temp": 25.3, "air_humidity": 65.2,
    "soil_moisture": 45.0, "light_intensity": 800
})

# 程序记忆（E3-4）：软性阈值（LearningAgent 会动态更新这里）
rules = await store.load_care_rules("default")
# 返回: {"soil_moisture_low": 30.0, "soil_moisture_high": 80.0, ...}

# 动作日志（E2-5）
await store.insert_action_log(
    plant_id="default",
    trigger_type="sensor_update",      # "fast_path" | "sensor_update" | "detection_update"
    action_detail={"commands": [...]},
    sensor_snapshot=sensor_data,
    detection_snapshot=None,
    outcome="executed"                 # "executed" | "rejected" | "pending"
)

# 语义记忆（E3-3）+ BGE 向量检索
docs = await store.search_knowledge("白粉病", category="disease", top_k=3)
# 返回: [{"title": "白粉病防治", "content": "..."}, ...]
```

**BGE Embedding 降级链**：
```
有 FlagEmbedding + 有 DB + 有 embedding → pgvector 余弦搜索（最优）
有 FlagEmbedding + 有 DB + 无 embedding → ILIKE 关键词搜索
无 FlagEmbedding + 有 DB               → ILIKE 关键词搜索
无 DB                                   → 内存关键词匹配
```

### 5.4 `memory_agents.py` — 情景增强与自学习

**MemoryAgent（E5-1 情景记忆增强）**：
```python
from memory_agents import MemoryAgent

agent = MemoryAgent(memory_store)

# 在 process_event 前调用，将传感器历史注入 LLM 上下文
sensor_ctx = await agent.enrich_sensor_context("default")
# 返回: [{"title": "传感器历史", "content": "[14:30] 温度25.3°C 湿度65% 土壤45%..."}]
# 最近10条记录，超过2000字符自动截断

action_ctx = await agent.enrich_action_context("default")
# 返回: [{"title": "历史操作记录", "content": "[04-29] sensor_update: water_pump start"}]
# 最近5条操作日志
```

**LearningAgent（E5-2 阈值自优化）**：
- 每 24 小时触发一次学习周期（`INTERVAL_HOURS=24`）
- 分析最近 7 天传感器数据（`ANALYSIS_DAYS=7`），至少需要 100 条记录（`MIN_RECORDS=100`）
- 调用 GLM-4-flash 分析并输出建议阈值（JSON 格式）
- 安全边界验证：`soil_moisture_low ∈ [15, 50]`，`air_temp_warn ∈ [25, 40]`
- 写入 `care_rules` 表，广播 `rule_updated` WebSocket 消息

### 5.5 `plant_graph.py` — LangGraph 多智能体图

**PlantSystemState 关键字段**：

| 字段 | 类型 | 由哪个节点写入 | 说明 |
|------|------|--------------|------|
| `sensor_snapshot` | Dict | 初始化 | 当前传感器读数 |
| `fast_path` | bool | sensing_node | True = 跳过 LLM 直接执行 |
| `fast_path_result` | Dict | sensing_node | 快速路径要执行的指令 |
| `soft_rules` | Dict | 初始化前加载 | 从 care_rules 表读取的动态阈值 |
| `rag_context` | List[Dict] | 初始化前填充 | 知识库检索结果 + 传感器历史摘要 |
| `next_agent` | str | supervisor_node | "care" \| "alert" \| "skip" |
| `care_advice` | str | care_node | LLM 生成的养护建议 |
| `alert_assessment` | str | alert_node | LLM 生成的病虫害评估 |
| `hardware_commands` | List | execution_node | 验证后可执行的硬件指令 |
| `websocket_broadcast` | Dict | care/alert/execution | 推送前端的消息 |
| `require_confirmation` | bool | alert_node | True = 需要用户二次确认 |

**PlantAgentSystem 方法**：
```python
from plant_graph import PlantAgentSystem

system = PlantAgentSystem(api_key="...", memory_store=store)
system.status_callback = some_async_callback   # 可选，每个节点开始/结束时回调

result = await system.process_event({
    "event_type": "sensor_update",   # 或 "detection_update"
    "data": {"soil_moisture": 25, "air_temp": 28, ...}
})
# 返回: {"payload": {"type": "agent_care_advice", "data": {...}}}
# 或:   None（skip 路径或出错）
```

### 5.6 `agent_bridge.py` — 薄桥接层

```python
from agent_bridge import AgentBridge

# 同时 re-export，server.py 只需导入 agent_bridge：
from agent_bridge import PlantAgentSystem, MemoryStore, LearningAgent

bridge = AgentBridge()
# event_queue: asyncio.Queue(maxsize=100)  ← 事件入口
# result_queue: asyncio.Queue(maxsize=100) ← 结果出口

# TCP 线程安全发布（threading → asyncio 跨线程）
bridge.publish_event_threadsafe(loop, "sensor_update", sensor_data)

# asyncio task：消费事件队列，调用 agent_system.process_event()
asyncio.ensure_future(bridge.start_event_consumer(agent_system))

# asyncio task：消费结果队列，分发到三个回调
asyncio.ensure_future(bridge.start_result_consumer(
    on_hardware_command=callback1,      # 硬件指令
    on_broadcast=callback2,             # WebSocket 广播
    on_confirmation_required=callback3, # 需用户确认
))

# 收到前端确认响应后调用
await bridge.handle_confirmation_response(confirmation_id, approved=True)
```

---

## 六、端到端数据流详解

### 6.1 传感器事件完整路径

```
Hi3861 设备
  │  TCP JSON: {"type":"sensor","data":{"soil_moisture":25,"air_temp":28,...}}
  ↓
TCPServer.handle_json_stream()
  └── process_json_data(data, addr)
        ├── DataStore.update_sensor()          ← 内存缓存（线程安全）
        ├── broadcast("sensor_update", ...)    ← 实时推送前端显示数值
        ├── bridge.publish_event_threadsafe()  ← 发布到 Agent 事件队列
        └── memory_store.insert_sensor_record() ← 写入 PG sensor_records 表
              （失败时静默跳过，不影响主流程）

AgentBridge.event_consumer  [asyncio task]
  └── PlantAgentSystem.process_event({"event_type":"sensor_update","data":{...}})
        ├── 1. memory_store.load_care_rules()          → soft_rules = {soil_moisture_low:30,...}
        ├── 2. memory_agent.enrich_sensor_context()    → 最近10条传感器摘要
        ├── 3. memory_agent.enrich_action_context()    → 最近5条操作日志
        └── 4. graph.astream(initial_state)
              │
              ▼ sensing_node(state)
                ├── rule_engine.check_fast_path(sensor)
                │    soil_moisture=25 > HARD_MIN(10) → None（不触发快速路径）
                ├── rule_engine.check_soft_thresholds(sensor, soft_rules)
                │    soil_moisture=25 < soft_rules["soil_moisture_low"]=30 → trigger_care=True
                └── state: fast_path=False, soft_threshold_result={trigger_care:True, reasons:["土壤偏低"]}
              │
              ▼ supervisor_node(state)
                └── call_zhipu([system_prompt, user_prompt], run_name="supervisor")
                      → {"route":"care","reasoning":"土壤湿度低，需补水建议"}
                    state: next_agent="care"
              │
              ▼ care_node(state)
                └── call_zhipu([带 rag_context 的 prompt], run_name="care")
                      → "当前土壤湿度25%，低于正常范围30%。建议适量浇水..."
                    state: care_advice="...", websocket_broadcast={type:"agent_care_advice",data:{...}}
              │
              ▼ END
        └── 5. memory_store.insert_action_log(...)     ← 写入动作日志
        └── 返回 {"payload": {"type":"agent_care_advice","data":{"advice":"...","sensor":{...}}}}

AgentBridge.result_consumer  [asyncio task]
  └── on_broadcast({"type":"agent_care_advice","data":{...}})
        └── WebSocketServer.broadcast() → 推送给所有 WebSocket 客户端

Web 前端 app.js
  └── case "agent_care_advice":
        showAgentNotification("🌱 养护建议", "当前土壤湿度25%...", "info")
        displayAgentDecision(data)  ← AGENT DECISIONS 面板更新
```

### 6.2 快速路径流程（硬性规则触发）

```
soil_moisture = 5%  < HARD_LIMIT(10%)
  ↓
sensing_node → fast_path = True
             → fast_path_result = {
                   trigger:"soil_dry_critical",
                   message:"土壤极度干燥，立即浇水",
                   commands:[{device:"water_pump",action:"start",duration_sec:30}],
                   severity:"critical"
               }
  ↓ （路由到 execution，跳过 supervisor/care/alert）
execution_node
  └── rule_engine.validate_llm_commands(commands) → [水泵指令] ✓ 通过白名单
      hardware_commands = [{device:"water_pump",action:"start",duration_sec:30}]
      websocket_broadcast = {type:"agent_fast_action",data:{message,commands,severity}}
  ↓
result_consumer
  ├── on_hardware_command(cmd_json) → DataStore.command_queue.put()
  │     ← TCPServer 轮询 → 发送给 Hi3861 TCP 连接 → 水泵启动
  └── on_broadcast → 前端显示 "⚡ 立即浇水"
```

### 6.3 视觉检测路径（RK3588 → Alert Agent）

```
RK3588 发送（自定义二进制协议，两个包）：
  包1: [4字节长度][type=1][JSON长度][JSON: {detections:[{label,confidence,box}], count}]
  包2: [4字节长度][type=2][图片长度][JPEG字节]

server.py process_image_data():
  ├── image_base64 = base64.encode(jpeg_bytes)
  ├── broadcast("detection_update", {count, detections[], image_base64})  ← 前端显示图片
  ├── bridge.publish_event_threadsafe(loop, "detection_update", detection_data)
  └── play_smart_music()  ← 根据检测到的病害类型播放背景音乐

detection_update 的 Agent 路径：
  1. 额外执行：rag_context += memory_store.search_knowledge("病虫害", "disease")
  2. sensing_node: rule_engine.filter_detections() 过滤置信度 < 0.7
                   有效检测 → trigger_alert=True
  3. supervisor: {"route":"alert"}
  4. alert_node: 评估 → {severity:"中等", advice:"...", need_confirm:false}
     如果 need_confirm=true → require_confirmation=True
       └── on_confirmation_required → 前端弹出确认 Modal
           用户点击确认 → bridge.handle_confirmation_response(id, True)
           重新注入 result_queue 作为已确认的 hardware command
```

---

## 七、WebSocket 消息协议（完整）

### 7.1 服务端 → 前端

| type | 触发时机 | data 字段 |
|------|---------|----------|
| `init_state` | 客户端连接时 | `{sensor:{}, detection:{}, chat:[]}` |
| `sensor_update` | Hi3861 上报 | `{air_temp, air_humidity, soil_moisture, light_intensity, watering}` |
| `detection_update` | RK3588 上报 | `{count, detections:[{label,confidence,box}], image_base64, location_id}` |
| `agent_care_advice` | Care Node 输出 | `{advice, sensor, reasons, timestamp}` |
| `agent_alert` | Alert Node 输出 | `{severity, advice, detections[], need_confirm, timestamp}` |
| `agent_fast_action` | Sensing 快速路径 | `{message, commands[], severity, timestamp}` |
| `agent_status` | 每个 Node 开始/完成 | `{active_node:"sensing"\|"supervisor"\|...\|null, status:"processing"\|"idle"}` |
| `agent_confirmation_required` | Alert 需确认 | `{confirmation_id, message, timestamp}` |
| `chat_message` | 对话完成 | `{user, ai, timestamp}` |
| `music_status` | 音乐状态变化 | `{is_playing, current_music}` |
| `voice_recognized` | 语音识别完成 | `{text}` |
| `rule_updated` | LearningAgent 更新阈值 | `{updated_rules:[{key,value}], analysis_days, timestamp}` |
| `error` | 服务端处理异常 | `{message}` |

### 7.2 前端 → 服务端

| type | 说明 | 字段 |
|------|------|------|
| `text_message` | 用户文字对话 | `{text}` |
| `voice`（二进制帧） | 录音数据 | WebM/Opus 二进制 |
| `play_music` | 手动播放音乐 | `{music_file}` |
| `stop_music` | 停止播放 | — |
| `music_mode_control` | 切换自动/手动 | `{mode:"auto"\|"manual"}` |
| `control_command` | 手动控制硬件 | `{command}` |
| `agent_confirmation` | 用户确认/拒绝操作 | `{confirmation_id, approved:bool}` |

---

## 八、数据库表结构（db_init.sql）

```sql
-- E3-2 情景记忆：传感器历史
CREATE TABLE sensor_records (
    id BIGSERIAL PRIMARY KEY,
    plant_id VARCHAR(64) DEFAULT 'default',
    air_temp FLOAT, air_humidity FLOAT,
    soil_moisture FLOAT, light_intensity FLOAT,
    watering BOOLEAN DEFAULT FALSE,
    recorded_at TIMESTAMPTZ DEFAULT NOW()
);

-- E3-4 程序记忆：软性阈值（LearningAgent 动态更新）
CREATE TABLE care_rules (
    id SERIAL PRIMARY KEY,
    plant_id VARCHAR(64) DEFAULT 'default',
    rule_key VARCHAR(64),
    rule_value FLOAT,
    updated_at TIMESTAMPTZ DEFAULT NOW(),
    UNIQUE(plant_id, rule_key)
);
-- 预置 4 条：soil_moisture_low=30, soil_moisture_high=80,
--            air_temp_warn=35, detection_confidence_min=0.7

-- E3-3 语义记忆：病害知识 + pgvector 1024维
CREATE TABLE plant_knowledge (
    id SERIAL PRIMARY KEY,
    title VARCHAR(200),
    content TEXT,
    category VARCHAR(64),   -- 'disease' | 'care' | 'environment'
    embedding VECTOR(1024)  -- BGE-large-zh，可为 NULL
);
-- 预置 5 条病害知识（embed_knowledge.py 生成向量）

-- E2-5 动作日志
CREATE TABLE action_logs (
    id BIGSERIAL PRIMARY KEY,
    plant_id VARCHAR(64),
    trigger_type VARCHAR(64),       -- 'fast_path' | 'sensor_update' | 'detection_update'
    action_detail JSONB,            -- {"commands": [...]}
    sensor_snapshot JSONB,
    detection_snapshot JSONB,
    outcome VARCHAR(32),            -- 'executed' | 'rejected' | 'pending'
    created_at TIMESTAMPTZ DEFAULT NOW()
);

-- E3-1 工作记忆：LangGraph Checkpoint
CREATE TABLE agent_checkpoints (
    id BIGSERIAL PRIMARY KEY,
    thread_id VARCHAR(64),
    checkpoint JSONB,
    created_at TIMESTAMPTZ DEFAULT NOW()
);
```

---

## 九、验收测试（可直接运行）

```bash
cd f:\smart_plant\smart_plant_system2\server

# ── 测试 1：规则引擎 ──────────────────────────────────────
python -c "
from rule_engine import RuleEngine
r = RuleEngine()
# 硬性规则触发
result = r.check_fast_path({'soil_moisture': 5})
assert result is not None, 'fast_path should trigger for soil=5'
assert result['trigger'] == 'soil_dry_critical'
assert len(result['commands']) > 0
# 正常范围不触发
result2 = r.check_fast_path({'soil_moisture': 50})
assert result2 is None, 'should not trigger for soil=50'
# 指令白名单
cmds = r.validate_llm_commands([{'device':'water_pump','action':'start','duration_sec':30}])
assert len(cmds) == 1
cmds_bad = r.validate_llm_commands([{'device':'fan','action':'start','duration_sec':10}])
assert len(cmds_bad) == 0, 'fan not in whitelist'
cmds_long = r.validate_llm_commands([{'device':'water_pump','action':'start','duration_sec':300}])
assert len(cmds_long) == 0, 'duration > 60s should be rejected'
print('✅ RuleEngine: ALL PASS')
"

# ── 测试 2：LLM 客户端 ─────────────────────────────────────
python -c "
import os; from llm_client import call_zhipu
key = os.getenv('ZHIPU_API_KEY','')
if not key:
    print('⚠️  跳过 LLM 测试：未设置 ZHIPU_API_KEY')
else:
    resp = call_zhipu([{'role':'user','content':'一句话回答：1+1='}], key)
    assert isinstance(resp, str), 'should return str'
    assert len(resp) > 0, 'LLM response should not be empty'
    print('✅ LLM Client: PASS, resp =', resp[:30])
"

# ── 测试 3：AgentBridge 队列 ───────────────────────────────
python -c "
import asyncio
from agent_bridge import AgentBridge
async def test():
    b = AgentBridge()
    loop = asyncio.get_event_loop()
    b.publish_event_threadsafe(loop, 'sensor_update', {'soil_moisture': 50})
    ev = await asyncio.wait_for(b.event_queue.get(), timeout=1.0)
    assert ev['event_type'] == 'sensor_update'
    assert ev['data']['soil_moisture'] == 50
    print('✅ AgentBridge queue: PASS')
asyncio.run(test())
"

# ── 测试 4：PlantAgentSystem 快速路径（无 DB，无 API Key）───
python -c "
import asyncio
from plant_graph import PlantAgentSystem
async def test():
    sys = PlantAgentSystem(api_key='', memory_store=None)
    # 触发快速路径
    result = await sys.process_event({'event_type':'sensor_update','data':{'soil_moisture':5}})
    assert result is not None, 'fast path should return result'
    payload = result.get('payload', {})
    assert payload.get('type') == 'agent_fast_action', f'expected agent_fast_action, got {payload.get(\"type\")}'
    print('✅ PlantAgentSystem fast_path: PASS')
asyncio.run(test())
"

# ── 测试 5：MemoryStore 降级（无 PG）─────────────────────────
python -c "
import asyncio
from memory_store import MemoryStore
async def test():
    store = MemoryStore(dsn='postgresql://invalid:5432/none')
    ok = await store.connect()
    assert ok == False, 'should return False when PG unavailable'
    assert not store.is_connected
    rules = await store.load_care_rules()
    assert isinstance(rules, dict), 'degraded mode should return empty dict'
    docs = await store.search_knowledge('白粉病')
    assert isinstance(docs, list), 'degraded mode should return list'
    print('✅ MemoryStore degraded mode: PASS')
asyncio.run(test())
"

# ── 测试 6：模块导入链 ─────────────────────────────────────
python -c "
from agent_bridge import AgentBridge, PlantAgentSystem, MemoryStore, LearningAgent
print('AgentBridge:', AgentBridge)
print('PlantAgentSystem:', PlantAgentSystem)
print('MemoryStore:', MemoryStore)
print('LearningAgent:', LearningAgent)
print('✅ Module imports: ALL PASS')
"
```

---

## 十、常见问题 FAQ

**Q: 启动时显示 `[PlantAgentSystem] Initialized in rule-only fallback mode`？**  
```bash
pip install langgraph langchain-core typing_extensions
python server.py  # 重启后应看到：
# [PlantAgentSystem] Initialized in LangGraph multi-agent mode
```

**Q: `[MemoryStore] PG connect failed`，但服务继续运行？**  
正常。PostgreSQL 可选，未连接时所有功能（含 Agent）正常运行，只是历史记录不持久化。
若要启用，设置 `DATABASE_URL=postgresql://user:pass@host:5432/smart_plant`。

**Q: 前端无法连接 WebSocket？**  
1. 确认 `python server.py` 已运行（看到 `WebSocket Server started on ws://0.0.0.0:8765`）
2. 前端必须通过 `http://` 访问（不能是 `file://`），用 `python -m http.server 8000`
3. 检查 `web_frontend/app.js` 中的 `WS_URL`，默认是 `ws://localhost:8765`

**Q: 传感器数据收到但 Agent 没响应？**  
1. 检查 `ZHIPU_API_KEY` 是否填写（`.env` 文件）
2. 服务端日志搜索 `[LLM] ZhipuAI call failed`
3. 快速路径（硬性规则）不需要 LLM，应立即有 `agent_fast_action` 消息

**Q: BGE 模型加载很慢 / 失败？**  
- 首次运行自动从 HuggingFace 下载模型（约 1.3GB），需网络
- 可预先下载到本地并设置 `BGE_MODEL_NAME=/path/to/local/model`
- 加载失败时自动降级为 ILIKE，不影响其他功能

**Q: Docker Compose 启动后 server 容器退出？**  
```bash
docker-compose logs server
# 常见原因：server/.env 未创建，或 DATABASE_URL 格式有误
```

**Q: 语音识别报错？**  
- 需要 FFmpeg（Windows: 下载 ffmpeg.exe 放入 `server/`）
- 需要华为云账号（`HUAWEI_USERNAME/PASSWORD/DOMAIN_NAME/PROJECT_ID`）

---

## 十一、E7 实验脚本

```bash
cd f:\smart_plant\smart_plant_system2\server

# E7-1：对比规则路径 vs Agent 路径的执行质量
python experiments/compare_rule_vs_agent.py --days 7
# 输出：触发次数、执行率%、拒绝率%、日均频率

# E7-2：验证记忆系统效果
python experiments/analyze_memory_effect.py --days 7
# 输出：重复浇水抑制率（30分钟内），阈值学习调整幅度
```

---
*[Execution → QA] | 文档版本: v2.0 | 最后更新: 2026-04-30*
