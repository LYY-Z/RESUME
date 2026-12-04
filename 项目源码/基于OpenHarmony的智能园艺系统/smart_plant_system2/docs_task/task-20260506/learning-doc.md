# 学习文档 — 智慧植物系统 v2.0 重构

> 面向零基础读者。你只需了解 Python 基础语法和 HTML/CSS 基本概念，其余所有技术术语均在文档内解释。

---

## 前置知识清单

阅读本文档前，仅需具备以下知识：
1. Python 基础语法（变量、函数、循环）
2. HTML/CSS 基本概念（标签、选择器、属性）
3. 了解"客户端"和"服务器"的概念

其余所有概念本文档均会逐一解释。

---

## 一、核心概念讲解

### 1.1 WebSocket — 实时"热线电话"

**类比**：普通 HTTP 请求像发短信（一问一答），WebSocket 像打热线电话（双方随时可以说话）。

**为什么需要它**：传感器数据每秒都在变化，如果用 HTTP 轮询（每秒问一次"有新数据吗？"），浪费带宽且有延迟。WebSocket 建立一次连接后，服务器有数据时**主动推送**。

**在本项目中的角色**：
- 服务器（`server.py`）同时监听 WebSocket 端口 8765（新系统）和 8766（旧系统）。
- 前端（`app.js`）连接后接收 JSON 消息，按 `msg.type` 路由到不同的 UI 更新逻辑。

```javascript
// 最小可运行示例（浏览器控制台粘贴即可）
const ws = new WebSocket('ws://localhost:8765');
ws.onopen    = () => console.log('连接成功');
ws.onmessage = (e) => {
    const msg = JSON.parse(e.data);
    console.log('收到消息类型:', msg.type, msg.data);
};
ws.onclose   = () => console.log('连接断开，3秒后重连...');
```

---

### 1.2 Multi-Agent 系统 — 分工明确的"工厂流水线"

**类比**：想象一座工厂，每台机器只做一件事：
- **QC 检测机**（SensingAgent）：只负责接收原料（传感器数据），标准化为工厂格式。
- **调度员**（SupervisorAgent）：看一眼报告，决定送给哪条生产线。
- **快速路径**（ExecutionAgent）：紧急情况直接执行，不等工程师开会。
- **咨询工程师**（AlertAgent/CareAgent）：需要专家意见时才调用（使用 LLM）。
- **下班打卡**（SkipAgent）：一切正常时直接跳过，不浪费资源。

**为什么需要它**：每次传感器更新都调用大模型（LLM）成本高且慢。Multi-Agent 架构让正常情况（约 70%）完全绕过 LLM，只在真正需要时才"请出工程师"。

```
传感器数据
    │
    ▼
SensingAgent（数据预处理）
    │
    ▼
SupervisorAgent（路由决策）
    ├─ 极端值（土壤<5% 或温度>45°C） ──→ ExecutionAgent（<10ms 执行）
    ├─ 告警级（多项异常）           ──→ AlertAgent（RAG + LLM）
    ├─ 关怀级（单项轻微异常）       ──→ CareAgent（RAG + LLM）
    └─ 正常                         ──→ SkipAgent（直接跳过）
```

---

### 1.3 RAG — "考前翻笔记"的 AI

**全称**：Retrieval-Augmented Generation（检索增强生成）

**类比**：学生答题时带着笔记本。AI 回答问题前先在向量数据库里搜索相关知识（如"土壤湿度低于 30% 的处理案例"），然后把找到的内容附在问题前一起发给大模型，让答案更有针对性，而非靠 AI "凭空想象"。

**在本项目中的角色**：当 CareAgent/AlertAgent 被触发时，先从 PostgreSQL（向量扩展 pgvector）检索历史护理记录和专家知识，再将检索结果作为上下文交给 LLM 生成建议。

---

### 1.4 CSS Flex 布局的"min-height: 0 陷阱"

**问题描述**：给容器设了 `height: 100vh; overflow: hidden`，子元素仍然溢出？

**原因（CSS 规范细节）**：
在 CSS Flexbox 规范中，flex 子项的 `min-height` 默认值是 **`auto`**（不是 0）。
`auto` 意味着子项的最小高度等于其**内容高度**，flex 压缩算法不会让子项比内容更小。

```css
/* ❌ 错误示范：面板会随内容撑高整个页面 */
.panel { flex: 1; overflow: hidden; }

/* ✅ 正确方式：两个属性缺一不可 */
.panel { flex: 1; overflow: hidden; min-height: 0; }

/* ✅ 内部可滚动区：内容多时在区块内滚动，不影响外层 */
.chat-history { flex: 1; min-height: 0; overflow-y: auto; }
```

**记忆口诀**："Flex 子项要固高，min-height 得设 0。"

---

### 1.5 CSS Grid — 精确到像素的"格子布局"

