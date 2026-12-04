---
description: "修改 app.js 时使用。覆盖 WebSocket 连接、DOM 操作、事件处理、数据更新、性能优化等前端开发规范。"
applyTo: "web_frontend/app.js"
name: "App.js 前端规范"
---

# App.js 前端规范

当修改 Web 前端 JavaScript 代码时遵循这些模式。

## 1. DOM 元素缓存

### 禁止做法
```javascript
// ❌ 错误：重复查询 DOM（性能差）
function updateData() {
    document.getElementById('temp').textContent = data.temp;
    document.getElementById('moisture').textContent = data.moisture;
    document.getElementById('humidity').textContent = data.humidity;
}

// ❌ 错误：没有 null 检查导致崩溃
function updateDetection(data) {
    document.getElementById('detection-image').src = data.image;  // 如果元素不存在会崩溃
}
```

### 正确做法
```javascript
// ✅ 正确：集中缓存所有 DOM 元素
const els = {
    // 传感器数据显示
    temp: document.getElementById('temp'),
    moisture: document.getElementById('moisture'),
    humidity: document.getElementById('humidity'),
    light: document.getElementById('light'),
    
    // 进度条
    tempBar: document.getElementById('temp-bar'),
    moistureBar: document.getElementById('moisture-bar'),
    humidityBar: document.getElementById('humidity-bar'),
    lightBar: document.getElementById('light-bar'),
    
    // 聊天界面
    chatHistory: document.getElementById('chat-history'),
    chatInput: document.getElementById('chat-input'),
    sendBtn: document.getElementById('send-btn'),
    recordBtn: document.getElementById('record-btn'),
    
    // 检测和控制
    detectionImage: document.getElementById('detection-image'),
    detectionInfo: document.getElementById('detection-info'),
    waterStatus: document.getElementById('water-status'),
    
    // 状态和日志
    status: document.getElementById('connection-status'),
    clock: document.getElementById('clock'),
    logTerminal: document.getElementById('log-terminal')
};

// ✅ 正确：null 安全的更新
function updateSensorData(data) {
    if (!data) return;
    
    // 安全地更新每个元素（检查是否存在）
    if (els.temp) els.temp.textContent = data.air_temp || '--';
    if (els.moisture) els.moisture.textContent = data.soil_moisture || '--';
    if (els.humidity) els.humidity.textContent = data.air_humidity || '--';
    if (els.light) els.light.textContent = data.light_intensity || '--';
}
```

---

## 2. WebSocket 连接管理

### 禁止做法
```javascript
// ❌ 错误：硬编码 IP 地址
const wsUrl = 'ws://192.168.1.100:8765';

// ❌ 错误：没有重连机制
ws.onclose = () => {
    console.log('Disconnected');
    // 没有重连！
};

// ❌ 错误：混淆二进制和文本数据
ws.onmessage = (event) => {
    const data = JSON.parse(event.data);  // 如果是二进制会崩溃
};
```

### 正确做法
```javascript
// ✅ 正确：动态 WebSocket URL
const wsHost = window.location.hostname || 'localhost';
const wsPort = 8765;
const wsUrl = `ws://${wsHost}:${wsPort}`;

let ws;
let reconnectTimeout;
const RECONNECT_INTERVAL = 3000;  // 3 秒

function connectWebSocket() {
    try {
        ws = new WebSocket(wsUrl);
        
        ws.onopen = () => {
            updateStatus(true);
            log('系统已连接到服务器');
            clearTimeout(reconnectTimeout);
        };
        
        ws.onmessage = (event) => {
            // ✅ 正确：区分二进制和文本数据
            if (event.data instanceof Blob) {
                // 处理音频 Blob
                playAudioResponse(event.data);
            } else {
                // 处理 JSON 文本
                try {
                    const msg = JSON.parse(event.data);
                    handleMessage(msg);
                } catch (e) {
                    console.error('JSON 解析错误:', e);
                    log(`错误: 无法解析消息 - ${e.message}`);
                }
            }
        };
        
        ws.onerror = (error) => {
            console.error('WebSocket 错误:', error);
            log(`连接错误: ${error}`);
        };
        
        ws.onclose = () => {
            updateStatus(false);
            log('连接已断开，3秒后尝试重新连接...');
            
            // ✅ 正确：自动重连
            reconnectTimeout = setTimeout(connectWebSocket, RECONNECT_INTERVAL);
        };
        
    } catch (e) {
        console.error('WebSocket 连接失败:', e);
        reconnectTimeout = setTimeout(connectWebSocket, RECONNECT_INTERVAL);
    }
}

