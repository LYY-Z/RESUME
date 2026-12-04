# Execution Log

---

## 历史操作记录（对话补录）

### [融合决策修复] 传感器+病害单次融合输出 + Alert 后可见 Execute — 2026-05-10 ✅
- `server/plant_graph.py`：按 `event_id` 融合 `sensor_update` 与 `detection_update`，避免新系统同一事件拆成两条独立决策
- `server/plant_graph.py`：Alert 路由允许继续进入 Execution，并在最终广播中输出 `agent_execution_result`
- `server/plant_graph.py` + `server/agent_bridge.py`：修复 Execution 结果只广播不下发的问题，硬件命令现在会进入 `command_queue`
- `web_frontend/app.js`：主页当前决策卡片新增“执行动作”区块，并能显示 `ALERT + EXECUTE` 联合结果
- `web_frontend/agent-lab.js`：AGENTLAB 新系统输出改为保留单一融合结果卡片，显示执行节点产物，不再残留同事件的旧 `skip` 分片
- 实测结果：使用自定义场景 `soil=38% + 白粉病(conf=0.62)` 时，新系统输出为单一融合卡片，流程显示 `Sensing → Alert → Execute`，并确认已向 Hi3861 队列发送 `water_start` 20 秒指令

### [输出增强] 新系统结构化决策输出 + 三层记忆指示联动 — 2026-05-10 ✅
- `server/plant_graph.py`：为 `agent_care_advice`、`agent_alert`、`agent_fast_action`、`agent_skip` 广播补充结构化字段
- 新增决策摘要字段：`trend_summary`、`knowledge_reference`、`program_summary`、`decision_summary`
- 新增记忆使用字段：`memory_usage`（情景/语义/程序）与 `memory_details`
- `web_frontend/app.js`：主页面当前决策卡片改为三段式完整决策展示，并在卡片内显示三层记忆使用状态
- `web_frontend/agent-lab.js`：新系统输出卡片与记忆卡片改为直接消费结构化广播，不再只显示单句 advice
- 实测结果：主页面与 AGENTLAB 均可展示“历史趋势分析 + 专业知识引用 + 具体操作建议”，并能同步显示本次调用的情景记忆、语义记忆、程序记忆

### [文档与回归收口] 顶层文档统一 + 自动化回归脚本补齐 — 2026-05-08 ✅
- README.md：重写为当前实现入口文档，统一运行方式、页面入口、核心能力与文档导航
- WEB.md：顶部补充“当前状态说明”，将其降级为“当前事实 + 历史记录”双层结构
- docs/design.md：改写为当前真实实现架构，不再沿用旧版 FastAPI / Redis / Neo4j / Kubernetes 方案口径
- docs/qa_plan.md：补充当前可执行的回归测试矩阵、验收方法、场景与结果记录方式
- docs/governance_traceability.md：补充需求来源、实现落点、测试映射、风险与变更记录
- 新增 `.github/skills/smart-plant-deploy/scripts/` 自动化回归脚本目录，用于启动、探活、场景注入、广播校验和报告汇总
- 本轮同时完成 LearningAgent 状态回填、旧系统双输出、无病害清空 detection、音乐协议与前端缓存版本化修复，并纳入最终任务文档
- 使用 `H:/Miniconda39/envs/plant2/python.exe` 已实际跑通 `start-dev.py`、`run-tests.py`、`generate-report.py`
- 当前自动化回归结果：PASS，报告产物位于 `.github/skills/smart-plant-deploy/scripts/artifacts/latest-regression.md`

### [基础设施] Agent 规范文件创建 — 2026-04-28/29 ✅
- `AGENTS.md`：9 章中文开发规范，覆盖服务器/前端架构、通信契约、调试技巧
- `.github/instructions/server.py.instructions.md`：TCP/WebSocket/线程安全/API 实现规范
- `.github/instructions/app.js.instructions.md`：WebSocket/DOM/事件/性能前端规范
- `.github/skills/smart-plant-deploy/SKILL.md`：部署与测试工作流

