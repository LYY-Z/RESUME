# 学习文档 — task-20260507-2
**面向读者**: 了解基本 Python / JavaScript 语法，对异步编程、WebSocket、LangGraph 完全陌生的初学者  
**目标**: 读完本文后，能够理解本次修复涉及的核心概念，并在类似项目中应用

---

## 前置知识清单

在阅读本文之前，你只需要了解：
- Python 基础语法（函数、类、字典）
- JavaScript 基础语法（函数、对象、DOM 操作）
- HTTP 是什么（能解释"客户端发请求，服务器返回响应"）

其他所有概念将在文中逐一解释。

---

## 一、WebSocket 是什么？

### 生活化比喻
HTTP 就像寄信：你写信（发请求）→ 等待回信（服务器响应）。每次通信都是独立的，寄完这封信和下一封信没有关系。

WebSocket 就像打电话：一旦电话接通，双方都可以随时说话，不需要一方先"发请求"。服务器可以主动把数据推给客户端。

### 为什么植物监控需要 WebSocket？
传感器每5秒产生一次数据，如果用 HTTP，前端需要每5秒主动问一次"有新数据吗？"（轮询）。用 WebSocket，服务器有数据了就主动推过来，实时性更好。

```python
# 服务器端（Python websockets 库）
async def handler(websocket):
    # 一旦有客户端连接，就保存它
    self.clients.add(websocket)
    try:
        await websocket.wait_closed()
    finally:
        self.clients.remove(websocket)

# 广播：向所有连接的客户端发送消息
async def broadcast(self, msg_dict):
    msg = json.dumps(msg_dict)
    await asyncio.gather(*[ws.send(msg) for ws in self.clients])
```

```javascript
// 前端（浏览器原生 WebSocket API）
const ws = new WebSocket('ws://localhost:8765');

ws.onmessage = (event) => {
    const msg = JSON.parse(event.data);
    if (msg.type === 'sensor_update') {
        // 更新界面
    }
};
```

---

## 二、`async/await` 和 `asyncio` 是什么？

### 生活化比喻
单线程同步代码就像只有一个收银员的超市：一个顾客结账时，后面所有人只能等着。

`asyncio` 就像一个聪明的收银员：当等待顾客找零时（I/O 等待），先去给下一个顾客扫码（切换到其他任务）。

### 关键概念

```python
import asyncio

# "async def" 声明一个协程函数（可以被暂停的函数）
async def fetch_data():
    # "await" 表示：等待这个操作完成，等待期间可以执行其他任务
    result = await some_io_operation()
    return result

# 协程必须在事件循环中运行
asyncio.run(fetch_data())
```

### 为什么 WebSocket 服务器用 asyncio？
WebSocket 服务器同时处理多个客户端。如果用阻塞代码，处理客户端A时，客户端B的消息就收不到。`asyncio` 允许在等待客户端A发消息时，顺便处理客户端B的消息。

---

## 三、多线程与 asyncio 混合：双引擎架构

### 本项目的架构挑战

```
问题：TCP 服务器必须用阻塞 accept()，但 WebSocket 需要 asyncio 事件循环
     这两者无法直接在同一个线程中共存
```

### 解决方案：分离线程

```
主线程
├── TCP 线程（threading.Thread）
│   └── server_socket.accept()  ← 阻塞等待连接
│   └── 接收数据 → event_queue.put()
└── WebSocket 线程（threading.Thread）
    └── asyncio.run(ws_server.start())
    └── 广播消息到所有客户端
```

### 线程间通信

```python
import queue
event_queue = queue.Queue()

# TCP 线程（放入）
event_queue.put({"type": "sensor", "data": {...}})

# asyncio 线程（取出）
# 问题：asyncio 的 queue 和 threading.Queue 不互通
# 解决：用 asyncio.get_event_loop().run_in_executor 或线程安全的 call_soon_threadsafe
loop.call_soon_threadsafe(asyncio_queue.put_nowait, item)
```

---

## 四、本次 Bug 根因：双重字典提取

### 问题场景

想象你快递了一个礼物盒（外层盒子 = result），里面有一个内层盒子（payload），内层盒子里才是礼物。

- `agent_bridge.py` 的 `start_result_consumer` 把内层盒子取出来，传给 `_on_agent_broadcast`
- `_on_agent_broadcast` 收到内层盒子后，**又试图从内层盒子里取"payload"**，但内层盒子里根本没有"payload"键
- 结果取出来是空的 `{}`，什么都没广播

