# Learning Doc — 从零理解智慧植物多智能体系统

> **任务**: task-20260429-1500 | **面向读者**: 有基础 Python 经验，但对 LangGraph/asyncio/WebSocket 完全陌生

---

## 前置知识清单

阅读本文档前，你只需要了解：
- Python 基础语法（函数、类、字典）
- 知道什么是 HTTP（浏览器和服务器通信）
- 知道什么是数据库（表、行、列）

**其他所有概念均在本文档内解释。**

---

## 一、核心概念讲解

### 1.1 什么是 WebSocket？

**生活比喻**：普通 HTTP 就像发信——你写一封信，等对方回一封，然后连接断开。WebSocket 就像打电话——连接建立后双方随时可以说话，不需要每次重新拨号。

在本系统中：
- 服务器检测到植物缺水 → 立刻"打电话"给浏览器 → 浏览器立刻显示告警
- 用户在浏览器说了一句话 → 实时发给服务器 → 服务器立刻回复

```python
# 最小可运行示例（服务端，需 pip install websockets）
import asyncio
import websockets

async def handler(websocket):
    await websocket.send('你好，植物！')     # 服务器主动推送
    msg = await websocket.recv()             # 等待客户端消息
    print(f'收到: {msg}')

async def main():
    async with websockets.serve(handler, 'localhost', 8765):
        await asyncio.Future()              # 永久运行

asyncio.run(main())
```

### 1.2 什么是 asyncio？

**生活比喻**：一个人同时管理 100 个对话。他不是同时说话（多线程），而是：说完一句话等对方回复时，先去回复另一个人，等消息来了再切回来。这叫"协作式多任务"。

`async def` 定义可"暂停"的函数，`await` 表示"我先等着，你去做其他事"：

```python
import asyncio

async def 浇水(植物名):
    print(f'开始给 {植物名} 浇水')
    await asyncio.sleep(3)    # 等3秒（期间可做其他事）
    print(f'{植物名} 浇水完成')

async def main():
    # 同时给两株植物浇水，总共只需要3秒（而非6秒）
    await asyncio.gather(
        浇水('玫瑰'),
        浇水('多肉')
    )

asyncio.run(main())
```

### 1.3 什么是 LangGraph？

**生活比喻**：工厂流水线。每个工人（Node，节点）做一道工序，工序之间有传送带（Edge，边）连接，管理员（Router，路由）决定送去哪个工人。

在本系统中：
```
传感器数据 → [Sensing节点 检查是否紧急]
                        ↓ 不紧急
              [Supervisor节点 GLM决策]
                  ↓care          ↓alert
        [Care节点 养护建议]  [Alert节点 病虫害评估]
                  ↓                  ↓
              [完成，广播给前端]
```

```python
# 最小可运行示例（需 pip install langgraph）
from langgraph.graph import StateGraph, END
from typing_extensions import TypedDict

class State(TypedDict):     # 流水线上传递的"箱子"
    message: str
    result: str

def 节点A(state: State) -> State:
    return {**state, "result": f"处理了: {state['message']}"}

graph = StateGraph(State)
graph.add_node("A", 节点A)
graph.set_entry_point("A")
graph.add_edge("A", END)
app = graph.compile()

result = app.invoke({"message": "植物缺水", "result": ""})
print(result["result"])    # 输出: 处理了: 植物缺水
```

### 1.4 什么是 TypedDict？

**比喻**：一个有固定格式的信封。规定了信封里必须有哪些内容，类型是什么。

```python
from typing_extensions import TypedDict

class 传感器数据(TypedDict):
    温度: float
    湿度: float
    是否浇水: bool

# 使用时像普通字典，但有类型提示
数据: 传感器数据 = {"温度": 25.5, "湿度": 60.0, "是否浇水": False}
```

### 1.5 什么是 PostgreSQL + pgvector？

**比喻**：pgvector 是给 PostgreSQL 数据库安装的"相似度搜索引擎"。普通数据库能查"湿度等于50"，pgvector 能查"和这段描述最相似的知识"。

```sql
-- 存入知识（embedding 由 BGE 模型生成）
INSERT INTO plant_knowledge (content, embedding) VALUES ('白粉病处置方法...', '[0.1, 0.2, ...]');

-- 找最相似的知识（<-> 表示余弦距离，越小越相似）
SELECT content FROM plant_knowledge
ORDER BY embedding <-> '[0.15, 0.18, ...]'
LIMIT 3;
```

### 1.6 什么是 Embedding（文本向量化）？

**比喻**：把文字翻译成数字坐标。"白粉病"和"植物霉菌病"在语义上相近，翻译后的坐标在空间中也靠近。普通关键词搜索找不到"霉菌病"（因为字面不匹配），向量搜索能找到（因为语义相近）。