**类比**：办公室工位的格子隔断，可以指定每列宽度。

```css
/* 三栏布局：左列固定 240px，右列固定 268px，中间弹性拉伸 */
main.dashboard {
    display: grid;
    grid-template-columns: 240px 1fr 268px;
    gap: 8px;
}
```

`1fr` 表示"剩余空间全给我"，随着窗口宽度变化自动伸缩，左右两栏保持固定宽度。

---

### 1.6 asyncio 与线程的跨边界通信

**问题背景**：`server.py` 同时运行 TCP 线程（接收硬件数据）和 asyncio 事件循环（WebSocket 广播）。TCP 线程不在 asyncio 的"管辖范围"内，不能直接调用 `await`。

**正确方式**：`loop.call_soon_threadsafe()`

```python
# 在 TCP 线程中（同步线程）
def on_new_sensor_data(data):
    # 通过此方法，把任务"投递"到 asyncio 事件循环
    loop.call_soon_threadsafe(
        queue.put_nowait,   # 在 asyncio 线程中执行的同步函数
        data
    )

# 在 asyncio 协程中消费队列
async def broadcast_loop():
    while True:
        data = await queue.get()
        await ws_server.broadcast(data)
```

**为什么用 `call_soon_threadsafe` 而不是 `asyncio.run_coroutine_threadsafe`**：
- 后者需要 `.result()` 等待，会阻塞调用线程。
- 传感器数据每秒多次，阻塞 TCP 线程会导致数据积压丢失。
- `call_soon_threadsafe` 是**非阻塞投递**，适合高频事件。

---

### 1.7 threading.Event — 线程间的"信号枪"

**类比**：马拉松起跑线上，发令员鸣枪（set），所有选手同时起跑（wake）。

**在 simulate_dual.py 中的用途**：确保新旧两个系统在同一时刻使用同一份传感器数据（可信对比的前提）。

```python
import threading, time

data_event = threading.Event()
shared_data = {}

def generator():
    """数据生成线程：每 3 秒生成一份数据，通知消费者"""
    while True:
        shared_data.update({"temp": 25.0, "soil": 45.0})
        data_event.set()    # 鸣枪（通知所有等待线程）
        data_event.clear()  # 立即重置（"脉冲"模式，只通知一轮）
        time.sleep(3)

def consumer(name):
    """消费者线程：等待信号后立即读取共享数据"""
    while True:
        data_event.wait(timeout=10)  # 阻塞等待，最多10秒超时
        print(f"[{name}] 收到数据: {shared_data.copy()}")

# 启动
t_gen  = threading.Thread(target=generator)
t_new  = threading.Thread(target=consumer, args=("新系统",))
t_old  = threading.Thread(target=consumer, args=("旧系统",))
t_gen.start(); t_new.start(); t_old.start()
```

---

## 二、项目实战复现（从零到运行）

> 本节按照真实操作顺序引导，过滤了所有失败路径。

### 步骤 1：克隆/获取代码

```bash
# 假设代码已在本地 f:\smart_plant\smart_plant_system2
cd f:\smart_plant\smart_plant_system2\server
```

### 步骤 2：安装 Python 依赖

```bash
pip install -r requirements.txt
# 如需完整 LangGraph 功能（可选）：
pip install langgraph>=0.1.0 langchain langchain-community
```

### 步骤 3：配置环境变量

```bash
# 复制模板文件
copy .env.example .env
```

编辑 `.env`，填入以下内容（替换为真实值）：
```
ZHIPU_API_KEY=YOUR_KEY_HERE
HUAWEI_ASR_URL=YOUR_URL_HERE
HUAWEI_TTS_URL=YOUR_URL_HERE
```

> ⚠️ 安全提示：`.env` 文件已在 `.gitignore` 中，**永远不要提交到 Git**。

### 步骤 4：启动服务器

```bash
python server.py
# 期望输出：TCP :5000 ready, WS :8765 ready
```

### 步骤 5：启动前端

```bash
cd ..\web_frontend
python -m http.server 8000
```

访问 http://localhost:8000/index.html

### 步骤 6：注入测试数据（无需硬件）

```bash
cd ..\server
python simulate_device.py
```

此时前端应能看到传感器数值实时变化。

### 步骤 7（可选）：对比实验

```bash
# 启动旧系统（需另开终端）
cd server\old_server
python server.py

# 启动双路模拟（需另开终端）
cd server
python simulate_dual.py
```

访问 http://localhost:8000/agent-lab.html 查看对比。

---

## 三、常见误区与调试技巧

### 误区 1：CSS `overflow: hidden` 加了但仍然溢出

**根因**：忘记加 `min-height: 0`。两个属性必须同时存在：
```css
.panel { overflow: hidden; min-height: 0; }  /* 缺一不可 */
```