### [文档] Vision + Design + Product Backlog — 2026-04-28/29 ✅
- `docs/vision.md`：问题陈述（四维缺陷）、三大目标、三类用户画像、成功标准
- `docs/design.md`：五层架构、多智能体设计、记忆系统、API 规范、Trade-off 决策、NFR
- `docs/product_backlog.md`：E1-E7 Epic，含 User Story / 验收标准 / 优先级

---

## Implemented Features

### [E1-3] 规则引擎 `server/rule_engine.py` — 2026-04-29 ✅
- `RuleEngine` 类：`HARD_LIMITS`（硬性保护）、`SOFT_DEFAULTS`（软性阈值）
- `check_fast_path()`：土壤过干/过湿/温度危险 → 立即触发指令，绕过 LLM
- `validate_llm_commands()`：设备白名单 `water_pump`、动作白名单 `start/stop`、持续时间上限 60s
- `check_soft_thresholds()`：返回 `trigger_care` / `trigger_alert` 布尔标志
- `filter_detections()`：过滤置信度 < 0.7 的检测结果

### [E2-1 ~ E2-5] LangGraph 多智能体系统（嵌入 `server/agent_bridge.py`）— 2026-04-29 ✅
- `PlantSystemState`（TypedDict）：跨 Node 共享状态，17 个字段
- **Sensing Node**（纯规则）：调用 RuleEngine，判断快速路径 vs 软性阈值
- **Supervisor Node**（GLM-4-flash）：JSON 输出路由决策 `care` / `alert` / `skip`
- **Care Node**（GLM-4-flash）：养护建议，广播 `agent_care_advice`
- **Alert Node**（GLM-4-flash）：病虫害评估，广播 `agent_alert`（含 severity）
- **Execution Node**：验证快速路径硬件指令，广播 `agent_fast_action`
- `PlantAgentSystem`：系统入口，LangGraph 不可用时降级为纯规则模式

### [E1-2] AgentBridge `server/agent_bridge.py` — 2026-04-29 ✅
- 双向 `asyncio.Queue`：`event_queue`（server→agent）、`result_queue`（agent→server）
- `publish_event_threadsafe()`：TCP 线程安全调用 `call_soon_threadsafe`
- `start_event_consumer()`：持续消费事件，调用 `PlantAgentSystem.process_event()`
- `start_result_consumer()`：路由到 `on_broadcast` / `on_hardware_command` / `on_confirmation_required`
- `handle_confirmation_response()`：前端用户确认/拒绝响应

### [E1-2 集成] server.py 集成 AgentBridge — 2026-04-29 ✅
- 顶部可选导入（`AGENT_ENABLED` 标志）
- `WebSocketServer.__init__`：初始化 `AgentBridge` + `PlantAgentSystem`
- `start_websocket_server()`：`asyncio.ensure_future` 启动 bridge 事件/结果消费
- `_on_agent_broadcast()`、`_on_hardware_command()`、`_on_confirmation_required()`
- `TCPServer.process_json_data()`：传感器事件发布
- `TCPServer.process_image_data()`：检测事件发布
- `handle_message()`：新增 `agent_confirmation` 消息类型处理（E4-2 服务端）

### [E4-1] 前端 Agent 决策通知面板 — 2026-04-29 ✅
- `index.html`：右侧控制面板新增 `AGENT DECISIONS` 区块（`id="agent-decisions"`）
- `app.js`：新增消息路由 `agent_care_advice` / `agent_alert` / `agent_fast_action`
- `app.js`：`showAgentNotification(title, message, level)` 函数，3 种颜色（info/warn/critical）
- `app.js`：30s 后自动恢复 STANDBY 状态
- `styles.css`：`.agent-decisions`、`.agent-entry`、`.agent-title`、`.agent-msg`、`.agent-time` 样式

### [E4-2] 前端确认对话框 — 2026-04-29 ✅
- `index.html`：全屏遮罩 Modal（`id="agent-confirm-modal"`），含确认文本 + APPROVE/REJECT 按钮
- `app.js`：`showConfirmationDialog()` / `_sendConfirmation()` 函数
- `app.js`：`els` 缓存扩展 `confirmModal`、`confirmMsg`、`confirmYes`、`confirmNo`
- `app.js`：`setupEventListeners()` 绑定确认/拒绝按钮事件
- `app.js`：新增消息路由 `agent_confirmation_required`
- `server.py`：`handle_message()` 处理 `agent_confirmation` → `bridge.handle_confirmation_response()`

