# 系统设计文档

## 1. 文档定位

本文档描述当前版本 Smart Plant System 的真实实现架构，重点覆盖当前代码中已经存在并参与运行的系统组件、通信关系、前端职责和学习机制。本文档不再沿用早期未落地的 FastAPI、Redis、Neo4j、Kubernetes 主架构口径。

## 2. 当前系统结构

当前系统由以下四层组成：

1. 输入层
   - Hi3861 传感器数据
   - RK3588 病虫害检测数据
   - simulate_device.py 与 simulate_dual.py 提供的模拟数据
   - AGENTLAB 场景注入与自定义注入

2. 服务层
   - 新系统后端：server/server.py
   - 旧系统后端：server/old_server/server.py
   - DataStore：保存当前状态与历史缓存
   - WebSocketServer：负责向前端广播数据与系统状态
   - TCPServer：负责接收设备或模拟输入

3. 智能决策层
   - RuleEngine：快速路径和软阈值检查
   - AgentBridge：事件桥接和异步消费
   - PlantAgentSystem：多智能体决策入口
   - LearningAgent：历史数据分析与规则更新
   - MemoryStore：规则、知识与历史数据存取

4. 前端展示层
   - 主页面：web_frontend/index.html + app.js
   - AGENTLAB：web_frontend/agent-lab.html + agent-lab.js

## 3. 端口与协议

| 组件 | 协议 | 端口 | 用途 |
| --- | --- | --- | --- |
| 新系统后端 | TCP | 5000 | 接收传感器与检测输入 |
| 新系统后端 | WebSocket | 8765 | 向主页面和 AGENTLAB 广播状态 |
| 旧系统后端 | TCP | 5001 | 对照系统输入 |
| 旧系统后端 | WebSocket | 8766 | 向 AGENTLAB 提供旧系统广播 |
| 前端静态服务 | HTTP | 8000 | 页面访问入口 |

## 4. 新系统决策架构

### 4.1 决策主链

当前新系统的核心决策链路为：

1. Sensing
   - 负责输入归一化与阈值识别
   - 判断是否命中快速路径、是否需要软性决策、是否检测到病害

2. Supervisor
   - 根据 Sensing 输出选择下一步路径
   - 路由到 CARE、ALERT、FAST PATH 或 SKIP

3. 专家输出路径
   - CARE：给出养护建议
   - ALERT：给出病害或高风险提示
   - FAST PATH：直接执行规则动作
   - SKIP：无需介入

### 4.2 当前新系统输出类型

当前代码中对前端广播的结果类型主要包括：

- agent_care_advice
- agent_alert
- agent_fast_action
- agent_skip
- agent_confirmation_required
- rule_updated
- learning_status
- system_status

## 5. 旧系统设计定位

旧系统当前作为演示对照基线存在。它的设计目标不是完整复刻早期历史系统，而是稳定表达下列特征：

1. 缺少多智能体链路展示
2. 缺少记忆与学习反馈
3. 缺少确认机制
4. 更接近直接规则或黑盒式结果

在 AGENTLAB 中，旧系统需要保证以下展示能力：

- sensor 输入可生成一条建议输出
- detection 输入可生成一条告警输出
- 在复合场景下允许保留两路输出，便于与新系统对比

## 6. 记忆与学习设计

### 6.1 记忆分层

当前系统语义上包含四类记忆：

1. 工作记忆：当前事件与当前会话上下文
2. 情景记忆：历史传感器和事件序列
3. 语义记忆：知识库与 RAG 检索结果
4. 程序记忆：care_rules 中的软阈值规则

### 6.2 MemoryStore

MemoryStore 负责：

- 连接 PostgreSQL
- 维护 care_rules
- 检索 plant_knowledge
- 写入/读取历史数据
- 支撑 LearningAgent 和 RAG

### 6.3 LearningAgent

LearningAgent 当前支持两种触发方式：

1. 周期学习
2. AGENTLAB 手动触发学习

LearningAgent 当前会保存并广播：

- last_learn_time
- data_count
- adj_count
- thresholds

系统状态消息 system_status 中也会回填 learning_status，确保页面刷新后仍能恢复学习面板内容。

## 7. 前端设计职责

### 7.1 主页面职责

主页面负责：

- 展示环境数据
- 展示视觉状态
- 展示当前决策和决策历史
- 展示系统状态与日志
- 提供文本聊天
- 提供音乐控制
- 提供手动水泵控制

### 7.2 AGENTLAB 职责

AGENTLAB 负责：

- 同步驱动新旧系统
- 展示新旧系统当前输入与输出
- 展示新系统流程与记忆信息
- 展示旧系统对照输出
- 提供预设场景和自定义注入
- 提供学习触发与阈值快照展示
- 汇总实验对比结果

## 8. 当前关键设计约束

1. 同一事件下，新系统允许 sensor 输出与 detect 输出并列展示。
2. 旧系统对照页同样需要支持并列显示两路结果，避免复合场景被覆盖。
3. 无病害场景必须显式发送空 detection 更新，否则后端会残留上一条病害状态。
4. 学习状态必须同时支持即时广播和刷新回填，单靠前端临时状态无法保证一致性。
5. 浏览器脚本引用使用版本参数，避免缓存导致的旧逻辑残留。

## 9. 当前设计边界

以下内容是当前设计边界，而不是已经完全交付的能力：

1. 浏览器麦克风录音全链路
2. 硬件真实接入下的长期运行
3. 完整的生产化监控与部署体系

这些内容可以继续扩展，但不应覆盖当前实现的真实口径。
