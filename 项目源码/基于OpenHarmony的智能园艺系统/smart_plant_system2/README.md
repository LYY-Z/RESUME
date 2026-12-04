# Smart Plant System

智慧植物系统当前已经收口为一套可运行、可演示、可对比、可继续扩展的系统，核心由新系统后端、旧系统对照后端、主页面和 AGENTLAB 组成。

## 当前入口

- 主页面：web_frontend/index.html
- AGENTLAB：web_frontend/agent-lab.html
- 新系统后端：server/server.py
- 旧系统后端：server/old_server/server.py
- 最终交付说明：docs_task/final-task-docs.md

## 当前核心能力

- 新系统支持多智能体决策链路、快速路径、RAG、程序记忆、LearningAgent 与状态广播。
- 旧系统作为对照基线，用于在相同输入下展示传统直接建议或直接告警路径。
- 主页面负责运行监控、视觉状态、对话、音乐和手动控制。
- AGENTLAB 负责预设场景、自定义注入、新旧系统并列展示、学习状态和实验对比。

## 当前推荐运行环境

- Conda 环境：plant2
- Python：H:/Miniconda39/envs/plant2/python.exe
- 新系统：TCP 5000 / WebSocket 8765
- 旧系统：TCP 5001 / WebSocket 8766
- 前端静态服务：HTTP 8000

## 当前推荐启动方式

### 1. 启动前端

```powershell
Set-Location 'f:\smart_plant\smart_plant_system2\web_frontend'
H:/Miniconda39/envs/plant2/python.exe -m http.server 8000
```

### 2. 启动新系统

```powershell
Set-Location 'f:\smart_plant\smart_plant_system2\server'
H:/Miniconda39/envs/plant2/python.exe server.py
```

### 3. 启动旧系统

```powershell
Set-Location 'f:\smart_plant\smart_plant_system2\server\old_server'
H:/Miniconda39/envs/plant2/python.exe server.py
```

### 4. 打开页面

- http://127.0.0.1:8000/index.html
- http://127.0.0.1:8000/agent-lab.html

## 自动化回归脚本

当前自动化脚本目录：

- .github/skills/smart-plant-deploy/scripts/start-dev.py
- .github/skills/smart-plant-deploy/scripts/stop-dev.py
- .github/skills/smart-plant-deploy/scripts/run-regression.py
- .github/skills/smart-plant-deploy/scripts/generate-report.py

回归脚本会覆盖：

- 服务启动与探活
- WebSocket 连接验证
- 典型场景注入
- 新旧系统关键广播检查
- Markdown 与 JSON 报告输出

## 文档导航

- 当前交付总文档：docs_task/final-task-docs.md
- 当前系统设计：docs/design.md
- 当前测试计划：docs/qa_plan.md
- 当前治理与追踪：docs/governance_traceability.md
- 当前执行记录：docs/execution_log.md
- 历史问题与草案：WEB.md

## 当前已知边界

- 浏览器麦克风语音录制链路本轮未做完整端到端验证。
- 硬件真实接入场景的长时稳定性尚需后续补做。
- 顶层历史方案文档仍保留演进痕迹，阅读时应以 docs_task/final-task-docs.md 与 docs 目录当前文档为准。
