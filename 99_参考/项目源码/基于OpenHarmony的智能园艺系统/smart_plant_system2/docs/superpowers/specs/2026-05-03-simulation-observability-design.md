# 智慧植物系统：模拟数据与可观测性设计

> 脱敏声明：本文档不包含任何真实密钥或账号信息，敏感值以 YOUR_KEY_HERE 表示。

## 1. 目标与范围
- 扩展模拟脚本，覆盖两类数据：
  - 传感器数据（空气温度、空气湿度、土壤湿度、光照强度、水泵状态）
  - 病虫害数据（检测图片、病虫害类型、置信度）
- 模拟数据通过两个 TCP 连接分别发送：
  - 传感器数据：每 2 秒发送一次
  - 病虫害数据：每 10 秒发送一次
- 增强可观测性：在前端、服务器日志、数据库层面明确展示“多智能体与数据库在工作”。
- 维护 task-docs.md 要求的过程文档与技术/学习文档。

非目标：
- 不引入新框架或重构 Agent 逻辑。
- 不改变服务器 TCP/WebSocket 协议结构。

## 2. 现状观察
- 现有 [server/simulate_device.py](../../server/simulate_device.py) 仅模拟传感器，字段缺少 `light_intensity`。
- 服务器支持两类 TCP 数据：
  - Hi3861 JSON 流（以 `{` 开头）
  - RK3588 二进制流（长度包 + payload 的序列，含 type/len/data）
- 前端已具备 Agent 面板与日志终端，但缺少明确的 DB/Agent 运行状态提示。

## 3. 数据协议与发送策略
### 3.1 传感器数据（Hi3861 JSON 流）
- 发送 JSON：
  - `type: "sensor"`
  - `data: { air_temp, air_humidity, soil_moisture, light_intensity, watering }`
- 发送方式：裸 JSON 字符串（无需额外头），确保首字节为 `{`，触发 server 端 JSON 流解析。

### 3.2 病虫害数据（RK3588 二进制流）
- 协议序列（与 server 端 `handle_rk3588_stream` 兼容）：
  1. 发送 [Length][TypePayload]，TypePayload 为 4 字节 `data_type`（1=JSON，2=图片）
  2. 发送 [Length][LenPayload]，LenPayload 为 4 字节 `data_len`
  3. 发送 [Length][DataPayload]
- 模拟时先发送 JSON 包（type=1），再发送图片包（type=2）：
  - JSON 包内容包含 `detection_data`、`location_id` 等字段
  - 图片包内容为 JPEG bytes

## 4. 病虫害图片映射规则
- 图片来源：`plant_disease_image/` 下 `p1` 至 `p150`
- 映射规则：
  - p1–p30：白粉病
  - p31–p60：黑斑病
  - p61–p90：炭疽病
  - p91–p120：红蜘蛛病
  - p121–p150：蚜虫病
- 对应检测输出：
  - `detections: [{ class, confidence, bbox }]`
  - `count` 与 detections 数量一致

## 5. 可观测性与展示
### 5.1 前端展示
- 使用现有 Agent 面板与日志终端。
- 新增系统状态消息：
  - Agent 是否启用、运行模式（LangGraph 或规则降级）
  - 数据库连接状态
  - BGE Embedding 模型加载状态

### 5.2 服务器日志
- 输出以下关键日志：
  - DB 连接成功/失败
  - BGE 模型加载状态
  - Agent 模式与关键流程节点
  - 关键事件统计（如传感器写入次数、动作日志写入次数）

### 5.3 数据库验证
- 提供标准 SQL 查询，用于验证：
  - `sensor_records` 持续写入
  - `action_logs` 写入（触发 Agent/快速路径时）
  - `care_rules` 被 Learning Agent 更新

## 6. 实现清单
- 扩展 [server/simulate_device.py](../../server/simulate_device.py)
  - 两个 TCP 连接并行发送
  - 补齐 `light_intensity`
  - 按映射规则随机选择图片并生成 `detections`
- 增强 [server/server.py](../../server/server.py) 的日志与系统状态广播
- 增强 [web_frontend/app.js](../../web_frontend/app.js) 的系统状态展示
- 补充验证文档（SQL 查询 + 前端可视化检查清单）

## 7. 验证与验收
- 前端可见：
  - `sensor_update` 与 `detection_update` 正常更新
  - `agent_*` 事件在条件触发时出现
  - `system_status` 提示 DB/Agent/BGE 状态
- 服务器日志可见：
  - DB 连接与 BGE 加载日志
  - Agent 模式与节点执行日志
- 数据库可见：
  - `sensor_records`、`action_logs`、`care_rules` 可查询到最新记录

## 8. 风险与缓解
- 风险：BGE 模型加载时间长或失败
  - 缓解：降级为 ILIKE 检索，日志明确提示
- 风险：模拟图片数量不足或路径不一致
  - 缓解：启动前校验目录与文件列表，缺失时降级为不发送图片
