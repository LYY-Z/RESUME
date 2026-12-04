# 过程日志

[初始化] 文档目录创建 - 2026-05-03 21:07
- **现象**：用户要求开始记录并按 task-docs.md 输出过程文档。
- **影响**：需要创建任务目录并维护三份文档。
- **处理**：创建 docs_task/task-20260503-2107/ 及 process-log.md、technical-doc.md、learning-doc.md。

[阶段] 设计文档创建 - 2026-05-03 21:07
- **现象**：用户确认方案 B，要求扩展模拟数据并增强多智能体/数据库可见性。
- **影响**：需要输出设计文档并进入实现前评审流程。
- **处理**：创建设计文档 docs/superpowers/specs/2026-05-03-simulation-observability-design.md。

[实现] 扩展模拟数据脚本 - 2026-05-03 21:12
- **现象**：原 simulate_device.py 使用二进制头发送 JSON，无法被 JSON 流解析；缺少病虫害模拟与光照字段。
- **影响**：无法稳定触发传感器与病虫害数据链路，前端难以验证功能。
- **处理**：
	- 改为两路 TCP 连接：传感器 JSON 流 + 病虫害二进制流。
	- 增加 light_intensity 字段与图片病种映射。
	- 新增可选环境变量控制发送间隔。

[实现] 系统状态可观测性 - 2026-05-03 21:18
- **现象**：多智能体/数据库运行效果在前端不可见。
- **影响**：无法判断数据库连接、Embedding 加载与 Agent 模式。
- **处理**：
	- server.py 增加 system_status 广播与前端推送。
	- memory_store.py 增加写入计数与 embedding 状态。
	- app.js 增加 system_status UI 输出。
	- AGENTS.md 更新 WebSocket 消息类型列表。

[文档] 任务文档更新 - 2026-05-03 21:22
- **现象**：technical-doc 与 learning-doc 仍为草稿占位。
- **影响**：无法按 task-docs.md 要求完成可复现文档。
- **处理**：补充架构图、运行步骤、SQL 验证与学习示例代码。

[阶段] 新需求设计文档 - 2026-05-03 21:40
- **现象**：新增映射区间、前端图像固定、模拟频率调整、skip 优化、优雅退出等需求。
- **影响**：需要补充新的设计文档并重新评审。
- **处理**：创建设计文档 docs/superpowers/specs/2026-05-03-agent-ux-tuning-design.md。

[实现] 多智能体调参与可视化增强 - 2026-05-03 21:55
- **现象**：多智能体触发频率低，前端缺少 skip 说明。
- **影响**：系统升级点不明显，用户难以理解 Agent 行为。
- **处理**：
	- 降低软性阈值（SOFT_DEFAULTS）并自动写入 care_rules。
	- 新增 agent_skip 广播，前端展示 skip 原因。

[实现] 模拟数据与前端图像优化 - 2026-05-03 22:00
- **现象**：病虫害映射区间与频率需调整，前端图像大小不一致。
- **影响**：展示效果不稳定，难以演示病虫害场景。
- **处理**：
	- 更新映射区间与默认频率（传感器 10s / 病虫害 60s）。
	- 固定图像显示区域并使用 cover 填充。

[实现] 优雅退出 - 2026-05-03 22:05
- **现象**：server.py 与 simulate_device.py 无法通过 Ctrl+C 正常退出。
- **影响**：开发调试体验差，进程易残留。
- **处理**：
	- 增加 stop_event 与 signal 处理，TCP/WebSocket/模拟线程可停止。

[实现] 旧系统端口隔离 - 2026-05-03 22:15
- **现象**：新旧系统使用相同端口（5000/8765），无法同时运行进行对比。
- **影响**：对比测试需要两套系统同时运行，端口冲突导致无法启动。
- **处理**：
	- old_server/server.py TCP 端口改为 5001，WebSocket 端口改为 8766。
	- 所有硬编码凭据替换为 `os.getenv()` 调用，与 .env 文件绑定。
	- 两套系统可同时运行互不干扰。

