# 智慧植物系统 v2.0 — 系统说明与启动指南

## 一、本次修改内容

### 1. 前端完整重构 (`web_frontend/`)

| 文件 | 改动 | 原因 |
|------|------|------|
| `styles.css` | 完整重写 | 修复布局截断：`body/html overflow:hidden`，`panel min-height:0`，可滚动区 `overflow-y:auto` |
| `index.html` | 完整重写 | 移除重复 `<body>` 标签，重构为 3 列 flex/grid 布局 |
| `app.js` | 完整重写 | 增加 Agent 管道动画、决策历史卡片、记忆状态指示灯 |
| `agent-lab.html` | 完整重写 | 修复溢出截断，新增 RAG 显示、学习时间线、底部指标栏 |
| `agent-lab.js` | 完整重写 | 双 WebSocket 实时路由动画，跳过率/LLM 调用统计对比 |

**布局问题根因及修复：**
```
旧（错误）：  .panel { overflow:hidden } — 内容超出后直接裁剪
新（正确）：  .panel { overflow:hidden; min-height:0 }  — flex 容器限制
              .chat-history { flex:1; min-height:0; overflow-y:auto }  — 内部滚动
              main.dashboard { flex:1; min-height:0 }  — 关键：允许收缩
```

### 2. 后端改动（之前会话已应用，本次文档整理）

- `server.py`：`run_simulation()` 增加 6 个场景轮换（干旱/高温/正常），同时向 `agent_bridge` 推送事件
- `plant_graph.py`：LangGraph 不可用时降级 3 档（硬限制/软告警/跳过），提供详细安装提示
- `simulate_dual.py`：共享数据生成器确保新旧系统收到完全相同的传感器数据

---

## 二、布局设计原则（CSS）

```
html, body { height: 100%; overflow: hidden }
  └── .container  (flex-column, height:100vh, gap:7px)
        ├── header  (flex:0 0 auto)
        └── main.dashboard  (flex:1, min-height:0, CSS grid 3列)
              ├── .panel  (flex-column, overflow:hidden, min-height:0)
              │     ├── .panel-header  (flex:0 0 auto)
              │     ├── 固定内容区  (flex:0 0 auto)
              │     ├── 可滚动区  (flex:1, min-height:0, overflow-y:auto)  ← 关键
              │     └── 固定底部  (flex:0 0 Npx)
```

---

## 三、Multi-Agent 系统架构

```
传感器数据
    │
    ▼
[SensingAgent] — 数据预处理、标准化
    │
    ▼
[SupervisorAgent] — 路由判断
    ├─ 极端值 ──→ [ExecutionAgent] (快速路径，无 LLM)
    ├─ 告警级 ──→ [AlertAgent]    (RAG + LLM)
    ├─ 关怀级 ──→ [CareAgent]     (RAG + LLM)
    └─ 正常   ──→ [SkipAgent]     (直接跳过，无 LLM)
```

**新 vs 旧 的核心差异：**

| 特性 | 旧系统 | 新系统 |
|------|-------|-------|
| LLM 调用 | 每次数据更新都可能调用 | 仅异常时调用，正常跳过 |
| 快速路径 | 无 | 极端值直接执行，延迟 <10ms |
| 记忆 | 无 | PostgreSQL + RAG 向量检索 |
| 学习 | 无 | LearningAgent 更新规则阈值 |
| 跳过率 | 0% | 正常状态 ~70% 跳过 |

---

## 四、启动步骤（完整）

### 前置要求
- Python 3.8+
- Node.js（可选，用于 npm 依赖）
- PostgreSQL（可选，无则降级为内存模式）

### 步骤 1：安装依赖
```bash
cd f:\smart_plant\smart_plant_system2\server
pip install -r requirements.txt
# 可选：安装 LangGraph
pip install langgraph>=0.1.0 langchain langchain-community
```

### 步骤 2：配置环境变量
```bash
# 复制模板
copy .env.example .env
# 编辑 .env 填入：
# ZHIPU_API_KEY=...
# HUAWEI_ASR_URL=...
# 等
```

### 步骤 3：启动新系统服务器
```bash
cd server
python server.py
# 输出：TCP :5000 ready, WS :8765 ready
```

### 步骤 4（可选）：启动旧系统对比服务器
```bash
cd server/old_server
python server.py
# 输出：TCP :5001 ready, WS :8766 ready
```

### 步骤 5：启动前端
```bash
cd web_frontend
python -m http.server 8000
# 或使用 VS Code Live Server
```

### 步骤 6：访问前端
- **主界面**：http://localhost:8000/index.html
- **Agent Lab**：http://localhost:8000/agent-lab.html

### 步骤 7（可选）：启动模拟数据
```bash
# 先确保步骤 3 的服务器已运行！
cd server
python simulate_device.py   # 仅向新系统发送
# 或
python simulate_dual.py     # 同时向新旧系统发送（用于 Agent Lab 对比）
```

> ⚠️ **关于 `[WinError 10061] 连接被拒绝`**：
> 这是正常现象！意味着目标服务器（新/旧系统）未启动。
> 模拟器会每 5 秒自动重试。先启动服务器，再运行模拟器即可消除此错误。

---

## 五、Agent Lab 使用方法

1. 启动新系统（WS:8765）和旧系统（WS:8766）
2. 打开 http://localhost:8000/agent-lab.html
3. 顶部绿点 = 连接成功，红点 = 未连接
4. 点击"注入测试场景"按钮直接模拟不同状态：
   - **✅ 正常**：温度 24.5°C，土壤湿度 55% — 新系统 SKIP，旧系统 RULE PASS
   - **🌵 干旱**：土壤湿度 12% — 新系统 CARE+RAG，旧系统直接 LLM
   - **🔥 高温**：温度 37.5°C — 新系统可能触发快速路径
   - **🦠 病害**：高湿度低光照 — 新系统 ALERT+确认弹窗
5. 观察底部指标栏：LLM 调用次数、跳过率、快速路径次数

---

## 六、常见问题

| 问题 | 原因 | 解决 |
|------|------|------|
| `[WinError 10061]` | 目标服务器未启动 | 先启动 server.py，再运行模拟器 |
| Agent Lab 两栏红点 | WS:8766 旧服务器未启动 | 启动 old_server/server.py |
| LangGraph 未找到 | 未安装 | `pip install langgraph>=0.1.0` |
| 前端内容被截断 | 浏览器缩放 | 确保使用最新重构版 styles.css |
| 图片不显示 | RK3588 未连接 | 使用模拟器或等待真实设备 |