### 代码对比

```python
# start_result_consumer（agent_bridge.py）
async def result_consumer():
    result = await result_queue.get()
    # result = {"success": True, "payload": {"type": "agent_care_advice", "data": {...}}}
    
    payload = result.get("payload", {})
    # payload = {"type": "agent_care_advice", "data": {...}}  ← 已经提取了
    
    await on_broadcast(payload)  # 把 payload 传进去
    # 注意：传进去的是 payload，不是 result

# _on_agent_broadcast（server.py）—— 修复前
async def _on_agent_broadcast(self, result: Dict):
    # 收到的 result 参数 = {"type": "agent_care_advice", "data": {...}}
    # 但代码还以为它是完整的 result，再次提取 payload：
    payload = result.get("payload", {})
    # payload = {}  ← 因为 {"type":..., "data":...} 里没有 "payload" 键！
    if payload:  # {} 是假值
        await self.broadcast(payload)  # 永远不执行！
```

### 修复方法

```python
# _on_agent_broadcast（server.py）—— 修复后
async def _on_agent_broadcast(self, result: Dict):
    # result 本身就是 payload，直接广播
    if result:
        await self.broadcast(result)
```

### 举一反三

当你看到类似代码 `data.get("data", {}).get("key")` 时，要思考：
- 第一个 `.get("data")` 取出的是什么？
- 是否已经是你期望的那一层？
- 是否会造成双重提取？

---

## 五、CSS Flexbox 比例布局

### 问题
如何让两个区域保持 7:3 的高度比例，无论窗口大小如何变化？

### 错误方案：固定像素
```css
.visual-section { height: 490px; }  /* 窗口缩小时超出 */
.ai-section { height: 210px; }
```

### 正确方案：flex 比例

```css
/* 父容器：flex 纵向排列 */
.center-panel {
    display: flex;
    flex-direction: column;
    height: 100%;
}

/* 子元素：用比例分配空间 */
.visual-section { flex: 7; min-height: 0; }  /* 占 7/10 */
.ai-section     { flex: 3; min-height: 0; }  /* 占 3/10 */
```

**为什么需要 `min-height: 0`？**  
flex 子元素的默认 `min-height` 是 `auto`，意思是"至少要能容纳我的内容"。这会覆盖 flex 的比例计算，导致比例不准确。设置 `min-height: 0` 才能让 flex 完全控制高度。

### 三列网格

```css
main.dashboard {
    display: grid;
    grid-template-columns: 240px 5fr 3fr;
    /* 三列：固定240px / 弹性5份 / 弹性3份 */
}
```

`fr` = fraction（份），`5fr 3fr` 表示中间列和右列按 5:3 分配剩余空间。

---

## 六、线程优雅退出：信号与事件

### 问题
```python
while True:
    client, addr = server_socket.accept()  # 阻塞！CTRL+C 有时无法立即停止
```

### 解决：超时 + 停止标志

```python
import threading, socket, signal

stop_event = threading.Event()

# TCP 服务器：每1秒检查一次停止信号
server_socket.settimeout(1.0)
while not stop_event.is_set():
    try:
        client, addr = server_socket.accept()
        handle_client(client)
    except socket.timeout:
        continue  # 超时是正常的，继续检查

# 信号处理：CTRL+C 时设置停止标志
def on_ctrl_c(signum, frame):
    stop_event.set()  # 通知所有线程停止

signal.signal(signal.SIGINT, on_ctrl_c)
```

### 关键概念：`threading.Event`

```python
stop_event = threading.Event()

# 在任何线程中：
stop_event.set()       # 设置标志（相当于"开关拨到停止"）
stop_event.is_set()    # 检查标志（True 或 False）
stop_event.wait(5)     # 等待5秒，或被 set() 提前唤醒
```

`stop_event.wait(5)` 比 `time.sleep(5)` 更好：如果收到停止信号，`wait()` 立即返回，不会傻等5秒。

### asyncio Future 的跨线程控制

```python
# asyncio 线程内创建 Future
self._stop_future = asyncio.get_event_loop().create_future()
await self._stop_future  # 等待（直到被完成）

# 其他线程（如信号处理器）完成这个 Future：
self.loop.call_soon_threadsafe(self._stop_future.set_result, None)
# call_soon_threadsafe 是 asyncio 线程安全的唯一正确方式
```

直接在非 asyncio 线程中调用 `future.set_result()` 是不安全的！必须通过 `call_soon_threadsafe`。

---

## 七、AGENTLAB 界面设计原则

