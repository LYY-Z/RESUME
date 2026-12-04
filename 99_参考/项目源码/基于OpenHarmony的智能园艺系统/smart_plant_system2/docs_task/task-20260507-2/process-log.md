# 过程日志 — task-20260507-2
**任务名称**: WEB.md 任务 1-5 — 前端显示修复 + 布局优化 + 旧服务器优化 + AGENTLAB 中文化  
**执行日期**: 2026-05-07（第二次任务）  
**执行者**: AI Agent (GitHub Copilot)

---

## [问题1] agent_care_advice 消息无法在前端显示 - 2026-05-07

### 现象
服务器日志显示多智能体管线已正常执行至 CARE 节点：
```
2026-05-05 22:16:01,568 [INFO] [Supervisor] Route → care: 土壤湿度偏低，需要浇水建议
2026-05-05 22:16:03,312 [INFO] [Care] 建议：立即浇水，保持土壤湿度在60%以上。
```
但主页面（`index.html`）和 AGENTLAB（`agent-lab.html`）均无任何智能体响应显示，一直处于初始状态。

### 影响
- 主仪表盘 MULTI-AGENT PIPELINE 节点图永远不被激活
- 决策输出卡片保持"-- NO DATA --"
- AGENTLAB 新旧系统对比数据全部为 0

### 排查过程

**假设1：前端 WebSocket 消息处理逻辑有误**
- **验证方法**：阅读 `app.js` 中 `handleMessage()` 函数的 `switch` 分支
- **验证结果**：`case 'agent_care_advice'` 分支存在，调用了 `animateRoute(['sensing', 'supervisor', 'care'])` 和 `setCurrentDecision()`，逻辑正确
- **结论**：排除前端处理问题

**假设2：WebSocket 消息根本没有发送到前端**
- **验证方法**：在浏览器 DevTools → Network → WS 面板检查实际收到的消息
- **验证结果**：只有 `sensor_update` 和 `system_status` 消息，从未收到 `agent_care_advice`
- **结论**：确认消息在服务器端就没有发出

**假设3：`agent_bridge.py` 的 `start_result_consumer` 中广播路由有误**
- **验证方法**：阅读 `agent_bridge.py` 第 102-140 行，追踪 `on_broadcast` 调用链
- **验证结果**：`start_result_consumer` 调用 `on_broadcast(result.get("payload", {}))` — 传入的是已经提取的 payload 字典（如 `{"type":"agent_care_advice","data":{...}}`），这是正确的
- **结论**：`agent_bridge.py` 本身正常

**假设4（根因）：`_on_agent_broadcast` 对 payload 双重提取**
- **验证方法**：阅读 `server.py` 第 859-863 行的 `_on_agent_broadcast` 函数：
  ```python
  async def _on_agent_broadcast(self, result: Dict):
      payload = result.get("payload", {})  # ← 这里错误！
      if payload:
          await self.broadcast(payload)
  ```
  此时 `result` 参数已经是 payload（如 `{"type":"agent_care_advice","data":{...}}`），
  对其调用 `.get("payload", {})` 返回空字典 `{}`，导致 `if payload` 为假，什么都不广播。
- **验证结果**：完全符合现象，这是双重提取 bug
- **结论**：这是根因 ✅

### 根因
`server.py` 中 `_on_agent_broadcast(self, result)` 错误地对 `result`（已是 payload）再次提取 `"payload"` 键，导致永远广播空内容。

### 解决方案
**文件**: `server/server.py` 第 859-863 行

```diff
- async def _on_agent_broadcast(self, result: Dict):
-     """将 Agent 结果广播到前端"""
-     payload = result.get("payload", {})
-     if payload:
-         await self.broadcast(payload)
+ async def _on_agent_broadcast(self, result: Dict):
+     """将 Agent 结果广播到前端。
+     注意：result 本身已是 payload（start_result_consumer 已提取过 payload 字段），
+     直接广播即可，不再二次提取。
+     """
+     if result:
+         await self.broadcast(result)
```

### 预防措施
- 在 `agent_bridge.py` 和 `server.py` 之间建立清晰的接口契约注释，说明 `on_broadcast` 回调接收的是已提取的 payload，而非完整 result 包装
- 添加集成测试验证 WebSocket 消息实际到达前端

---

## [问题2] 主页面 VISUAL FEED 与 AI INTERFACE 比例不协调 - 2026-05-07

### 现象
- VISUAL FEED（摄像头+检测画面）高度偏小，有固定 `max-height:195px` 限制
- AI INTERFACE（聊天区）占据大部分中间列高度，比例失调
- 三列布局中间列过宽（`240px 7fr 3fr`），右侧控制面板太窄

### 解决方案
**文件**: `web_frontend/styles.css`

```diff
# 三列比例调整（给右侧控制面板更多空间）
- main.dashboard { grid-template-columns: 240px 7fr 3fr; }
+ main.dashboard { grid-template-columns: 240px 5fr 3fr; }

# VISUAL FEED 改为 flex:7（70%高度）
- .visual-section { flex: 0 0 auto; padding: 5px 7px; ... }
- .camera-feed { max-height: 195px; aspect-ratio: 16/10; ... }
+ .visual-section { flex: 7; min-height: 0; display: flex; flex-direction: column; }
+ .camera-feed { flex: 1; min-height: 0; ... }  # 取消固定高度

# AI INTERFACE 改为 flex:3（30%高度）
- .ai-section { flex: 1; ... }
+ .ai-section { flex: 3; ... }
```

