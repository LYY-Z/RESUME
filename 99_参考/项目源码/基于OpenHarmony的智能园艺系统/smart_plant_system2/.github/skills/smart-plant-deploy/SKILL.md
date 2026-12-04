---
name: smart-plant-deploy
description: '智慧植物系统的部署和测试工作流。使用此技能来: 启动开发环境、模拟设备数据、运行集成测试、生成测试报告、部署到生产环境。'
argument-hint: '操作类型: start-dev | test | report | deploy-prod'
user-invocable: true
---

# 智慧植物系统 - 部署与测试工作流

完整的开发、测试和部署自动化工作流。

## 何时使用

- **本地开发**: 启动服务器 + 前端 + 设备模拟器
- **集成测试**: 运行端到端测试，验证 TCP/WebSocket 通信
- **CI/CD 部署**: 部署到生产环境，配置虚拟环境
- **问题诊断**: 生成详细的测试报告，分析连接问题

---

## 工作流概述

```
┌─────────────────────────────────────────────────┐
│         Smart Plant Development Workflow        │
├─────────────────────────────────────────────────┤
│                                                 │
│  1. 环境检查                                    │
│     ├─ Python 版本 (3.8+)                      │
│     ├─ Node.js 环境 (可选)                     │
│     └─ 依赖包 (websockets, pygame, etc.)      │
│                                                 │
│  2. 启动开发环境                                │
│     ├─ 启动 TCP 服务器 (端口 5000)             │
│     ├─ 启动 WebSocket 服务器 (端口 8765)      │
│     ├─ 启动 Web 前端 (端口 8000)               │
│     └─ 启动设备模拟器 (模拟 Hi3861)            │
│                                                 │
│  3. 集成测试                                    │
│     ├─ 测试 TCP 连接和数据解析                │
│     ├─ 测试 WebSocket 广播                     │
│     ├─ 测试前端 UI 更新                       │
│     └─ 测试 API 集成 (华为云、Zhipu)          │
│                                                 │
│  4. 生成报告                                    │
│     ├─ 连接性报告                              │
│     ├─ 数据流测试结果                          │
│     └─ 性能指标                                │
│                                                 │
│  5. 部署                                        │
│     ├─ 配置生产环境                            │
│     ├─ 启动服务                                │
│     └─ 监控和日志                              │
│                                                 │
└─────────────────────────────────────────────────┘
```

---

## 快速开始

### 1. 启动开发环境

```bash
# 一键启动所有组件
cd smart_plant_system2
python .github/skills/smart-plant-deploy/scripts/start-dev.py

# 或手动启动各组件
# 终端 1: 启动服务器
cd server
python server.py

# 终端 2: 启动前端（可选）
cd web_frontend
python -m http.server 8000

# 终端 3: 启动设备模拟器
cd server
python simulate_device.py
```

### 2. 访问系统

- **Web 界面**: http://localhost:8000
- **TCP 服务器**: 127.0.0.1:5000
- **WebSocket 服务器**: ws://127.0.0.1:8765

### 3. 运行集成测试

```bash
# 运行完整的测试套件
python .github/skills/smart-plant-deploy/scripts/run-tests.py

# 运行特定测试
python .github/skills/smart-plant-deploy/scripts/test-tcp-connection.py
python .github/skills/smart-plant-deploy/scripts/test-websocket.py
```

---

## 详细程序

### A. 环境检查（5 分钟）

```bash
# 检查 Python 环本地
python --version  # 需要 3.8+

# 创建虚拟环境（如果还没有）
python -m venv venv
# Windows
venv\Scripts\activate
# macOS/Linux
source venv/bin/activate

# 安装依赖
pip install -r server/requirements.txt
```

**检查清单**:
- ✅ Python 版本 ≥ 3.8
- ✅ 虚拟环境已激活
- ✅ 所有包已安装（websockets, pygame, requests, python-dotenv）

---

### B. 启动本地开发环境（10 分钟）

#### 步骤 1: 启动 Python 服务器

