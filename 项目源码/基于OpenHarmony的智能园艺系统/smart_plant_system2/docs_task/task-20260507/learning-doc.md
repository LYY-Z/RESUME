# 学习文档 — task-20260507

**任务**: AGENTLAB 2.0 前端重写 + 系统调试  
**日期**: 2026-05-07

---

## 1. Python asyncio + threading 混合模式经验

### 1.1 跨线程调用 asyncio coroutine

TCP Server 运行在独立线程（阻塞 I/O），需要向 asyncio 事件循环发送消息：

```python
# 正确方式：asyncio.run_coroutine_threadsafe
asyncio.run_coroutine_threadsafe(
    self.broadcast(msg),
    self.loop  # 保存在 __init__ 中的事件循环引用
)
```

**经验**：不能在线程中直接 `await`，也不能直接调用 `loop.run_coroutine_threadsafe(coro())`（该方法不存在）。必须使用 `asyncio.run_coroutine_threadsafe(coro, loop)`。

### 1.2 asyncio.Queue 与 threading.Queue 的区别

- `asyncio.Queue`：只能在同一事件循环内使用 `await queue.put()` / `await queue.get()`
- `threading.Queue`：跨线程安全，但不能在 asyncio 代码中直接 `await`

**经验**：AgentBridge 内部使用 `asyncio.Queue`，事件由 TCP 线程通过 `run_coroutine_threadsafe` 投入。

---

## 2. LangGraph `astream` 与 `ainvoke` 选择

### 2.1 问题背景

`PlantAgentSystem.process_event()` 内部调用 LangGraph 图：
```python
async for chunk in self.graph.astream(state, config):
    # 收集所有节点输出
    final_state = chunk
```

### 2.2 经验教训

`astream` 每个 yield 是一个节点的输出（`{node_name: state_dict}`），不是最终结果。如果想获取整个图运行完毕后的最终状态，使用 `ainvoke`：
```python
final_state = await self.graph.ainvoke(state, config)
```

`astream` 适用于需要实时反馈每个节点执行进度的场景（可配合 `agent_node_enter` WebSocket 消息推送给前端）。

---

## 3. TCP 协议设计：二进制头部 vs 纯 JSON

### 3.1 两种协议对比

| 特性 | 二进制头部协议 | 纯 JSON 流协议 |
|------|-------------|--------------|
| 格式 | `[type:uint32][len:uint32][data]` | `{...}\n` |
| 优点 | 高效、支持二进制负载 | 简单、可读、易调试 |
| 缺点 | 需要固定格式解析 | 大数据效率低 |
| 适用 | Hi3861（C语言端）、RK3588 | Python 模拟器 |

### 3.2 经验

服务器通过 `MSG_PEEK` 偷看首字节来区分两种协议，非常优雅：
```python
first_byte = conn.recv(1, socket.MSG_PEEK)
if first_byte == b'{':
    handle_json_stream(conn)
else:
    handle_binary_stream(conn)
```

模拟器（Python）应该使用纯 JSON 流，硬件端（C）使用二进制头部。**不要在模拟器中模拟二进制协议**，这会增加不必要的复杂性。

---

## 4. CSS Grid 全高布局技巧

### 4.1 实现 100vh 无滚动布局

```css
html, body { height: 100%; overflow: hidden; }
.lab-root {
    display: flex;
    flex-direction: column;
    height: 100vh;   /* 必须显式设置 */
    overflow: hidden;
}
.lab-body {
    flex: 1;
    min-height: 0;   /* 关键！防止 flex 子项溢出父容器 */
    display: grid;
    grid-template-columns: 205px 1fr 230px;
    overflow: hidden;
}
.scrollable-panel {
    overflow-y: auto;  /* 在面板内部实现滚动 */
    min-height: 0;     /* flex/grid 子项必须设置，否则不会缩小 */
}
```

**关键经验**：`min-height: 0` 是 flex/grid 布局中实现真正等高列的必要条件。在 flex/grid 上下文中，子项默认 `min-height: auto`，会根据内容扩展，导致溢出。

### 4.2 嵌套 Grid 子网格

```css
/* 父网格 */
.lab-compare { display: grid; grid-template-columns: 30fr 70fr; }

/* 新系统列内部再嵌套两列 */
.sys-new { display: grid; grid-template-rows: auto 1fr; }
.new-bottom-grid { display: grid; grid-template-columns: 1fr 1fr; }
```

---

## 5. Chart.js 实时数据更新最佳实践

### 5.1 性能优化