### 双系统对比实验室的核心理念

AGENTLAB 不只是一个监控界面，而是一个**可重复的实验平台**：
- **旧系统（左30%）**：黑盒规则引擎，LLM 每次都调用，无解释性
- **新系统（右70%）**：白盒多智能体，节点实时可见，有记忆，会学习

通过预设场景，可以量化对比：
| 指标 | 旧系统 | 新系统 |
|------|--------|--------|
| LLM 调用次数 | 高 | 低（跳过节省） |
| 响应解释性 | 无 | 有（决策日志） |
| 长期优化 | 无 | 有（阈值自学习） |
| 危险操作保护 | 无 | 有（安全确认） |

### DOM 元素命名规范

界面中所有可动态更新的元素都有唯一 `id`：
- `af-*`：Agent Flow 节点（`af-s`, `af-sup`, `af-care` 等）
- `m-*`：Memory 面板数值（`m-thread`, `m-epi` 等）
- `new-*` / `old-*`：新旧系统对应数据（`new-llm`, `old-llm` 等）

这样 JavaScript 可以用 `document.getElementById('af-care').classList.add('active')` 精准更新。

---

## 八、常见误区与调试技巧

### 误区1：以为 console.log 没输出就是前端问题
正确思路：先在浏览器 Network → WS 标签页确认 WebSocket 消息是否到达前端，再排查前端逻辑。

### 误区2：flex 比例不生效
检查清单：
1. 父容器是否设置了 `display: flex; flex-direction: column`？
2. 父容器是否有确定的高度（如 `height: 100%` 而非自动高度）？
3. 子元素是否设置了 `min-height: 0`？

### 误区3：asyncio 线程中直接调用非线程安全函数
症状：偶发 `RuntimeError: Future <...> attached to a different loop`  
修复：用 `loop.call_soon_threadsafe()` 跨线程调用 asyncio 函数

### 误区4：字典层级搞错（双重提取 bug）
调试技巧：在函数入口处加 `print(f"DEBUG received: {result!r}")` 打印实际收到的数据结构，确认层级是否符合预期。

### 调试 WebSocket 消息的最快方法
1. 浏览器 F12 → Network → WS 选项卡
2. 点击 WebSocket 连接（如 `ws://localhost:8765`）
3. 切换到 "Messages" 标签
4. 实时查看收发的每一条消息内容

---

## 九、本文知识点索引

| 概念 | 章节 | 在项目中的位置 |
|------|------|-------------|
| WebSocket 基础 | 一 | `server.py` broadcast + `app.js` onmessage |
| asyncio / await | 二 | `server.py` 全文 |
| 多线程+asyncio混合 | 三 | `server.py` TCP线程 + WS协程 |
| 字典双重提取 bug | 四 | `server.py` `_on_agent_broadcast` 修复 |
| CSS flex 比例布局 | 五 | `styles.css` visual-section / ai-section |
| 线程优雅退出 | 六 | `old_server/server.py` |
| AGENTLAB 设计 | 七 | `agent-lab.html` + `agent-lab.js` |

---

## 十、为什么同一个场景会出现两次输出

这个问题是本项目里最容易让人误判的一点。

很多人直觉上会以为：

1. “我点了一次场景按钮，系统就应该只产生一次输出。”

但在这个系统里，一次场景按钮实际上会触发两种不同的数据：

1. `sensor_update`：环境侧输入。
2. `detection_update`：视觉侧输入。

这两个输入会独立进入后端，再独立触发决策链路。

所以同一个场景里，理论上完全可能出现：

1. `sensor_update` 给出 `SKIP` 或 `FAST`。
2. `detection_update` 给出 `ALERT`。

这不表示系统矛盾，而是说明系统正在分别回答两个问题：

1. 传感器角度看，环境是否需要处理？
2. 视觉角度看，是否发现病虫害？

过去之所以让人感觉“有 bug”，是因为页面只放了一张输出卡，后到达的结果会覆盖先到达的结果。

---

## 十一、为什么主页面和 AGENTLAB 的处理方式不同

虽然两个页面都连同一个新系统，但它们的目标不同，所以展示策略也不同。

### 主页面的目标

主页面的核心目标是“运行时监控”。

因此它追求的是：

1. 当前状态清晰。
2. 当前结论唯一。
3. 不让用户看到同一事件的中间态来回跳动。

所以主页面采用的是：

