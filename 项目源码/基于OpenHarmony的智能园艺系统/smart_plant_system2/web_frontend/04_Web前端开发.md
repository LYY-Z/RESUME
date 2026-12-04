# Web前端开发文档

## 1. 模块概述

### 1.1 功能定位
Web前端是智慧植物养护系统的**用户交互层**,运行在用户的浏览器中。它提供了一个科技感十足的可视化界面,让用户能够实时监控植物状态、查看AI检测结果、手动控制设备以及与AI进行语音/文字交互。

### 1.2 核心功能
- **实时数据展示**: 显示温度、湿度、光照、土壤湿度等传感器数据
- **视觉监控**: 展示RK3588实时传回的检测画面和识别结果
- **设备控制**: 手动开关水泵、播放/停止音乐
- **模式切换**: 自动/手动模式一键切换
- **语音交互**: 支持语音指令和AI对话
- **响应式设计**: 适配桌面端和移动端

### 1.3 技术特点
- **原生JavaScript**: 无框架依赖,轻量快速
- **WebSocket实时通信**: 毫秒级数据推送
- **科技风UI设计**: 霓虹蓝配色+ 动态扫描线效果
- **性能优化**: 防闪烁、防重复渲染

## 2. 项目结构

### 2.1 文件组成
```
web_frontend/
├── index.html       # HTML结构
├── styles.css       # CSS样式
└── app.js           # JavaScript逻辑
```

### 2.2 页面布局
```
┌─────────────────────────────────────────────────────────┐
│                    Header (系统标题 + 时间)               │
└─────────────────────────────────────────────────────────┘
┌──────────────┬────────────────────────┬─────────────────┐
│              │                        │                 │
│  环境数据面板  │    视觉监控 + AI交互    │   控制面板       │
│              │                        │                 │
│  ┌─────────┐ │  ┌──────────────────┐ │  ┌────────────┐ │
│  │ 温度卡片 │ │  │  实时监控画面     │ │  │ 水泵控制   │ │
│  └─────────┘ │  │  (检测结果叠加)   │ │  │  - 自动/手动│ │
│  ┌─────────┐ │  └──────────────────┘ │  │  - ON/OFF  │ │
│  │ 湿度卡片 │ │                        │  └────────────┘ │
│  └─────────┘ │  ┌──────────────────┐ │  ┌────────────┐ │
│  ┌─────────┐ │  │  AI对话界面       │ │  │ 音乐控制   │ │
│  │ 光照卡片 │ │  │  - 对话历史      │ │  │  - 播放/停止│ │
│  └─────────┘ │  │  - 输入框        │ │  │  - 曲目选择 │ │
│              │  │  - 语音按钮      │ │  └────────────┘ │
│  ┌─────────┐ │  └──────────────────┘ │  ┌────────────┐ │
│  │ 数据图表 │ │                        │  │ 系统日志   │ │
│  └─────────┘ │                        │  └────────────┘ │
│              │                        │                 │
└──────────────┴────────────────────────┴─────────────────┘
```

## 3. HTML结构 (index.html)

### 3.1 头部
```html
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>智慧生态舱监控系统</title>
    <link rel="stylesheet" href="styles.css">
    <!-- Google Fonts -->
    <link href="https://fonts.googleapis.com/css2?family=Orbitron:wght@400;700&family=Rajdhani:wght@300;500;700&display=swap" rel="stylesheet">
</head>
```

**字体选择**:
- `Orbitron`: 科技感数字字体
- `Rajdhani`: 现代简洁字体

### 3.2 传感器数据卡片
```html
<div class="sensor-card">
    <div class="sensor-icon">🌡️</div>
    <div class="sensor-value" id="temp">--</div>
    <div class="sensor-label">TEMPERATURE (°C)</div>
    <div class="sensor-bar">
        <div class="bar-fill" id="temp-bar" style="width: 0%"></div>
    </div>
</div>
```

**数据绑定**:
- `sensor-value`: 显示数值
- `bar-fill`: 进度条宽度动态更新

### 3.3 手动模式切换开关
```html
<div class="mode-toggle">
    <label class="switch">
        <input type="checkbox" id="manual-mode-toggle" onchange="toggleManualMode(this)">
        <span class="slider round"></span>
    </label>
    <span id="mode-label">AUTO MODE</span>
</div>
```

