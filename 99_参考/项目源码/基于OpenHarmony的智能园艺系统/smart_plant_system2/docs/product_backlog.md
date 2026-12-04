# Product Backlog — 智慧植物养护多智能体系统

> **版本**: v1.1 | **日期**: 2026-04-29  
> *Links: [Vision](vision.md) → [Design](design.md)*

---

## 一、Epic 总览

| Epic | 描述 | 阶段 | 状态 |
|------|------|------|------|
| **E1** | 基础设施搭建 | Phase 1 | ✅ 完成（E1-1/2/3/4 全部完成）|
| **E2** | 核心智能体实现 | Phase 1 | ✅ 完成（E2-1~E2-5）|
| **E3** | 记忆系统实现 | Phase 1 | ✅ 完成（E3-1~E3-4）|
| **E4** | 前端 Agent 集成 | Phase 1 | ✅ 完成（E4-1/E4-2/E4-3）|
| **E5** | Memory + Learning Agent | Phase 2 | � 进行中（E5-1/E5-2 完成）|
| **E6** | 可观测性与部署 | Phase 2 | ✅ 完成（E6-1/E6-2）|
| **E7** | 论文实验与评估 | Phase 2 | ✅ 完成（E7-1/E7-2）|

---

## 二、Epic 详细分解

### E1：基础设施搭建

| ID | User Story | 验收标准 | 优先级 | 状态 |
|----|-----------|---------|-------|------|
| E1-1 | 作为开发者，我需要 PostgreSQL + pgvector 环境 | `CREATE EXTENSION vector` 成功；`care_rules`、`sensor_records` 等表创建成功 | 🔴 P0 | ✅ 完成 |
| E1-2 | 作为开发者，我需要 `agent_bridge.py` 桥接层 | `asyncio.Queue` 事件投递/消费正常；server.py 零修改 | 🔴 P0 | ✅ 完成 |
| E1-3 | 作为开发者，我需要 `rule_engine.py` 安全验证层 | 硬性阈值触发测试通过；LLM 越权指令被拒绝 | 🔴 P0 | ✅ 完成 |
| E1-4 | 作为开发者，我需要 BGE-large-zh 本地 Embedding | 模型加载成功；1024 维向量写入 pgvector 成功 | 🟡 P1 | ✅ 完成（无模型时 ILIKE 降级）|

### E2：核心智能体实现

| ID | User Story | 验收标准 | 优先级 | 状态 |
|----|-----------|---------|-------|------|
| E2-1 | 作为系统，Sensing Agent 需无 LLM 处理传感器数据 | 数据归一化正确；异常标记准确；fast_path 触发正常 | 🔴 P0 | ✅ 完成 |
| E2-2 | 作为系统，Supervisor Agent 需路由到正确子智能体 | care/alert/skip 三路路由均正常；优先级判断正确 | 🔴 P0 | ✅ 完成 |
| E2-3 | 作为系统，Care Agent 需生成合理养护建议 | GLM-4-flash 调用正常；输出经 rule_engine 验证；浇水指令格式正确 | 🔴 P0 | ✅ 完成 |
| E2-4 | 作为系统，Alert Agent 需评估病虫害并给出处置 | GLM-4-flash 调用正常；严重度分级正确（轻微/中等/严重）；建议合理 | 🔴 P0 | ✅ 完成 |
| E2-5 | 作为系统，execution_node 需执行硬件指令 | TCP 指令发送成功；WebSocket 广播正常；action_logs 写入 | 🔴 P0 | ✅ 完成 |

### E3：记忆系统实现

