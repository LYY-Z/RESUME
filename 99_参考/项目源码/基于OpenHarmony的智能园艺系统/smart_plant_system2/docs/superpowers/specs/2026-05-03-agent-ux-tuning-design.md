# 智慧植物系统：多智能体可视化与模拟调参设计

> 脱敏声明：本文档不包含任何真实密钥或账号信息，敏感值以 YOUR_KEY_HERE 表示。

## 1. 目标与范围
- 调整病虫害图片映射区间与模拟频率（传感器 10s、病虫害 60s）。
- 前端检测图像固定显示区域，统一尺寸并使用 `cover` 填满。
- 多智能体更容易触发（降低软性阈值），并展示 skip 原因。
- server.py 与 simulate_device.py 支持 Ctrl+C 优雅退出。
- 按 task-docs.md 维护过程文档与技术/学习文档。

非目标：
- 不重构 Agent 图结构，不引入新框架。
- 不改变 TCP/WebSocket 协议格式。

## 2. 病虫害图片映射
- 图片目录：`plant_disease_image/`
- 新映射区间：
  - p1–p25：白粉病
  - p31–p55：黑斑病
  - p61–p85：炭疽病
  - p91–p115：红蜘蛛病
  - p121–p145：蚜虫病
- 其余编号跳过，避免错误分类。

## 3. 模拟频率与优雅退出
- 传感器更新：默认 10 秒
- 病虫害更新：默认 60 秒
- simulate_device.py：使用 stop_event + 捕获 KeyboardInterrupt，关闭 socket 并退出线程。
- server.py：
  - TCP Server 增加 stop 方法，accept 使用超时轮询。
  - WebSocket Server 增加 stop 事件，停止 loop 并清理任务。

## 4. 多智能体触发调参
- 调低软性阈值（默认值 + DB care_rules 自动更新）。
- 推荐调整：
  - soil_moisture_low: 45.0
  - soil_moisture_high: 75.0
  - air_temp_warn: 30.0
  - detection_confidence_min: 0.6
- 启动时自动 UPSERT 到 `care_rules`，确保立即生效。

## 5. 可见性增强
- 新增 WebSocket 消息：`agent_skip`，包含 skip 原因。
- 前端 `AGENT DECISIONS` 面板显示 skip 原因与时间戳。

## 6. 前端图像显示
- `camera-feed` 固定高度或使用 `aspect-ratio`，防止布局抖动。
- `camera-feed img` 使用 `object-fit: cover`，保证充满区域。

## 7. 修改清单
- server/simulate_device.py：映射区间、频率、优雅退出。
- server/server.py：优雅退出、system_status 补充、DB 阈值自动更新。
- server/rule_engine.py：更新 SOFT_DEFAULTS。
- server/memory_store.py：新增 care_rules UPSERT 工具函数（用于自动更新）。
- server/plant_graph.py：新增 `agent_skip` 广播。
- web_frontend/styles.css：统一检测图像展示区域。
- web_frontend/app.js：处理 `agent_skip`。
- AGENTS.md：补充消息类型。
- docs_task：更新 process/technical/learning。

## 8. 验证与验收
- 前端检测图像区域固定，图片不再抖动。
- 前端日志出现 `agent_skip`、`agent_*` 以及更频繁的触发。
- 传感器与病虫害更新频率符合 10s/60s。
- Ctrl+C 能优雅退出 server.py 与 simulate_device.py。
- `care_rules` 更新为新阈值（SQL 可查）。

## 9. 风险与缓解
- 风险：阈值过低造成消息过多。
  - 缓解：保留可配置环境变量或快速调整 SQL。
- 风险：优雅退出未关闭全部线程。
  - 缓解：统一 stop_event 与 socket timeout 轮询。
