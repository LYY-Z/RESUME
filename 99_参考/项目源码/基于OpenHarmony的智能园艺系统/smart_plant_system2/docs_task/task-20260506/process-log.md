# 过程日志 — task-20260506

[初始化] 任务目录创建 - 2026-05-06
- **现象**：前次任务（task-20260505-1400）完成了 Agent 数据管道修复与 Agent Lab 基础版本，但前端仍存在布局截断、样式错位，以及 Agent Lab 展示能力不足等问题。
- **影响**：主界面在不同分辨率下变形；Agent Lab 无法直观展示"记忆"与"无记忆"的差异；旧版文档不完整。
- **处理**：新建任务，进行全面重构与文档补全。

---

[分析] 前端布局根因定位 - 2026-05-06 10:00
- **现象**：主页面在放大缩小时变形；页面越来越长（垂直滚动条出现）；`SYSTEM LOGS` 区域撑开整个右侧布局。
- **影响**：UI 无法固定在一屏内；赛博朋克风格的"控制台"观感完全破坏。
- **假设1**：`body/html` 未锁定高度，允许页面流式增长。
  - **验证方法**：检查 styles.css 中 `html, body` 的 `height` 和 `overflow` 属性。
  - **验证结果**：确认缺少 `height: 100%; overflow: hidden`。
  - **结论**：根因之一，保留。
- **假设2**：`.panel` 容器未设 `min-height: 0`，导致 flex 子项无法收缩（CSS Flex 规范中 min-height 默认为 auto）。
  - **验证方法**：检查 `.panel` 定义及注释。
  - **验证结果**：发现注释"移除固定高度限制，允许内容撑开"——这是上一次错误修改的残留。
  - **结论**：根因之二，保留。
- **假设3**：可滚动区块（聊天记录、日志）未设 `flex: 1; overflow-y: auto`，导致内容溢出容器。
  - **验证方法**：检查 `.chat-history`、`.log-terminal` 等元素。
  - **验证结果**：这些区块确实缺少 `overflow-y: auto`；`.log-terminal` CSS 块甚至缺少选择器（语法错误）。
  - **结论**：根因之三，保留。
- **根因**：CSS 架构设计错误 — 流式布局 + 缺失 min-height:0 + 选择器语法错误三重叠加。
- **解决方案**：
  - `html, body { height: 100%; overflow: hidden; margin: 0; }`
  - 主容器 `.container { display: flex; flex-direction: column; height: 100vh; }`
  - 网格区 `main.dashboard { flex: 1; min-height: 0; display: grid; grid-template-columns: 240px 1fr 268px; }`
  - 每个面板 `.panel { display: flex; flex-direction: column; overflow: hidden; min-height: 0; }`
  - 可滚动区 `.chat-history, .log-terminal { flex: 1; min-height: 0; overflow-y: auto; }`
  - 补全 `.log-terminal {` 选择器。
- **预防措施**：禁止在 `.panel` 注释中添加"允许撑开"类说明；任何新增可变长区块都必须同时添加 `overflow-y: auto`。

---

[问题] index.html 存在重复 `<body>` 标签 - 2026-05-06 10:30
- **现象**：HTML 验证器报告多个 `<body>` 开启/关闭标签。
- **影响**：浏览器解析出现不确定行为；某些元素可能落在"隐式 body"之外，导致样式失效。
- **假设1**：历次修改叠加，多次错误粘贴了 `<body>` 标签。
  - **验证方法**：`grep -n "<body" index.html`。
  - **验证结果**：确认存在两处 `<body` 开始标签。
  - **结论**：根因确认。
- **根因**：增量修改积累导致的 HTML 结构污染。
- **解决方案**：完整重写 `index.html`，按照明确的三列结构（左：传感器+日志，中：视觉+控制，右：AI 对话）重新布局。
- **预防措施**：每次结构性修改后用浏览器 DevTools "Elements" 面板确认 DOM 树无异常嵌套。

---