**Toggle Switch样式**:
- 使用纯CSS实现iOS风格滑动开关
- 切换时触发`toggleManualMode()`函数

### 3.4 视觉监控区域
```html
<div class="camera-feed" id="camera-feed">
    <div class="placeholder-text">NO SIGNAL</div>
    <img id="detection-image" src="" alt="Detection" style="display: none;">
</div>
<div class="detection-info" id="detection-info">SYSTEM READY</div>
```

**图像更新逻辑**:
- 初始显示"NO SIGNAL"占位符
- 收到图片后隐藏占位符,显示`<img>`标签
- `detection-info`显示检测结果文本

## 4. CSS样式 (styles.css)

### 4.1 CSS变量 (主题配色)
```css
:root {
    --bg-color: #0a0e1a;
    --card-bg: rgba(15, 25, 40, 0.8);
    --text-color: #a0aec0;
    --neon-blue: #00d9ff;
    --neon-purple: #b74aff;
    --success-color: #00ff88;
    --warning-color: #ff6b6b;
    --primary-color: #1a73e8;
}
```

**配色方案**:
- 深色背景(深空蓝)
- 霓虹蓝/紫作为强调色
- 绿色表示正常,红色表示警告

### 4.2 科技风动画效果
```css
/* 扫描线动画 */
.scan-line {
    position: fixed;
    width: 100%;
    height: 2px;
    background: linear-gradient(90deg, transparent, var(--neon-blue), transparent);
    animation: scan 3s linear infinite;
}

@keyframes scan {
    0% { top: 0; }
    100% { top: 100vh; }
}

/* 背景网格 */
.bg-grid {
    position: fixed;
    width: 100%;
    height: 100%;
    background-image: 
        linear-gradient(rgba(0, 217, 255, 0.1) 1px, transparent 1px),
        linear-gradient(90deg, rgba(0, 217, 255, 0.1) 1px, transparent 1px);
    background-size: 50px 50px;
    z-index: -1;
}
```

### 4.3 Toggle Switch样式
```css
.switch {
    position: relative;
    display: inline-block;
    width: 50px;
    height: 24px;
}

.switch input {
    opacity: 0;
    width: 0;
    height: 0;
}

.slider {
    position: absolute;
    cursor: pointer;
    top: 0;
    left: 0;
    right: 0;
    bottom: 0;
    background-color: #333;
    transition: 0.4s;
    border-radius: 24px;
}

.slider:before {
    position: absolute;
    content: "";
    height: 18px;
    width: 18px;
    left: 3px;
    bottom: 3px;
    background-color: white;
    transition: 0.4s;
    border-radius: 50%;
}

input:checked + .slider {
    background-color: var(--success-color);
}

input:checked + .slider:before {
    transform: translateX(26px);
}
```

### 4.4 防布局跳动
```css
.camera-feed {
    position: relative;
    width: 100%;
    min-height: 300px;  /* 固定最小高度 */
    background: rgba(0, 0, 0, 0.5);
    border-radius: 8px;
    overflow: hidden;
}

.detection-info {
    min-height: 60px;  /* 固定最小高度 */
    padding: 10px;
}
```

**防止闪烁的关键**:
- 使用`min-height`保持容器尺寸稳定
- 配合JavaScript中的Base64对比检查

## 5. JavaScript逻辑 (app.js)

### 5.1 WebSocket连接
```javascript
const wsHost = window.location.hostname || 'localhost';
const wsPort = 8765;
const wsUrl = `ws://${wsHost}:${wsPort}`;

let ws;