```bash
cd server

# 配置环境变量（复制模板）
cp .env.example .env

# 编辑 .env 填入 API 密钥
# HUAWEI_USERNAME=your_username
# HUAWEI_PASSWORD=your_password
# HUAWEI_PROJECT_ID=your_project_id
# ZHIPU_API_KEY=your_api_key

# 启动服务器
python server.py
```

**预期输出**:
```
2026-04-28 10:00:00 [INFO] TCP Server listening on 0.0.0.0:5000
2026-04-28 10:00:00 [INFO] WebSocket Server running on 0.0.0.0:8765
```

#### 步骤 2: 启动 Web 前端

```bash
# 终端 2
cd web_frontend
python -m http.server 8000
```

访问 http://localhost:8000

#### 步骤 3: 启动设备模拟器

```bash
# 终端 3
cd server
python simulate_device.py
```

**预期行为**:
- 模拟器每 2 秒发送一条传感器数据
- 服务器 TCP 日志显示 "Client connected"
- Web 前端显示实时传感器数据

---

### C. 集成测试（15 分钟）

#### 测试 TCP 连接

[查看测试脚本](./scripts/test-tcp-connection.py)

```bash
python .github/skills/smart-plant-deploy/scripts/test-tcp-connection.py
```

**测试内容**:
- ✅ TCP 连接建立
- ✅ 数据包头解析（`<II` 小端序）
- ✅ JSON 数据有效性
- ✅ 传感器字段完整性

**预期结果**:
```
✓ TCP 连接成功
✓ 传感器数据包格式正确
✓ 字段验证: air_temp=25.3, soil_moisture=45.2, air_humidity=58.5
✓ 测试通过
```

#### 测试 WebSocket 广播

[查看测试脚本](./scripts/test-websocket.py)

```bash
python .github/skills/smart-plant-deploy/scripts/test-websocket.py
```

**测试内容**:
- ✅ WebSocket 连接建立
- ✅ 接收 JSON 消息
- ✅ 消息类型检查（sensor_update, detection_update 等）
- ✅ 多客户端广播

**预期结果**:
```
✓ WebSocket 连接成功
✓ 接收到 sensor_update 消息
✓ 接收到 detection_update 消息
✓ 消息格式有效
✓ 测试通过
```

#### 测试前端 UI

[查看测试脚本](./scripts/test-frontend-ui.py)

```bash
python .github/skills/smart-plant-deploy/scripts/test-frontend-ui.py
```

**测试内容**:
- ✅ Web 页面加载
- ✅ DOM 元素存在（温度、湿度、聊天框等）
- ✅ WebSocket 连接状态显示
- ✅ 实时数据显示

---

### D. 生成测试报告（5 分钟）

```bash
# 生成完整的测试报告
python .github/skills/smart-plant-deploy/scripts/generate-report.py

# 查看报告
open reports/test-report.html
# 或
cat reports/test-report.txt
```

**报告内容**:
- 环境信息（Python 版本、包版本）
- 连接性测试结果
- 数据流测试结果
- 性能指标（延迟、吞吐量）
- 失败测试和推荐修复

---

### E. 部署到生产环境

#### 配置生产环境

```bash
# 1. 在生产服务器上创建虚拟环境
python3 -m venv /opt/smart_plant/venv
source /opt/smart_plant/venv/bin/activate

# 2. 安装依赖
pip install -r requirements.txt

# 3. 配置环境变量（使用真实的 API 密钥）
cp .env.example .env
# 编辑 .env 填入生产 API 密钥

# 4. 确保目录结构
mkdir -p /opt/smart_plant/data/images
mkdir -p /opt/smart_plant/music
mkdir -p /opt/smart_plant/logs
```

#### 启动服务（使用 systemd）

[查看 systemd 配置](./configs/smart-plant-server.service)

```bash
# 复制 systemd 服务文件
sudo cp .github/skills/smart-plant-deploy/configs/smart-plant-server.service \
    /etc/systemd/system/

# 编辑配置中的路径
sudo nano /etc/systemd/system/smart-plant-server.service

# 启用和启动服务
sudo systemctl enable smart-plant-server
sudo systemctl start smart-plant-server

# 查看状态
sudo systemctl status smart-plant-server

# 查看日志
sudo journalctl -u smart-plant-server -f
```