// ✅ 正确：页面卸载时清理
window.addEventListener('beforeunload', () => {
    if (ws && ws.readyState === WebSocket.OPEN) {
        ws.close();
    }
    clearTimeout(reconnectTimeout);
});
```

---

## 3. 消息路由和处理

### 禁止做法
```javascript
// ❌ 错误：嵌套 if-else
function handleMessage(msg) {
    if (msg.type === 'sensor_update') {
        // ...
    } else if (msg.type === 'detection_update') {
        // ...
    } else if (msg.type === 'chat_message') {
        // ...
    }
}

// ❌ 错误：缺少类型检查
function handleMessage(msg) {
    updateSensorData(msg.data.sensor);  // 可能 undefined！
}
```

### 正确做法
```javascript
// ✅ 正确：Switch 语句和消息处理器映射
const messageHandlers = {
    'init_state': handleInitState,
    'state_update': handleStateUpdate,
    'sensor_update': handleSensorUpdate,
    'detection_update': handleDetectionUpdate,
    'chat_message': handleChatMessage,
    'voice_recognized': handleVoiceRecognized,
    'music_status': handleMusicStatus
};

function handleMessage(msg) {
    if (!msg || !msg.type) {
        console.warn('Invalid message format:', msg);
        return;
    }
    
    const handler = messageHandlers[msg.type];
    if (handler) {
        try {
            handler(msg.data || {});
        } catch (e) {
            console.error(`Error handling ${msg.type}:`, e);
            log(`处理消息失败: ${msg.type}`);
        }
    } else {
        console.warn('Unknown message type:', msg.type);
    }
}

// ✅ 正确：各消息处理器
function handleSensorUpdate(data) {
    if (!data) return;
    updateSensorData(data);
}

function handleDetectionUpdate(data) {
    if (!data) return;
    updateDetection(data);
    
    // 检测到病虫害时触发警告
    if (data.detections && data.detections.length > 0) {
        playAlertSound();
    }
}

function handleChatMessage(data) {
    if (!data.user || !data.ai) return;
    
    if (els.chatHistory) {
        addChatMessage(data.user, 'user');
        addChatMessage(data.ai, 'ai');
    }
}
```

---

## 4. 实时数据更新

### 禁止做法
```javascript
// ❌ 错误：每次都更新 DOM，即使数据没变
function updateDetection(data) {
    if (data.image_base64) {
        els.detectionImage.src = `data:image/jpeg;base64,${data.image_base64}`;
    }
}

// ❌ 错误：进度条更新没有边界检查
function updateSensorData(data) {
    els.tempBar.style.width = `${data.air_temp * 2}%`;  // 可能超过 100%！
}
```

### 正确做法
```javascript
// ✅ 正确：检测变化后才更新图片
let lastImageBase64 = '';