```javascript
// 禁用动画，实时数据不需要过渡效果
trendChart.update('none');  // 'none' 比 {duration:0} 更快

// 不要每次都重建 datasets
// 直接修改 datasets[0].data 数组，然后 update
trend.temp.push(val);
if (trend.temp.length > 20) trend.temp.shift();
trendChart.update('none');
```

### 5.2 双 Y 轴配置

```javascript
scales: {
    y:  { position:'left',  min:0, max:50,  /* 温度 */ },
    y2: { position:'right', min:0, max:100, /* 湿度 */ }
}
// dataset 通过 yAxisID:'y' 或 yAxisID:'y2' 绑定到对应轴
```

---

## 6. LangGraph 多智能体架构经验

### 6.1 节点设计原则

每个节点应该：
1. 只做一件事（单一职责）
2. 返回更新后的 `state` 字典
3. 不直接进行 I/O，通过 state 传递副作用指令

```python
async def supervisor_node(state: AgentState) -> AgentState:
    # 决策逻辑
    if state['sensor']['soil_moisture'] < state['thresholds']['soil_low']:
        state['next'] = 'care_node'
    else:
        state['next'] = 'skip_node'
    return state
```

### 6.2 条件路由

```python
def route_after_supervisor(state: AgentState) -> str:
    return state.get('next', 'skip_node')

graph.add_conditional_edges('supervisor', route_after_supervisor, {
    'care_node': 'care_node',
    'alert_node': 'alert_node',
    'execution_node': 'execution_node',
    'skip_node': 'skip_node',
})
```

### 6.3 `process_event` 返回值

`process_event(event) -> Optional[Dict]` 返回：
- `None`：图执行完毕但无需广播
- `{"type": "broadcast", "payload": {...}}`：需要推送给前端
- `{"type": "hardware_command", ...}`：需要发送到硬件
- `{"type": "confirmation_required", ...}`：需要用户确认

**关键经验**：返回值是单个字典，不是字典的字典。曾经出现 `for result in results.values()` 的错误，根因是误以为返回多个结果。正确用法：
```python
result = await agent_system.process_event(event)
if result:
    await result_queue.put(result)
```

---

## 7. 前端 WebSocket 稳健实践

### 7.1 自动重连模式

```javascript
function connect() {
    ws = new WebSocket(URL);
    ws.onclose = () => setTimeout(connect, 4000);  // 4秒后重连
    ws.onerror = () => {};  // 静默处理错误，不要 console.error（影响性能）
}
```

### 7.2 二进制 vs 文本消息判断

```javascript
ws.onmessage = ev => {
    if (ev.data instanceof Blob) {
        // 二进制数据（音频）
        const audioUrl = URL.createObjectURL(ev.data);
        new Audio(audioUrl).play();
    } else {
        // 文本 JSON
        const msg = JSON.parse(ev.data);
        handleMessage(msg);
    }
};
```

---

## 8. 模拟器物理模型设计

### 8.1 为什么要用物理模型而非随机数

随机数模拟器的问题：
- 相邻时间步数据无关，趋势图呈锯齿状
- 无法测试"渐进式干旱"等真实场景
- 不能体现浇水-蒸发循环

物理模型的优点：
- 连续性好，趋势图平滑
- 可配置参数调出不同场景
- 更接近真实植物生长环境

### 8.2 模型参数调优

```python
# 温度正弦波参数
temp = 26 + 6 * math.sin(t * 2 * math.pi / 120)
# 120步 × 2秒/步 = 4分钟完整周期（适合演示）

# 土壤蒸发速率
evaporation = random.uniform(0.05, 0.15)  # 每步 0.1% 平均蒸发
# 65% → 20% 大约需要 450步 × 2秒 = 15分钟（合理）

# 恢复阈值
if soil < 20: soil = 65  # 模拟自动浇水
```

---

## 9. 赛博朋克 UI 设计经验

### 9.1 发光效果

```css
.active-node {
    box-shadow: 0 0 8px var(--cyan), 0 0 20px rgba(0,243,255,.3);
    text-shadow: 0 0 6px currentColor;
    transition: box-shadow .3s ease;
}
```

### 9.2 扫描线效果

```css
body::before {
    content: '';
    position: fixed;
    inset: 0;
    background: repeating-linear-gradient(
        0deg,
        transparent,
        transparent 2px,
        rgba(0,243,255,.03) 2px,
        rgba(0,243,255,.03) 4px
    );
    pointer-events: none;
    z-index: 9999;
}
```

### 9.3 CSS 变量使用原则

在 `:root` 中定义所有颜色变量，避免在样式中硬编码十六进制值。这样可以轻松实现主题切换，也使代码更语义化（`var(--warn)` 比 `#ffcc00` 更清晰）。