#### 部署前端

```bash
# 静态文件部署（使用 Nginx）
sudo cp -r web_frontend/* /var/www/smart-plant/

# 配置 Nginx 反向代理
# 见 .github/skills/smart-plant-deploy/configs/nginx.conf
```

---

## 常见问题排查

### 问题: "Address already in use" 端口被占用

```bash
# 查看占用端口的进程
netstat -antp | grep 5000  # Linux/macOS
netstat -ano | findstr :5000  # Windows

# 杀死进程
kill -9 <PID>  # Linux/macOS
taskkill /PID <PID> /F  # Windows

# 或使用不同端口
# 编辑 server/server.py 中的 Config 类
```

### 问题: WebSocket 连接失败

```bash
# 检查防火墙规则
sudo ufw allow 8765  # Linux
# Windows: 在防火墙例外中添加 8765

# 检查服务器是否运行
ps aux | grep python  # Linux
tasklist | findstr python  # Windows

# 检查 WebSocket 日志
tail -f server/smart_plant_server.log
```

### 问题: TCP 连接超时

```bash
# 测试网络连接
nc -zv 127.0.0.1 5000  # Linux/macOS
Test-NetConnection -ComputerName 127.0.0.1 -Port 5000  # Windows

# 检查服务器日志中的错误
grep ERROR server/smart_plant_server.log
```

### 问题: 前端显示 "SYSTEM OFFLINE"

1. 检查 WebSocket 连接 URL: `ws://localhost:8765`
2. 检查 DevTools Console 中的错误信息
3. 确认服务器正在运行
4. 尝试刷新页面

---

## 手动测试检查表

在提交代码前运行这些测试：

```
启动前检查:
  ☐ 虚拟环境已激活
  ☐ 所有依赖已安装
  ☐ .env 文件已配置
  ☐ TCP 和 WebSocket 端口未被占用

TCP 协议测试:
  ☐ 服务器成功绑定到 0.0.0.0:5000
  ☐ simulate_device.py 成功连接
  ☐ 传感器数据包格式正确
  ☐ JSON 解析无错误

WebSocket 测试:
  ☐ 服务器启动 WebSocket 服务在 0.0.0.0:8765
  ☐ 前端可以连接
  ☐ 接收到 sensor_update 消息
  ☐ 接收到 detection_update 消息
  ☐ 聊天消息正确发送

UI 测试:
  ☐ 页面加载无 JavaScript 错误
  ☐ 连接状态显示为"SYSTEM ONLINE"
  ☐ 传感器数据实时更新
  ☐ 聊天输入和发送正常工作
  ☐ 语音按钮可用（如果实现）

清理:
  ☐ 停止所有服务器进程
  ☐ 检查没有泄漏的 Python 进程
  ☐ 验证没有临时文件遗留
```

---

## 脚本参考

### 可用脚本

| 脚本 | 说明 |
|------|------|
| [start-dev.py](./scripts/start-dev.py) | 一键启动所有开发组件 |
| [test-tcp-connection.py](./scripts/test-tcp-connection.py) | 测试 TCP 连接和数据解析 |
| [test-websocket.py](./scripts/test-websocket.py) | 测试 WebSocket 消息传输 |
| [test-frontend-ui.py](./scripts/test-frontend-ui.py) | 测试前端 UI 和元素 |
| [generate-report.py](./scripts/generate-report.py) | 生成测试报告 |
| [health-check.py](./scripts/health-check.py) | 系统健康检查 |

---

## 性能基准

本地开发环境的预期性能：

| 指标 | 预期值 |
|------|--------|
| TCP 连接建立 | < 100ms |
| WebSocket 连接建立 | < 200ms |
| 传感器数据延迟 | < 50ms |
| 检测数据延迟（含图片） | < 500ms |
| UI 更新延迟 | < 100ms |
| 内存使用（服务器） | < 100MB |
| 内存使用（前端） | < 50MB |

---

## 后续步骤

1. ✅ 环境配置完成 → 运行集成测试
2. ✅ 测试通过 → 提交代码
3. ✅ 代码审查 → 部署到生产
4. ✅ 生产部署 → 监控和维护