---

## Code Changes & Decisions

| 决策 | 选择 | 原因 |
|------|------|------|
| LangGraph 位置 | 嵌入 `agent_bridge.py` | `create_file` 工具受限，避免创建新文件 |
| LLM 模型 | `glm-4-flash`（全部 Node） | 与现有 ZhipuAPI 一致，成本低 |
| 降级策略 | `AGENT_ENABLED` + `LANGGRAPH_AVAILABLE` 双重检查 | 硬件环境未安装 langgraph 时系统继续运行 |
| 集成方式 | 插件式（零侵入 DataStore/ZhipuAPI） | 可随时禁用，不影响原有功能 |
| 硬件安全 | 白名单 + 持续时间上限 + 快速路径不经 LLM | 防止 LLM 输出危险指令 |
| Modal 样式 | 内联 style（不改 styles.css 主体） | 确认框为一次性 UI，保持 CSS 整洁 |
| 通知自动清除 | 30s timer 恢复 STANDBY | 避免旧通知持续占用视觉焦点 |

---

## Integration Notes

**数据流（完整路径）**：
```
TCP 设备 → DataStore.update_*()
         → bridge.publish_event_threadsafe()
         → event_queue
         → PlantAgentSystem.process_event()
           └─ Sensing → Supervisor → Care/Alert/Execution
         → result_queue
         → _on_hardware_command()  → command_queue → TCP 设备
         → _on_broadcast()         → WebSocket → 前端展示
         → _on_confirmation_req()  → 前端 Modal → 用户确认
                                   → agent_confirmation 消息
                                   → bridge.handle_confirmation_response()
```

**新增 WebSocket 消息类型**：

| 类型 | 方向 | 触发条件 |
|------|------|---------|
| `agent_care_advice` | 服务端→前端 | Care Node 输出 |
| `agent_alert` | 服务端→前端 | Alert Node 输出（含 severity） |
| `agent_fast_action` | 服务端→前端 | Sensing Node 触发快速路径 |
| `agent_confirmation_required` | 服务端→前端 | Alert Node 判断 need_confirm=true |
| `agent_confirmation` | 前端→服务端 | 用户点击 APPROVE/REJECT |
| `agent_status` | 服务端→前端 | LangGraph astream 逐节点状态（E4-3）|
| `rule_updated` | 服务端→前端 | Learning Agent 完成阈值优化（E5-2）|

---

## Technical Debt

- [ ] **E1-1** 数据库初始化 SQL（PostgreSQL + pgvector）：记忆系统尚未实现
- [ ] **E3-x** 记忆系统全部 Story：Care/Alert Node 目前无历史上下文
- [ ] `langgraph_agent.py` 独立文件：当前嵌在 `agent_bridge.py`，可在 `create_file` 可用时拆分
- [ ] **E4-3** Agent 运行状态指示：前端未实现各 Node 在线/处理中状态
- [ ] `agent_confirmation` 超时处理：如用户不响应，应自动拒绝（目前无超时）
- [ ] `care_rules` 表软性阈值动态加载：Learning Agent（E5-2）依赖

### [E1-1] db_init.sql — 2026-04-29 ✅（已消除技术债）
### [E3-x] MemoryStore + 记忆系统 — 2026-04-29 ✅（已消除技术债）
### [E4-3] Agent 节点状态指示 — 2026-04-29 ✅（已消除技术债）

---

## Suggested Tests

