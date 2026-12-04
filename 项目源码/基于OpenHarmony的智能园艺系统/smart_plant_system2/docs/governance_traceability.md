# Governance & Traceability

## 1. 文档定位

本文档用于建立当前版本 Smart Plant System 的需求来源、实现位置、验证方式和风险边界之间的对应关系，避免文档、代码和验收口径再次分离。

## 2. 当前事实来源优先级

当前项目文档的优先级如下：

1. docs_task/final-task-docs.md
2. docs/design.md
3. docs/qa_plan.md
4. docs/execution_log.md
5. README.md
6. WEB.md 历史记录部分

当不同文档之间存在冲突时，应以上述顺序较高者为准。

## 3. 需求与实现追踪矩阵

| 需求/主题 | 当前实现位置 | 前端体现 | 验证方式 |
| --- | --- | --- | --- |
| 新旧系统对比 | server/server.py, server/old_server/server.py | AGENTLAB 双列对比 | 场景注入 + WebSocket 广播检查 |
| 多智能体流程 | server/plant_graph.py, server/agent_bridge.py | AGENTLAB 新系统流程区、主页决策区 | 场景回归 + 日志验证 |
| 快速路径 | server/rule_engine.py | AGENTLAB / 主页面执行结果 | 极端干旱场景 |
| RAG 检索 | server/memory_store.py, server/plant_graph.py | AGENTLAB 语义记忆区 | 病害场景 |
| 学习状态 | server/memory_agents.py, server/server.py | AGENTLAB 学习面板 | 手动学习 + 刷新回填 |
| 程序记忆规则 | server/memory_store.py | AGENTLAB 阈值显示 | learning_status / rule_updated |
| 主页面联动 | web_frontend/app.js | 主页面环境、视觉、决策、日志 | AGENTLAB 注入联动 |
| 音乐控制 | web_frontend/app.js, server/server.py | 主页面 MUSIC 区 | 播放 / 停止验证 |
| 手动水泵控制 | web_frontend/app.js, server/server.py | 主页面 WATER CONTROL 区 | manual on/off 验证 |
| 文本聊天 | web_frontend/app.js, server/server.py | 主页面 AI INTERFACE | 文本问答验证 |

## 4. 本轮变更追踪

### 4.1 代码变更重点

本轮已完成的关键修复包括：

1. LearningAgent 状态广播与刷新回填统一
2. 旧系统复合场景双输出修复
3. 无病害场景 detection 清空
4. 过湿场景阈值边界修复
5. 主页面音乐控制协议修复
6. 前端脚本版本参数，避免缓存旧逻辑
7. 顶层文档与 docs 目录收口
8. 自动化回归脚本补齐

### 4.2 文档变更重点

本轮重写或更新了：

- README.md
- WEB.md 顶部状态说明
- docs/design.md
- docs/qa_plan.md
- docs/governance_traceability.md
- docs/execution_log.md
- docs_task/final-task-docs.md

## 5. 当前风险登记

| 风险 | 当前状态 | 影响 | 对策 |
| --- | --- | --- | --- |
| 顶层旧文档与现实现不一致 | 已部分收口 | 误导读者 | 统一以 docs_task/final-task-docs.md 和 docs 当前文档为准 |
| 浏览器缓存导致旧脚本继续运行 | 已修复 | 误判前端未生效 | 使用脚本版本参数 |
| 无病害时残留病害标签 | 已修复 | 误导评审 | 显式发送空 detection_update |
| 学习状态刷新后丢失 | 已修复 | 学习能力展示失真 | system_status 回填 learning_status |
| 语音链路缺少完整验证 | 未解决 | 演示边界不清 | 标注为后续补测项 |
| 硬件长时稳定性未验证 | 未解决 | 生产口径不足 | 后续真实设备联调补测 |

## 6. 审计与变更原则

当前项目采用以下变更原则：

1. 当前事实优先于历史草案。
2. 关键行为必须通过页面验证或日志验证，不以静态说明代替。
3. 新旧系统对比必须建立在相同输入上。
4. 文档更新时要明确“当前实现”和“历史记录”的边界。
5. 自动化回归脚本要覆盖高价值路径，而不是只做服务启动检查。

## 7. 当前阶段完成性结论

截至当前版本，可以确认：

1. 主链路已打通。
2. 新旧系统差异展示成立。
3. 文档、代码和页面之间已有统一口径。
4. 自动化回归具备最小闭环基础。

仍应作为后续阶段处理的事项包括：

1. 硬件长时运行验证
2. 语音端到端验证
3. 更细粒度数据库验收与监控化建设
