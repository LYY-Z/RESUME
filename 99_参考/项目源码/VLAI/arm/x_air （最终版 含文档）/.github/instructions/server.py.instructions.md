---
description: "修改 server.py 时使用。覆盖 TCP 客户端处理、WebSocket 广播、线程安全、数据存储、外部 API 集成等实现细节。"
applyTo: "server/server.py"
name: "Server.py 实现规范"
---

# Server.py 实现规范

当修改 Python 服务器代码时遵循这些模式。

## 1. TCP 客户端处理

### 禁止做法
```python
# ❌ 错误：在主线程处理可能阻塞
def tcp_server():
    client_socket, addr = server.accept()
    handle_tcp_client(client_socket)  # 阻塞主线程！

# ❌ 错误：没有异常处理
def handle_tcp_client(sock):
    data = sock.recv(1024)
    json.loads(data)  # 可能崩溃！
```

### 正确做法
```python
# ✅ 正确：为每个客户端创建独立线程
def tcp_server_thread(self):
    server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server_socket.bind((Config.TCP_HOST, Config.TCP_PORT))
    server_socket.listen(5)
    
    while self.running:
        try:
            client_socket, addr = server_socket.accept()
            logger.info(f"TCP Client connected: {addr}")
            # 为每个客户端创建独立线程
            threading.Thread(
                target=self.handle_tcp_client,
                args=(client_socket, addr),
                daemon=True
            ).start()
        except Exception as e:
            logger.error(f"TCP accept error: {e}")

# ✅ 正确：完整的错误处理和资源清理
def handle_tcp_client(self, sock, addr):
    try:
        while self.running:
            # 读取 8 字节头: [data_type(4)] [length(4)]
            header = sock.recv(8)
            if not header or len(header) < 8:
                break
            
            data_type, length = struct.unpack('<II', header)
            
            # 读取完整数据
            data = b''
            while len(data) < length:
                chunk = sock.recv(min(4096, length - len(data)))
                if not chunk:
                    break
                data += chunk
            
            if data_type == 1:
                self._parse_sensor_data(data)
            elif data_type == 2:
                self._parse_detection_data(data)
                
    except Exception as e:
        logger.error(f"TCP client error: {e}")
    finally:
        sock.close()
        logger.info(f"TCP client disconnected: {addr}")
```

### 协议规则
- **数据类型 1**: 传感器 JSON
- **数据类型 2**: 检测数据（JPEG + JSON）
- **字节序**: 小端序 (`<II`)
- **超时**: 设置 `sock.settimeout(30)` 防止僵尸连接

---

## 2. DataStore 线程安全

### 禁止做法
```python
# ❌ 错误：竞态条件
def update_sensor(self, data):
    self.current_sensor = data  # 不安全！
    self.sensor_data.append(data)  # 可能并发冲突

# ❌ 错误：在锁内执行 I/O
def update_sensor(self, data):
    with self.lock:
        self.sensor_data.append(data)
        image_data = requests.get(url)  # 长时间阻塞锁！
```

### 正确做法
```python
# ✅ 正确：最小化锁的持有时间
def update_sensor(self, data: Dict):
    """更新传感器数据（线程安全）"""
    data['timestamp'] = time.time()
    
    with self.lock:
        self.current_sensor = data
        self.sensor_data.append(data)
        
        # 保留最近 1000 条防止内存泄漏
        if len(self.sensor_data) > 1000:
            self.sensor_data = self.sensor_data[-1000:]
    
    logger.info(f"Sensor updated: {data}")

# ✅ 正确：I/O 在锁外
def update_detection_with_image(self, json_data, image_bytes):
    """处理检测数据和图片"""
    # 保存图片在锁外
    image_path = self._save_image(image_bytes)
    
    # 只在锁内更新数据
    with self.lock:
        json_data['timestamp'] = time.time()
        json_data['image_path'] = image_path
        self.current_detection = json_data
        self.detection_data.append(json_data)
        
        if len(self.detection_data) > 1000:
            self.detection_data = self.detection_data[-1000:]
```

---

## 3. WebSocket 广播

### 禁止做法
```python
# ❌ 错误：同步操作阻塞事件循环
async def broadcast(self, msg):
    for ws in self.clients:
        await ws.send(msg)  # 按顺序等待，慢！

# ❌ 错误：硬编码消息类型
async def send_sensor_data(self):
    msg = '{"sensor": ...}'  # 容易出错
    await self.broadcast(msg)
```

### 正确做法
```python
# ✅ 正确：并发广播，异常处理
async def broadcast(self, msg_dict: Dict):
    """并发广播给所有客户端"""
    msg = json.dumps(msg_dict)
    
    if not self.clients:
        logger.debug("No connected clients")
        return
    
    # 并发发送，忽略异常
    results = await asyncio.gather(
        *[ws.send(msg) for ws in self.clients],
        return_exceptions=True
    )
    
    # 清理断开的连接
    for i, result in enumerate(results):
        if isinstance(result, Exception):
            logger.debug(f"Client {i} disconnected: {result}")
            if list(self.clients)[i] in self.clients:
                self.clients.discard(list(self.clients)[i])

# ✅ 正确：结构化消息格式
async def send_sensor_update(self, sensor_data):
    """发送传感器更新"""
    await self.broadcast({
        'type': 'sensor_update',
        'data': sensor_data
    })

async def send_detection_update(self, detection_data):
    """发送检测更新"""
    await self.broadcast({
        'type': 'detection_update',
        'data': detection_data
    })
```