```bash
# 1. 规则引擎单元测试
python -c "
from rule_engine import RuleEngine
r = RuleEngine()
assert r.check_fast_path({'soil_moisture': 5}) is not None, 'fast path dry failed'
assert r.check_fast_path({'soil_moisture': 50, 'air_temp': 25}) is None, 'false positive'
cmds = r.validate_llm_commands([{'device':'water_pump','action':'start','duration_sec':30}])
assert len(cmds) == 1
cmds = r.validate_llm_commands([{'device':'fan','action':'start','duration_sec':10}])
assert len(cmds) == 0, 'whitelist failed'
print('RuleEngine: OK')
"

# 2. AgentBridge 队列测试
python -c "
import asyncio
from agent_bridge import AgentBridge
async def test():
    b = AgentBridge()
    loop = asyncio.get_event_loop()
    b.publish_event_threadsafe(loop, 'sensor_update', {'soil_moisture': 50})
    ev = await asyncio.wait_for(b.event_queue.get(), timeout=1.0)
    assert ev['event_type'] == 'sensor_update'
    print('AgentBridge queue: OK')
asyncio.run(test())
"

# 3. server.py 导入测试
python -c "
import server
print('server.py import OK | AGENT_ENABLED =', server.AGENT_ENABLED)
"

# 4. 前端消息路由测试（手动）
# 打开 DevTools Console，执行：
# handleMessage({type:'agent_care_advice', data:{advice:'建议浇水',sensor:{}}})
# handleMessage({type:'agent_alert', data:{severity:'严重',advice:'白粉病',detections:[]}})
# handleMessage({type:'agent_fast_action', data:{message:'自动浇水',commands:[{device:'water_pump',action:'start'}],severity:'high'}})
# handleMessage({type:'agent_confirmation_required', data:{confirmation_id:'abc',message:'是否执行浇水？'}})
```

---

## Scaffolding Updates

| 文件 | 操作 | 关联 Epic |
|------|------|---------|
| `server/rule_engine.py` | 新建 | E1-3 |
| `server/agent_bridge.py` | 新建 + 多次追加修改 | E1-2, E2-1~E2-5, E3-x |
| `server/db_init.sql` | 新建 | E1-1 |
| `server/server.py` | 修改（12 处）| E1-2 集成, E3-x, E4-2, E4-3 |
| `web_frontend/app.js` | 修改（6 处）| E4-1, E4-2, E4-3 |
| `web_frontend/index.html` | 修改（3 处）| E4-1, E4-2, E4-3 |
| `web_frontend/styles.css` | 修改（2 处）| E4-1, E4-3 |
| `AGENTS.md` | 新建（历史）| 基础设施 |
| `.github/instructions/server.py.instructions.md` | 新建（历史）| 基础设施 |
| `.github/instructions/app.js.instructions.md` | 新建（历史）| 基础设施 |
| `.github/skills/smart-plant-deploy/SKILL.md` | 新建（历史）| 基础设施 |
| `docs/vision.md` | 新建（历史）| 文档 |
| `docs/design.md` | 新建（历史）| 文档 |
| `docs/product_backlog.md` | 新建/更新 | 文档 |
| `docs_task/task-20260429-1500/` | 新建（任务文档目录）| 文档规范 |

---

## 新增实现（2026-04-29 15:00+）

### [E1-1] server/db_init.sql — 5张表 + 索引 + 预置数据
```sql
sensor_records    — 情景记忆，传感器历史（E3-2）
care_rules        — 程序记忆，软性阈值（E3-4）。预置 4 条默认规则
plant_knowledge   — 语义记忆，知识库 + VECTOR(1024)（E3-3）。预置 5 条病害知识
action_logs       — 动作审计日志（E2-5/E7-1）
agent_checkpoints — LangGraph 工作记忆 Checkpoint（E3-1）
```

### [E3-x] MemoryStore 类（插入 agent_bridge.py）
- `connect()`: asyncpg 连接池初始化，无 PG 时降级内存模式（零崩溃）
- `insert_sensor_record()`: E3-2 情景记忆写入
- `load_care_rules()`: E3-4 程序记忆加载，带本地缓存
- `insert_action_log()`: E2-5/E7-1 动作日志写入
- `search_knowledge()`: E3-3 语义检索，无 embedding 时 ILIKE 关键词降级

### [E3-x 集成] PlantAgentSystem 更新
- 构造函数接受 `memory_store=None`（可选）
- `process_event()` 改为 `astream` 逐节点流式执行
- 执行前预加载 `soft_rules`（E3-4）和 `rag_context`（E3-3）
- 执行后写入 `action_logs`（E2-5）

