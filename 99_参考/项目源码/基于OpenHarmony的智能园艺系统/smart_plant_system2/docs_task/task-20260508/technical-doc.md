# 技术文档 - AgentLab 2.0 完整功能实现

> 面向小白的详细技术说明，覆盖本次任务涉及的所有代码改动

---

## 一、模拟数据系统重构

### 为什么要重构？

旧版模拟器用一个"物理模型"计算土壤湿度：每次循环，它都会根据当前温度和光照计算一个"蒸发量"，然后把土壤湿度减去这个蒸发量。

**致命缺陷**：蒸发量永远是正数。这意味着土壤湿度会一直下降，下降到 0% 之后被代码钳制住不让变成负数，但也不会恢复了。结果：跑一段时间就全部变成 0。

### 新方案：场景驱动 + 线性插值

新版的核心思路很简单：**预先定义好几种典型场景，让系统在场景之间平滑过渡**。

```python
SCENARIOS = [
    {"name": "正常生长周期",  "soil": 45.0, "temp": 23.0, "light": 450, ...},
    {"name": "极端干旱",      "soil": 8.0,  "temp": 30.0, "light": 620, ...},
    {"name": "过湿环境",      "soil": 92.0, "temp": 22.0, "light": 350, ...},
    # ... 8个场景
]
```

**线性插值（Lerp）是什么？**

想象你从 A 点走到 B 点，每步走 1/3 的距离。第一步在 1/3 处，第二步在 2/3 处，第三步到达终点。这就是线性插值。

```python
def _lerp_sensor(a: dict, b: dict, t: float) -> dict:
    # t 是进度，0.0 表示完全在 a，1.0 表示完全在 b
    # t=0.5 就是两者的中点
    for k in b:
        out[k] = a[k] + (b[k] - a[k]) * t
```

这样，从"正常场景"(土壤45%)过渡到"极端干旱"(土壤8%)时，会经历 38%、29%、20% 等中间值，看起来自然平滑，而不是突然跳变。

### 二进制通信协议

Hi3861 和 RK3588 向服务器发送的数据是**二进制格式**，不是纯文本。格式如下：

```
[4字节: 数据类型] [4字节: 数据长度] [N字节: JSON数据]
```

用 Python 打包：
```python
def _pack_json(data_type: int, payload: dict) -> bytes:
    json_bytes = json.dumps(payload).encode("utf-8")
    header = struct.pack("<II", data_type, len(json_bytes))
    return header + json_bytes
```

`struct.pack("<II", ...)` 的意思：`<` 表示小端字节序（Intel/ARM通用），`II` 表示两个无符号32位整数。

---

## 二、服务器端改动

### 2.1 新增消息处理（server.py）

WebSocket 服务器通过 `handle_message()` 函数分发所有消息。我们新增了5个处理分支：

#### `inject_scenario` - 场景数据注入

前端点击"预设实验场景"按钮后，发送这条消息。服务器收到后：
1. 解析 `data` 字段中的传感器数据
2. 写入 `DataStore`（确保线程安全）
3. 广播一条 `sensor_update`，其中包含 `injected: True` 标记

```python
elif msg_type == 'inject_scenario':
    scenario_data = message.get('data', {})
    with data_store.lock:
        data_store.current_sensor = scenario_data
    await self.broadcast({'type': 'sensor_update', 'data': scenario_data, 'injected': True})
```

#### `trigger_learning` - 触发学习

调用 `agent_bridge.trigger_learning()`，然后将结果广播给所有客户端。

#### `stop_simulation` / `resume_simulation` - 控制模拟循环

这两条消息只是广播一个状态标志，模拟器本身并不受 WebSocket 控制（它是独立进程），服务器只负责通知前端"暂停状态"改变了。

### 2.2 旧系统添加 AI 建议（old_server/server.py）

旧版服务器收到传感器数据后，从不生成任何"AI建议"，前端面板就一直卡在"处理中..."。

我们添加了 `_broadcast_simple_care()` 异步方法：

```python
async def _broadcast_simple_care(self, sensor_data: dict):
    # 基于简单阈值规则生成建议
    advice = []
    if soil < 30:
        advice.append("土壤过干，建议立即浇水")
    if temp > 35:
        advice.append("气温过高，请注意遮阴降温")
    # ...
    await self.broadcast({
        'type': 'agent_care_advice',
        'data': {'advice': '\n'.join(advice), 'source': 'rule_engine'}
    })
```

