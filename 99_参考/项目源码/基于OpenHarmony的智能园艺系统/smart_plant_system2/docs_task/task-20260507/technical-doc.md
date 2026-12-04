# 技术文档 — task-20260507

**项目**: 智慧植物系统 Smart Plant System 2  
**版本**: AGENTLAB 2.0 + 主仪表盘布局修复  
**日期**: 2026-05-07

---

## 1. 系统架构总览

### 1.1 整体架构图

```
┌────────────────── 硬件层 ──────────────────┐
│  Hi3861 (传感器)          RK3588 (YOLO检测) │
│  TCP → 端口 5000          TCP → 端口 5000   │
└────────────────────────────────────────────┘
            ↓ 原始 JSON 字节流（首字节为 {）
┌────────────────── 服务器层 ─────────────────┐
│  server.py                                   │
│  ┌─────────────┐   ┌──────────────────────┐ │
│  │ TCP Server  │   │  WebSocket Server    │ │
│  │ port 5000   │   │  port 8765 (new)     │ │
│  │ 线程模型     │   │  port 8766 (old)     │ │
│  └──────┬──────┘   └──────────┬───────────┘ │
│         │                     │              │
│  ┌──────▼──────────────────────▼──────────┐ │
│  │         DataStore (with Lock)           │ │
│  │  sensor_data[], detection_data[]        │ │
│  │  current_sensor, current_detection      │ │
│  └────────────────────┬───────────────────┘ │
│                        │                    │
│  ┌─────────────────────▼───────────────┐   │
│  │         AgentBridge                  │   │
│  │  event_queue → process_event()       │   │
│  │  result_queue → broadcast()          │   │
│  └─────────────────────────────────────┘   │
│                        │                    │
│  ┌─────────────────────▼───────────────┐   │
│  │       PlantAgentSystem (LangGraph)   │   │
│  │  Sensing → Supervisor → [Care|Alert  │   │
│  │            |Exec|Skip]               │   │
│  └─────────────────────────────────────┘   │
└────────────────────────────────────────────┘
            ↓ WebSocket JSON 消息
┌────────────────── 前端层 ──────────────────┐
│  index.html + app.js    → 主监控仪表盘      │
│  agent-lab.html + agent-lab.js → AGENTLAB  │
└────────────────────────────────────────────┘
```

### 1.2 新系统 vs 旧系统

| 维度 | 旧系统（端口 5001/8766） | 新系统（端口 5000/8765） |
|------|------------------------|------------------------|
| LLM 调用 | 每次传感器数据都调用 | 规则过滤后按需调用 |
| 跳过机制 | 无 | Supervisor 决策跳过 |
| 记忆体系 | 无 | 4 层（工作/情节/语义/程序） |
| 学习 | 无 | 阈值自适应学习 |
| 检测联动 | 简单转发 | YOLO 结果触发 Agent |
| 确认机制 | 无 | 高危命令需用户确认 |

---

## 2. AGENTLAB 2.0 前端设计

### 2.1 文件结构

```
web_frontend/
├── agent-lab.html    (356 行) — 完整内嵌 CSS + HTML 骨架
├── agent-lab.js      (513 行) — 完整交互逻辑
```

### 2.2 HTML 布局（CSS Grid 三栏）

```
.lab-root (flex column, 100vh)
├── header.lab-topbar
│   ├── 标题: AGENTLAB 2.0
│   ├── 模式按钮: REALTIME / REPLAY
│   ├── 模拟器状态徽章
│   └── 返回按钮
├── div.lab-body (grid: 205px 1fr 230px)
│   ├── aside.lab-control (左：场景控制)
│   │   ├── 6个场景按钮 (normal/dry/hot/pest/learn/chat)
│   │   ├── 自定义滑块 (soil/temp/disease/conf)
│   │   └── 管理按钮 (reset/learn/export)
│   ├── main.lab-compare (中：对比区域)
│   │   ├── grid: 30fr 70fr
│   │   ├── .sys-col.sys-old (旧系统 30%)
│   │   │   ├── 传感器芯片行
│   │   │   ├── 黑盒面板 (#old-bb)
│   │   │   ├── 输出卡片 (#old-output)
│   │   │   ├── 缺失特性列表
│   │   │   ├── 统计 KV 网格
│   │   │   └── 历史列表 (#old-history)
│   │   └── .sys-col.sys-new (新系统 70%)
│   │       ├── 传感器芯片行
│   │       ├── Agent Flow 流程图 (.af-flow)
│   │       │   └── 节点: af-s→af-sup→[af-care|af-alert|af-exec|af-skip]
│   │       ├── 4层记忆体系网格 (.mem-grid)
│   │       ├── RAG 上下文框 (#new-rag)
│   │       ├── 输出卡片 (#new-output)
│   │       ├── 安全徽章
│   │       ├── 子网格: 趋势图(#trend-chart) + 统计
│   │       ├── 决策日志终端 (#new-log)
│   │       └── 历史列表 (#new-history)
│   └── aside.lab-learning (右：学习面板)
│       ├── LearningAgent 状态
│       ├── 阈值表格
│       ├── 学习时间线 (#learn-tl)
│       ├── RAG 搜索框
│       └── 植物模板选择器
└── footer.lab-footer (6个 KPI 指标卡)
```

