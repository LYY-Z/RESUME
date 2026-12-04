# 过程日志 - 全面Bug修复与UI优化

> **任务区间**: 2026-05-08（续）
> **核心目标**: 修复主页面和AgentLab所有已知问题，完善布局与功能

---

## 阶段一：问题定位

### 1.1 流程显示止步于 SUP（最关键 Bug）
**现象**: 主页面和AgentLab中，Agent流程高亮只走到 SUP 节点，Care/Alert/Skip/Exec 节点永不亮起，决策历史始终为空。  
**根因定位**: `server.py` 的 `_on_agent_broadcast` 方法存在双重提取漏洞：  
```python
# 错误代码（line 872）：
async def _on_agent_broadcast(self, result: Dict):
    payload = result.get("payload", {})  # 错误：result本身就是payload！
    if payload:
        await self.broadcast(payload)  # 此行永远不执行
```
`agent_bridge.py` 已正确将 `result["payload"]` 传入，但 `_on_agent_broadcast` 再次提取 `.get("payload", {})` 得到空字典，导致 `agent_care_advice`、`agent_alert`、`agent_skip`、`agent_fast_action` 等消息全部静默丢弃。  
`agent_status` 消息之所以正常，是因为走的是另一条路径（`status_callback` 直接广播）。

### 1.2 文字对话无响应
**现象**: 主页面输入文字点击发送没有任何AI回应。  
**根因**: 前端 `app.js` 发送 `type: 'chat'`，服务器 `handle_message()` 只处理 `type: 'text_message'`，两者不匹配，消息被静默丢弃。

### 1.3 AgentLab 页面无法滚动、小屏看不全
**现象**: 在1366px以下屏幕上，内容被截断，无法向下滚动。  
**根因**: CSS 设置了 `body.lab-body { min-width: 1366px; }` 且只配置了 `overflow-x: auto`，缺少 `overflow-y: auto`。

### 1.4 功能导览、导出CSV 需删除
**需求**: 按用户要求，删除 AgentLab 的功能导览按钮和导出CSV按钮。

### 1.5 学习验证/RAG检索/快照加载无响应
**现象**: AgentLab 中触发学习、RAG检索发送到服务器但无回应。  
**根因**: 服务器 `handle_message()` 未处理 `trigger_learning`、`rag_search`、`load_snapshot` 消息类型。

### 1.6 工作记忆面板无活跃Checkpoint
**根因**: `_agent_status_callback` 广播的 `agent_status` 消息中缺少 `checkpoint_id` 字段，前端判断该字段存在才更新工作记忆面板。

### 1.7 预设场景注入后自动进入下一个
**现象**: 注入预设场景后没有暂停循环提示，也没有等待用户观察。  
**根因**: `runScene()` 调用 `pauseSimulation(false)` 静默暂停，但没有显示注入成功Toast和暂停提示。

### 1.8 主页面布局不符合要求
**需求**: 中列的 VISUAL FEED 和 AI INTERFACE 模块比例应为 7:3；CURRENT SCENARIO 模块应移至 MULTI-AGENT PIPELINE 和决策历史之间。

---

## 阶段二：修复实施

### 2.1 修复 `_on_agent_broadcast`（server.py）
```python
# 修复后：
async def _on_agent_broadcast(self, result: Dict):
    """将 Agent 结果广播到前端 - result即为payload，直接广播"""
    if result:
        await self.broadcast(result)
```

### 2.2 添加 `chat` 消息处理
```python
if msg_type == 'text_message' or msg_type == 'chat':
    await self.handle_text_message(websocket, message)
```

### 2.3 添加 trigger_learning / rag_search / load_snapshot 处理器
在 `handle_message()` 中新增三个 elif 分支，并实现对应的异步方法：
- `_do_trigger_learning()`: 调用 `learning_agent._run_learning_cycle()` 并广播结果
- `_do_rag_search()`: 调用 `memory_store.search_knowledge()` 并回复
- `_do_load_snapshot()`: 加载学习前/后规则快照

### 2.4 在 `_agent_status_callback` 中添加 `checkpoint_id`
```python
import uuid
checkpoint_id = str(uuid.uuid4())[:8] if node_name else None
await self.broadcast({"type": "agent_status", "data": {..., "checkpoint_id": checkpoint_id}})
```

### 2.5 修复 AgentLab CSS
- 移除 `min-width: 1366px`
- 添加 `overflow-y: auto`
- 添加响应式媒体查询（`@media (max-width:1200px)` 和 `@media (max-width:900px)`）

### 2.6 删除功能导览和导出CSV
- HTML: 删除 `startTour()` 和 `exportCSV()` 按钮
- HTML: 删除 `tour-overlay` 和 `tour-bubble` DOM元素
- HTML: 删除页面末尾的旧版重复 `<body>` 块

### 2.7 修复 runScene 场景注入提示
```javascript
// 注入后显示成功Toast
toast(`✅ 场景已注入：${sc.icon} ${sc.name}`, 'success', 3000);
setTimeout(() => toast('⏸ 循环已暂停，请观察结果后点击「恢复循环」继续', 'warn', 5000), 500);
```

### 2.8 主页面布局调整（styles.css + index.html）
- `styles.css`: `.visual-section{flex:7}` / `.ai-section{flex:3}`
- `index.html`: 将 `#scenario-group` 从内存状态下方移至 PIPELINE 和 `decisions-feed` 之间

### 2.9 添加 rag_result 消息处理（agent-lab.js）
在 `handleNew()` 的 switch 中添加 `case 'rag_result'` 分支，调用 `handleRAGResponse()`。

---

## 阶段三：验证

- Python 语法检查通过：`python -c "import ast; ast.parse(...)"` → `syntax OK`
- HTML 结构检查：无重复 `<body>` 标签，无 `min-width: 1366px`，无导览/CSV按钮
- 布局检查：CURRENT SCENARIO 位于 PIPELINE 和 decisions-feed 之间

---

## 变更文件清单

| 文件 | 修改内容 |
|------|---------|
| `server/server.py` | 修复 `_on_agent_broadcast`；添加 `chat` 处理；添加 learning/rag/snapshot 处理器；增加 checkpoint_id |
| `web_frontend/styles.css` | 修改 visual/ai section flex 比例为 7:3 |
| `web_frontend/index.html` | 移动 CURRENT SCENARIO 位置 |
| `web_frontend/agent-lab.html` | 删除 min-width；添加响应式；删除导览/CSV按钮和第二个body块 |
| `web_frontend/agent-lab.js` | 修复 runScene 注入提示；添加 rag_result 处理器 |