function connectWebSocket() {
    ws = new WebSocket(wsUrl);

    ws.onopen = () => {
        updateStatus(true);
        log('System connected to server');
    };

    ws.onclose = () => {
        updateStatus(false);
        log('Connection lost. Reconnecting in 3s...');
        setTimeout(connectWebSocket, 3000);  // 自动重连
    };

    ws.onmessage = (event) => {
        // 处理二进制数据 (音频)
        if (event.data instanceof Blob) {
            playAudioResponse(event.data);
            return;
        }

        // 处理JSON数据
        try {
            const msg = JSON.parse(event.data);
            handleMessage(msg);
        } catch (e) {
            console.error('Parse error:', e);
        }
    };
}
```

**自动重连机制**:
- 连接断开时3秒后自动重连
- 重连成功后同步最新状态

### 5.2 消息分发
```javascript
function handleMessage(msg) {
    switch (msg.type) {
        case 'init_state':
        case 'state_update':
            updateSensorData(msg.data.sensor);
            updateDetection(msg.data.detection);
            break;
        case 'sensor_update':
            updateSensorData(msg.data);
            break;
        case 'detection_update':
            updateDetection(msg.data);
            break;
        case 'chat_message':
            addChatMessage(msg.data.user, 'user');
            addChatMessage(msg.data.ai, 'ai');
            break;
        case 'music_status':
            updateMusicStatus(msg.data);
            break;
    }
}
```

### 5.3 传感器数据更新
```javascript
function updateSensorData(data) {
    if (!data) return;
    
    // 更新数值显示
    els.temp.textContent = data.air_temp || '--';
    els.moisture.textContent = data.soil_moisture || '--';
    els.humidity.textContent = data.air_humidity || '--';
    els.light.textContent = data.light_intensity || '--';

    // 更新进度条
    if (data.air_temp) {
        els.tempBar.style.width = `${Math.min(data.air_temp * 2, 100)}%`;
    }
    if (data.soil_moisture) {
        els.moistureBar.style.width = `${data.soil_moisture}%`;
    }
    if (data.air_humidity) {
        els.humidityBar.style.width = `${data.air_humidity}%`;
    }
    if (data.light_intensity) {
        els.lightBar.style.width = `${Math.min(data.light_intensity / 10, 100)}%`;
    }

    // 更新水泵状态
    if (data.watering !== undefined) {
        els.waterStatus.textContent = data.watering ? "PUMP: ON" : "PUMP: OFF";
        els.waterStatus.style.color = data.watering ? "var(--neon-blue)" : "var(--text-color)";
    }
}
```

### 5.4 图像更新 (防闪烁优化)
```javascript
let lastImageBase64 = '';

function updateDetection(data) {
    if (!data) return;
    
    // 更新图片 (仅当图片内容变化时)
    if (data.image_base64 && els.detectionImage) {
        if (data.image_base64 !== lastImageBase64) {  // 关键: Base64对比
            els.detectionImage.src = `data:image/jpeg;base64,${data.image_base64}`;
            els.detectionImage.style.display = 'block';
            lastImageBase64 = data.image_base64;
            
            // 隐藏占位符
            const placeholder = document.querySelector('.placeholder-text');
            if (placeholder) placeholder.style.display = 'none';
        }
    }
    
    // 更新检测信息
    if (els.detectionInfo) {
        let infoHtml = `TIME: ${new Date(data.timestamp * 1000).toLocaleTimeString()}<br>`;
        
        if (data.detections && data.detections.length > 0) {
            const det = data.detections[0];
            const confidence = (det.confidence * 100).toFixed(1);
            infoHtml += `
                <span style="color: var(--warning-color)">ALERT: ${det.class.toUpperCase()}</span><br>
                CONFIDENCE: ${confidence}%
            `;
            els.detectionInfo.style.borderColor = 'var(--warning-color)';
        } else {
            infoHtml += `STATUS: NORMAL<br>NO THREATS DETECTED`;
            els.detectionInfo.style.borderColor = 'var(--success-color)';
        }
        
        els.detectionInfo.innerHTML = infoHtml;
    }
}
```

**防闪烁关键点**:
1. 使用`lastImageBase64`缓存上一次的图片
2. 仅在图片内容实际变化时更新DOM
3. CSS中设置`min-height`防止布局跳动

### 5.5 手动模式控制
```javascript
function toggleManualMode(checkbox) {
    const isManual = checkbox.checked;
    const label = document.getElementById('mode-label');
    
    // 更新标签
    label.textContent = isManual ? "MANUAL MODE" : "AUTO MODE";
    label.style.color = isManual ? "var(--warning-color)" : "var(--text-color)";
    
    // 启用/禁用控制按钮
    const btnOn = document.getElementById('btn-water-on');
    const btnOff = document.getElementById('btn-water-off');
    btnOn.disabled = !isManual;
    btnOff.disabled = !isManual;
    
    // 发送到服务器
    if (ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({
            action: 'toggle_manual',
            enabled: isManual
        }));
    }
    
    log(isManual ? 'Switched to MANUAL mode' : 'Switched to AUTO mode');
}