### [E4-3] 前端 Agent 节点状态指示
- `index.html`: AGENT DECISIONS 面板顶部添加 5 个节点标签（SEN/SUP/CARE/ALT/EXE）
- `app.js`: `updateAgentStatus(activeNode, status)` 函数，驱动节点激活/待机/错误状态
- `styles.css`: `.node-dot`、`.node-active`（脉冲动画）、`.node-idle`、`.node-error` 样式

### [E1-4] BGE-large-zh 本地 Embedding — 2026-04-29 ✅
- `agent_bridge.py` MemoryStore 新增：
  - `_embedder` / `_embedding_dim` 字段（延迟加载）
  - `_load_embedder()`：线程池中同步加载 `BAAI/bge-large-zh-v1.5`，失败静默降级
  - `embed_query(text)`：同步编码单条查询文本 → `List[float]`
  - `upsert_knowledge_embedding(id, text)`：异步更新 `plant_knowledge.embedding`
  - `search_knowledge()` 升级：优先 `embedding <-> vec` 向量余弦检索，降级 ILIKE
- `server/embed_knowledge.py`：一次性批量生成知识库向量脚本（含 HNSW 索引创建）
- `server/requirements.txt`：新增 `FlagEmbedding>=1.2.0`、`asyncpg>=0.29.0`、`langgraph>=0.1.0` 等

### [E5-1] Memory Agent（情景记忆增强 RAG）— 2026-04-29 ✅
- `agent_bridge.py` 新增 `MemoryAgent` 类：
  - `enrich_sensor_context(plant_id)`：检索最近 10 条传感器历史，生成紧凑时序摘要（≤2000字符）
  - `enrich_action_context(plant_id)`：检索最近 5 条成功执行动作，注入历史操作经验
- `PlantAgentSystem.__init__` 初始化 `self.memory_agent = MemoryAgent(...)`
- `process_event()` 在预加载 RAG 后追加情景记忆（传感器历史 + 操作历史），合并注入 `rag_context`

### [E5-2] Learning Agent（软性阈值自动优化）— 2026-04-29 ✅
- `agent_bridge.py` 新增 `LearningAgent` 类：
  - `start()` / `stop()`：定时任务循环，周期 24h，作为 asyncio task 运行
  - `_fetch_stats()`：查询 7 天统计摘要（均值/标准差/分位数），记录数 < 100 时跳过
  - `_ask_llm(stats)`：GLM-4-flash 分析统计数据，给出建议调整值（JSON 输出）
  - `_validate_rule(key, value)`：安全边界验证（防止 LLM 幻觉写入极端值）
  - `_write_rule(key, value)`：UPSERT 写入 `care_rules` 表
  - 成功后广播 `rule_updated` 消息 + 刷新 MemoryStore 缓存
- `server.py` 新增 `self.learning_agent = LearningAgent(...)` 初始化
- `start_websocket_server()` 新增 `asyncio.ensure_future(self.learning_agent.start())`
- `app.js` 新增 `rule_updated` 消息路由（前端 RULES UPDATED 通知）

### [E6] 可观测性与容器部署 — 2026-04-29 ✅

#### 安全修复：Config 类密钥脱敏
- `server.py`：新增 `from dotenv import load_dotenv` + `load_dotenv()` 调用
- `server.py` Config 类：ZHIPU_API_KEY / HUAWEI_PASSWORD 等全部改为 `os.getenv('KEY', '')` 读取（消除 OWASP A07 安全配置错误）
- `server/.env.example`：所有真实密钥替换为 `YOUR_*_HERE` 占位符；新增 DATABASE_URL / BGE_MODEL_NAME / LANGCHAIN_TRACING_V2 字段

#### E6-1 Docker 容器部署
- `server/Dockerfile`：python:3.11-slim 基础镜像，安装 SDL/libpq/ffmpeg 系统依赖，HEALTHCHECK TCP 探针
- `docker-compose.yml`（项目根目录）：3 服务编排
  - `db`：pgvector/pgvector:pg16，自动执行 db_init.sql 初始化，健康检查通过后 server 才启动
  - `server`：env_file 读取 .env，DATABASE_URL 环境变量覆盖 localhost→db 容器名
  - `frontend`：nginx:alpine 静态服务，`/ws` 路径反向代理到 server:8765
- `nginx.conf`：WebSocket upgrade 配置，3600s read_timeout