本项目使用 **BGE-large-zh**（百度 BAAI 开源）：
- 输入：一段中文文本
- 输出：1024 维浮点向量
- 存入：pgvector 的 `VECTOR(1024)` 列

```python
# 最小可运行示例（需 pip install FlagEmbedding）
from FlagEmbedding import FlagModel

model = FlagModel(
    "BAAI/bge-large-zh-v1.5",
    query_instruction_for_retrieval="为这个句子生成表示以用于检索相关文章：",
    use_fp16=True,
)

# 编码查询（自动加 instruction 前缀）
query_vec = model.encode_queries(["白粉病如何处理"])[0]
print(f"向量维度: {len(query_vec)}")    # 1024

# 编码文档（不加前缀）
doc_vecs = model.encode(["白粉病处置方法：摘除病叶，喷施三唑酮..."])
print(f"文档向量维度: {doc_vecs.shape}")  # (1, 1024)
```

---

## 二、项目结构理解

### 2.1 三个关键文件

| 文件 | 角色 | 比喻 |
|------|------|------|
| `server.py` | 总调度员 | 收发所有消息，协调各模块 |
| `agent_bridge.py` | 智能体大脑 | 分析数据，做出决策 |
| `rule_engine.py` | 安全员 | 审查所有决策，防止危险操作 |

### 2.2 数据如何流动

```
[Hi3861 传感器] --TCP--> [server.py TCPServer]
                                  |
                    [DataStore 内存存储] --> [WebSocket 推送给浏览器]
                                  |
                    [AgentBridge.publish_event_threadsafe]
                                  |
                            [event_queue]
                                  |
                    [PlantAgentSystem.process_event]
                                  |
                    [LangGraph StateGraph 推理]
                                  |
                            [result_queue]
                                  |
                    [WebSocket 广播决策给浏览器]
```

---

## 三、项目实战复现（从零搭建）

### 步骤1：安装依赖

```bash
pip install websockets pygame requests python-dotenv
pip install langgraph langchain-core typing_extensions asyncpg
```

### 步骤2：创建 rule_engine.py

```python
# 安全规则引擎
HARD_LIMITS = {
    "soil_moisture_min": 10.0,   # 土壤湿度低于此值立即浇水
    "soil_moisture_max": 90.0,   # 高于此值立即停止
}

class RuleEngine:
    def check_fast_path(self, sensor):
        soil = sensor.get("soil_moisture")
        if soil is not None and soil < HARD_LIMITS["soil_moisture_min"]:
            return {"trigger": "soil_too_dry", 
                    "commands": [{"device": "water_pump", "action": "start"}]}
        return None  # 不触发快速路径
```

### 步骤3：定义 Agent 状态

```python
from typing_extensions import TypedDict
from typing import Dict, Any, List, Optional

class PlantSystemState(TypedDict):
    sensor_snapshot: Dict[str, Any]    # 传感器数据快照
    fast_path: bool                     # 是否触发快速路径
    fast_path_result: Optional[Dict]
    soft_threshold_result: Dict         # 软性阈值检查结果
    next_agent: str                     # 路由目标
    care_advice: str                    # Care Agent 的建议
    websocket_broadcast: Dict           # 最终广播内容
```

### 步骤4：构建 LangGraph

```python
from langgraph.graph import StateGraph, END

def sensing_node(state):
    # 检查是否需要快速响应
    rule_engine = RuleEngine()
    fast = rule_engine.check_fast_path(state["sensor_snapshot"])
    if fast:
        return {**state, "fast_path": True, "fast_path_result": fast}
    return {**state, "fast_path": False}

def route(state):
    return "execution" if state["fast_path"] else "skip"

g = StateGraph(PlantSystemState)
g.add_node("sensing", sensing_node)
g.add_node("execution", lambda s: s)
g.add_node("skip", lambda s: s)
g.set_entry_point("sensing")
g.add_conditional_edges("sensing", route, 
                         {"execution": "execution", "skip": "skip"})
g.add_edge("execution", END)
g.add_edge("skip", END)
app = g.compile()

# 测试
result = app.invoke({"sensor_snapshot": {"soil_moisture": 5}, 
                     "fast_path": False, "fast_path_result": None,
                     "soft_threshold_result": {}, "next_agent": "skip",
                     "care_advice": "", "websocket_broadcast": {}})
print(result["fast_path"])  # True
```

### 步骤5：连接 WebSocket