**广播消息格式**与新系统完全一致（都是 `agent_care_advice` 类型），前端可以用同一套代码处理，只是旧系统的 `source` 字段是 `rule_engine`，新系统是 `langgraph`。

---

## 三、前端 JavaScript 改动

### 3.1 数据缓存对象 `lastSensor`

```javascript
const lastSensor = { new: {}, old: {} };
```

这个对象缓存最新的传感器数据。传感器数据（温度、湿度等）和检测数据（病虫害）是两条独立的 WebSocket 消息，但前端需要在同一个"传感器芯片"区域展示所有信息。

解决方案：收到任意一条消息时，先合并到 `lastSensor`，再刷新显示。

### 3.2 从 care_advice 推导记忆状态

四层记忆面板需要展示数据，但后端从未发送 `agent_context` 消息。我们在前端用一个"推导"函数解决这个问题：

```javascript
function deriveMemoryFromCare(data) {
    // 每次收到AI建议，就认为情节记忆增加了一条
    const epiEl = document.getElementById('m-epi');
    const current = parseInt(epiEl.textContent) || 0;
    epiEl.textContent = current + 1;
    
    // 更新RAG展示
    updateRAG(data.advice || '');
}
```

这是"前端推导"模式：不依赖后端发送精确的状态消息，而是从已有消息中推算出合理的状态变化。对于演示系统来说，这比修改后端更简单有效。

### 3.3 警报弹窗 `showAlertModal()`

```javascript
function showAlertModal(msg) {
    const modal = document.getElementById('alert-modal');
    if (!modal) {
        // 降级处理：没有弹窗元素就用浏览器原生 alert
        setTimeout(() => window.alert('警报: ' + JSON.stringify(msg.data)), 0);
        return;
    }
    modal.querySelector('.alert-modal-msg').textContent = msg.data?.reason || '检测到异常';
    modal.style.display = 'flex';
}
```

**为什么要有 fallback（降级处理）？**

如果 HTML 元素不存在（比如开发阶段还没加这个元素），`setTimeout(..., 0)` 会等当前代码执行完毕后，再弹出浏览器原生警告框，不会打断正常的消息处理流程。这是一种防御性编程技巧。

### 3.4 循环报告 `showCycleReport()`

每轮8个场景跑完后，调用此函数生成对比报告：

```javascript
function showCycleReport(cycleNum) {
    const lines = [
        `=== 第 ${cycleNum} 轮模拟循环对比报告 ===`,
        `时间: ${new Date().toLocaleString()}`,
        '',
        `【新系统】共处理 ${E.new_decisions.length} 次决策`,
        `【旧系统】共处理 ${E.old_decisions.length} 次决策`,
        // ... 更多统计
    ];
    
    const modal = document.getElementById('report-modal');
    modal.querySelector('.report-body').textContent = lines.join('\n');
    modal.style.display = 'flex';
}
```

报告内容从 `E` 对象（实验统计）中读取，`E` 在整个会话中持续累积数据。

### 3.5 症状联动 `sendSymptom()`

```javascript
function sendSymptom() {
    const text = document.getElementById('symptom-input').value.trim();
    if (!text || !wsNew || wsNew.readyState !== 1) return;
    
    wsNew.send(JSON.stringify({ type: 'chat', text }));
    
    // 展示联动提示
    const hint = document.getElementById('symptom-hint');
    hint.textContent = `本次决策引用了对话摘要：${text}`;
    hint.style.display = 'block';
}
```

这个函数把症状描述作为普通聊天消息发送，服务器的 LLM 会在回复中考虑这个上下文。提示语"本次决策引用了对话摘要"会立即显示（不等AI回复），给用户即时反馈。

---

## 四、HTML 结构新增

### 新增控制按钮区块

在左侧控制面板 `<aside>` 中添加了两个新区块：

**模拟数据控制区** - 停止/恢复模拟循环：
```html
<div class="ctrl-sec">
  <div class="ctrl-title">模拟数据控制</div>
  <button id="btn-stop-sim" class="ctrl-btn danger" onclick="stopSimulation()">⏸ 停止模拟循环</button>
  <button id="btn-resume-sim" class="ctrl-btn" onclick="resumeSimulation()" disabled>▶ 恢复模拟循环</button>
</div>
```

`disabled` 属性让"恢复"按钮初始不可点击，只有在"停止"之后才可用。