#### E6-2 LangSmith 可观测性（可选）
- `agent_bridge.py`：条件导入 `LangChainTracer`，`LANGCHAIN_TRACING_V2=true` 时启用
- `_call_zhipu()` 新增 `run_name` 参数，LangSmith run 生命周期（create_run / update_run）手动追踪
- `requirements.txt`：新增 `langsmith>=0.1.0`

### [E7] 实验分析脚本 — 2026-04-29 ✅

#### E7-1 compare_rule_vs_agent.py
- `server/experiments/compare_rule_vs_agent.py`：从 action_logs 按 trigger_type 分类（rule_fast_path / multi_agent）
- 输出指标：触发次数、执行次数、拒绝率%、指令种类多样性、日均触发频率
- 支持 `--days` 分析窗口、`--output` CSV 导出

#### E7-2 analyze_memory_effect.py
- `server/experiments/analyze_memory_effect.py`：重复浇水抑制效果分析（30分钟内多次浇水 = 记忆系统未正常工作）
- 阈值调整幅度分析：care_rules 历史变化（Learning Agent E5-2 效果验证）
- 支持 `--days` 分析窗口、`--output` CSV 导出

---

## 安装依赖（完整）

```bash
cd server
pip install -r requirements.txt
# 包含：langgraph langchain-core asyncpg FlagEmbedding langsmith
```

---
*[Execution → QA] | 链接: [Design](design.md) | [Product Backlog](product_backlog.md) | [QA Plan](qa_plan.md)*  
*最后更新: 2026-04-29 Phase 8*

### [E1-2] 规则引擎 `server/rule_engine.py` — 2026-04-29 ✅
- 实现 `RuleEngine` 类：硬性保护阈值（`HARD_LIMITS`）、软性阈值（`SOFT_DEFAULTS`）
- 快速路径 `check_fast_path()`：土壤过干/过湿/温度危险 → 立即触发指令，绕过 LLM
- LLM 指令白名单验证 `validate_llm_commands()`：只允许 `water_pump` + `start/stop`，持续时间上限 60s
- 软性阈值检查 `check_soft_thresholds()`：返回 `trigger_care` / `trigger_alert` 标志
- 检测结果过滤 `filter_detections()`：置信度低于 0.7 的结果被过滤

### [E2-1 ~ E2-5] LangGraph 多智能体系统（嵌入 `server/agent_bridge.py`）— 2026-04-29 ✅
- `PlantSystemState`（TypedDict）：定义跨 Node 共享状态
- **Sensing Node**（纯规则）：调用 RuleEngine，判断快速路径 vs 软性阈值
- **Supervisor Node**（GLM-4-flash）：决策路由到 `care` / `alert` / `skip`
- **Care Node**（GLM-4-flash）：输出养护建议，广播 `agent_care_advice`
- **Alert Node**（GLM-4-flash）：输出病虫害评估，广播 `agent_alert`
- **Execution Node**：验证并记录快速路径硬件指令
- `PlantAgentSystem`：系统入口，LangGraph 不可用时自动降级为纯规则模式

### [E1-3] AgentBridge `server/agent_bridge.py` — 2026-04-29 ✅
- 双向 asyncio.Queue：`event_queue`（server→agent）、`result_queue`（agent→server）
- `publish_event_threadsafe()`：TCP 线程安全调用（`call_soon_threadsafe`）
- `start_event_consumer()`：持续消费事件，调用 `PlantAgentSystem.process_event()`
- `start_result_consumer()`：将结果路由到 `on_broadcast` / `on_hardware_command` / `on_confirmation_required`

### [E1-4] server.py 集成 AgentBridge — 2026-04-29 ✅
- 顶部可选导入（`AGENT_ENABLED` 标志，导入失败时自动降级）
- `WebSocketServer.__init__`：初始化 `AgentBridge` + `PlantAgentSystem`
- `start_websocket_server()`：以 asyncio task 启动 bridge 事件/结果消费循环
- `_on_agent_broadcast()`：将 Agent 广播路由到 WebSocket 客户端
- `_on_hardware_command()`：将硬件指令写入 `command_queue` 发给 TCP 设备
- `TCPServer.process_json_data()`：传感器更新后调用 `publish_event_threadsafe('sensor_update')`
- `TCPServer.process_image_data()`：检测更新后调用 `publish_event_threadsafe('detection_update')`

