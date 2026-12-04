# 第15周周报 - 广播流水线修复与决策历史恢复机制完善
**日期**: 2026年5月4日 - 2026年5月5日

## 一、实践内容

本周集中修复了系统集成测试中发现的关键 Bug，其中最重要的是**决策广播流水线**和**历史记录恢复机制**两个问题。  
**（1）广播流水线 Bug 修复**：发现 `server.py` 的 `_on_agent_broadcast` 方法存在"双重提取"问题——原本 LangGraph 图已将结果封装为 `{type, text, ...}` 格式传入，但 `_on_agent_broadcast` 又对 `result` 进行了一次错误的字段提取，导致广播数据为空。修复方法：直接判断 `if result: await self.broadcast(result)`，去掉多余的解包逻辑。  
**（2）决策历史缓存**：在 `DataStore` 中新增 `agent_decisions` 列表，实现 `add_agent_decision(decision: Dict)` 方法（插入到列表头部，保持最新在前，最多1000条）；`get_current_state()` 方法返回 `agent_decisions[:10]`，供 `init_state` 消息使用。  
**（3）前端历史恢复**：在 `app.js` 中实现了 `syncDecisionSnapshot(entries)` 函数，在收到 `init_state` 消息时调用，将服务器端缓存的决策历史与本地 localStorage 缓存合并去重后展示。  
**（4）版本号更新**：将 `app.js` 和 `agent-lab.js` 的引用版本号更新为 `?v=20260509`，确保浏览器缓存失效，加载最新版本。

## 二、实践收获

这次调试经历深刻说明了"端到端测试"的重要性：广播流水线的 Bug 只有在完整运行系统时才能暴露，单元测试无法发现（因为每个模块单独测试都是正确的，问题出在模块间的接口）。理解了"双写"机制（服务器端缓存 + 客户端 localStorage）在提高可靠性方面的价值：任意一方数据丢失，都可以从另一方恢复，两份缓存互为备份，系统的历史记录展示更加稳定。掌握了去重合并的设计技巧：使用 `type + text + time` 组合作为唯一键，避免同一条决策因为不同来源（WebSocket广播 vs init_state）而重复显示。

## 三、实践体会

Bug 修复过程中，需要耐心地追踪数据流：从 LangGraph 图输出 → agent_bridge → server.py 广播 → WebSocket → 前端接收，每一步都可能引入问题。建立完整的数据流追踪日志（在每个关键节点打印数据内容）是快速定位问题的有效方法。

## 四、遇到的问题及解决方法

**问题1**：修复广播 Bug 后，发现 `init_state` 消息发送时 `agent_decisions` 有时为空，即使系统已运行一段时间。  
**解决方法**：检查发现 `_remember_agent_decision` 方法在某些决策类型（skip）时未被调用。修复：将 `_remember_agent_decision` 的调用移到 `_on_agent_broadcast` 的最前面，确保所有类型的决策都被缓存。

**问题2**：更新版本号后，某些浏览器仍然加载了缓存的旧 JS 文件。  
**解决方法**：在浏览器中手动按 Ctrl+Shift+R 强制刷新，清除浏览器缓存；同时建议用户在演示前清除浏览器缓存。

---
**周报日期**: 第15周  
**撰写日期**: 2026年5月5日