---

## [问题3] 旧服务器 CTRL+C 无法优雅退出 - 2026-05-07

### 现象
在 `server/old_server/server.py` 中按 CTRL+C 后，程序不能立即退出：
- TCP `server_socket.accept()` 是阻塞调用，CTRL+C 中断信号无法立即终止等待中的 accept
- WebSocket 服务器的 `await asyncio.Future()` 永不完成，对外部信号不响应
- 模拟器线程使用 `while True: ... time.sleep(5)` 无停止机制

### 解决方案
**文件**: `server/old_server/server.py`

1. **TCP Socket 超时**：`server_socket.settimeout(1.0)` + `while not stop_event.is_set():`，每1秒检查一次退出信号
2. **WebSocket 用 Future 替代**：将 `await asyncio.Future()` 改为 `await self._stop_future`，通过 `loop.call_soon_threadsafe(future.set_result, None)` 从外部终止
3. **模拟器使用 stop_event.wait()**：替换 `time.sleep(5)` 为 `stop_event.wait(5)`，可被中断
4. **信号处理器**：在 `main()` 中注册 `SIGINT` 和 `SIGTERM` 处理器

```python
def _signal_handler(signum, frame):
    stop_event.set()
    ws_server.stop_websocket_server()

signal.signal(signal.SIGINT,  _signal_handler)
signal.signal(signal.SIGTERM, _signal_handler)
```

---

## [问题4] AGENTLAB 全英文界面，导师/评审难以理解 - 2026-05-07

### 现象
`agent-lab.html` 中大量英文标签：
- 模式按钮 "REALTIME" / "REPLAY"
- 节点名称 "SENSING", "SUPERVISOR", "CARE", "ALERT", "EXEC", "SKIP"
- 记忆类型 "WORKING", "EPISODIC", "SEMANTIC", "PROCEDURAL"
- 区域标题 "SENSOR INPUT", "MULTI-AGENT PIPELINE" 等
- 按钮 "SEND CUSTOM DATA", "RESET SESSION", "EXPORT REPORT" 等
- 底部指标 "LLM CALLS", "SKIP RATE", "FAST PATH" 等

### 解决方案
全面汉化（保留部分关键技术术语英文缩写如 RAG、LLM、WebSocket 端口号以便检索）：

| 原文 | 中文 |
|------|------|
| REALTIME | 实时同步 |
| REPLAY | 场景回放 |
| SENSING | 感知层 |
| SUPERVISOR | 主控器 |
| CARE | 养护 |
| ALERT | 告警 |
| EXEC | 执行 |
| SKIP | 跳过 |
| WORKING | 🧠 工作记忆 |
| EPISODIC | 📖 情节记忆 |
| SEMANTIC | 🔍 语义记忆 |
| PROCEDURAL | 📋 程序记忆 |
| MULTI-AGENT PIPELINE | 多智能体流程图（实时高亮当前节点） |
| MEMORY SYSTEM (4 LAYERS) | 四层记忆体系（旧系统无此能力） |
| RAG CONTEXT | RAG 知识检索结果（从向量数据库实时检索） |
| SAFETY | 安全护栏（旧系统无保护） |
| SEND CUSTOM DATA | 发送自定义数据 |
| RESET SESSION | 重置会话数据 |
| EXPORT REPORT | 导出实验报告 |
| TRIGGER LEARNING | 手动触发学习 |
| LLM CALLS | LLM调用次数 |
| SKIP RATE | 跳过率 |
| FAST PATH | 快速路径次数 |
| MEMORY | 记忆体系 |
| CONFIRM | 安全确认次数 |
| EXPERIMENT LOG | 实验日志 |

---

## 验证清单

- [x] `server.py` `_on_agent_broadcast` 修复并验证无语法错误
- [x] `styles.css` VISUAL FEED:AI INTERFACE = 7:3（flex: 7 / flex: 3）
- [x] `styles.css` 三列比例 `240px 5fr 3fr` 更均衡
- [x] `old_server/server.py` 添加 stop_event + socket timeout + signal handler
- [x] `agent-lab.html` 全面中文化（节点/记忆/按钮/区域/底部指标）

---

## [收尾] 联调环境停止与文档补齐 - 2026-05-07

### 本次收尾动作

为满足“执行选项 1 和 2”的要求，本次额外完成了两项收尾工作：

1. 停止本轮联调用到的新系统、旧系统、双路模拟器和前端静态服务。
2. 将 `technical-doc.md` 从“局部修复记录”扩展为“小白可读的完整系统技术说明书”。

### 已停止的服务

通过端口和进程检查，确认以下服务已停止：

1. 新系统：TCP `5000` / WS `8765`
2. 旧系统：TCP `5001` / WS `8766`
3. 前端静态服务：`8000`
4. 双路模拟器：`simulate_dual.py`

### 文档补齐内容

更新后的 `technical-doc.md` 已覆盖：

1. 系统整体架构
2. 新旧系统职责区别
3. 主要目录结构
4. 前后端模块说明
5. 数据库与记忆系统说明
6. 本地启动步骤
7. Docker 启动方式
8. 页面使用方式
9. 本轮已修复问题总结
10. 常见故障排查与停止方法
