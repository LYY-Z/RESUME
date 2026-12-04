# 学习文档

> 脱敏声明：本文档不包含任何真实密钥或账号信息，敏感值以 YOUR_KEY_HERE 表示。

## 前置知识清单
- 了解 Python 基础语法（函数、类、异步/线程）
- 了解 JavaScript 基础语法（ES6+、async/await）
- 了解 TCP 与 WebSocket 的基本概念
- 了解 PostgreSQL 基本 SQL 操作
- （可选）了解 LangGraph 图状态机概念

---

## 核心概念讲解

### 1. 为什么需要两套系统并行运行？

本项目的核心价值在于展示「单 LLM 直接调用」与「多智能体路由」的真实性能差异。两套系统接收完全相同的传感器输入，但响应策略不同：

| 对比维度 | 旧系统（5001/8766） | 新系统（5000/8765） |
|----------|-------------------|-------------------|
| 决策逻辑 | 硬规则触发 + LLM 单次调用 | 多智能体路由（care/alert/exec/skip） |
| LLM 调用 | 每次传感器更新都可能调用 | 仅 care_needed 或 alert_needed 时调用 |
| Fast Path | 无 | soil_moisture<10% 或 air_temp>45°C 直接 exec |
| 学习能力 | 规则固定 | 通过 PostgreSQL 记忆，可更新 care_rules |
| 植物类型感知 | 无 | 支持 set_plant_type 切换，影响 LLM 系统提示 |

### 2. 模拟数据（Simulation）

模拟数据用于在没有真实硬件时验证系统端到端功能。本项目有两个模拟器：

**simulate_device.py**（单路，仅新系统）

核心结构：两个独立线程同时运行

`python
import threading, time

STOP_EVENT = threading.Event()

def simulate_sensor_stream():
    """每 10 秒发送一次传感器 JSON"""
    while not STOP_EVENT.is_set():
        # 通过 TCP 发送 data ...
        STOP_EVENT.wait(10)  # 可被 Ctrl+C 中断的 sleep

def main():
    t = threading.Thread(target=simulate_sensor_stream, daemon=True)
    t.start()
    try:
        STOP_EVENT.wait()  # 主线程阻塞，等待退出信号
    except KeyboardInterrupt:
        STOP_EVENT.set()   # 通知所有线程退出
`

**simulate_dual.py**（双路，同时向新旧系统发送）

`python
import socket

def send_to_server(host, port, data_bytes):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.connect((host, port))
        s.sendall(data_bytes)

# 每次模拟循环同时向两个端口发送
send_to_server("127.0.0.1", 5000, packet)  # 新系统
send_to_server("127.0.0.1", 5001, packet)  # 旧系统
`

### 3. 病虫害图片编号映射为病种

图片文件命名：plant_disease_image/p{n}.jpg，n=1~150。

`python
def _map_index_to_disease(index: int) -> str:
    if 1 <= index <= 25:    return "powdery_mildew"   # 白粉病
    if 31 <= index <= 55:   return "black_spot"        # 黑斑病
    if 61 <= index <= 85:   return "anthracnose"       # 炭疽病
    if 91 <= index <= 115:  return "red_spider"        # 红蜘蛛
    if 121 <= index <= 145: return "aphid"             # 蚜虫
    return "unknown"

print(_map_index_to_disease(12))   # powdery_mildew
print(_map_index_to_disease(72))   # anthracnose
print(_map_index_to_disease(130))  # aphid
`

### 4. LangGraph 多智能体路由

LangGraph 将 Agent 逻辑分解为多个节点，通过条件边实现动态路由：

`python
def supervisor_node(state):
    """决策路由：根据传感器值决定走哪条路径"""
    sensor = state["sensor_data"]
    # Hard limit → fast path
    if sensor["soil_moisture"] < 10 or sensor["soil_moisture"] > 90:
        return {"next": "exec_node", "reason": "hard_limit"}
    # Care needed（低于软性阈值）
    if sensor["soil_moisture"] < state["thresholds"]["soil_moisture_low"]:
        return {"next": "care_agent"}
    # Detection alert
    if state.get("detection_confidence", 0) >= state["thresholds"]["detection_confidence_min"]:
        return {"next": "alert_agent"}
    # 否则 skip
    return {"next": "skip_node", "reason": "normal_state"}
`