```python
import asyncio, websockets, json

clients = set()

async def broadcast(msg):
    if clients:
        await asyncio.gather(*[c.send(json.dumps(msg)) for c in clients])

async def handler(ws):
    clients.add(ws)
    try:
        async for msg in ws:
            data = json.loads(msg)
            # 触发 Agent 处理...
    finally:
        clients.remove(ws)

asyncio.run(websockets.serve(handler, "localhost", 8765).__aenter__())
```

### 步骤6：初始化数据库（可选）

```bash
createdb smart_plant
psql -d smart_plant -f server/db_init.sql
```

设置环境变量：
```
DATABASE_URL=postgresql://user:password@localhost/smart_plant
```

### 步骤7：启动完整系统

```bash
cd server
python server.py   # 监听 TCP:5000 和 WS:8765

# 新终端
cd web_frontend
python -m http.server 8000  # 访问 http://localhost:8000
```

---

## 四、常见误区与调试技巧

### 误区1：以为 async 函数可以直接调用

```python
# ❌ 错误
result = my_async_function()   # 这只是创建了协程对象，没有执行

# ✅ 正确
result = await my_async_function()      # 在 async 函数内
result = asyncio.run(my_async_function())  # 在同步代码中
```

### 误区2：在 asyncio 事件循环线程中调用阻塞函数

```python
# ❌ 错误：在 WebSocket handler 中直接调用阻塞的数据库操作
async def handler(ws):
    data = requests.get("...")   # 阻塞！会卡死所有 WebSocket 客户端

# ✅ 正确：使用 run_in_executor 或 asyncpg
async def handler(ws):
    data = await asyncio.get_event_loop().run_in_executor(None, requests.get, "...")
    # 或使用原生异步库：asyncpg, aiohttp
```

### 误区3：跨线程调用 asyncio

```python
# ❌ 错误：从 TCP 线程中直接 await
def tcp_handler():
    await ws_server.broadcast(...)  # SyntaxError，普通函数不能 await

# ✅ 正确：使用 run_coroutine_threadsafe
def tcp_handler():
    asyncio.run_coroutine_threadsafe(
        ws_server.broadcast(...),
        ws_server.loop    # 需要持有事件循环引用
    )
```

### 误区4：LangGraph StateGraph 节点必须返回完整状态

```python
# ❌ 错误：只返回修改的字段
def node(state):
    return {"result": "done"}   # 其他字段会丢失！

# ✅ 正确：用 {**state, ...} 合并
def node(state):
    return {**state, "result": "done"}
```

---

## 五、自测练习

**Q1**: asyncio 中 `await` 的作用是什么？  
**A1**: 告诉事件循环"这里可以暂停，先去处理其他任务"。被 await 的操作通常是 I/O 等待（网络、文件、数据库），暂停期间 CPU 可以做其他事。

**Q2**: LangGraph 中 `StateGraph` 的 "State" 是什么概念？  
**A2**: 在图中所有节点之间传递的共享数据字典（TypedDict）。每个节点接收状态作为输入，返回更新后的状态作为输出。

**Q3**: 为什么 `rule_engine.py` 的 `validate_llm_commands()` 要有白名单？  
**A3**: LLM 可能生成任意设备指令（如"关闭所有电源"）。白名单确保只有已知安全设备（`water_pump`）和已知安全动作（`start`/`stop`）能被执行，防止 LLM 幻觉导致硬件损坏。

**Q4**: `MemoryStore.connect()` 失败时系统会崩溃吗？  
**A4**: 不会。MemoryStore 实现了降级策略：连接失败时 `self._pool = None`，后续所有数据库方法在开头检查 `if not self._pool: return`，降级为内存缓存模式继续运行。

**Q5**: `publish_event_threadsafe` 为什么不直接用 `await`？  
**A5**: 因为 TCP 处理函数 `handle_client()` 运行在普通线程（非 asyncio）中，不能使用 `await`。必须用 `call_soon_threadsafe` 将协程调度到正确的 asyncio 事件循环线程中执行。

---

## 六、参考资料（延伸阅读）

> 本文档已覆盖项目所需全部知识，以下资料仅作拓展。

### 入门
- Python asyncio 官方文档：https://docs.python.org/3/library/asyncio.html
- WebSocket 协议简介：https://developer.mozilla.org/zh-CN/docs/Web/API/WebSocket

### 进阶  
- LangGraph 官方文档：https://langchain-ai.github.io/langgraph/
- pgvector 使用指南：https://github.com/pgvector/pgvector

### 论文
- LangGraph 原始论文（ReAct）: "ReAct: Synergizing Reasoning and Acting in Language Models"
- 向量数据库 RAG: "Retrieval-Augmented Generation for Knowledge-Intensive NLP Tasks"
</content>
