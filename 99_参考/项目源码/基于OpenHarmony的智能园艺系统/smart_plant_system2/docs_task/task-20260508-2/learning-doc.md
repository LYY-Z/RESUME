# 学习文档 - 全面Bug修复经验总结

> **任务**: 智慧植物系统 全面Bug修复与UI优化  
> **时间**: 2026-05-08

---

## 关键学习点

### 1. 数据流追踪方法

**经验**: 当消息"消失"时，需要沿着完整数据流逐步验证每一步：

```
plant_graph.py → agent_bridge.py → server.py → WebSocket → app.js/agent-lab.js
```

本次 `_on_agent_broadcast` 的 Bug 只能通过完整追踪才能发现：中间的 `agent_bridge.py` 正确工作，问题在最后一跳。

**技巧**: 
- 已知某类消息（`agent_status`）能到达前端 → 对比两类消息的传递路径差异
- `agent_status` 走 `status_callback` → 直接 `broadcast`
- `agent_care_advice` 走 `_on_agent_broadcast` → 此处有Bug

### 2. asyncio + threading 混合架构的陷阱

**问题**: `asyncio.ensure_future()` 必须在 event loop 线程中调用；从非 loop 线程调用需用 `loop.call_soon_threadsafe()` 或 `asyncio.run_coroutine_threadsafe()`。

**这次的新处理器**: 所有新增的 `_do_trigger_learning`、`_do_rag_search` 都在 WebSocket handler（asyncio 协程）中用 `asyncio.ensure_future()` 启动，安全。

### 3. 前后端消息类型约定问题

**经验**: 前后端分开开发时，消息类型字符串容易出现命名不一致。  
**建议**: 在通信协约文档（AGENTS.md §4）统一维护所有消息类型，前后端都参考同一份文档。  
**解决模式**: 服务器侧对别名兼容处理：`if msg_type in ('chat', 'text_message')`。

### 4. HTML 文件有重复 body 块的排查方法

**发现方式**: `grep_search` 搜索 `<body` 关键词，发现两次匹配。  
**影响**: 浏览器解析时会忽略第二个 `<body>` 标签，但其中的内容会被插入 `<body>` 末尾，导致页面出现乱码和不可见元素占用内存。  
**根因**: 旧版文件备份残留在同一文件中。

### 5. CSS flex 比例布局

**flex:7 vs flex:3** 在一个 `flex-direction: column` 容器中意味着：
- 父容器高度的 7/10 给 visual-section
- 父容器高度的 3/10 给 ai-section
- 子元素本身需要 `min-height: 0` 才能真正缩放（flex 默认 `min-height: auto` 会阻止压缩）

### 6. 响应式设计媒体查询的断点选择

- 1200px: 三栏布局列宽缩减，仍维持三栏
- 900px: 折叠为单栏（手机/平板）

选择断点时参考内容最窄时的合理显示宽度，而非设备宽度。

---

## Bug 预防检查清单

- [ ] 新增 WebSocket 消息类型时，同时更新：服务器处理、前端接收、通信协约文档
- [ ] 修改数据流的任何中间环节时，追踪从源到终点的完整路径
- [ ] 前后端同步开发时，消息类型字符串使用同一常量定义
- [ ] HTML 文件修改后搜索 `<body` 确保无重复
- [ ] flex 容器内嵌套时，检查 `min-height: 0` 防止内容溢出

---

## 参考资料

- [asyncio 文档 - ensure_future](https://docs.python.org/3/library/asyncio-future.html#asyncio.ensure_future)
- [CSS Flexbox - flex 属性](https://developer.mozilla.org/zh-CN/docs/Web/CSS/flex)
- [LangGraph 节点状态广播机制](../server/03_服务器开发.md)