核心优势：相比单 LLM 调用，多智能体路由在正常状态下完全不调用 LLM（skip），只在真正需要时才付出 API 成本。

### 5. 软性阈值与自学习

soft 阈值存储在 PostgreSQL care_rules 表中，可通过 Agent 决策动态更新：

`python
# memory_store.py 中的写入逻辑
async def upsert_threshold(key: str, value: float):
    await conn.execute("""
        INSERT INTO care_rules (rule_key, rule_value, updated_at)
        VALUES (, , NOW())
        ON CONFLICT (rule_key) DO UPDATE
            SET rule_value = , updated_at = NOW()
    """, key, value)
`

当 Agent 通过多次观察发现某个阈值需要调整时（例如特定植物更怕干），它可以调用此方法更新数据库，下次决策时自动使用新阈值。

### 6. WebSocket 前端消息路由模式

`javascript
// app.js 核心路由模式
ws.onmessage = (event) => {
    if (event.data instanceof Blob) { playAudio(event.data); return; }
    const msg = JSON.parse(event.data);
    handleMessage(msg);
};

function handleMessage(msg) {
    switch (msg.type) {
        case 'sensor_update':
            updateSensorDisplay(msg.data);
            pushTrendPoint(msg.data);   // 追加趋势图
            break;
        case 'agent_care_advice':
            agentStats.llm++;
            agentStats.care++;
            updateStatDisplays();
            appendDecisionHistory('care', msg.data.advice);
            break;
        case 'agent_skip':
            agentStats.skip++;
            updateStatDisplays();
            appendDecisionHistory('skip', msg.data.reason);
            break;
    }
}
`

### 7. Chart.js 趋势图实现

`javascript
function initTrendChart() {
    const canvas = document.getElementById('trend-chart');
    if (!canvas) return;
    trendChart = new Chart(canvas.getContext('2d'), {
        type: 'line',
        data: {
            labels: trendData.labels,
            datasets: [
                { label: '温度', data: trendData.temp,     borderColor: '#ff6633' },
                { label: '土壤', data: trendData.moisture, borderColor: '#33aaff' },
                { label: '空气湿度', data: trendData.humidity, borderColor: '#33ff33' },
            ]
        },
        options: { animation: false }
    });
}

function pushTrendPoint(data) {
    trendData.labels.push(new Date().toLocaleTimeString('zh-CN', { hour12: false }));
    trendData.temp.push(data.air_temp ?? null);
    trendData.moisture.push(data.soil_moisture ?? null);
    trendData.humidity.push(data.air_humidity ?? null);
    // 滚动窗口：保留最近 60 个点
    if (trendData.labels.length > MAX_TREND_POINTS) {
        ['labels','temp','moisture','humidity'].forEach(k => trendData[k].shift());
    }
    trendChart.update('none');  // 'none' 跳过动画，性能更好
}
`

### 8. 优雅退出（Graceful Shutdown）

`python
# server.py：注册信号处理器
import signal, asyncio

def _shutdown_handler(sig, frame):
    asyncio.get_event_loop().stop()

signal.signal(signal.SIGINT,  _shutdown_handler)
signal.signal(signal.SIGTERM, _shutdown_handler)

# simulate_device.py：threading.Event 广播退出
STOP_EVENT = threading.Event()

def simulate_sensor_stream():
    while not STOP_EVENT.is_set():
        # ... 发送数据
        STOP_EVENT.wait(INTERVAL)  # 可被中断的 sleep

try:
    STOP_EVENT.wait()
except KeyboardInterrupt:
    STOP_EVENT.set()  # 广播给所有等待的线程
`

---

## 项目实战复现

### 步骤一：启动双系统
`ash
# 新系统
cd f:\smart_plant\smart_plant_system2\server
python server.py

# 新开终端，旧系统
cd f:\smart_plant\smart_plant_system2\server\old_server
python server.py
`

### 步骤二：启动双路模拟器
`ash
cd f:\smart_plant\smart_plant_system2\server
python simulate_dual.py
`

