# 学习文档 - 智能体实验平台开发心得

> 本次任务的核心学习收获：如何在复杂的全栈 IoT 系统中做"有效的补丁"

---

## 1. 找到根因比修复症状更重要

### 土壤湿度归零的教训

最初看到"土壤湿度变成0"，直觉是"加一个最小值限制"。但这只是治标，湿度会在最小值卡死同样失去意义。

真正的问题是设计哲学错误：**用随机扰动模型模拟确定性的场景**。物理模型适合模拟真实世界的连续变化，但对于"演示8种不同极端情况"这个需求，场景化设计更直接、更可控。

**学到的原则**: 在诊断问题时，先问"这个功能的初衷是什么"，再看当前实现是否服务于这个初衷。

---

## 2. 消息类型对齐是分布式系统的基础

### 聊天无响应的教训

前端发 `type: 'chat'`，服务器只认 `type: 'text_message'`。一个字符串对比，让整个功能完全失效，而且没有任何错误提示。

**这类问题的特征**：
- 看起来什么都正常，但功能就是不工作
- 日志里没有错误，只有"消息被丢弃"的沉默
- 通常发生在跨团队/跨时间开发时，双方对协议的理解有微小偏差

**防御方法**：
1. 服务器对未知消息类型打印警告日志，而不是静默忽略
2. 通信协议文档化（见 AGENTS.md § 4）
3. 发送端和接收端用同一个常量文件定义消息类型

---

## 3. 前端推导模式（当后端"说谎"时）

### 记忆面板不更新的解法

后端应该发送 `agent_context` 消息来更新记忆面板，但实际上从未发送。有两种修复路径：

- **路径A（修后端）**: 在每次处理完消息后，构造并发送 `agent_context` 消息
- **路径B（前端推导）**: 从已有的 `agent_care_advice` 消息中推断记忆变化

选择了路径B，原因：
1. 路径A需要修改核心业务逻辑，风险更高
2. "演示用的记忆计数器"和"真实的记忆状态"之间的差距对用户不可见
3. 前端推导实现简单，只需要几行 JS

**这是"渐进增强"的思想**：用户看到的界面是完整的，内部实现可以是简化版本。

---

## 4. 弹窗 UI 的 Fallback 设计

`showAlertModal()` 和 `showCycleReport()` 都有两套路径：

```javascript
function showAlertModal(msg) {
    const modal = document.getElementById('alert-modal');
    if (!modal) {
        // 路径B：HTML 元素不存在时的降级
        setTimeout(() => window.alert(...), 0);
        return;
    }
    // 路径A：正常展示弹窗
    modal.style.display = 'flex';
}
```

**为什么用 `setTimeout(..., 0)`？**

`window.alert()` 是同步阻塞的，会打断当前的 WebSocket 消息处理循环。把它包在 `setTimeout` 里，会把它推到下一个事件循环，等当前所有代码执行完再弹出。这样 WebSocket 的消息队列不会被堵塞。

---

## 5. "按钮状态"管理模式

```javascript
function stopSimulation() {
    document.getElementById('btn-stop-sim').disabled = true;
    document.getElementById('btn-resume-sim').disabled = false;
    wsNew.send(JSON.stringify({ type: 'stop_simulation' }));
}
```

**立即更新 UI，不等服务器确认**。这是"乐观更新"(Optimistic Update)：假设网络请求会成功，先更新界面让用户感觉响应快。如果请求失败，再回滚状态。对于局域网内部的 WebSocket 来说，失败概率极低，这个权衡是合理的。

---

## 6. 调试技巧：grep 验证"缺失的元素"

在修改 `agent-lab.js` 之前，先用搜索确认目标 HTML 元素是否真的不存在：

```
grep_search("btn-stop-sim|report-modal|alert-modal") → NO MATCHES
```

这一步防止了"元素已存在但找不到"的调试陷阱。在修改前后都验证状态，是严谨开发的基本功。

---

## 7. 线程安全不能省略

`server.py` 中所有对 `data_store` 的写操作都要用 `with data_store.lock:`：

```python
with data_store.lock:
    data_store.current_sensor = scenario_data
```

TCP 线程和 WebSocket 协程是并发运行的，如果没有锁，可能出现 TCP 线程正在写入数据的同时，WebSocket 读取了半完成的数据，导致格式错误的 JSON 被广播出去。

**锁的最小原则**：只在真正需要互斥的最小代码范围内持有锁，不要在锁内做 I/O 或 API 调用。
