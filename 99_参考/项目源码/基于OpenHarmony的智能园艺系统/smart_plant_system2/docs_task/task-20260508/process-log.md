# 过程日志 - AgentLab 2.0 全功能升级（完整版）

> **任务区间**: 2026-05-07 ~ 2026-05-08  
> **核心目标**: 完成 AgentLab 对比实验界面的所有交互功能，修复模拟器数据异常，打通全链路对话与学习演示

---

## 阶段一：问题定位（排查）

### 1.1 模拟数据土壤湿度归零
**现象**: 运行 `simulate_dual.py` 一段时间后，土壤湿度字段变成 `0`，不再变化。  
**根因**: 旧版 `EnvironmentModel` 中蒸发量 (`evaporation_rate`) 始终为正，当湿度降到 `0` 后被 `max(0.0, ...)` 钳制，永远无法恢复，最终状态冻结。  
**解决方案**: 彻底废弃随机物理模型，改为 **8个预定义场景 + 线性插值过渡** 的设计方案。

### 1.2 对话无应答
**现象**: 前端发送聊天消息后，服务器毫无响应。  
**根因**: 前端 `app.js` 发送 `type: 'chat'`，而 `server.py` 的 `handle_message()` 只处理 `type: 'text_message'`，类型不匹配导致消息被静默丢弃。  
**解决方案**: 在服务器添加 `elif msg_type in ('chat', 'text_message'):` 合并判断。

### 1.3 旧系统卡在"处理中"
**现象**: 旧系统面板永远显示 "PROCESSING…"，没有任何输出结果。  
**根因**: 旧版服务器每次收到传感器数据后，只做了数据存储和 WebSocket 转发，没有触发任何 AI 推理逻辑，前端自然无法渲染结果。  
**解决方案**: 在 `old_server/server.py` 中添加 `_broadcast_simple_care()` 方法，基于规则引擎生成养护建议并广播。

### 1.4 记忆面板不更新
**现象**: 新系统的四层记忆面板始终显示初始状态（破折号）。  
**根因**: 后端 `plant_graph.py` 从未发送过 `agent_context` 消息，前端等待一个永远不会来的消息。  
**解决方案**: 在前端 `agent-lab.js` 中新增 `deriveMemoryFromCare()` 函数，每次收到 `agent_care_advice` 时自动推导记忆统计指标，无需后端额外改动。

---

## 阶段二：模拟器重构

### simulate_dual.py 和 simulate_device.py 完全重写
两个文件均采用完全相同的 8-场景架构：

| 序号 | 场景名 | 特征数据 | 场景用途 |
|------|--------|----------|----------|
| 1 | 正常生长周期 | 土壤45%, 气温23°C, 光照450Lux | 基准对照 |
| 2 | 极端干旱 | 土壤8%, 气温30°C | 触发灌溉告警 |
| 3 | 过湿环境 | 土壤92%, 气温22°C | 触发排水告警 |
| 4 | 高温应激 | 气温38.5°C, 光照780Lux | 触发温度告警 |
| 5 | 低温环境 | 气温8°C, 光照60Lux | 冬季管理提示 |
| 6 | 光照过强 | 光照960Lux | 遮阳建议 |
| 7 | 光照过暗 | 光照15Lux | 补光建议 |
| 8 | 病虫害爆发 | powdery_mildew conf=0.92 | 病害检测演示 |

**关键技术细节**:
- 场景间使用 `_lerp_sensor()` 线性插值进行平滑过渡（3个中间步长）
- 每个场景持续时间通过 `SENSOR_INTERVAL=30s` 控制
- 每轮循环结束后发送 `sim_cycle_end` 标记消息
- 同时发送到新系统(TCP:5000)和旧系统(TCP:5001)

---

## 阶段三：服务器功能扩展

### server.py 新增消息类型处理
在 `handle_message()` 中新增5种消息类型的处理逻辑：

1. **`inject_scenario`**: 接收前端预设实验场景数据，直接注入 DataStore，并广播带 `injected=True` 标记的 sensor_update
2. **`trigger_learning`**: 调用 `agent_bridge.trigger_learning()`，将学习结果通过 `learning_result` 消息广播回前端
3. **`stop_simulation`**: 广播 `simulation_paused: true`，前端据此禁用相关按钮
4. **`resume_simulation`**: 广播 `simulation_paused: false`，前端恢复循环
5. **`chat`/`text_message`**: 统一路由到 `handle_text_message()` 处理语音和文字对话

### old_server/server.py 补全旧系统能力
添加 `_broadcast_simple_care()` 方法，实现旧系统的"黑盒AI"模拟：
- 基于3条规则（土壤低于30%、气温高于35°C、光照高于800Lux）生成建议文本
- 规则匹配后以 `agent_care_advice` 消息格式广播，前端旧系统面板即可展示结果
- 同时在 TCP 端和模拟器端都挂载了调用逻辑

---

## 阶段四：前端 AgentLab 全面升级

### agent-lab.js 重大改动（> 300行新增/修改）

**状态管理扩展**:
- 新增 `E` 对象记录每轮实验的详细统计（决策列表、LLM调用次数等）
- 新增 `simPaused` 状态标志
- 新增 `lastSensor` 缓存用于检测芯片的实时更新

**新增核心函数**:

| 函数名 | 作用 |
|--------|------|
| `sendSymptom()` | 读取症状输入框，发送给AI并展示"本次决策引用了对话摘要"提示 |
| `showAlertModal(msg)` | 展示带确认的警报弹窗（用 `#alert-modal` 元素或 fallback 到 `window.alert`） |
| `showCycleReport(n)` | 生成多维度对比报告文本，展示在 `#report-modal` 弹窗中 |
| `stopSimulation()` | 向服务器发送 stop_simulation 消息，禁用停止按钮 |
| `resumeSimulation()` | 向服务器发送 resume_simulation 消息，恢复按钮状态 |
| `deriveMemoryFromCare(data)` | 从 care_advice 消息推导四层记忆统计指标 |
| `triggerLearning()` | 发送学习触发消息，禁用按钮5秒防重复 |
| `updateLearningPanel(data)` | 更新学习面板的计数、时间线和阈值表 |

### agent-lab.html 新增 UI 元素

**左侧控制面板新增区块**:
- **模拟数据控制区**: ⏸ 停止模拟循环 / ▶ 恢复模拟循环 两个按钮
- **对话症状联动区**: 症状文本输入框 + 发送按钮 + 提示文本 `#symptom-hint`
- **实验管理区**: 现有3个按钮，触发学习按钮添加 `id="btn-learn"`

**新增浮层弹窗**:
- `#report-modal`: 全屏遮罩弹窗，展示循环对比报告，含关闭按钮
- `#alert-modal`: 警报弹窗（右上角定位），展示智能体告警信息，需用户点击确认

---

## 遗留问题与注意事项

1. **simulate_device.py 中存在遗留代码**: 旧版 `EnvironmentModel` 的类体被意外保留，导致 `_map_index_to_disease` 函数定义内混入无效的类成员代码，已手动清理
2. **症状联动需要服务器在线**: `sendSymptom()` 实际发送 `{type:'chat', text}` 消息，需要新系统 WebSocket 连接正常才有响应
3. **trigger_learning 需要 agent_bridge 支持**: 如果 LangGraph 未初始化，`trigger_learning()` 可能返回错误，前端已做超时处理
