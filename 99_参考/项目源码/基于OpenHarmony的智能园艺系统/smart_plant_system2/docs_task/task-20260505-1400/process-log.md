# 过程日志

[初始化] 任务目录创建 - 2026-05-05 14:00
- **现象**：上一任务（task-20260503-2107）已完成 Agent Lab 页面创建，但多个关键 Bug 仍未修复。
- **影响**：Agent 从未被模拟数据触发，Agent Lab 对比无意义，前端可能出现滚动问题。
- **处理**：新建任务目录，开始全面修复工作。

[分析] Bug 根因定位 - 2026-05-05 14:05
- **现象**：Agent 从不响应模拟数据；simulate_dual.py 新旧系统数据不一致；LangGraph 降级无提示。
- **影响**：系统核心功能实际上处于失效状态，前端展示的 "skip" 全是因为 Agent 根本没收到数据。
- **处理**：通读 server.py、plant_graph.py、simulate_dual.py 源码，定位以下四个根因：
  1. `run_simulation()` 只调用 `ws_server.broadcast()` 但未调用 `agent_bridge.publish_event_threadsafe()`，Agent 永远收不到模拟数据。
  2. 模拟数据范围 soil=40-80%、temp=20-30°C，与软阈值 soil<45、temp>30 几乎无交集，即使 Agent 收到数据也极少触发。
  3. `simulate_dual.py` 两路传感器流各自独立生成随机数，新旧系统收到完全不同的数值，对比失去意义。
  4. `_fallback()` 只检查 HARD_LIMITS（土壤<10 或>90、温度>45），不检查软阈值，不广播 skip 消息，降级模式完全静默。

[实现] server/server.py — 修复 run_simulation() - 2026-05-05 14:15
- **现象**：模拟循环中缺少 agent_bridge 通知调用。
- **影响**：所有来自模拟的传感器数据对 Agent 系统不可见，Agent 永远处于空闲状态。
- **处理**：
  - 新增 `_SIM_SCENARIOS` 场景轮转表（6 个场景：normal×2、care_dry×2、care_hot×1、fast_path×1）。
  - 数据生成改为按场景轮转，覆盖 soil=3-70%、temp=22-38°C，确保各 Agent 路径都能被触发。
  - 在 broadcast 调用之后，新增 `ws_server.agent_bridge.publish_event_threadsafe()` 调用。
  - 新增 `light_intensity` 字段，与前端显示对齐。

[实现] server/plant_graph.py — LangGraph 错误提示 + _fallback 修复 - 2026-05-05 14:25
- **现象**：LangGraph 不可用时静默降级，_fallback 只处理极端硬规则，不广播软阈值结果。
- **影响**：用户不知道为何 Agent 不工作；降级模式下 care/skip 消息无法到达前端。
- **处理**：
  - LangGraph ImportError 时打印详细提示，包含 `pip install langgraph>=0.1.0` 命令。
  - `_fallback()` 重构为三层：硬规则→软阈值（care 建议）→skip 广播，确保每种情况都有前端消息。

[实现] server/simulate_dual.py — 同步数据生成 - 2026-05-05 14:35
- **现象**：两路传感器线程各自独立生成随机数，对比实验结果不可信。
- **影响**：新旧系统收到不同的输入，用户无法判断输出差异是由 Agent 能力还是随机输入差异造成的。
- **处理**：
  - 新增 `_DUAL_SCENARIOS` 场景轮转表（与 server.py 保持一致的 6 场景设计）。
  - 新增 `_sensor_generator()` 主线程，每周期生成一份数据，写入共享变量 `_current_sensor_data`。
  - 两路 `_sensor_stream_to()` 改为从共享数据读取（通过 `threading.Event` 等待信号），确保新旧系统收到完全相同的值。
  - `main()` 增加 sensor-generator 线程，总计 5 个线程（1生成器 + 2传感器 + 2检测）。

[实现] web_frontend/styles.css — 布局修复 - 2026-05-05 14:45
- **现象**：`.panel` 注释说"移除固定高度限制，允许内容撑开"，导致面板无限增高；`.log-terminal` CSS 块缺少选择器。
- **影响**：主页可能出现垂直滚动条；log-terminal 样式完全失效。
- **处理**：
  - `.panel` 加回 `overflow: hidden; min-height: 0;`，防止面板撑开整体布局。
  - 补全 `.log-terminal {` 选择器，修复 CSS 语法错误。

[实现] web_frontend/agent-lab.html + agent-lab.js — 全屏 + 记忆可视化 - 2026-05-05 15:00
- **现象**：Agent Lab 页面允许滚动；新系统列缺少记忆/RAG/学习可视化。
- **影响**：Agent Lab 的核心展示价值（记忆学习 vs 无记忆）无法体现。
- **处理**：
  - body 改为 `overflow: hidden; height: 100vh;`，compare-grid 改为内部滚动。
  - 新系统列新增三个区域：
    - 🧠 记忆 & RAG 上下文：情景记忆条数、RAG 检索条数、规则库条数、检索文本预览。
    - 📚 LearningAgent 规则更新时间线：实时显示规则变更记录。
    - 🖥 系统状态：Agent 模式、DB 连接状态、传感器记录数。
  - agent-lab.js 新增 `agent_context`、`rule_learned` 消息处理，`system_status` 处理补充 UI 更新。

[完成] 所有修复完成 - 2026-05-05 15:10
- 6 个文件修改完毕。
- Agent 系统现在可以正确接收并处理模拟数据。
- 新旧系统对比实验具有可信度（相同输入）。
- 前端布局固定，Agent Lab 展示更丰富。