### 误区 2：`[WinError 10061] 连接被拒绝`

**根因**：模拟器先于服务器启动，或服务器未启动。
**解决**：先启动 `server.py`，再运行 `simulate_device.py`。模拟器每 5 秒自动重试，不需要重启。

### 误区 3：Agent 从不触发，一直 SKIP

**根因**：模拟数据范围与触发阈值没有交集。
**排查**：检查 `server.py` 中 `_SIM_SCENARIOS` 的数据范围是否与 `plant_graph.py` 中阈值重叠：
```python
# 触发 CARE 的软阈值
CARE_THRESHOLDS = {"soil_moisture": 45, "air_temp": 30}

# 模拟数据必须覆盖阈值边界（如 soil=3-70% 才能触发 care）
```

### 误区 4：LangGraph 未找到，系统报错退出

**根因**：未安装 LangGraph，但代码未做降级处理。
**解决**：确认 `plant_graph.py` 顶部有 try/except 捕获 ImportError，并降级到规则引擎（`_fallback()` 模式）。系统应当在无 LangGraph 的情况下仍能运行。

### 误区 5：Agent Lab 两栏数据不同步

**根因**：`simulate_dual.py` 两路传感器独立生成随机数。
**解决**：确认使用共享 `_current_sensor_data` + `threading.Event` 信号同步模式（见 1.7 节）。

---

## 四、自测练习

### 题目 1
在 CSS Flex 布局中，要使子元素可以被压缩到比其内容更小，需要设置什么属性？

**答案**：`min-height: 0`（或 `min-width: 0`，取决于主轴方向）。CSS 规范中 flex 子项默认 `min-height: auto`，等于内容高度，必须显式设为 0 才允许收缩。

---

### 题目 2
在 Python 多线程环境中，TCP 线程需要向 asyncio 事件循环提交一个任务，应该用哪个函数？为什么不能直接 `await`？

**答案**：使用 `loop.call_soon_threadsafe(func, args)`。不能直接 `await` 是因为 `await` 只能在协程（asyncio 线程）内部使用；在普通线程中调用会抛出 `RuntimeError`。

---

### 题目 3
`threading.Event` 的 `set()` 后立即 `clear()` 的模式叫什么？它适合什么场景？

**答案**：叫"脉冲（Pulse）"模式。适合"通知所有等待者本轮数据已就绪，下一轮等下次信号"的场景。如果不 `clear()`，后续调用 `wait()` 的线程会立即返回（因为 Event 仍为 set 状态），无法区分"新信号"和"旧信号"。

---

### 题目 4
Multi-Agent 系统中，为什么要设计"跳过路径"（SkipAgent）？直接每次都调用 LLM 有什么问题？

**答案**：
1. **成本**：LLM API 按 Token 计费，每秒一次传感器更新 × 24 小时 = 86400 次/天，代价极高。
2. **延迟**：LLM 响应时间通常 1-5 秒，而紧急情况（如设备过热）需要毫秒级响应。
3. **意义**：传感器数据 70% 以上处于正常范围，"一切正常"本身不需要 AI 建议。

---

### 题目 5
WebSocket 消息中，`msg.type` 字段的作用是什么？前端如何根据它路由到不同的 UI 更新函数？

**答案**：`msg.type` 是消息分类标签，前端用 `switch` 或 `if-else` 路由：
```javascript
function handleMessage(msg) {
    switch (msg.type) {
        case 'sensor_update':    updateSensorUI(msg.data);  break;
        case 'detection_update': updateDetectionUI(msg.data); break;
        case 'agent_skip':       showSkipBadge(msg.data);  break;
        case 'chat_message':     appendChatMessage(msg.data); break;
    }
}
```
这样每种消息只触发对应的 UI 更新，不影响其他区域，也方便后续新增消息类型。

---

## 五、参考资料

> 本学习文档已覆盖所有必要知识，以下资料仅作延伸阅读。

### 入门
- [CSS Flexbox 完全指南 (CSS-Tricks)](https://css-tricks.com/snippets/css/a-guide-to-flexbox/)
- [WebSocket API (MDN)](https://developer.mozilla.org/zh-CN/docs/Web/API/WebSocket)
- [Python threading 文档](https://docs.python.org/zh-cn/3/library/threading.html)

### 进阶
- [Python asyncio 官方文档](https://docs.python.org/zh-cn/3/library/asyncio.html)
- [LangGraph 官方文档](https://langchain-ai.github.io/langgraph/)
- [pgvector - PostgreSQL 向量扩展](https://github.com/pgvector/pgvector)

### 论文 / 深入
- ReAct: Synergizing Reasoning and Acting in Language Models (2022) — Multi-Agent 理论基础
- RAG: Retrieval-Augmented Generation for Knowledge-Intensive NLP Tasks (2020) — RAG 原始论文