1. 用 `event_id` 判断是不是同一事件。
2. 同一事件只保留一个当前结论。
3. 同一事件的中间态不进入历史。
4. 病害事件里，低优先级 `SKIP` 不允许覆盖 `ALERT`。

### AGENTLAB 的目标

AGENTLAB 的核心目标是“实验和分析”。

因此它追求的是：

1. 让用户看见最终结论。
2. 也让用户看见这个结论来自哪条输入链路。

所以 AGENTLAB 采用的是：

1. 顶部显示一条“当前总览”。
2. 下方保留来源卡片，并标注 `sensor` 或 `detect`。

这样就能同时满足“看结果”和“查机制”两个需求。

---

## 十二、为什么语义记忆不能直接复用传感器历史

“语义记忆”和“情景记忆”听起来都像“记忆”，但它们解决的是完全不同的问题。

### 情景记忆是什么

情景记忆记录的是“系统最近经历过什么”。

例如：

1. 最近 10 条传感器数据。
2. 最近执行过哪些浇水或处理动作。

这些信息适合回答：

1. 最近是不是已经浇过水？
2. 土壤湿度是在持续下降还是刚刚下降？

### 语义记忆是什么

语义记忆记录的是“项目已经知道的知识”。

例如：

1. 白粉病如何处置。
2. 土壤干旱如何养护。
3. 正常生长周期应该维持什么节奏。

这些信息适合回答：

1. 白粉病一般应该怎么处理？
2. 干旱场景下的标准养护建议是什么？

### 为什么不能混用

如果把“最近 10 条传感器记录”直接显示在“语义记忆”面板里，用户会误以为：

1. 系统命中了知识库。

其实那只是历史数据，不是知识。

因此本轮修复后，后端把它们拆成两层：

1. `knowledge_context`：只用于语义记忆展示。
2. `rag_context`：给 LLM 推理时用，可以继续混合知识和历史摘要。

这就是“给模型看的上下文”和“给用户看的知识面板”必须拆开的原因。

---

## 十三、为什么非病害场景也要命中知识库

很多人一听“知识库”，第一反应会想到病虫害。

但对于植物系统来说，病虫害只是知识的一部分。

实际上，以下场景同样需要知识库支持：

1. 干旱如何浇水。
2. 过湿如何排水。
3. 高温如何遮阴通风。
4. 弱光如何补光。
5. 正常场景如何维持稳定养护节奏。

如果系统只在病害场景里检索知识，就会出现两个问题：

1. 非病害场景的语义记忆面板长期空白。
2. 用户会误以为系统没有使用知识库，只在用规则。

因此本轮修复后，新系统会在 `sensor_update` 时也构造 care 类查询词。

例如：

1. 干旱场景查询“土壤干旱 浇水 养护建议”。
2. 正常场景查询“健康生长 日常养护建议”。

这样在 AGENTLAB 里就能看到：

1. 干旱场景命中“土壤干旱养护”。
2. 正常场景命中“健康生长维护”。

---

## 十四、双路模拟器为什么过去容易不同步

过去的模拟器把 `sensor` 和 `detect` 分成不同线程循环发送。

看起来好像很合理，但实际上会有两个隐藏问题：

1. 每个线程各自 sleep，时间一长就会漂移。
2. 一旦某次连接重试，只会影响其中一个线程，另一个线程不会等它。

结果就是：

1. 新系统可能先收到这一轮的 `sensor`。
2. 旧系统可能晚一点才收到这一轮的 `detect`。
3. 页面上就会出现“同一轮实验两边不同步”的现象。

本轮修复后的思路是：

1. 先确定当前 `event_id`。
2. 再按这个 `event_id` 依次发送 `sensor` 和 `detect`。
3. 只有两者都发送完成，才算这一轮真正发完。

这是一种典型的“事件级同步”思路。

---

## 十五、本轮修复后应该如何解读页面

如果你现在看到 AGENTLAB 页面，建议这样理解：

1. **当前输入**：这一轮送进系统的原始数据。
2. **当前总览**：这一轮里优先级最高、最值得参考的结论。
3. **来源卡片**：分别展示 `sensor` 和 `detect` 链路的结论。
4. **语义记忆**：知识库命中的知识，不再是历史传感器摘要。
5. **情景记忆**：最近发生过的状态与记录。

如果看到：

1. `FAST/sensor` + `ALERT/detect`

说明系统正在表达：

1. 从环境规则角度，已经触发了快速动作。
2. 从视觉病害角度，还检测到了需要告警的病虫害。

这不是冲突，而是来自两条不同链路的并行结论。
