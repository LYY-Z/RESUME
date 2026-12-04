# 技术文档 - 全面Bug修复与UI优化

> **版本**: 2026-05-08-2  
> **涉及组件**: server.py, styles.css, index.html, agent-lab.html, agent-lab.js

---

## 1. 核心Bug修复

### 1.1 `_on_agent_broadcast` 双重提取漏洞

**位置**: `server/server.py`

**问题代码**:
```python
async def _on_agent_broadcast(self, result: Dict):
    payload = result.get("payload", {})  # BUG: result IS payload
    if payload:
        await self.broadcast(payload)    # Never reached
```

**数据流分析**:
1. `plant_graph.py` → `_extract_broadcast()` 返回 `{"result_type": "broadcast", "payload": {...}}`
2. `agent_bridge.py` → `start_result_consumer()` 提取 `result.get("payload", {})` 传给 `on_broadcast`
3. `server.py` → `_on_agent_broadcast(result)` 接收到的 `result` 已经是 `{"type": "agent_care_advice", "data": {...}}`
4. 错误地再次调用 `.get("payload", {})` → 返回 `{}`

**修复后**:
```python
async def _on_agent_broadcast(self, result: Dict):
    """result即为payload字典，直接广播"""
    if result:
        await self.broadcast(result)
```

---

### 1.2 WebSocket 消息类型不匹配

**位置**: `server/server.py` → `handle_message()`

**问题**: 前端 `app.js` 和 `agent-lab.js` 发送 `{"type": "chat", "text": "..."}`, 服务器只识别 `type: 'text_message'`

**修复**:
```python
if msg_type == 'text_message' or msg_type == 'chat':
    await self.handle_text_message(websocket, message)
```

---

## 2. 新增服务器功能

### 2.1 学习触发处理器

```python
elif msg_type == 'trigger_learning':
    if self.learning_agent:
        asyncio.ensure_future(self._do_trigger_learning(websocket))

async def _do_trigger_learning(self, websocket):
    # 调用 _run_learning_cycle()
    # 读取最新规则并广播 learning_status + rule_learned
```

### 2.2 RAG 检索处理器

```python
elif msg_type == 'rag_search':
    query = message.get('query', '')
    if self.memory_store and query:
        asyncio.ensure_future(self._do_rag_search(websocket, query))

async def _do_rag_search(self, websocket, query):
    results = await self.memory_store.search_knowledge(query, top_k=3)
    await websocket.send(json.dumps({'type': 'rag_result', 'data': {...}}))
```

### 2.3 快照加载处理器

```python
elif msg_type == 'load_snapshot':
    snapshot = message.get('snapshot', 'before')
    asyncio.ensure_future(self._do_load_snapshot(websocket, snapshot))
```

### 2.4 Checkpoint ID 广播

每次节点状态回调时，生成随机8字符 UUID 作为 checkpoint_id 并广播到前端，用于工作记忆面板显示活跃检查点。

---

## 3. 主页面布局变更

### 3.1 VISUAL FEED / AI INTERFACE 比例 7:3

```css
/* 修改前 */
.visual-section { flex: 0 0 auto; }
.ai-section { flex: 1; }

/* 修改后 */
.visual-section { flex: 7; min-height: 0; display: flex; flex-direction: column; }
.camera-feed { flex: 1; min-height: 80px; }
.detection-info { flex: 0 0 auto; }
.ai-section { flex: 3; min-height: 0; }
```

### 3.2 CURRENT SCENARIO 位置

移动位置：从 `.memory-status` 下方 → `.agent-pipeline-section` 和 `#decisions-feed` 之间。

新顺序（右列）：
1. 🧠 MULTI-AGENT PIPELINE
2. 🌍 CURRENT SCENARIO（已移入此处）
3. — 决策历史 —
4. 记忆状态（DB/RAG/Agent）
5. WATER CONTROL
6. MUSIC
7. SYSTEM LOG

---

## 4. AGENTLAB 修复

### 4.1 页面滚动修复

```css
/* 修改前 */
body.lab-body {
    min-width: 1366px;
    overflow-x: auto;
}

/* 修改后 */
body.lab-body {
    overflow-x: auto;
    overflow-y: auto;
}
```

### 4.2 响应式布局

```css
.lab-layout { grid-template-columns: 280px 1fr 300px; }
@media (max-width:1200px) {
    .lab-layout { grid-template-columns: 240px 1fr 260px; }
}
@media (max-width:900px) {
    .lab-layout { grid-template-columns: 1fr; }
}
```

### 4.3 删除功能项

- 删除"功能导览"按钮 (`startTour()`)
- 删除"导出CSV"按钮 (`exportCSV()`)
- 删除 `tour-overlay` 和 `tour-bubble` DOM 元素
- 删除文件末尾的旧版重复 `<body>` 块（原 line ~902 开始的旧版页面内容）

### 4.4 预设场景注入流程优化

注入预设场景时：
1. 自动暂停模拟循环（如果正在运行）
2. 显示"✅ 场景已注入"成功Toast（3秒）
3. 延迟500ms后显示"⏸ 循环已暂停，请观察结果后手动恢复"警告Toast（5秒）
4. 用户在完成观察后，手动点击"▶ 恢复循环"按钮

### 4.5 RAG 结果处理

在 `handleNew()` 中添加 `rag_result` 消息类型处理，收到后调用 `handleRAGResponse()` 渲染检索结果到UI。

---

## 5. 消息协议变更

新增服务器 → 前端消息类型：

| 消息类型 | 触发条件 | 数据结构 |
|---------|---------|---------|
| `learning_status` | 收到 `trigger_learning` 或学习完成 | `{status, message, thresholds?, last_learn_time?}` |
| `rule_learned` | 学习完成且有规则更新 | `{updated_rules: [{key, new_value}], timestamp}` |
| `rag_result` | 收到 `rag_search` | `{query, results: [{title, snippet, score}], is_vector}` |
| `snapshot_loaded` | 收到 `load_snapshot` | `{snapshot: 'before'|'after', rules: {...}}` |
| `agent_status` | 每个节点执行时 | `{active_node, status, checkpoint_id}` |

新增前端 → 服务器消息类型：

| 消息类型 | 参数 | 说明 |
|---------|-----|-----|
| `chat` | `{text}` | 文字对话（已有 `text_message` 的别名） |
| `trigger_learning` | （无） | 手动触发学习循环 |
| `rag_search` | `{query}` | 知识库语义检索 |
| `load_snapshot` | `{snapshot: 'before'|'after'}` | 加载阈值快照 |