function updateDetection(data) {
    if (!data) return;
    
    // 只在图片改变时更新 DOM
    if (data.image_base64 && data.image_base64 !== lastImageBase64) {
        if (els.detectionImage) {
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
        let infoHtml = `时间: ${new Date(data.timestamp * 1000).toLocaleTimeString()}<br>`;
        
        if (data.detections && data.detections.length > 0) {
            const det = data.detections[0];
            const confidence = (det.confidence * 100).toFixed(1);
            infoHtml += `
                <span style="color: var(--warning-color)">警告: ${det.class.toUpperCase()}</span><br>
                置信度: ${confidence}%
            `;
            els.detectionInfo.style.borderColor = 'var(--warning-color)';
        } else {
            infoHtml += '未检测到异常';
            els.detectionInfo.style.borderColor = 'var(--border-color)';
        }
        
        els.detectionInfo.innerHTML = infoHtml;
    }
}

// ✅ 正确：进度条值限制在 0-100%
function updateSensorData(data) {
    if (!data) return;
    
    if (data.air_temp && els.tempBar) {
        const percent = Math.min(Math.max(data.air_temp * 2, 0), 100);
        els.tempBar.style.width = `${percent}%`;
    }
    
    if (data.soil_moisture && els.moistureBar) {
        const percent = Math.min(Math.max(data.soil_moisture, 0), 100);
        els.moistureBar.style.width = `${percent}%`;
    }
    
    if (data.air_humidity && els.humidityBar) {
        const percent = Math.min(Math.max(data.air_humidity, 0), 100);
        els.humidityBar.style.width = `${percent}%`;
    }
    
    if (data.light_intensity && els.lightBar) {
        const percent = Math.min(data.light_intensity / 10, 100);
        els.lightBar.style.width = `${percent}%`;
    }
    
    // 更新数字显示
    if (els.temp) els.temp.textContent = data.air_temp || '--';
    if (els.moisture) els.moisture.textContent = data.soil_moisture || '--';
    if (els.humidity) els.humidity.textContent = data.air_humidity || '--';
    if (els.light) els.light.textContent = data.light_intensity || '--';
}
```

---

## 5. 聊天历史管理

### 禁止做法
```javascript
// ❌ 错误：无限增长的 DOM
function addChatMessage(text, role) {
    const div = document.createElement('div');
    div.textContent = text;
    els.chatHistory.appendChild(div);
    // 每个消息都加到 DOM 中，最终会很慢！
}

// ❌ 错误：没有自动滚动
function addChatMessage(text, role) {
    // ...添加消息
    // 用户看不到最新消息！
}
```

### 正确做法
```javascript
// ✅ 正确：限制 DOM 大小，自动滚动
function addChatMessage(text, role) {
    if (!els.chatHistory) return;
    
    const messageDiv = document.createElement('div');
    messageDiv.className = `message ${role}`;
    messageDiv.textContent = text;
    
    els.chatHistory.appendChild(messageDiv);
    
    // ✅ 正确：限制可见消息数量（性能优化）
    const messages = els.chatHistory.querySelectorAll('.message');
    const MAX_VISIBLE_MESSAGES = 50;
    
    if (messages.length > MAX_VISIBLE_MESSAGES) {
        // 删除最早的消息
        for (let i = 0; i < messages.length - MAX_VISIBLE_MESSAGES; i++) {
            messages[i].remove();
        }
    }
    
    // ✅ 正确：自动滚动到底部
    els.chatHistory.scrollTop = els.chatHistory.scrollHeight;
}

function clearChatHistory() {
    if (els.chatHistory) {
        els.chatHistory.innerHTML = '';
    }
}
```

---

## 6. 事件处理和输入验证

### 禁止做法
```javascript
// ❌ 错误：没有输入验证
document.getElementById('send-btn').addEventListener('click', () => {
    const msg = document.getElementById('chat-input').value;
    ws.send(msg);  // 可能是空字符串！
});

// ❌ 错误：没有禁用状态管理
function startRecording() {
    recordBtn.disabled = false;  // 用户可能同时启动多个录音！
    mediaRecorder.start();
}
```

### 正确做法
```javascript
// ✅ 正确：完整的事件处理和验证
function setupEventListeners() {
    if (els.sendBtn) {
        els.sendBtn.addEventListener('click', sendChatMessage);
    }
    
    if (els.chatInput) {
        els.chatInput.addEventListener('keypress', (e) => {
            if (e.key === 'Enter') {
                sendChatMessage();
            }
        });
    }
    
    if (els.recordBtn) {
        els.recordBtn.addEventListener('click', toggleRecording);
    }
}

function sendChatMessage() {
    const text = els.chatInput?.value?.trim();
    
    // ✅ 正确：完整的输入验证
    if (!text) {
        log('消息不能为空');
        return;
    }
    
    if (text.length > 500) {
        log('消息过长（最多 500 字）');
        return;
    }
    
    if (ws && ws.readyState === WebSocket.OPEN) {
        try {
            ws.send(JSON.stringify({
                type: 'chat',
                text: text
            }));
            els.chatInput.value = '';
        } catch (e) {
            console.error('发送失败:', e);
            log(`发送失败: ${e.message}`);
        }
    } else {
        log('未连接到服务器');
    }
}

// ✅ 正确：状态管理防止重复操作
let isRecording = false;

function toggleRecording() {
    if (isRecording) {
        stopRecording();
    } else {
        startRecording();
    }
}

function startRecording() {
    if (isRecording) return;  // 已在录音
    
    isRecording = true;
    els.recordBtn.textContent = '停止录音';
    els.recordBtn.style.backgroundColor = 'var(--warning-color)';
    
    try {
        navigator.mediaDevices.getUserMedia({ audio: true })
            .then(stream => {
                audioChunks = [];
                mediaRecorder = new MediaRecorder(stream);
                
                mediaRecorder.ondataavailable = (e) => {
                    audioChunks.push(e.data);
                };
                
                mediaRecorder.onstop = () => {
                    const blob = new Blob(audioChunks, { type: 'audio/webm' });
                    sendAudio(blob);
                };
                
                mediaRecorder.start();
                log('录音已开始...');
            })
            .catch(e => {
                isRecording = false;
                log(`麦克风访问失败: ${e.message}`);
                resetRecordingUI();
            });
    } catch (e) {
        isRecording = false;
        log(`录音启动失败: ${e.message}`);
        resetRecordingUI();
    }
}

function stopRecording() {
    if (!isRecording) return;
    
    mediaRecorder.stop();
    mediaRecorder.stream.getTracks().forEach(track => track.stop());
    isRecording = false;
    resetRecordingUI();
    log('录音已停止');
}

function resetRecordingUI() {
    if (els.recordBtn) {
        els.recordBtn.textContent = '🎤 语音';
        els.recordBtn.style.backgroundColor = '';
    }
}
```

---

## 7. 日志和调试

### 正确做法
```javascript
// ✅ 正确：集中日志函数
function log(msg) {
    const timestamp = new Date().toLocaleTimeString();
    console.log(`[${timestamp}] ${msg}`);
    
    if (els.logTerminal) {
        const entry = document.createElement('div');
        entry.textContent = `[${timestamp}] ${msg}`;
        entry.style.color = 'var(--text-color)';
        els.logTerminal.appendChild(entry);
        
        // 限制日志条数防止内存泄漏
        const MAX_LOG_LINES = 100;
        const lines = els.logTerminal.querySelectorAll('div');
        if (lines.length > MAX_LOG_LINES) {
            for (let i = 0; i < lines.length - MAX_LOG_LINES; i++) {
                lines[i].remove();
            }
        }
        
        // 自动滚动到底部
        els.logTerminal.scrollTop = els.logTerminal.scrollHeight;
    }
}

function updateStatus(isConnected) {
    if (!els.status) return;
    
    els.status.textContent = isConnected ? '系统在线' : '系统离线';
    els.status.className = isConnected ? 'status-item online' : 'status-item offline';
}
```

---

## 8. 性能优化检查表

当添加新功能时检查：

- [ ] 是否使用 DOM 元素缓存（`els` 对象）？
- [ ] 是否有 null 检查防止崩溃？
- [ ] 是否避免了不必要的 DOM 更新？
- [ ] 是否限制了 DOM 节点数量（聊天、日志）？
- [ ] WebSocket 连接是否支持自动重连？
- [ ] 事件处理是否验证输入？
- [ ] 是否有状态管理防止并发问题？
- [ ] 页面卸载时是否清理资源（WebSocket、定时器）？
- [ ] 进度条值是否限制在合理范围？
- [ ] 图片更新是否检测了内容变化？

