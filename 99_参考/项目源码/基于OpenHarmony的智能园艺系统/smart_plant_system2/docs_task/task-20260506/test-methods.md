# 验证新旧系统差异 — 测试方法

## 方法一：Agent Lab 可视化对比（推荐）

### 准备
```bash
cd server
# 终端 A: 新系统
python server.py

# 终端 B: 旧系统
python old_server\server.py

# 终端 C: 双向模拟
python simulate_dual.py
```

### 观察指标
浏览器打开 http://localhost:8000/agent-lab.html

| 场景 | 新系统预期 | 旧系统预期 |
|------|-----------|-----------|
| 正常  | SKIP（无 LLM 调用） | RULE PASS 或 LLM 调用 |
| 干旱 | CARE（RAG+LLM） | LLM 调用 |
| 高温 | FAST PATH（直接执行） | LLM 调用 |
| 极端 | ALERT + 确认弹窗 | LLM 调用 |

---

## 方法二：WebSocket 手动抓包

```javascript
// 浏览器 DevTools → Console → 粘贴以下脚本
// 监测新系统
const ws = new WebSocket('ws://localhost:8765');
ws.onmessage = e => {
    const msg = JSON.parse(e.data);
    if (!['sensor_update','state_update'].includes(msg.type))
        console.log('%c[新系统]', 'color:#0ff', msg.type, msg.data);
};

// 监测旧系统（另一个 console 标签页）
const wsOld = new WebSocket('ws://localhost:8766');
wsOld.onmessage = e => {
    const msg = JSON.parse(e.data);
    if (!['sensor_update','state_update'].includes(msg.type))
        console.log('%c[旧系统]', 'color:#f80', msg.type, msg.data);
};
```

---

## 方法三：注入测试脚本

```python
# test_inject.py — 直接向 TCP 服务器发送测试数据
import socket, json, struct, time

def send_sensor(host, port, data):
    payload = json.dumps(data).encode()
    header  = struct.pack('<II', 1, len(payload))
    with socket.socket() as s:
        s.connect((host, port))
        s.sendall(header + payload)
    print(f"  -> 已发送到 {host}:{port}")

scenarios = {
    "正常"  : {"air_temp":24.5, "soil_moisture":55, "air_humidity":62, "light_intensity":480},
    "干旱"  : {"air_temp":26.0, "soil_moisture":12, "air_humidity":40, "light_intensity":800},
    "高温"  : {"air_temp":38.0, "soil_moisture":30, "air_humidity":35, "light_intensity":950},
    "病害"  : {"air_temp":28.0, "soil_moisture":45, "air_humidity":85, "light_intensity":200},
}

for name, data in scenarios.items():
    print(f"\n=== 注入场景：{name} ===")
    send_sensor("localhost", 5000, data)   # 新系统
    send_sensor("localhost", 5001, data)   # 旧系统
    time.sleep(3)  # 等待双系统响应
```

运行：`python test_inject.py`，同时观察 Agent Lab 页面

---

## 方法四：指标统计验证

运行 10 分钟 simulate_dual.py 后，在 Agent Lab 底部指标栏读取：

**预期结论：**
- 新系统 LLM 调用次数 ≪ 旧系统（因为正常状态跳过）
- 新系统跳过率 60-80%（旧系统 0%）
- 新系统有快速路径触发次数（旧系统无此概念）

---

## 方法五：日志对比

```bash
# 新系统日志（含路由信息）
cd server && python server.py 2>&1 | Tee-Object -FilePath new_system.log

# 旧系统日志
cd server\old_server && python server.py 2>&1 | Tee-Object -FilePath old_system.log

# 统计 LLM 调用次数（新系统）
Select-String -Path new_system.log -Pattern "(LLM|llm_call|agent_care|agent_alert)" | Measure-Object | Select Count

# 统计规则触发次数
Select-String -Path old_system.log -Pattern "(rule|RULE|skip)" | Measure-Object | Select Count
```