### 2.3 WebSocket 消息路由（新系统）

| 消息类型 | 处理逻辑 |
|---------|---------|
| `sensor_update` | 更新传感器芯片 → 激活 af-s 节点 → 更新趋势图 |
| `agent_care_advice` | LLM计数++ → 激活 s→sup→care 流程 → 更新输出卡 → 更新 RAG |
| `agent_alert` | 激活 s→sup→alert 流程 → 红色输出卡 |
| `agent_skip` | skip计数++ → 激活 s→sup→skip 流程 → 灰色输出 |
| `agent_fast_action` | fast计数++ → 激活 s→sup→exec → 橙色输出 |
| `agent_context` | 更新记忆体系面板 (m-thread/m-epi/m-sem...) |
| `rule_updated` | 更新阈值表 → 学习时间线追加条目 → learn-upd++ |
| `agent_confirmation_required` | confirm计数++ → 弹出确认弹窗 |
| `agent_node_enter` | 通过 node 名称映射激活对应 AF 节点 |
| `system_status` | 更新 DB 连接状态 + Agent 模式日志 |

### 2.4 Chart.js 趋势图配置

```javascript
// 双 Y 轴：温度（橙色/左轴 0-50°C）+ 土壤湿度（青色/右轴 0-100%）
datasets: [
  { label:'Temp', borderColor:'#ff9900', yAxisID:'y',  min:0, max:50  },
  { label:'Soil', borderColor:'#00f3ff', yAxisID:'y2', min:0, max:100 }
]
// 保留最近 20 个读数，animation:false 保证实时流畅
```

### 2.5 Agent Flow 节点激活动画

```javascript
function activateFlow(nodes) {
  clearFlow();
  nodes.forEach((id, i) => setTimeout(() => activateNode(id), i * 200));
}
// 每个节点激活时添加 .active 类，2500ms 后自动移除
// 通过 CSS transition: box-shadow .3s 实现霓虹发光效果
```

---

## 3. 主仪表盘布局修复（Task 1）

### 3.1 修改文件
`web_frontend/styles.css` 第 35 行

### 3.2 修改内容

```css
/* 修改前 */
main.dashboard { grid-template-columns: 240px 1fr 268px; }

/* 修改后 */
main.dashboard { grid-template-columns: 240px 7fr 3fr; }
```

### 3.3 效果说明

- 左侧传感器面板：固定 240px
- VISUAL FEED（中间：摄像头 + 检测）：占剩余空间 70%
- AI INTERFACE（右侧：聊天 + 决策）：占剩余空间 30%
- 使用比例值（fr）而非固定像素，使布局自适应窗口宽度

---

## 4. 后端修复详情

### 4.1 agent_bridge.py — 多智能体管线修复

**问题根因**：
```python
# 错误代码（前序版本）
results = await agent_system.process_event(event)
for result in results.values():  # process_event 返回 Optional[Dict]，不是 Dict of Dicts
    await self.result_queue.put(result)
```

`PlantAgentSystem.process_event()` 的类型签名为 `async def process_event(...) -> Optional[Dict]`，返回单个字典或 None，不能对其调用 `.values()`。当返回值非 None 时，`results.values()` 返回字典的值列表，导致将字典的值逐个入队（而非整个字典），使后续路由逻辑失效。

**修复**：
```python
result = await agent_system.process_event(event)
if result:
    await self.result_queue.put(result)
```

### 4.2 simulate_dual.py — TCP 协议修复

**问题根因**：
```python
# 错误代码
header = struct.pack('<II', data_type, len(data_bytes))
conn.sendall(header + data_bytes)  # 带 8 字节二进制头部
```