[实现] styles.css 完整重写 - 2026-05-06 10:45
- **处理**：
  - 确立 CSS 变量体系（`--primary-color: #00f3ff` 等）。
  - 全局锁定视口：`html, body { height: 100%; overflow: hidden }`。
  - 三栏 CSS Grid 布局：`grid-template-columns: 240px 1fr 268px`，中间列弹性拉伸。
  - `object-fit: cover; aspect-ratio: 4/3` 修复检测图片变形问题。
  - 修复 `.log-terminal` 选择器缺失问题。

---

[实现] index.html 完整重写 - 2026-05-06 11:00
- **处理**：
  - 移除重复 `<body>` 标签，确立唯一根结构。
  - 采用 `.container → header + main.dashboard` 的两层 flex/grid 架构。
  - 左栏：传感器数据卡片 + 系统日志。
  - 中栏：视觉反馈（检测图片）+ 控制面板 + 音乐控制。
  - 右栏：AI 聊天界面 + 语音控制。

---

[实现] app.js 完整重写 - 2026-05-06 11:20
- **处理**：
  - 增加 Agent 管道动画（各节点亮起/熄灭效果）。
  - 新增"决策历史"卡片，记录每次 Agent 路由结果。
  - 增加记忆状态指示灯（显示 DB 连接状态、RAG 条数）。
  - 完善 `agent_skip`、`agent_care_advice`、`system_status` 等消息处理。
  - `els` 对象统一管理所有 DOM 引用。

---

[实现] agent-lab.html + agent-lab.js 完整重写 - 2026-05-06 12:00
- **现象**：Agent Lab 页面允许垂直滚动；新系统列缺少记忆/RAG/学习可视化，无法直观对比。
- **影响**：Agent Lab 的核心展示价值（记忆学习 vs 无记忆）无法体现。
- **处理**：
  - `body { overflow: hidden; height: 100vh }` 锁定页面，`compare-grid` 改为内部滚动。
  - 新系统列新增三个展示区：
    - 🧠 **记忆 & RAG 上下文**：情景记忆条数、RAG 检索条数、规则库条数、检索文本预览。
    - 📚 **LearningAgent 规则更新时间线**：实时显示规则变更记录（何时更新哪条阈值）。
    - 🖥 **系统状态栏**：Agent 模式（LangGraph/Fallback）、DB 连接状态、传感器记录总数。
  - 底部新增"指标对比栏"（Metrics Bar）：LLM 调用次数、跳过率、快速路径次数，三项指标实时滚动对比。
  - `agent-lab.js` 新增消息类型处理：`agent_context`（RAG 上下文更新）、`rule_learned`（规则变更）、`system_status`（系统状态）。

---

[分析] 旧版 simulate_dual.py 两路数据不同步 - 2026-05-06 13:00
- **现象**：Agent Lab 对比时，新旧系统收到的温度、湿度数值不同，干扰对比结论。
- **影响**：用户无法判断行为差异来自 Agent 能力差异还是输入差异，实验可信度为零。
- **根因**：`simulate_dual.py` 中两路传感器线程各自调用 `random.uniform()`，生成完全独立的随机数。
- **解决方案**（已在上一任务实现，本次文档补充）：
  - 新增 `_sensor_generator()` 主线程，每周期生成一份数据写入共享变量 `_current_sensor_data`。
  - 两路 `_sensor_stream_to()` 改为从共享变量读取并使用 `threading.Event` 等待信号。
  - 效果：新旧系统每轮收到完全相同的传感器值，对比实验结果可信。

---

[完成] 文档整理与收尾 - 2026-05-06 14:00
- **处理**：
  - 整理 `startup-guide.md`：完整启动步骤、Agent Lab 使用方法、常见问题 FAQ。
  - 整理 `technical-doc.md`：布局原则、Multi-Agent 架构、新旧系统对比表。
  - 整理 `test-methods.md`：Agent Lab 可视化对比方法 + WebSocket 手动抓包脚本。
  - 补全 `process-log.md`（本文件）与 `learning-doc.md`。
- **验收**：所有五个前端文件完成重写；文档体系完整。