| ID | User Story | 验收标准 | 优先级 |
|----|-----------|---------|-------|
| E3-1 | 作为系统，工作记忆需通过 PG Checkpoint 持久化 | `agent_checkpoints` 表就绪；`MemoryStore` 类实现 | 🔴 P0 | ✅ 完成 |
| E3-2 | 作为系统，情景记忆需记录所有传感器数据 | `sensor_records` 按时写入；`insert_sensor_record()` 调用成功 | 🔴 P0 | ✅ 完成 |
| E3-3 | 作为系统，语义记忆需支持 RAG 检索 | 病虫害查询返回相关结果；ILIKE 降级检索可用 | 🟡 P1 | ✅ 完成（ILIKE 降级，待 E1-4 升级向量检索）|
| E3-4 | 作为系统，程序记忆中的软性阈值需可查询 | `care_rules` 表数据正确；Care Agent 能读取并应用 | 🟡 P1 | ✅ 完成 |

### E4：前端 Agent 集成

| ID | User Story | 验收标准 | 优先级 | 状态 |
|----|-----------|---------|-------|------|
| E4-1 | 作为用户，我需要在前端看到 Agent 决策通知 | `agent_decision` 消息正确显示；严重度颜色区分 | 🟡 P1 | ✅ 完成 |
| E4-2 | 作为用户，高危操作需弹出确认对话框 | `confirmation_request` 正确弹出；确认/拒绝均正常响应 | 🟡 P1 | ✅ 完成 |
| E4-3 | 作为用户，我需要看到 Agent 运行状态指示 | `agent_status` 消息显示各节点激活/待机/错误状态 | 🟢 P2 | ✅ 完成 |

### E5：Memory + Learning Agent（Phase 2）

| ID | User Story | 验收标准 | 优先级 |
|----|-----------|---------|-------|
| E5-1 | 作为系统，Memory Agent 需检索历史经验增强上下文 | RAG 检索结果正确注入 prompt；Token 控制在 2000 以内 | Phase 2 | ✅ 完成 |
| E5-2 | 作为系统，Learning Agent 需每日优化软性阈值 | `care_rules` 表参数随反馈更新；规则更新日志可查 | Phase 2 | ✅ 完成 |

### E6：可观测性与部署（Phase 2）

| ID | User Story | 验收标准 | 优先级 |
|----|-----------|---------|-------|
| E6-1 | 作为开发者，我需要 Docker Compose 一键启动环境 | `docker-compose up` 成功启动全部服务 | Phase 2 | ✅ 完成 |
| E6-2 | 作为开发者，我需要 LangSmith 追踪 LLM 调用 | 每次 LLM 调用在 LangSmith 可视化 | Phase 2 | ✅ 完成（可选）|

### E7：论文实验（Phase 2）

| ID | User Story | 验收标准 | 优先级 |
|----|-----------|---------|-------|
| E7-1 | 作为研究者，我需要对比实验数据（规则 vs 多智能体）| `action_logs` 数据完整；对比分析脚本可运行 | Phase 2 | ✅ 完成 |
| E7-2 | 作为研究者，我需要记忆系统效果对比数据 | 有/无记忆场景的重复错误率数据可导出 | Phase 2 | ✅ 完成 |

---

## 三、优先级矩阵
高价值 + 低风险（立即做）:
E1-1, E1-2, E1-3 基础设施
E2-1, E2-2 Sensing + Supervisor
E3-1, E3-2 工作记忆 + 情景记忆

高价值 + 高风险（谨慎做）:
E2-3, E2-4 Care + Alert (LLM 集成)
E2-5 Execution Node

中等价值（Phase 1 收尾）:
E1-4, E3-3, E3-4 Embedding + RAG + 规则表
E4-1, E4-2 前端集成

低优先级（Phase 2）:
E5, E6, E7


---

## 四、依赖关系
E1-1 (PostgreSQL)
└──► E3-1 (工作记忆)
└──► E3-2 (情景记忆)
└──► E3-3 (语义记忆/RAG)

E1-2 (agent_bridge)
└──► E2-1 (Sensing Agent)
└──► E2-2 (Supervisor)
└──► E2-3 (Care Agent)
└──► E2-4 (Alert Agent)
└──► E2-5 (Execution Node)
└──► E4-1 (前端通知)
└──► E4-2 (确认对话框)

E1-3 (rule_engine)
└──► E2-3, E2-4 (所有 LLM 输出验证)