function controlWater(action) {
    if (ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({
            action: 'control_water',
            state: action
        }));
        log(`Water ${action.toUpperCase()}`);
    }
}
```

### 5.6 语音录制
```javascript
let mediaRecorder;
let audioChunks = [];

async function startRecording() {
    try {
        const stream = await navigator.mediaDevices.getUserMedia({ audio: true });
        mediaRecorder = new MediaRecorder(stream);
        audioChunks = [];
        
        mediaRecorder.startTime = Date.now();

        mediaRecorder.ondataavailable = (event) => {
            if (event.data.size > 0) {
                audioChunks.push(event.data);
            }
        };

        mediaRecorder.onstop = () => {
            const duration = Date.now() - mediaRecorder.startTime;
            
            // 过滤过短的录音
            if (duration < 500) {
                log('Recording too short (< 0.5s), ignored.');
                return;
            }
            
            const audioBlob = new Blob(audioChunks, { type: 'audio/wav' });
            
            // 过滤过小的录音
            if (audioBlob.size < 3000) {
                log(`Recording too small (${audioBlob.size} bytes), ignored.`);
                return;
            }
            
            sendAudio(audioBlob);
        };

        mediaRecorder.start();
        els.recordBtn.classList.add('recording');
        els.recordBtn.style.background = 'var(--warning-color)';
        log('Recording voice... (Hold button)');
        
    } catch (e) {
        console.error('Error accessing microphone:', e);
        let errorMsg = 'Microphone access denied';
        
        // 详细错误提示
        if (e.name === 'NotAllowedError') {
            errorMsg = 'Mic permission denied by user';
        } else if (e.name === 'NotFoundError') {
            errorMsg = 'No microphone found';
        } else if (window.location.protocol === 'http:' && 
                   window.location.hostname !== 'localhost' && 
                   window.location.hostname !== '127.0.0.1') {
            errorMsg = 'Mic blocked (Insecure Origin). Use localhost or HTTPS.';
        }
        
        log(errorMsg);
        alert(errorMsg + "\nCheck console for details.");
    }
}

function stopRecording() {
    if (mediaRecorder && mediaRecorder.state !== 'inactive') {
        mediaRecorder.stop();
        els.recordBtn.classList.remove('recording');
        els.recordBtn.style.background = '';
        log('Processing voice...');
    }
}
```

**语音录制注意事项**:
1. **浏览器安全限制**: `getUserMedia`只能在HTTPS或localhost下使用
2. **过滤无效录音**: 过短(<0.5s)或过小(<3KB)的录音会被忽略
3. **错误处理**: 详细的错误提示帮助用户排查问题

## 6. 部署运行

### 6.1 本地开发
```bash
# 方法1: 使用Python http.server
cd web_frontend
python -m http.server 5500

# 方法2: 使用VS Code Live Server
# 右键index.html -> Open with Live Server
```

## 7. 浏览器兼容性

| 功能 | Chrome | Edge | Firefox | Safari |
|------|--------|------|---------|--------|
| WebSocket | ✅ | ✅ | ✅ | ✅ |
| getUserMedia | ✅ (HTTPS) | ✅ (HTTPS) | ✅ (HTTPS) | ✅ (HTTPS) |
| CSS Grid/Flex | ✅ | ✅ | ✅ | ✅ |
| ES6 | ✅ | ✅ | ✅ | ✅ |

**推荐浏览器**: Chrome 90+ / Edge 90+

## 8. 常见问题

### 8.1 WebSocket连接失败
**问题**: 控制台显示`WebSocket connection failed`

**排查**:
1. 检查服务器是否启动
2. 确认WebSocket端口(8765)正确
3. 检查防火墙设置
4. 查看服务器日志

### 8.2 语音录制不可用
**问题**: 点击录音按钮提示权限错误

**解决**:
1. 使用HTTPS或localhost访问
2. 检查浏览器麦克风权限
3. 对于局域网IP,配置Chrome Flags:
   - 访问: `chrome://flags/#unsafely-treat-insecure-origin-as-secure`
   - 添加: `http://192.168.1.100:5500`
   - 重启浏览器

### 8.3 图片闪烁
**问题**: 监控画面频繁闪烁

**解决**:
- 确认代码中有`lastImageBase64`对比检查
- 检查CSS中`min-height`设置
- 降低RK3588推送频率