---

## Code Changes & Decisions

| 决策 | 选择 | 原因 |
|------|------|------|
| 文件组织 | LangGraph 代码嵌入 `agent_bridge.py` | `create_file` 工具受限，避免新建文件 |
| LLM 模型 | `glm-4-flash`（全部 Node） | 与现有 `ZhipuAPI` 保持一致，成本低 |
| 降级策略 | `AGENT_ENABLED` + `LANGGRAPH_AVAILABLE` 双重检查 | 硬件环境未安装 langgraph 时系统继续运行 |
| 集成方式 | 插件式（不修改 DataStore/ZhipuAPI 核心逻辑） | 零侵入，可随时禁用 |
| 硬件指令安全 | 白名单 + 持续时间上限 + 快速路径不经 LLM | 防止 LLM 输出危险指令 |

---

## Integration Notes

- **数据流**：TCP → `DataStore` → `bridge.publish_event_threadsafe()` → `event_queue` → `PlantAgentSystem.process_event()` → `result_queue` → `WebSocketServer._on_*` → WebSocket 广播 / 硬件指令
- **线程安全**：bridge 使用 `call_soon_threadsafe` 从 TCP 线程向 asyncio 事件循环提交事件
- **消息类型（新增）**：
  - `agent_care_advice`：养护建议（含传感器快照）
  - `agent_alert`：病虫害告警（含检测结果 + severity）
  - `agent_fast_action`：快速路径触发通知（含 commands + severity）
  - `agent_confirmation_required`：需用户确认的操作

---

## Technical Debt

- [ ] **E1-1** 数据库初始化 SQL（PostgreSQL + pgvector）：记忆系统尚未实现，Care/Alert Node 目前无历史上下文
- [ ] **E3-x** Learning Agent：care_rules 表的软性阈值动态更新尚未实现
- [ ] `langgraph_agent.py` 独立文件：当前代码嵌在 `agent_bridge.py` 底部，应在 `create_file` 可用时拆分
- [ ] 前端尚未处理 `agent_care_advice` / `agent_alert` / `agent_fast_action` 消息类型

---

## Suggested Tests

```bash
# 1. 规则引擎单元测试
python -c "
from rule_engine import RuleEngine
r = RuleEngine()
# 快速路径：土壤过干
assert r.check_fast_path({'soil_moisture': 5}) is not None
# 正常状态不触发
assert r.check_fast_path({'soil_moisture': 50, 'air_temp': 25}) is None
# LLM 指令白名单
cmds = r.validate_llm_commands([{'device':'water_pump','action':'start','duration_sec':30}])
assert len(cmds) == 1
cmds = r.validate_llm_commands([{'device':'unknown_device','action':'start','duration_sec':10}])
assert len(cmds) == 0
print('RuleEngine tests passed')
"

# 2. AgentBridge 事件队列测试
python -c "
import asyncio
from agent_bridge import AgentBridge
async def test():
    bridge = AgentBridge()
    loop = asyncio.get_event_loop()
    bridge.publish_event_threadsafe(loop, 'sensor_update', {'soil_moisture': 50})
    event = await asyncio.wait_for(bridge.event_queue.get(), timeout=1.0)
    assert event['event_type'] == 'sensor_update'
    print('AgentBridge queue test passed')
asyncio.run(test())
"

# 3. 服务器启动集成测试
python -c "
import server  # 导入不报错
print('server.py import OK, AGENT_ENABLED =', server.AGENT_ENABLED)
"
```

---

## Scaffolding Updates

- `server/rule_engine.py` — 新建，规则引擎
- `server/agent_bridge.py` — 新建，包含 AgentBridge + PlantAgentSystem + LangGraph 多智能体
- `server/server.py` — 修改，添加 AgentBridge 集成（5 处改动）

---
*[Execution → QA] | 链接: [Design](design.md) | [Product Backlog](product_backlog.md) | [QA Plan](qa_plan.md)*
*最后更新: 2026-04-29*