### 步骤三：启动前端
`ash
cd f:\smart_plant\smart_plant_system2\web_frontend
python -m http.server 8000
`

### 步骤四：观察效果
1. 主页 http://localhost:8000：
   - 传感器数值持续更新，趋势图出现三条折线（温度/湿度/土壤）
   - Agent 统计（LLM/Care/Skip/Exec/Alert）计数递增
   - 决策历史出现彩色条目（care=蓝，skip=灰，alert=红）
2. Agent Lab http://localhost:8000/agent-lab.html：
   - 两列均有绿色连接灯
   - 点击「🌱 Care」→ 右列蓝色 CARE AGENT 卡片，LLM 计数 +1
   - 点击「⚡ Fast Path」→ 右列橙色 EXEC AGENT 卡片，左列 LLM 依然调用（旧系统无 fast path）
   - 指标栏对比：旧系统 LLM 次数显著高于新系统

### 步骤五：数据库验证
`sql
SELECT agent_type, COUNT(*) FROM action_logs GROUP BY agent_type;
-- 预期：care/alert/exec/skip 各有记录

SELECT rule_key, rule_value FROM care_rules;
-- 预期：soil_moisture_low=45, soil_moisture_high=72, ...
`

---

## 常见误区与调试技巧

| 现象 | 原因 | 解决 |
|------|------|------|
| Agent 始终 skip | 阈值过高 / care_rules 未写入 | 执行 SELECT * FROM care_rules 验证；重启 server.py |
| Agent Lab 两列空白 | 旧系统未启动 / 用了单路模拟器 | 确认两个 server.py 均运行；改用 simulate_dual.py |
| 趋势图不出现 | Chart.js CDN 加载失败 | DevTools → Network 查看 chart.js 请求 |
| 图片高度不一致 | 旧版 styles.css | 已修复为 height: 240px; object-fit: cover |
| 退出时卡住 | asyncio loop 未停止 | 按两次 Ctrl+C，或 	askkill /IM python.exe /F |

---

## 自测练习

1. **基础**：什么是 Fast Path？它与 care_agent 的触发条件有什么区别？
   > 提示：硬限制（<10% 或 >90% 土壤湿度）vs 软性阈值（45~72%）

2. **基础**：为什么 simulate_dual.py 需要两条独立的 TCP 连接而不能共用一条？
   > 提示：TCP 是面向连接的流协议，不同 IP+Port 的 server 是不同的端点

3. **进阶**：如果你想让新系统对「玫瑰」植物采用比「多肉」更低的浇水阈值，应该修改哪里？
   > 提示：set_plant_type 消息 + care_rules 表 + supervisor_node 的条件逻辑

4. **进阶**：Agent Lab 的「平均延迟」指标计算的是什么时间段？
   > 提示：从收到 sensor_update 消息 到 收到 agent_* 消息的时间差（JavaScript Date.now()）

5. **挑战**：如何修改 memory_store.py 使规则更新时自动广播 rule_updated 消息给前端？
   > 提示：upsert_threshold() 执行成功后调用 WebSocket broadcast()，注意跨线程异步上下文

---

## 参考资料

**入门级**
- [LangGraph 官方文档](https://langchain-ai.github.io/langgraph/) — 图状态机与条件边
- [WebSocket API（MDN）](https://developer.mozilla.org/zh-CN/docs/Web/API/WebSocket) — 前端 WebSocket 使用
- [Chart.js 快速入门](https://www.chartjs.org/docs/latest/getting-started/) — 折线图初始化与实时更新

**进阶级**
- [PostgreSQL pgvector 扩展](https://github.com/pgvector/pgvector) — 向量相似度搜索
- [asyncio 线程安全](https://docs.python.org/3/library/asyncio-dev.html#concurrency-and-multithreading) — run_in_executor 与 run_coroutine_threadsafe
- [Python signal 模块](https://docs.python.org/3/library/signal.html) — SIGINT/SIGTERM 处理

**论文/深入**
- ReAct: Synergizing Reasoning and Acting in Language Models (Yao et al., 2022)
- LangGraph: Building Stateful Multi-Agent Applications (LangChain, 2024)