`server.py` 中 `handle_client` 以首字节判断协议类型：
```python
first_byte = conn.recv(1, socket.MSG_PEEK)
if first_byte == b'{':
    handle_json_stream(conn)  # 纯 JSON 路径
else:
    handle_binary_stream(conn)  # 二进制路径（Hi3861）
```

带头部的数据首字节为 `\x01`（data_type=1 小端），不是 `{`，导致走二进制路径解析失败。

**修复**：
```python
def _send_json(self, sock, data: dict):
    raw = json.dumps(data).encode('utf-8')
    sock.sendall(raw)  # 直接发送原始 JSON
```

### 4.3 simulate_device.py + simulate_dual.py — 连续数据修复

**问题根因**：原代码使用 `random.uniform(20, 80)` 生成完全随机的土壤湿度，导致每次发送的数据与上次无关，在前端趋势图中表现为锯齿状突变。

**修复**：引入 `EnvironmentModel` 物理模型：
- 温度：正弦波（周期 120 步 ≈ 2 分钟，中心 26°C，振幅 ±6°C）
- 光照：半正弦波（周期 240 步，模拟白天光照曲线）
- 土壤湿度：线性蒸发（每步 -0.05~-0.15%），降至 20% 时模拟浇水恢复到 65%

### 4.4 server.py — 图片 base64 检测数据处理

**问题根因**：`process_json_data` 中 `detection_result` 类型处理假设 `image_path` 字段存在，但模拟器发送的是内嵌 `image_base64` 字段。

**修复**：
```python
if 'image_base64' in json_data:
    # 直接使用 base64，不需要读取文件
    detection_payload['image_base64'] = json_data['image_base64']
```

---

## 5. 关键数据流追踪

### 5.1 传感器数据端到端流

```
Hi3861/simulate_dual.py
    → TCP connect 5000
    → send b'{"type":"sensor_data", "air_temp":26.3, ...}'

server.py: handle_client()
    → peek first byte == b'{' → handle_json_stream()
    → recv until '\n' → json.loads()
    → process_json_data(data, type='sensor_data')
    → datastore.update_sensor(data)
    → asyncio.run_coroutine_threadsafe(broadcast_sensor_update(), loop)
    → agent_bridge.on_sensor_update(data) → event_queue.put()

agent_bridge: start_event_consumer()
    → event = await event_queue.get()
    → result = await plant_agent_system.process_event(event)
    → if result: result_queue.put(result)

agent_bridge: start_result_consumer()
    → result = await result_queue.get()
    → if result['type'] == 'broadcast': on_broadcast(result['payload'])
    → on_broadcast → ws_broadcast({"type":"agent_skip", ...})

前端 agent-lab.js: wsNew.onmessage
    → handleNew(msg)
    → case 'agent_skip': S.n.skip++ → activateFlow(['af-s','af-sup','af-skip'])
```

---

## 6. WebSocket 消息格式完整参考

### 6.1 服务器 → 前端（新系统 8765）

```json
{"type": "sensor_update",    "data": {"air_temp":26.3, "air_humidity":58, "soil_moisture":45, "light_intensity":420}}
{"type": "detection_update", "data": {"detections":[{"class":"powdery_mildew","confidence":0.85}], "image_base64":"..."}}
{"type": "agent_care_advice","data": {"advice":"建议增加浇水频率", "rag_context":"..."}}
{"type": "agent_alert",      "data": {"message":"温度超出安全范围", "severity":"high"}}
{"type": "agent_skip",       "data": {"reason":"所有指标正常，跳过LLM调用"}}
{"type": "agent_fast_action","data": {"action":"触发水泵30秒"}}
{"type": "agent_context",    "data": {"thread_id":"xxx", "episodic_count":42, "semantic_count":128, "rag_hits":3, "procedural_count":5}}
{"type": "rule_updated",     "data": {"description":"土壤低阈值从30%调整至28%", "soil_low_threshold":28}}
{"type": "agent_confirmation_required", "data": {"confirmation_id":"abc", "description":"建议施加化学农药，是否确认？"}}
{"type": "agent_node_enter", "data": {"node":"supervisor"}}
{"type": "system_status",    "data": {"agent_enabled":true, "agent_mode":"langgraph", "db_connected":true}}
```

### 6.2 前端 → 服务器（新系统 8765）

```json
{"type": "inject_scenario", "data": {"soil_moisture":12, "air_temp":38, ...}}
{"type": "trigger_learning"}
{"type": "agent_confirmation", "confirmation_id":"abc", "approved":true}
```
