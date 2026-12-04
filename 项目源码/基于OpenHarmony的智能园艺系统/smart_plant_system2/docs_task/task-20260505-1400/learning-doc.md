# 学习文档

> 本任务涉及的关键学习点：多线程数据同步、asyncio 跨线程通信、CSS Flex 布局陷阱。

---

## 1. asyncio 与线程的跨边界通信

### 问题背景

Python 的 asyncio 事件循环运行在单独的线程中（通过 `threading.Thread + loop.run_until_complete()`）。
当 TCP 接收线程（阻塞线程）需要向 asyncio 事件循环提交任务时，**不能直接调用 `await`**。

### 正确方式：`loop.call_soon_threadsafe()`

```python
# 在 TCP 线程中（非 asyncio 线程）
def publish_event_threadsafe(self, loop, event_type, data):
    """线程安全地向 asyncio 事件循环提交事件"""
    loop.call_soon_threadsafe(
        self._put_event_nowait,   # 同步函数，放入 asyncio.Queue
        {"type": event_type, "data": data}
    )

def _put_event_nowait(self, event):
    """在 asyncio 线程中执行，向队列写入（非阻塞）"""
    self.event_queue.put_nowait(event)
```

### 为什么不能用 asyncio.run_coroutine_threadsafe() 直接 await？

`asyncio.run_coroutine_threadsafe()` 返回 `concurrent.futures.Future`，调用 `.result()` 会阻塞线程。
对于高频传感器数据，阻塞 TCP 线程会导致数据积压。
`call_soon_threadsafe()` 是非阻塞的，适合高频事件。

---

## 2. threading.Event 用于线程间数据同步

### 问题背景

在 simulate_dual.py 中，需要让两个发送线程在同一时刻使用同一份数据。

### 错误方式：轮询

```python
# ❌ 轮询：浪费 CPU，时机不精确
while True:
    data = shared_data.copy()
    send(data)
    time.sleep(interval)
```

### 正确方式：threading.Event

```python
data_event = threading.Event()

# 生成器线程：
def generator():
    while True:
        new_data = generate()
        shared_data.update(new_data)
        data_event.set()    # 通知消费者
        data_event.clear()  # 立即重置（避免遗留信号）
        time.sleep(interval)

# 消费者线程：
def consumer():
    while True:
        data_event.wait(timeout=15)  # 等待信号（可超时）
        send(shared_data.copy())
```

**注意**：`Event.set()` 后立即 `Event.clear()`，这是经典的"脉冲"模式。
如果需要"所有等待者都收到"，改用 `Event.set()` 不 `clear()`，但本场景每次只需一轮通知。

---

## 3. CSS Flex 布局中的 min-height: 0 陷阱

### 问题背景

给 flex 容器设置了 `height: 100vh; overflow: hidden`，但子元素仍然溢出？

### 原因

CSS Flex 规范中，flex 子项的 `min-height` 默认值是 `auto`（而非 `0`）。
`auto` 意味着子项的最小高度等于其内容高度，flex 收缩算法不会让子项小于内容。

```css
/* 问题场景 */
.container { display: flex; flex-direction: column; height: 100vh; overflow: hidden; }
.panel     { flex: 1; }   /* min-height 默认 auto → 内容多时溢出 */

/* 修复 */
.panel { flex: 1; min-height: 0; overflow: hidden; }
```

### 记忆口诀

**"Flex 子项要固高，min-height 得设 0"**

---

## 4. LangGraph 状态图的降级设计模式

### 原则

多智能体系统中，降级模式的输出语义应与正常模式保持一致，否则前端需要区分处理两种不同的消息格式。

```python
# ✅ 好的降级设计：_fallback() 输出与 care_node/skip_node 相同格式
return {
    "result_type": "broadcast",
    "payload": {
        "type": "agent_care_advice",   # 与 LangGraph care_node 相同消息类型
        "data": {"advice": "...", "mode": "fallback_rule"}
    }
}

# ❌ 差的降级设计：输出不同类型
return {"fallback_message": "规则触发"}  # 前端需要额外处理
```

`mode: "fallback_rule"` 字段可以让前端/日志区分是 LLM 输出还是规则降级，但消息类型保持统一。