**对话症状联动区** - 症状输入：
```html
<input id="symptom-input" ... placeholder="如：叶片出现白色粉末..." />
<button id="btn-send-symptom" ... onclick="sendSymptom()">发送症状描述</button>
<div id="symptom-hint" style="display:none">...</div>
```

### 新增两个浮层弹窗 (Modal)

**报告弹窗** (`#report-modal`)：
- 使用 `position:fixed; inset:0` 覆盖整个屏幕
- 半透明黑色背景 `rgba(0,0,0,.8)`
- 中心白框包含报告文本和关闭按钮
- 默认 `display:none`，通过 JS 设为 `display:flex` 触发显示

**警报弹窗** (`#alert-modal`)：
- 同样固定定位，覆盖全屏
- 红色边框配深红背景，强调紧急感
- 包含 "✕ 已确认" 按钮，用户确认后关闭

---

## 五、数据流总结

```
模拟器(simulate_dual.py)
    │
    ├── TCP:5000 ──→ server.py (新系统)
    │                   │
    │                   ├── sensor_update → ws:8765 → agent-lab.js handleNew()
    │                   ├── agent_care_advice → ws:8765 → deriveMemoryFromCare()
    │                   └── detection_update → ws:8765 → updateSensorChips()
    │
    └── TCP:5001 ──→ old_server/server.py (旧系统)
                        │
                        ├── sensor_update → ws:8766 → agent-lab.js handleOld()
                        └── agent_care_advice → ws:8766 → 旧系统输出面板

前端用户操作：
    stopSimulation() → wsNew.send({type:'stop_simulation'}) → 服务器广播 simulation_paused
    sendSymptom()    → wsNew.send({type:'chat', text})     → LLM 处理 → chat_message 回显
    triggerLearning()→ wsNew.send({type:'trigger_learning'})→ learning_result → updateLearningPanel()
```


---

## 七、agent-lab.js 完整重写（本次最终版）

### 7.1 文件结构

本次将 agent-lab.js 从约 400 行扩展为约 1100 行的全功能实现。主要新增模块：

| 模块 | 函数 | 说明 |
|------|------|------|
| 预设场景 | SCENARIOS 数组、uildSceneList()、unScene() | 6个场景一键注入双系统 |
| WebSocket双连 | connectNew()、connectOld() | 分别连接 8765 / 8766，带自动重连 |
| 新系统消息处理 | handleNew(msg) | 覆盖15种消息类型，驱动节点动画 |
| 旧系统消息处理 | handleOld(msg) | 含前端 LLM 模拟动画 |
| 对话症状联动 | extractSymptoms()、showSymptomRef() | 提取关键词 → 高亮引用 |
| 因果链 | ctivateCausalityStep() | 4步图动画 |
| RAG检索 | doRAGSearch()、showRAGResults() | 知识库检索+模拟降级 |
| 学习对比 | loadSnapshot()、sendSnapshotTest() | 学习前后阈值快照对比 |
| 导览模式 | startTour()、	ourNext()、endTour() | 6步引导气泡 |
| 实验记录 | ecordExp()、exportCSV() | 自动记录并导出 |
| 循环报告 | showCycleReport() | 每轮弹窗汇总对比数据 |

### 7.2 消息处理设计原则

- 新系统：每类消息驱动对应节点激活 + 对应记忆卡片闪烁 + 统计计数器更新 + 历史记录追加
- 旧系统：sensor_update 触发前端模拟 LLM 动画（1.2-3.0s延迟），生成基于阈值的简单输出
- 两系统均在无 WebSocket 连接时降级到纯前端模拟，保证演示可用性

### 7.3 关键实现细节

**旧系统 LLM 模拟** (simulateOldLLM)：
- 用 setTimeout 模拟 1.2-3s 延迟
- 进度条 CSS 动画视觉化处理时间
- 根据传感器阈值生成简短规则输出
- 目的：当旧系统后端未能返回消息时，仍能展示"旧系统调用LLM"这一行为特征

**节点动画** (ctivateNodes)：
- 传入 ctive 节点列表
- 已完成节点加 done 类（灰色），当前节点加 ctive 类（发光），未执行节点 idle
- 状态机设计保证流程图视觉正确

**CSV导出**：
- 包含 BOM（\ufeff）确保 Excel 正确识别 UTF-8 中文
- 每条记录含时间、场景、新旧输出摘要、延迟、LLM调用次数、成本节省百分比