---

## 4. 异步 + 线程混合模式

### 禁止做法
```python
# ❌ 错误：在事件循环中调用阻塞的 requests
async def get_token(self):
    response = requests.post(url)  # 阻塞！

# ❌ 错误：没有正确的异步上下文
def sync_function():
    asyncio.run(async_function())  # 循环已在运行！
```

### 正确做法
```python
# ✅ 正确：在执行器中运行阻塞 I/O
async def get_huawei_token(self):
    """获取华为云 Token（线程安全）"""
    loop = asyncio.get_running_loop()
    
    # 在线程池中运行阻塞操作
    token = await loop.run_in_executor(
        None,
        self._fetch_token_blocking
    )
    return token

def _fetch_token_blocking(self):
    """阻塞的 HTTP 请求"""
    try:
        response = requests.post(
            Config.HUAWEI_IAM_URL,
            headers={'Content-Type': 'application/json'},
            json={...},
            timeout=10
        )
        return response.json()['token']
    except Exception as e:
        logger.error(f"Token fetch failed: {e}")
        return None
```

---

## 5. 外部 API 集成

### 华为云 Token 管理
```python
# ✅ 正确：检查过期时间
def should_refresh_token(self) -> bool:
    """检查 Token 是否需要刷新"""
    current_time = time.time()
    # 提前 5 分钟刷新
    return current_time >= (self.token_expire_time - 300)

async def get_valid_token(self) -> str:
    """获取有效 Token"""
    if self.should_refresh_token():
        logger.info("Refreshing Huawei Cloud token...")
        token = await self.get_huawei_token()
        if token:
            self.token = token
            # Token 有效期通常 24 小时
            self.token_expire_time = time.time() + 86400
    return self.token
```

### Zhipu AI 对话
```python
# ✅ 正确：维持对话历史上下文
def chat_with_llm(self, user_message: str) -> str:
    """AI 对话"""
    try:
        # 添加用户消息到历史
        self.chat_history.append({
            'role': 'user',
            'content': user_message
        })
        
        # 只保留最近 20 条消息
        if len(self.chat_history) > 20:
            self.chat_history = self.chat_history[-20:]
        
        # 调用 Zhipu AI
        response = requests.post(
            Config.ZHIPU_URL,
            headers={
                'Authorization': f'Bearer {Config.ZHIPU_API_KEY}'
            },
            json={
                'model': 'glm-4',
                'messages': [
                    {'role': 'system', 'content': '你是一个友好的植物助手'},
                    *self.chat_history
                ],
                'temperature': 0.7
            }
        )
        
        ai_message = response.json()['choices'][0]['message']['content']
        
        # 添加 AI 回复到历史
        self.chat_history.append({
            'role': 'assistant',
            'content': ai_message
        })
        
        return ai_message
        
    except Exception as e:
        logger.error(f"LLM error: {e}")
        return "抱歉，我遇到了问题。"
```

---

## 6. 日志最佳实践

```python
# ✅ 正确：结构化日志
logger.info(f"Sensor updated: temp={data['air_temp']}, moisture={data['soil_moisture']}")

# ✅ 正确：错误日志包含完整信息
try:
    result = operation()
except Exception as e:
    logger.error(f"Operation failed: {e}", exc_info=True)

# ❌ 错误：打印敏感数据
logger.info(f"Token: {token}")  # 不要日志记录 Token

# ❌ 错误：过度详细
logger.debug(f"Variable x = {x}")  # 除非必要，避免大量 debug 日志
```

---

## 7. 路径管理

```python
# ✅ 必须：使用绝对路径
class Config:
    BASE_DIR = os.path.dirname(os.path.abspath(__file__))
    MUSIC_DIR = os.path.join(BASE_DIR, "music")
    DATA_DIR = os.path.join(BASE_DIR, "data")
    IMAGES_DIR = os.path.join(DATA_DIR, "images")

# ✅ 正确：确保目录存在
os.makedirs(Config.IMAGES_DIR, exist_ok=True)

# ❌ 错误：相对路径
MUSIC_DIR = "./music"  # 当工作目录改变时会失败！

# ❌ 错误：硬编码路径
IMAGE_PATH = "C:/Users/lyy/images"  # 不可移植！
```

---

## 8. 添加新功能清单

当添加新的 TCP 数据处理或 WebSocket 消息类型时：

- [ ] 在 `handle_tcp_client()` 中添加解析逻辑
- [ ] 在 `DataStore` 中添加对应的存储方法（带锁保护）
- [ ] 在 WebSocket 广播函数中添加新消息类型
- [ ] 更新 `AGENTS.md` 中的通信契约 § 4
- [ ] 添加到 `app.js` 的 `handleMessage()` 中
- [ ] 用 `simulate_device.py` 测试
- [ ] 添加日志记录

