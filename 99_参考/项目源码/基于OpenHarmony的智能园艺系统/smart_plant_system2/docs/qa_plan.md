# QA Plan

## 1. 文档定位

本文档描述当前版本 Smart Plant System 的测试范围、回归口径、执行方法和结果记录方式。本文档以当前代码实现和 docs_task/final-task-docs.md 为准，不再使用占位式测试描述。

## 2. 测试目标

当前测试目标包括：

1. 验证新旧系统服务能够同时启动并保持在线。
2. 验证主页面能够正确显示新系统广播结果。
3. 验证 AGENTLAB 能够对同一输入展示新旧系统差异。
4. 验证 LearningAgent、RAG、场景注入、音乐控制、手动控制等关键闭环。
5. 验证常见典型场景下的输出与预期一致。

## 3. 测试分层

### 3.1 服务可用性测试

目标：确认系统能正常启动并提供入口。

检查项：

- HTTP 8000 可访问
- 新系统 WebSocket 8765 可连接
- 旧系统 WebSocket 8766 可连接
- 新系统 get_state/system_status 可返回有效数据

### 3.2 广播与注入测试

目标：确认场景注入能同时驱动新旧系统。

检查项：

- inject_sensor 可触发新旧系统输入更新
- inject_detection 可触发 detect 广播
- 无病害场景会发送空 detection，清空旧病害残留
- 新系统和旧系统都能对相同 event_id 作出响应

### 3.3 场景回归测试

当前最小回归场景为：

1. normal
2. dry
3. wet
4. cold
5. disease
6. custom hot + disease

这些场景用于验证新旧系统在典型输入下的稳定表现。

### 3.4 主页面交互测试

检查项：

- 环境数据更新
- 视觉区 NORMAL / 病害标签切换
- 文本聊天请求和响应
- 音乐播放与停止
- 手动模式下水泵按钮启用和消息发送

### 3.5 学习与状态回填测试

检查项：

- 手动触发学习后面板立即更新
- 刷新后 learning_status 能回填
- 调整次数前后显示一致

## 4. 当前回归验收标准

### 4.1 AGENTLAB 验收标准

- 正常场景：新系统输出 SKIP，旧系统输出正常建议或普通结果
- 干旱场景：新系统输出 FAST PATH，旧系统输出浇水建议
- 过湿场景：新系统输出 CARE，旧系统输出停止浇水建议
- 低温场景：新系统输出 CARE，旧系统输出保暖建议
- 病害场景：新系统输出 ALERT，并能展示病害相关知识摘要
- 高温 + 病害场景：新旧系统都保留 sensor 与 detect 两路输出

### 4.2 主页面验收标准

- 当前环境数据与 AGENTLAB 注入结果一致
- 无病害时视觉区显示 NORMAL
- 聊天消息能够形成请求和回复闭环
- 音乐按钮能够驱动播放与停止状态变化
- 手动模式下水泵控制按钮可用并能发出控制消息

## 5. 自动化回归脚本

当前自动化回归脚本目录为：

- .github/skills/smart-plant-deploy/scripts/start-dev.py
- .github/skills/smart-plant-deploy/scripts/stop-dev.py
- .github/skills/smart-plant-deploy/scripts/run-regression.py
- .github/skills/smart-plant-deploy/scripts/generate-report.py

自动化回归覆盖内容：

1. 启动前端、新系统、旧系统
2. 检查 HTTP 与 WebSocket 可达性
3. 注入关键场景
4. 抓取新旧系统广播消息
5. 输出 JSON 和 Markdown 报告
6. 在测试后停止后台进程

当前报告输出位置：

- .github/skills/smart-plant-deploy/scripts/artifacts/latest-regression.json
- .github/skills/smart-plant-deploy/scripts/artifacts/latest-regression.md

## 6. 当前推荐执行方式

### 6.1 启动开发环境

```powershell
H:/Miniconda39/envs/plant2/python.exe .github/skills/smart-plant-deploy/scripts/start-dev.py
```

### 6.2 执行回归

```powershell
H:/Miniconda39/envs/plant2/python.exe .github/skills/smart-plant-deploy/scripts/run-regression.py
```

### 6.3 生成 Markdown 报告

```powershell
H:/Miniconda39/envs/plant2/python.exe .github/skills/smart-plant-deploy/scripts/generate-report.py
```

### 6.4 停止服务

```powershell
H:/Miniconda39/envs/plant2/python.exe .github/skills/smart-plant-deploy/scripts/stop-dev.py
```

## 7. 当前测试证据来源

当前可信测试证据主要来自：

1. 浏览器实际页面验证
2. 后端运行日志
3. 自动化回归生成的 JSON/Markdown 报告
4. docs_task/final-task-docs.md 中的已验证场景记录

以下文档不应单独作为当前测试事实来源：

- 早期占位式 QA 文档
- 未经更新的旧设计草案

## 8. 当前已知测试缺口

1. 麦克风语音录音链路未纳入本轮自动化
2. 硬件真实接入链路未纳入本轮自动化
3. 数据库逐表 SQL 验证未纳入本轮自动化

这些项目应在后续硬件联调阶段补充。
