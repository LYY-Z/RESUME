# 技术文档

> 本任务修复期间涉及的技术决策与实现细节。

## 1. Agent 数据流修复（最关键）

### 问题
TCP 路径（真实硬件）中，`process_json_data()` 正确调用了 `agent_bridge.publish_event_threadsafe()`。
但 `run_simulation()` 中只调用了 `ws_server.broadcast()`，缺少 agent_bridge 通知。

### 修复后的数据流

```
run_simulation() 循环
    ↓
data_store.update_sensor(sim_data)          # 持久化到内存
    ↓
ws_server.broadcast({'type':'sensor_update', ...})  # 推送到前端
    ↓  ← ★ 新增
ws_server.agent_bridge.publish_event_threadsafe(ws_server.loop, 'sensor_update', sim_data)
    ↓
event_queue.put(event)   (asyncio 线程安全)
    ↓
start_event_consumer() 协程消费
    ↓
PlantAgentSystem.process_event()
    ↓
LangGraph graph.astream(state)
```

### 关键代码片段

```python
# server.py run_simulation()
if ws_server.agent_bridge:
    ws_server.agent_bridge.publish_event_threadsafe(
        ws_server.loop, 'sensor_update', sim_data
    )
```

---

## 2. 场景轮转设计

单纯随机数据很难覆盖所有 Agent 路径，因为：
- Fast Path 要求 soil < 10% → 均匀分布下概率仅 ~3%
- care 要求 soil < 45% → 均匀分布下概率 ~50%，但 temp > 30° 要求概率更低

### 轮转表设计

| 场景       | soil 范围 | temp 范围 | 预期 Agent 路径 |
|-----------|-----------|-----------|----------------|
| normal    | 55-70%   | 22-28°C  | supervisor → skip |
| care_dry  | 20-40%   | 22-28°C  | supervisor → care_agent |
| care_hot  | 55-70%   | 33-38°C  | supervisor → care_agent |
| fast_path | 3-9%     | 22-28°C  | sensing → execution (fast) |
| normal    | 55-70%   | 22-28°C  | supervisor → skip |
| care_dry  | 25-44%   | 22-28°C  | supervisor → care_agent |

6 个场景循环，确保每 6 次有 1 次 fast_path、3 次 care、2 次 skip。

---

## 3. simulate_dual.py 同步设计

### 旧设计（有 Bug）
```
Thread A: new/sensor → random() → send to 5000
Thread B: old/sensor → random() → send to 5001
```
两路各自调用 random()，新旧系统收到不同数值。

### 新设计
```
_sensor_generator thread:
    生成 data = random(scenario)
    _current_sensor_data = data
    _sensor_data_event.set()  # 通知两路消费者

Thread A: new/sensor → wait(event) → read _current_sensor_data → send to 5000
Thread B: old/sensor → wait(event) → read _current_sensor_data → send to 5001
```
两路消费同一份数据，保证对比有效性。

### 线程事件机制注意点

使用 `threading.Event.wait(timeout=...)` 而非 `time.sleep()`，原因：
- 支持 STOP_EVENT 检查（可被 Ctrl+C 中断）
- 生成器更新数据后立即触发，减少延迟
- 超时处理避免线程死锁

---

## 4. _fallback() 三层降级设计

```python
def _fallback(self, state):
    sensor = state.get("sensor_snapshot", {})
    
    # 层 1: 硬性快速路径（极端值，立即执行）
    fast = rule_engine.check_fast_path(sensor)
    if fast:
        return broadcast(agent_fast_action, ...)
    
    # 层 2: 软性阈值（温度/湿度异常，给出建议）
    soft = rule_engine.check_soft_thresholds(sensor, {})
    if soft.get("trigger_care"):
        return broadcast(agent_care_advice, ...)
    
    # 层 3: 无需干预（正常状态）
    return broadcast(agent_skip, ...)
```

这与 LangGraph 完整流程的三路分支保持语义一致，确保降级模式下前端也能看到三种不同的响应。

---

## 5. LangGraph 可用性检测

```python
try:
    from langgraph.graph import StateGraph, END
    LANGGRAPH_AVAILABLE = True
except ImportError:
    LANGGRAPH_AVAILABLE = False
    print("""
==============================
❌ LangGraph 未安装！
请运行：pip install langgraph>=0.1.0
==============================
""")
```

若安装了 LangGraph 但版本过低，graph.compile() 会在运行时抛出异常，被 `process_event()` 的 try/except 捕获，自动降级到 `_fallback()`。

---

## 6. 前端 CSS 修复细节

### .panel overflow 修复

```css
/* 修复前 */
.panel {
    /* 移除固定高度限制，允许内容撑开 */
}

/* 修复后 */
.panel {
    overflow: hidden;
    min-height: 0;
}
```

`min-height: 0` 是 flex 子项的关键属性，防止子项不顾 flex 容器限制而溢出。

### .log-terminal CSS 修复

修复前：CSS 文件末尾有一段孤立属性块（缺少选择器），所有属性被浏览器忽略。
修复后：补充 `.log-terminal {` 选择器，终端样式恢复正常。

---

## 7. Agent Lab 记忆可视化

新系统列新增的三个可视化区域对应后端三类消息：

| 前端区域 | WebSocket 消息类型 | 数据字段 |
|---------|------------------|---------|
| 记忆 & RAG | `agent_context` | rag_context[], episodic_count, rules_count |
| 学习时间线 | `rule_learned` | rule_name, old_value, new_value, reason |
| 系统状态 | `system_status` | agent_mode, db_connected, sensor_records |

> 注：server.py 目前尚未广播 `agent_context` 消息，前端已预留接口，待后续实现服务端广播。
