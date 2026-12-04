# 技术文档（草稿）

> 脱敏声明：本文档不包含任何真实密钥或账号信息，敏感值以 YOUR_KEY_HERE 表示。

## 项目概述
智慧植物系统的服务器与前端协同，完成传感器/病虫害数据采集、可视化与多智能体决策展示。

## 架构设计
```mermaid
flowchart LR
	SimSensor[simulate_device.py 传感器模拟] -->|TCP JSON| TCP[TCP Server]
	SimDetect[simulate_device.py 病虫害模拟] -->|TCP Binary| TCP
	TCP --> DataStore[DataStore]
	TCP --> Agent[PlantAgentSystem]
	DataStore --> WS[WebSocketServer]
	Agent --> WS
	WS --> FE[Web Frontend]
	TCP --> Memory[MemoryStore -> PostgreSQL]
```

数据流说明：
- 传感器与病虫害数据通过两路 TCP 连接进入 `server.py`。
- `MemoryStore` 写入数据库并维护统计计数。
- Agent 处理结果通过 WebSocket 广播到前端。
- 前端通过 `system_status` 与 `agent_*` 消息可见多智能体与数据库状态。

## 目录结构说明
- server/simulate_device.py：模拟传感器与病虫害数据（两路 TCP）。
- server/server.py：新增 `system_status` 广播与状态聚合。
- server/memory_store.py：新增数据库写入计数与 embedding 状态。
- web_frontend/app.js：新增 `system_status` 处理与 UI 提示。
- AGENTS.md：补充 WebSocket 消息类型文档。

## 环境配置
必要环境变量（脱敏示例）：
- DATABASE_URL=YOUR_DB_URL
- ZHIPU_API_KEY=YOUR_KEY_HERE

模拟脚本可选环境变量：
- SIM_SERVER_IP=127.0.0.1
- SIM_SERVER_PORT=5000
- SIM_SENSOR_INTERVAL=2
- SIM_DETECTION_INTERVAL=10

## 核心模块讲解
1. 模拟数据
	- 传感器：`type=sensor` JSON，字段包含 `air_temp`、`air_humidity`、`soil_moisture`、`light_intensity`。
	- 病虫害：二进制协议分包，先 JSON 后 JPEG，按 p1-p150 分段映射病种。
2. 系统状态
	- `system_status` 消息包含 `agent_enabled`、`agent_mode`、`db_connected`、`embedding_ready`、`stats`。
3. 数据库写入
	- `sensor_records` 与 `action_logs` 写入时计数并周期性日志输出。

## 运行与部署
1. 启动服务器
	- `python server/server.py`
2. 启动前端
	- `python -m http.server 8000`（在 web_frontend 目录）
3. 启动模拟脚本
	- `python server/simulate_device.py`

验证要点：
- 前端日志终端出现 `[System] agent=... db=...`。
- 传感器与病虫害数据持续更新。

## 测试策略
SQL 验证示例（psql）：
```sql
SELECT COUNT(*) FROM sensor_records;
SELECT COUNT(*) FROM action_logs;
SELECT rule_key, rule_value, updated_at FROM care_rules ORDER BY updated_at DESC LIMIT 5;
```

前端验证：
- `system_status` 触发 UI 日志输出。
- `agent_status`、`agent_*` 消息可见。

## 常见问题 FAQ
Q: 看不到数据库效果？
- A: 确认 `system_status` 中 `db_connected=ON`，并执行 SQL 验证写入。

Q: 看不到多智能体效果？
- A: 确认 `system_status` 中 `agent_mode=langgraph`，并查看 `agent_status` 与 `agent_*` 日志。