[实现] 双路模拟器 - 2026-05-04 10:30
- **现象**：原 simulate_device.py 只能向新系统（5000 端口）发送数据。
- **影响**：对比测试时旧系统无数据，无法完成双系统并排展示。
- **处理**：
	- 创建 server/simulate_dual.py，同时向新系统（5000）和旧系统（5001）发送相同数据。
	- 两路连接独立维护，任一连接失败不影响另一路。
	- 支持相同的环境变量配置（SIM_SENSOR_INTERVAL / SIM_DETECTION_INTERVAL）。

[实现] 阈值调整与数据库联动 - 2026-05-04 10:45
- **现象**：模拟数据范围（土壤湿度 30-80%）与原软性阈值（soil_moisture_low=30）几乎无交集，导致 Agent 始终走 skip 路径。
- **影响**：前端几乎看不到 care / alert / exec 响应，无法展示多智能体价值。
- **处理**：
	- rule_engine.py SOFT_DEFAULTS：soil_moisture_low=45, soil_moisture_high=72, air_temp_warn=32, detection_confidence_min=0.55
	- db_init.sql 同步更新默认值，新初始化的数据库直接使用正确阈值。
	- memory_store.py 在启动时自动 UPSERT 阈值到 care_rules，无需手动执行 SQL。
	- memory_store.py 新增写入计数器（sensor_write_count / action_write_count），定期 INFO 日志输出。

[实现] 主界面多智能体视觉增强 - 2026-05-04 11:00
- **现象**：前端主页缺少植物类型选择、传感器历史趋势、Agent 统计指标、决策历史等展示元素。
- **影响**：多智能体系统的决策过程不可见，用户难以理解新系统的价值。
- **处理**：
	- index.html 全面重构：植物类型下拉（#plant-type-select）、Agent Lab 入口按钮、趋势图画布（#trend-chart）、统计计数（#stat-llm / #stat-alert / #stat-care / #stat-skip / #stat-exec）、决策历史列表（#decision-history）、彩色节点圆点（.node-sensing 等）。
	- app.js 新增：initTrendChart()（Chart.js 折线图，60 个点滚动窗口）、pushTrendPoint()（实时追加温度/湿度/土壤湿度）、appendDecisionHistory()（保留最近 3 条，按类型着色）、updateStatDisplays()（同步到 DOM）、changePlantType()（发送 set_plant_type WebSocket 消息）。
	- styles.css 新增：.node-sensing/supervisor/care/alert/execution/skip 节点颜色类、.plant-selector、.trend-chart-container、.stat-row/.stat-block、.dh-item 决策历史条目样式。

[实现] Agent Lab 对比页面 - 2026-05-05 10:00
- **现象**：需要一个独立页面同时展示新旧系统的实时决策差异，辅助演示多智能体价值。
- **影响**：无法直观对比单 LLM 调用与多智能体路由在同等输入下的表现。
- **处理**：
	- 创建 web_frontend/agent-lab.html：双列布局，左侧旧系统（WS:8766）、右侧新系统（WS:8765）。
	- 创建 web_frontend/agent-lab.js：同时建立两条 WebSocket 连接，独立处理消息，实时高亮路由步骤。
	- 旧系统显示「硬规则→LLM→输出」线性流程。
	- 新系统显示「感知→Supervisor→Care/Alert/Exec/Skip」分支路由，按消息类型自动着色输出卡片。
	- 底部指标对比栏：LLM 调用次数、Fast Path 次数、Skip 次数、规则更新次数、平均延迟（新旧并排）。
	- 6 个测试场景注入按钮：fast_path/care/alert/skip/extreme_heat/low_light，通过 WS 向服务端发送 inject_sensor 控制消息。
	- 支持三种视图模式切换：对照 / 仅新系统 / 仅旧系统。
	- index.html 顶部已添加 Agent Lab 跳转按钮（⚗ AGENT LAB）。

[文档] 全量文档更新 - 2026-05-05 10:30
- **现象**：三份任务文档仅覆盖早期实现，缺少旧系统隔离、双路模拟、阈值调整、前端增强、Agent Lab 等新内容。
- **影响**：文档与代码现状脱节，无法作为独立复现参考。
- **处理**：全量更新 process-log.md、technical-doc.md、learning-doc.md，覆盖全部实现细节。
