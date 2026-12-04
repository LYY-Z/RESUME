"""
智慧花盆系统 - 统一服务器 (修复版)
整合TCP接收、语音识别、AI对话、语音合成、音乐播放、WebSocket推送
修复异步事件循环问题
"""

import socket
import json
import struct
import threading
import time
import queue
import logging
import signal
from datetime import datetime
from typing import Dict, List, Any
import asyncio
import websockets
import pygame
import base64
import requests
import os
import random
import wave
import subprocess
import functools
import tempfile
from dotenv import load_dotenv

# 加载 .env 文件（开发环境；生产环境用 Docker env_file 注入）
load_dotenv(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".env"))

# Agent 桥接层（可选，导入失败时禁用多智能体功能）
try:
    from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.agent_bridge import AgentBridge, PlantAgentSystem, MemoryStore, LearningAgent
    AGENT_ENABLED = True
except ImportError as _e:
    AGENT_ENABLED = False
    logging.getLogger(__name__).warning(f"Agent bridge not available: {_e}")

# 配置日志
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s [%(levelname)s] %(message)s',
    handlers=[
        # logging.FileHandler('smart_plant_server.log'), # 禁用文件日志以防止触发Live Server刷新
        logging.StreamHandler()
    ]
)
logger = logging.getLogger(__name__)

# 获取当前文件所在目录
BASE_DIR = os.path.dirname(os.path.abspath(__file__))

class Config:
    """配置类 — 所有敏感值从环境变量读取（.env 或 Docker env_file）"""
    # TCP服务器配置
    TCP_HOST = '0.0.0.0'
    TCP_PORT = int(os.getenv('TCP_PORT', '5000'))

    # WebSocket服务器配置
    WS_HOST = '0.0.0.0'
    WS_PORT = int(os.getenv('WS_PORT', '8765'))

    # 华为云API配置
    HUAWEI_IAM_URL     = os.getenv('HUAWEI_IAM_URL', 'https://iam.cn-north-4.myhuaweicloud.com/v3/auth/tokens')
    HUAWEI_SIS_ENDPOINT = os.getenv('HUAWEI_SIS_ENDPOINT', 'sis-ext.cn-north-4.myhuaweicloud.com')
    HUAWEI_PROJECT_ID  = os.getenv('HUAWEI_PROJECT_ID', '')
    HUAWEI_USERNAME    = os.getenv('HUAWEI_USERNAME', '')
    HUAWEI_PASSWORD    = os.getenv('HUAWEI_PASSWORD', '')
    HUAWEI_DOMAIN_NAME = os.getenv('HUAWEI_DOMAIN_NAME', '')

    # 智谱AI配置
    ZHIPU_API_KEY = os.getenv('ZHIPU_API_KEY', '')
    ZHIPU_URL     = os.getenv('ZHIPU_URL', 'https://open.bigmodel.cn/api/paas/v4/chat/completions')

    # 音乐文件目录 (使用绝对路径)
    MUSIC_DIR = os.path.join(BASE_DIR, "music")

    # 数据存储目录 (使用绝对路径)
    DATA_DIR   = os.path.join(BASE_DIR, "data")
    IMAGES_DIR = os.path.join(BASE_DIR, "data", "images")

    # 模拟数据开关
    ENABLE_SIMULATION = os.getenv('ENABLE_SIMULATION', 'false').lower() == 'true'
    SIM_SENSOR_INTERVAL = float(os.getenv('SIM_SENSOR_INTERVAL', '10'))

def run_in_thread(func, *args):
    """兼容Python < 3.9的异步线程执行"""
    loop = asyncio.get_running_loop()
    return loop.run_in_executor(None, func, *args)

class DataStore:
    """数据存储类"""
    def __init__(self):
        self.sensor_data = []  # 传感器历史数据
        self.detection_data = []  # 检测历史数据
        self.chat_history = []  # 对话历史
        self.agent_decisions = []  # Agent 最近决策历史
        self.current_sensor = {}  # 当前传感器数据
        self.current_detection = {}  # 当前检测数据
        self.current_detection_json = {}  # 临时存储检测JSON
        self.current_location_id = 'unknown'  # 临时存储位置ID
        self.current_plant_type = 'general'   # 当前植物类型
        self.command_queue = queue.Queue()  # 命令队列
        self.lock = threading.Lock()
        
        # 确保目录存在
        os.makedirs(Config.DATA_DIR, exist_ok=True)
        os.makedirs(Config.IMAGES_DIR, exist_ok=True)
        os.makedirs(Config.MUSIC_DIR, exist_ok=True)
    
    def update_sensor(self, data: Dict):
        """更新传感器数据"""
        with self.lock:
            data['timestamp'] = time.time()
            self.current_sensor = data
            self.sensor_data.append(data)
            # 只保留最近1000条
            if len(self.sensor_data) > 1000:
                self.sensor_data = self.sensor_data[-1000:]
            logger.info(f"Sensor data updated: {data}")
    
    def update_detection(self, data: Dict, image_path: str = None):
        """更新检测数据"""
        with self.lock:
            detections = data.get('detections') or []
            if 'count' not in data:
                data['count'] = len(detections) if detections else (1 if data.get('disease_type') else 0)
            data['timestamp'] = time.time()
            data['image_path'] = image_path
            self.current_detection = data
            self.detection_data.append(data)
            if len(self.detection_data) > 1000:
                self.detection_data = self.detection_data[-1000:]
            logger.info(f"Detection data updated: {data['count']} objects detected")
    
    def add_chat(self, user_msg: str, ai_msg: str):
        """添加对话记录"""
        with self.lock:
            chat = {
                'timestamp': time.time(),
                'user': user_msg,
                'ai': ai_msg
            }
            self.chat_history.append(chat)
            # 保留最近1000条记录 (约1天的量)
            if len(self.chat_history) > 1000:
                self.chat_history = self.chat_history[-1000:]
            logger.info(f"Chat added: User='{user_msg}' AI='{ai_msg}'")

    def add_agent_decision(self, decision: Dict):
        """记录最近 Agent 决策，供新连接前端回填历史。"""
        if not decision:
            return
        with self.lock:
            self.agent_decisions.insert(0, decision)
            if len(self.agent_decisions) > 1000:
                self.agent_decisions = self.agent_decisions[:1000]
    
    def get_current_state(self) -> Dict:
        """获取当前状态"""
        with self.lock:
            return {
                'sensor': self.current_sensor.copy() if self.current_sensor else {},
                'detection': self.current_detection.copy() if self.current_detection else {},
                'chat': self.chat_history[-10:] if self.chat_history else [],
                'agent_decisions': self.agent_decisions[:10] if self.agent_decisions else [],
            }

class HuaweiCloudAPI:
    """华为云API封装"""
    def __init__(self):
        self.token = None
        self.token_expire_time = 0
    
    def get_token(self) -> str:
        """获取Token"""
        current_time = time.time()
        if self.token and current_time < self.token_expire_time:
            return self.token
        
        payload = {
            "auth": {
                "identity": {
                    "methods": ["password"],
                    "password": {
                        "user": {
                            "name": Config.HUAWEI_USERNAME,
                            "password": Config.HUAWEI_PASSWORD,
                            "domain": {"name": Config.HUAWEI_DOMAIN_NAME}
                        }
                    }
                },
                "scope": {
                    "project": {"name": "cn-north-4"}
                }
            }
        }
        headers = {'Content-Type': 'application/json'}
        
        # 禁用代理，防止本地代理配置导致连接失败
        proxies = {"http": None, "https": None}
        
        try:
            response = requests.post(Config.HUAWEI_IAM_URL, headers=headers, json=payload, timeout=10, proxies=proxies)
            response.raise_for_status()
            self.token = response.headers["X-Subject-Token"]
            self.token_expire_time = current_time + 3600  # Token有效期1小时
            logger.info("Got Huawei Cloud token successfully")
            return self.token
        except Exception as e:
            logger.error(f"Failed to get token: {e}")
            return None
    
    def speech_to_text(self, audio_data: bytes) -> str:
        """语音识别"""
        token = self.get_token()
        if not token:
            return None
        
        url = f"https://{Config.HUAWEI_SIS_ENDPOINT}/v1/{Config.HUAWEI_PROJECT_ID}/asr/short-audio"
        
        base64_data = base64.b64encode(audio_data).decode("utf-8")
        
        headers = {
            "Content-Type": "application/json",
            "X-Auth-Token": token
        }
        body = {
            "config": {
                "audio_format": "wav",
                "property": "chinese_16k_common"
            },
            "data": base64_data
        }
        
        proxies = {"http": None, "https": None}
        
        try:
            resp = requests.post(url, data=json.dumps(body), headers=headers, timeout=30, proxies=proxies)
            resp.raise_for_status()
            response = resp.json()
            text = response['result']['text']
            logger.info(f"Speech to text: {text}")
            return text
        except Exception as e:
            logger.error(f"Speech to text failed: {e}")
            return None
    
    def text_to_speech(self, text: str, output_path: str) -> bool:
        """语音合成"""
        token = self.get_token()
        if not token:
            return False
        
        url = f"https://{Config.HUAWEI_SIS_ENDPOINT}/v1/{Config.HUAWEI_PROJECT_ID}/tts"
        
        headers = {
            "Content-Type": "application/json",
            "X-Auth-Token": token
        }
        body = {
            "text": text,
            "config": {
                "audio_format": "wav",
                "sample_rate": "16000",
                "property": "chinese_xiaoyan_common"
            }
        }
        
        proxies = {"http": None, "https": None}
        
        try:
            resp = requests.post(url, data=json.dumps(body), headers=headers, timeout=30, proxies=proxies)
            resp.raise_for_status()
            response = resp.json()
            
            if 'result' in response and 'data' in response['result']:
                audio_data = base64.b64decode(response['result']['data'])
                with open(output_path, 'wb') as f:
                    f.write(audio_data)
                logger.info(f"Text to speech saved: {output_path}")
                return True
        except Exception as e:
            logger.error(f"Text to speech failed: {e}")
        
        return False

class ZhipuAPI:
    """智谱AI API封装"""
    @staticmethod
    def chat(user_message: str, sensor_data: Dict = None, detection_data: Dict = None) -> str:
        """AI对话"""
        # 构建系统提示词
        env_desc = ""
        if sensor_data:
            env_desc += f"""
- 空气温度：{sensor_data.get('air_temp', 25)}摄氏度
- 土壤湿度：{sensor_data.get('soil_moisture', 60)}%
- 空气湿度：{sensor_data.get('air_humidity', 50)}%
"""
        if detection_data:
            count = detection_data.get('count', 0)
            if count > 0:
                env_desc += f"- 病虫害检测：发现{count}处异常/病虫害\n"
            else:
                env_desc += "- 病虫害检测：健康，未发现异常\n"
        
        system_prompt = f"""你是一株智能植物，当前环境数据：{env_desc}

请根据实际环境数据，用拟人化的可爱口吻回答，要符合植物学常识。
如果发现病虫害，要表现出不舒服，请求主人帮助；
如果湿度在60%左右，说明水分充足不需要浇水；
如果提到温度30度，说明温度适宜；
回答要简短，不超过50字。
同时你也是一个博学的AI，如果用户问的问题与植物无关，你也可以正常回答。"""
        
        headers = {
            "Content-Type": "application/json",
            "Authorization": f"Bearer {Config.ZHIPU_API_KEY}"
        }
        
        data = {
            "model": "glm-4-flash",
            "messages": [
                {"role": "system", "content": system_prompt},
                {"role": "user", "content": user_message}
            ],
            "max_tokens": 100,
            "temperature": 0.7,
            "stream": False
        }
        
        try:
            response = requests.post(Config.ZHIPU_URL, headers=headers, json=data, timeout=30, proxies={"http": None, "https": None})
            if response.status_code == 200:
                result = response.json()
                ai_response = result['choices'][0]['message']['content']
                logger.info(f"ZhipuAI response: {ai_response}")
                return ai_response
            else:
                logger.error(f"ZhipuAI error: {response.text}")
                return ZhipuAPI.get_fallback_response(user_message, sensor_data, detection_data)
        except Exception as e:
            logger.error(f"ZhipuAI request failed: {e}")
            return ZhipuAPI.get_fallback_response(user_message, sensor_data, detection_data)

    @staticmethod
    def get_fallback_response(text, sensor_data, detection_data=None):
        """备用回复"""
        temp = sensor_data.get('air_temp', 25) if sensor_data else 25
        humi = sensor_data.get('soil_moisture', 60) if sensor_data else 60
        
        # 优先检查病虫害
        if detection_data and detection_data.get('count', 0) > 0:
            return "哎呀，我好像生病了，叶子上有点不舒服，快帮我看看吧！"
        
        text_lower = text.lower()
        if any(word in text_lower for word in ["喝水", "渴", "水分", "浇水", "水"]):
            if 50 <= humi <= 70:
                return "现在的土壤湿度刚刚好呢，水分很充足，我不需要额外喝水~"
            elif humi < 50:
                return "土壤有点干了，可以给我浇点水吗？谢谢~"
            else:
                return "水分太多啦！暂时不需要浇水哦~"
        
        return f"我现在感觉还不错，温度{temp}度，湿度{humi}%，一切正常~"

class MusicPlayer:
    """音乐播放器"""
    def __init__(self):
        self.current_music = None
        self.is_playing = False
        try:
            # 尝试初始化音频驱动，如果失败则尝试dummy驱动
            try:
                pygame.mixer.init()
            except Exception:
                os.environ["SDL_VIDEODRIVER"] = "dummy"
                os.environ["SDL_AUDIODRIVER"] = "dummy"
                pygame.mixer.init()
            
            # 播放启动音效
            self.play("calm.mp3")
            
        except Exception as e:
            logger.error(f"Failed to init pygame mixer: {e}")
        
    def play(self, music_file: str, loops=0):
        """播放音乐"""
        try:
            # 确保文件名正确
            if not music_file.endswith('.mp3'):
                music_file += '.mp3'
                
            music_path = os.path.join(Config.MUSIC_DIR, music_file)
            if not os.path.exists(music_path):
                logger.error(f"Music file not found: {music_path}")
                # 尝试查找目录下的其他文件
                files = os.listdir(Config.MUSIC_DIR)
                logger.info(f"Available music files: {files}")
                return False
            
            # 如果正在播放同一首音乐，且正在播放中，则不重新开始
            if self.is_playing and self.current_music == music_file and pygame.mixer.music.get_busy():
                logger.info(f"Music {music_file} is already playing, skipping restart.")
                return True

            if pygame.mixer.music.get_busy():
                pygame.mixer.music.stop()
                
            pygame.mixer.music.load(music_path)
            pygame.mixer.music.play(loops=loops)
            self.current_music = music_file
            self.is_playing = True
            logger.info(f"Playing music: {music_path} (loops={loops})")
            return True
        except Exception as e:
            logger.error(f"Failed to play music: {e}")
            return False
    
    def stop(self):
        """停止播放"""
        pygame.mixer.music.stop()
        self.is_playing = False
        logger.info("Music stopped")
    
    def get_status(self) -> Dict:
        """获取播放状态"""
        return {
            'is_playing': self.is_playing,
            'current_music': self.current_music
        }

class WebSocketServer:
    """WebSocket服务器"""
    def __init__(self, data_store: DataStore, music_player: MusicPlayer):
        self.data_store = data_store
        self.music_player = music_player
        self.clients = set()
        self.huawei_api = HuaweiCloudAPI()
        self.zhipu_api = ZhipuAPI()
        self.loop = None
        self.music_manual_mode = False # 音乐手动模式标志
        self._stop_event = asyncio.Event()

        # Agent 桥接层初始化
        if AGENT_ENABLED:
            self.agent_bridge = AgentBridge()
            self.memory_store = MemoryStore()          # 从 DATABASE_URL 环境变量读取 DSN
            self.agent_system = PlantAgentSystem(Config.ZHIPU_API_KEY, self.memory_store)
            self.agent_system.status_callback = self._agent_status_callback  # E4-3
            # E5-2: Learning Agent（定时软性阈值优化）
            self.learning_agent = LearningAgent(
                api_key=Config.ZHIPU_API_KEY,
                memory_store=self.memory_store,
                rule_engine=self.agent_system.rule_engine,
                broadcast_callback=self.broadcast,
            )
        else:
            self.agent_bridge = None
            self.memory_store = None
            self.agent_system = None
            self.learning_agent = None

    def _build_system_status(self) -> Dict:
        agent_mode = "disabled"
        if self.agent_system:
            agent_mode = "langgraph" if self.agent_system.graph else "rule-only"

        db_connected = bool(self.memory_store and self.memory_store.is_connected)
        embedding_ready = bool(self.memory_store and self.memory_store.embedding_ready)
        stats = self.memory_store.get_stats() if self.memory_store else {}
        learning_status = {}
        if self.learning_agent:
            learning_status = {
                "last_learn_time": datetime.fromtimestamp(self.learning_agent.last_learn_time).strftime('%Y-%m-%d %H:%M:%S') if self.learning_agent.last_learn_time else None,
                "data_count": self.learning_agent.last_data_count,
                "adj_count": self.learning_agent.last_adjust_count,
            }

        return {
            "agent_enabled": bool(self.agent_system),
            "agent_mode": agent_mode,
            "db_connected": db_connected,
            "embedding_ready": embedding_ready,
            "stats": stats,
            "learning_status": learning_status,
            "timestamp": time.time(),
        }

    async def send_system_status(self, websocket=None, reason: str = ""):
        status = self._build_system_status()
        if reason:
            logger.info(
                "[System] Status(%s): agent=%s mode=%s db=%s embedder=%s",
                reason,
                status.get("agent_enabled"),
                status.get("agent_mode"),
                status.get("db_connected"),
                status.get("embedding_ready"),
            )

        message = {"type": "system_status", "data": status}
        if websocket:
            await websocket.send(json.dumps(message))
        else:
            await self.broadcast(message)

    async def _shutdown(self):
        if self.learning_agent:
            await self.learning_agent.stop()
        if self.agent_bridge:
            await self.agent_bridge.stop()
        if self.memory_store:
            await self.memory_store.close()
        logger.info("[System] WebSocket server shutdown completed")

    def stop(self):
        if self.loop and self.loop.is_running():
            self.loop.call_soon_threadsafe(self._stop_event.set)
    
    async def register(self, websocket):
        """注册客户端"""
        self.clients.add(websocket)
        logger.info(f"WebSocket client connected. Total: {len(self.clients)}")
        
        # 发送当前状态
        state = self.data_store.get_current_state()
        await websocket.send(json.dumps({
            'type': 'init_state',
            'data': state
        }))

        await self.send_system_status(websocket, reason="client_register")
    
    async def unregister(self, websocket):
        """注销客户端"""
        self.clients.remove(websocket)
        logger.info(f"WebSocket client disconnected. Total: {len(self.clients)}")
    
    async def broadcast(self, message: Dict):
        """广播消息到所有客户端"""
        if self.clients:
            message_str = json.dumps(message)
            disconnected = []
            
            for client in self.clients:
                try:
                    await client.send(message_str)
                except websockets.exceptions.ConnectionClosed:
                    disconnected.append(client)
                except Exception as e:
                    logger.error(f"Error sending to client: {e}")
                    disconnected.append(client)
            
            # 移除断开连接的客户端
            for client in disconnected:
                if client in self.clients:
                    self.clients.remove(client)
    
    async def handle_message(self, websocket, message_str: str):
        """处理客户端消息"""
        try:
            # 检查是否是二进制消息(语音数据)
            if isinstance(message_str, bytes):
                await self.handle_voice_data(websocket, message_str)
                return

            message = json.loads(message_str)
            msg_type = message.get('type')
            
            if msg_type == 'text_message' or msg_type == 'chat':
                await self.handle_text_message(websocket, message)
                
            elif msg_type == 'play_music':
                # 只有在手动模式下才允许手动播放，或者允许覆盖？
                # 既然用户点击了播放，应该允许，但最好是在手动模式下
                if self.music_manual_mode:
                    music_file = message.get('music_file', 'calm.mp3')
                    success = self.music_player.play(music_file)
                    await self.broadcast({
                        'type': 'music_status',
                        'data': self.music_player.get_status(),
                        'success': success
                    })
                
            elif msg_type == 'stop_music':
                if self.music_manual_mode:
                    self.music_player.stop()
                    await self.broadcast({
                        'type': 'music_status',
                        'data': self.music_player.get_status()
                    })
            
            elif msg_type == 'music_mode_control':
                mode = message.get('mode')
                if mode == 'manual':
                    self.music_manual_mode = True
                    self.music_player.stop() # 切换到手动模式时，停止当前自动播放的音乐
                    await self.broadcast({
                        'type': 'music_status',
                        'data': self.music_player.get_status()
                    })
                    logger.info("Music switched to MANUAL mode (Music Stopped)")
                elif mode == 'auto':
                    self.music_manual_mode = False
                    logger.info("Music switched to AUTO mode")
                    # 切回自动模式时，立即触发一次智能播放检查
                    await self.play_smart_music()

            elif msg_type == 'control_command':
                cmd = message.get('command')
                if cmd:
                    logger.info(f"Received control command: {cmd}")
                    self.data_store.command_queue.put(cmd)

            elif msg_type == 'agent_confirmation':
                # E4-2：前端用户对 Agent 高危指令的确认/拒绝
                if self.agent_bridge:
                    confirmation_id = message.get('confirmation_id', '')
                    approved = bool(message.get('approved', False))
                    await self.agent_bridge.handle_confirmation_response(
                        confirmation_id, approved
                    )
                    logger.info(f"Agent confirmation: id={confirmation_id} approved={approved}")

            elif msg_type == 'plant_type_change':
                # 植物类型切换：更新内存并广播确认
                plant_type = message.get('plant_type', 'general')
                self.data_store.current_plant_type = plant_type
                logger.info(f"Plant type changed to: {plant_type}")
                await websocket.send(json.dumps({
                    'type': 'plant_type_ack',
                    'plant_type': plant_type,
                    'message': f'已切换植物类型: {plant_type}'
                }))
                # 如果启用了Agent，触发规则重载
                if self.agent_bridge and hasattr(self.agent_bridge, 'reload_rules_for_plant'):
                    await run_in_thread(
                        self.agent_bridge.reload_rules_for_plant, plant_type
                    )

            elif msg_type == 'get_sensor_history':
                # 返回最近 N 条传感器历史（用于趋势图）
                limit = int(message.get('limit', 60))
                with self.data_store.lock:
                    history = list(self.data_store.sensor_data[-limit:])
                await websocket.send(json.dumps({
                    'type': 'sensor_history',
                    'data': history
                }))

            elif msg_type == 'inject_sensor':
                data = message.get('data', {})
                self.data_store.update_sensor(data)
                await self.broadcast({'type': 'sensor_update', 'data': data})
                if self.agent_bridge:
                    self.agent_bridge.publish_event_threadsafe(self.loop, 'sensor_update', data)

            elif msg_type == 'inject_detection':
                data = message.get('data', {})
                self.data_store.update_detection(data)
                await self.broadcast({'type': 'detection_update', 'data': data})
                if self.agent_bridge:
                    self.agent_bridge.publish_event_threadsafe(self.loop, 'detection_update', data)

            elif msg_type == 'trigger_learning':
                # 手动触发学习 Agent
                if self.learning_agent:
                    asyncio.ensure_future(
                        self._do_trigger_learning(
                            websocket,
                            message.get('dataset') or [],
                            message.get('expected_rules') or {},
                        )
                    )
                else:
                    await websocket.send(json.dumps({'type': 'learning_status', 'data': {'error': '学习Agent未启用'}}))

            elif msg_type == 'rag_search':
                # RAG 知识库检索
                query = message.get('query', '')
                if self.memory_store and query:
                    asyncio.ensure_future(self._do_rag_search(websocket, query))
                else:
                    await websocket.send(json.dumps({'type': 'rag_result', 'data': {'query': query, 'results': [], 'is_vector': False}}))

            elif msg_type == 'load_snapshot':
                # 加载学习前/后快照（AGENTLAB用）
                snapshot = message.get('snapshot', 'before')
                if self.memory_store:
                    asyncio.ensure_future(self._do_load_snapshot(websocket, snapshot))

            elif msg_type == 'get_state':
                state = self.data_store.get_current_state()
                await websocket.send(json.dumps({'type': 'init_state', 'data': state}))
                await self.send_system_status(websocket, reason='get_state')

            elif msg_type == 'sim_control':
                action = message.get('action', '')
                ctrl_file = os.path.join(BASE_DIR, 'sim_control.txt')
                try:
                    with open(ctrl_file, 'w') as f:
                        f.write(action)
                    logger.info(f"[sim_control] action={action}")
                except Exception as e:
                    logger.error(f"[sim_control] write error: {e}")

        except Exception as e:
            logger.error(f"Error handling message: {e}")

    def _normalize_learning_rules(self, expected_rules: Dict) -> Dict[str, float]:
        rule_map = {
            'soil_low': 'soil_moisture_low',
            'soil_high': 'soil_moisture_high',
            'temp_warn': 'air_temp_warn',
            'soil_moisture_low': 'soil_moisture_low',
            'soil_moisture_high': 'soil_moisture_high',
            'air_temp_warn': 'air_temp_warn',
        }
        normalized = {}
        for key, value in (expected_rules or {}).items():
            target_key = rule_map.get(key)
            if not target_key:
                continue
            try:
                normalized[target_key] = float(str(value).replace('%', '').replace('°C', '').strip())
            except Exception:
                continue
        return normalized

    async def _do_trigger_learning(self, websocket, dataset=None, expected_rules=None):
        """异步触发学习 Agent"""
        try:
            await websocket.send(json.dumps({'type': 'learning_status', 'data': {'status': 'running', 'message': '学习中...'}}))
            manual_rules = self._normalize_learning_rules(expected_rules or {})
            if manual_rules and self.memory_store:
                await self.memory_store.upsert_care_rules(manual_rules)
            elif self.learning_agent:
                await self.learning_agent._run_learning_cycle()
            now = datetime.now().strftime('%Y-%m-%d %H:%M:%S')
            rules = {}
            if self.memory_store:
                try:
                    rules = await self.memory_store.load_care_rules()
                except Exception:
                    pass
            normalized_rules = self._normalize_learning_rules(rules)
            adjustment_count = len(normalized_rules or manual_rules)
            if self.learning_agent:
                self.learning_agent.last_learn_time = time.time()
                self.learning_agent.last_data_count = len(dataset or [])
                self.learning_agent.last_adjust_count = adjustment_count
            payload = {'type': 'learning_status', 'data': {
                'status': 'done',
                'last_learn_time': now,
                'message': '学习完成',
                'thresholds': normalized_rules,
                'data_count': len(dataset or []),
                'adj_count': adjustment_count,
            }}
            await self.broadcast(payload)
            if normalized_rules:
                await self.broadcast({'type': 'rule_learned', 'data': {
                    'updated_rules': [{'key': k, 'new_value': v} for k, v in normalized_rules.items()],
                    'thresholds': normalized_rules,
                    'timestamp': time.time(),
                }})
        except Exception as e:
            logger.error(f'[Learning] Trigger error: {e}')
            try:
                await websocket.send(json.dumps({'type': 'learning_status', 'data': {'status': 'error', 'message': str(e)}}))
            except Exception:
                pass

    async def _do_rag_search(self, websocket, query: str):
        """异步 RAG 检索"""
        try:
            results = await self.memory_store.search_knowledge(query, top_k=3)
            is_vector = bool(self.memory_store.embedding_ready)
            await websocket.send(json.dumps({
                'type': 'rag_result',
                'data': {'query': query, 'results': results, 'is_vector': is_vector}
            }))
        except Exception as e:
            logger.error(f'[RAG] Search error: {e}')
            await websocket.send(json.dumps({'type': 'rag_result', 'data': {'query': query, 'results': [], 'is_vector': False}}))

    async def _do_load_snapshot(self, websocket, snapshot: str):
        """加载阈值快照"""
        try:
            if snapshot == 'after':
                rules = await self.memory_store.load_care_rules()
            else:
                from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.rule_engine import SOFT_DEFAULTS
                rules = dict(SOFT_DEFAULTS)
            await websocket.send(json.dumps({'type': 'snapshot_loaded', 'data': {'snapshot': snapshot, 'rules': rules}}))
        except Exception as e:
            logger.error(f'[Snapshot] Load error: {e}')
            await websocket.send(json.dumps({'type': 'snapshot_loaded', 'data': {'snapshot': snapshot, 'rules': {}}}))

    async def handle_voice_data(self, websocket, audio_data: bytes):
        """处理语音二进制数据"""
        logger.info(f"Received voice data: {len(audio_data)} bytes")
        
        temp_webm = None
        temp_wav = None
        
        # 尝试转换音频格式 (WebM -> WAV)
        # 浏览器通常发送 WebM/Opus，华为云需要 WAV/PCM/MP3
        try:
            # 使用系统临时文件，避免触发前端刷新
            with tempfile.NamedTemporaryFile(suffix=".webm", delete=False) as f:
                temp_webm = f.name
                f.write(audio_data)
            
            temp_wav = temp_webm + ".wav"
            
            # 检查ffmpeg是否存在
            import shutil
            ffmpeg_path = shutil.which("ffmpeg")
            if not ffmpeg_path:
                # 尝试在当前目录查找
                local_ffmpeg = os.path.join(BASE_DIR, "ffmpeg.exe")
                if os.path.exists(local_ffmpeg):
                    ffmpeg_path = local_ffmpeg
            
            if not ffmpeg_path:
                logger.error("FFmpeg not found! Please install FFmpeg or place ffmpeg.exe in the server directory.")
                await websocket.send(json.dumps({'type': 'error', 'message': '服务器缺少FFmpeg组件，无法处理语音'}))
                return

            # 使用 ffmpeg 转换
            cmd = f'"{ffmpeg_path}" -y -i "{temp_webm}" -ac 1 -ar 16000 "{temp_wav}"'
            
            # 使用 run_in_thread 执行阻塞的 subprocess
            def run_ffmpeg():
                return subprocess.run(cmd, shell=True, capture_output=True, text=True)
            
            process = await run_in_thread(run_ffmpeg)
            
            if process.returncode != 0:
                logger.error(f"FFmpeg failed: {process.stderr}")
                await websocket.send(json.dumps({'type': 'error', 'message': '语音格式转换失败'}))
                return
            
            # 读取转换后的 WAV
            if os.path.exists(temp_wav):
                with open(temp_wav, 'rb') as f:
                    audio_data = f.read()
                logger.info(f"Converted audio to WAV: {len(audio_data)} bytes")
            else:
                logger.error("Audio conversion failed: Output file not found")
                return
                
        except Exception as e:
            logger.error(f"Audio conversion error: {e}")
            return
        finally:
            # 清理临时文件
            if temp_webm and os.path.exists(temp_webm):
                try: os.remove(temp_webm)
                except: pass
            if temp_wav and os.path.exists(temp_wav):
                try: os.remove(temp_wav)
                except: pass
        
        # 1. 语音识别
        text = await run_in_thread(self.huawei_api.speech_to_text, audio_data)
        if not text:
            logger.warning("Speech to text returned empty string")
            try:
                await websocket.send(json.dumps({'type': 'voice_recognized', 'text': '(未识别到语音)'}))
            except:
                pass
            return
            
        # 发送识别结果给前端
        try:
            await websocket.send(json.dumps({'type': 'voice_recognized', 'text': text}))
        except Exception as e:
            logger.error(f"Failed to send recognition result: {e}")
            return
        
        # 2. AI对话
        await self.handle_text_message(websocket, {'text': text}, is_voice=True)

    async def handle_text_message(self, websocket, message: Dict, is_voice=False):
        """处理文本消息"""
        user_text = message.get('text', '')
        if not user_text:
            return
            
        sensor_data = self.data_store.current_sensor
        detection_data = self.data_store.current_detection
        
        try:
            # 调用AI对话
            ai_response = await run_in_thread(self.zhipu_api.chat, user_text, sensor_data, detection_data)
            
            # 保存对话历史
            self.data_store.add_chat(user_text, ai_response)
            
            # 广播AI回复文本
            await self.broadcast({
                'type': 'chat_message',
                'data': {
                    'user': user_text,
                    'ai': ai_response,
                    'timestamp': time.time()
                }
            })
            
            # 如果是语音交互，生成语音回复
            if is_voice:
                output_path = None
                try:
                    # 使用系统临时文件
                    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f:
                        output_path = f.name
                    
                    success = await run_in_thread(self.huawei_api.text_to_speech, ai_response, output_path)
                    
                    if success:
                        # 读取音频文件并发送给前端
                        with open(output_path, 'rb') as f:
                            audio_bytes = f.read()
                            # 发送二进制音频
                            try:
                                await websocket.send(audio_bytes)
                            except websockets.exceptions.ConnectionClosed:
                                logger.warning("WebSocket closed before sending audio")
                                return
                    else:
                        logger.error("Text to speech failed")
                        try:
                            await websocket.send(json.dumps({'type': 'error', 'message': '语音合成失败'}))
                        except:
                            pass
                finally:
                    # 清理文件
                    if output_path and os.path.exists(output_path):
                        try: os.remove(output_path)
                        except: pass

        except Exception as e:
            logger.error(f"Error in handle_text_message: {e}")
            try:
                await websocket.send(json.dumps({'type': 'error', 'message': f'处理消息时出错: {str(e)}'}))
            except:
                pass

    async def play_smart_music(self):
        """根据环境和病虫害情况智能播放音乐"""
        # 如果处于手动模式，不自动播放
        if self.music_manual_mode:
            logger.info("Smart Music skipped (Manual Mode)")
            return

        try:
            sensor = self.data_store.current_sensor
            detection = self.data_store.current_detection
            
            music_file = "calm.mp3" # 默认音乐
            reason = "default"
            loops = 0
            
            # 1. 优先检查病虫害
            if detection and detection.get('count', 0) > 0:
                music_file = "warning.mp3"
                reason = "disease_detected"
                loops = -1 # 循环播放警告
            
            # 2. 检查环境数据 (如果没有病虫害)
            else:
                temp = sensor.get('air_temp', 25)
                humidity = sensor.get('air_humidity', 50)
                
                if temp > 30:
                    music_file = "calm.mp3" # 高温降噪
                    reason = "high_temp"
                elif humidity < 40:
                    music_file = "calm.mp3" # 干燥舒缓 (如果有rain.mp3更好)
                    reason = "low_humidity"
                elif 20 <= temp <= 28 and 50 <= humidity <= 70:
                    music_file = "happy.mp3" # 适宜生长
                    reason = "optimal_growth"
            
            # 播放音乐
            success = self.music_player.play(music_file, loops=loops)
            
            if success:
                logger.info(f"Smart Music: Playing {music_file} due to {reason}")
                await self.broadcast({
                    'type': 'music_status',
                    'data': self.music_player.get_status(),
                    'success': success,
                    'reason': reason
                })
                
        except Exception as e:
            logger.error(f"Failed to play smart music: {e}")
    
    async def handler(self, websocket):
        """WebSocket处理函数"""
        await self.register(websocket)
        try:
            async for message in websocket:
                await self.handle_message(websocket, message)
        except websockets.exceptions.ConnectionClosed:
            logger.info("WebSocket connection closed")
        except Exception as e:
            logger.error(f"WebSocket handler error: {e}")
        finally:
            await self.unregister(websocket)
    
    async def _agent_status_callback(self, node_name, status: str):
        """E4-3: Agent 节点状态广播（逐节点实时更新前端指示灯）"""
        import uuid
        checkpoint_id = str(uuid.uuid4())[:8] if node_name else None
        await self.broadcast({
            "type": "agent_status",
            "data": {"active_node": node_name, "status": status, "checkpoint_id": checkpoint_id},
        })

    async def _on_agent_broadcast(self, result: Dict):
        """将 Agent 结果广播到前端"""
        self._remember_agent_decision(result)
        # result 已经是 payload 字典 {type: ..., data: ...}，直接广播
        if result:
            await self.broadcast(result)

    def _remember_agent_decision(self, result: Dict):
        """缓存最近 Agent 决策，供主页/实验页首次连接时恢复历史。"""
        if not result:
            return
        msg_type = result.get('type', '')
        data = result.get('data') or {}
        decision_type = ''
        label = ''
        text = ''

        if msg_type == 'agent_care_advice':
            decision_type = 'care'
            label = f"🌱 CARE [{data.get('mode') or 'llm'}]"
            text = data.get('advice', '')
        elif msg_type == 'agent_alert':
            decision_type = 'alert'
            severity = data.get('severity', '')
            label = f"🚨 ALERT [{severity}]" if severity else '🚨 ALERT'
            text = data.get('advice') or data.get('message', '')
        elif msg_type == 'agent_fast_action':
            decision_type = 'exec'
            label = '⚡ FAST PATH'
            text = data.get('message', '')
        elif msg_type == 'agent_execution_result':
            decision_type = 'exec'
            label = '🚨 ALERT + ⚡ EXECUTE'
            text = data.get('message') or data.get('execution_summary', '')
        elif msg_type == 'agent_skip':
            decision_type = 'skip'
            label = '⏭ SKIP'
            text = data.get('reason', '')

        if not decision_type or not text:
            return

        timestamp = data.get('timestamp') or time.time()
        self.data_store.add_agent_decision({
            'type': decision_type,
            'text': text,
            'mode': label,
            'time': datetime.fromtimestamp(timestamp).strftime('%H:%M:%S'),
            'eventKey': str(data.get('event_id') or ''),
        })

    async def _on_hardware_command(self, result: Dict):
        """执行硬件指令（写入命令队列，由 TCP 线程转发给设备）"""
        for cmd in result.get("commands", []):
            device = cmd.get("device", "")
            action = cmd.get("action", "")
            if device == "water_pump":
                duration = cmd.get("duration_sec", 0)
                cmd_str = json.dumps({"command": action, "device": device,
                                      "duration": duration})
                self.data_store.command_queue.put(cmd_str)
                logger.info(f"[Agent] Hardware command queued: {cmd_str}")

    async def _on_confirmation_required(self, result: Dict):
        """向前端请求用户确认"""
        await self.broadcast({
            "type": "agent_confirmation_required",
            "data": {
                "confirmation_id": result.get("confirmation_id", ""),
                "message": result.get("message", ""),
                "timestamp": time.time(),
            },
        })

    async def start_websocket_server(self):
        """启动WebSocket服务器"""
        async with websockets.serve(self.handler, Config.WS_HOST, Config.WS_PORT):
            logger.info(f"WebSocket Server started on ws://{Config.WS_HOST}:{Config.WS_PORT}")
            self.loop = asyncio.get_event_loop()

            # E3: 初始化记忆存储连接
            if self.memory_store:
                await self.memory_store.connect()
                from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.rule_engine import SOFT_DEFAULTS
                await self.memory_store.upsert_care_rules(SOFT_DEFAULTS)
                await self.memory_store.ensure_knowledge_entries()
                await self.send_system_status(reason="startup")

            # 启动 Agent Bridge 任务
            if self.agent_bridge and self.agent_system:
                asyncio.ensure_future(
                    self.agent_bridge.start_event_consumer(self.agent_system)
                )
                asyncio.ensure_future(
                    self.agent_bridge.start_result_consumer(
                        on_hardware_command=self._on_hardware_command,
                        on_broadcast=self._on_agent_broadcast,
                        on_confirmation_required=self._on_confirmation_required,
                    )
                )
                # E5-2: 启动 Learning Agent 定时任务
                if self.learning_agent:
                    asyncio.ensure_future(self.learning_agent.start())
                logger.info("[Agent] Bridge tasks started")

            await self._stop_event.wait()
            await self._shutdown()

class TCPServer:
    """TCP服务器"""
    def __init__(self, data_store: DataStore, ws_server: WebSocketServer):
        self.data_store = data_store
        self.ws_server = ws_server
        self.running = False
        self.server_socket = None
    
    def start(self):
        """启动TCP服务器"""
        self.server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.server_socket.bind((Config.TCP_HOST, Config.TCP_PORT))
        self.server_socket.listen(5)
        self.server_socket.settimeout(1.0)
        
        self.running = True
        logger.info(f"TCP Server started on {Config.TCP_HOST}:{Config.TCP_PORT}")
        
        try:
            while self.running:
                try:
                    client_socket, addr = self.server_socket.accept()
                except socket.timeout:
                    continue

                logger.info(f"TCP Client connected: {addr}")

                thread = threading.Thread(
                    target=self.handle_client,
                    args=(client_socket, addr),
                    daemon=True
                )
                thread.start()
        except KeyboardInterrupt:
            logger.info("TCP Server stopping...")
        except Exception as e:
            logger.error(f"TCP Server error: {e}")
        finally:
            if self.server_socket:
                self.server_socket.close()
                self.server_socket = None

    def stop(self):
        self.running = False
        if self.server_socket:
            try:
                self.server_socket.close()
            except Exception:
                pass
            self.server_socket = None
    
    def handle_client(self, client_socket, addr):
        """处理客户端连接"""
        try:
            client_socket.settimeout(30.0)
            
            # 预读1个字节来判断协议
            try:
                first_byte = client_socket.recv(1, socket.MSG_PEEK)
            except Exception:
                return

            if not first_byte:
                return

            if first_byte == b'{':
                self.handle_json_stream(client_socket, addr)
            else:
                self.handle_rk3588_stream(client_socket, addr)
        except Exception as e:
            logger.error(f"Error dispatching client {addr}: {e}")
            client_socket.close()

    def handle_json_stream(self, client_socket, addr):
        """处理纯JSON流 (Hi3861)"""
        try:
            client_socket.settimeout(1.0) # 设置短超时以便检查命令队列
            buffer = ""
            while self.running:
                # 1. 检查是否有命令需要发送
                try:
                    while not self.data_store.command_queue.empty():
                        cmd = self.data_store.command_queue.get_nowait()
                        logger.info(f"Sending command to {addr}: {cmd}")
                        client_socket.send(cmd.encode('utf-8'))
                except Exception as e:
                    logger.error(f"Error sending command: {e}")

                # 2. 接收数据
                try:
                    chunk = client_socket.recv(1024)
                    if not chunk:
                        break
                    
                    buffer += chunk.decode('utf-8', errors='ignore')
                    
                    # 简单的JSON提取逻辑
                    while '{' in buffer:
                        start = buffer.find('{')
                        if start == -1:
                            break
                            
                        # 寻找匹配的右括号
                        brace_count = 0
                        end = -1
                        for i in range(start, len(buffer)):
                            if buffer[i] == '{':
                                brace_count += 1
                            elif buffer[i] == '}':
                                brace_count -= 1
                                if brace_count == 0:
                                    end = i
                                    break
                        
                        if end != -1:
                            json_str = buffer[start:end+1]
                            self.process_json_data(json_str.encode('utf-8'), addr)
                            buffer = buffer[end+1:]
                        else:
                            # JSON不完整，等待更多数据
                            break
                except socket.timeout:
                    continue
                except Exception as e:
                    logger.error(f"Error receiving data: {e}")
                    break
                            
        except Exception as e:
            logger.error(f"Error in JSON stream {addr}: {e}")
        finally:
            client_socket.close()
            logger.info(f"Client disconnected: {addr}")

    def handle_rk3588_stream(self, client_socket, addr):
        """处理RK3588协议流"""
        try:
            client_socket.settimeout(30.0)
            
            # 接收数据包
            # RK3588发送格式: [4字节长度][4字节类型] + [4字节长度][数据]
            # 实际上C++的tcp_send_data函数会在每次发送前加一个长度头
            # 所以我们需要按照 [Length][Payload] 的格式来读取
            
            def recv_packet():
                """读取一个完整的数据包"""
                # 读取4字节长度
                len_bytes = self.recv_exact(client_socket, 4)
                if not len_bytes:
                    return None
                length = struct.unpack('!I', len_bytes)[0]
                
                # 读取Payload
                payload = self.recv_exact(client_socket, length)
                return payload

            while True:
                # 1. 读取类型包 [Length=4][Type]
                type_payload = recv_packet()
                if not type_payload:
                    break
                
                if len(type_payload) != 4:
                    logger.warning(f"Invalid type payload length: {len(type_payload)}")
                    continue
                    
                data_type = struct.unpack('!I', type_payload)[0]
                
                # 2. 读取长度包 [Length=4][DataLen] (这是C++代码中显式发送的长度)
                # 注意：这个包本身也有一个由tcp_send_data添加的长度头
                len_payload = recv_packet()
                if not len_payload:
                    break
                
                # 3. 读取数据包 [Length=DataLen][Data]
                # 这里的Length就是DataLen，所以我们直接读取这个包就是数据了
                data = recv_packet()
                if not data:
                    break
                
                # 处理不同类型的数据
                if data_type == 1:  # JSON数据
                    self.process_json_data(data, addr)
                elif data_type == 2:  # 图片数据
                    self.process_image_data(data, addr)
                else:
                    logger.warning(f"Unknown data type: {data_type}")
            
            # 发送响应
            response = json.dumps({"status": "ok", "message": "Data received"})
            client_socket.send(response.encode())
            
        except socket.timeout:
            logger.warning(f"Client timeout: {addr}")
        except Exception as e:
            logger.error(f"Error handling client {addr}: {e}")
        finally:
            client_socket.close()
            logger.info(f"TCP Client disconnected: {addr}")
    
    def recv_exact(self, sock, length):
        """接收指定长度的数据"""
        data = b''
        while len(data) < length:
            try:
                chunk = sock.recv(length - len(data))
                if not chunk:
                    return None
                data += chunk
            except socket.timeout:
                break
            except Exception as e:
                logger.error(f"Error receiving data: {e}")
                return None
        return data
    
    def process_json_data(self, data: bytes, addr):
        """处理JSON数据"""
        try:
            json_str = data.decode('utf-8')
            logger.info(f"Raw JSON received: {json_str}")
            
            json_data = json.loads(json_str)
            
            data_type = json_data.get('type')
            
            # 自动推断类型 (修复RK3588不发送type的问题)
            if not data_type:
                if 'detections' in json_data or 'count' in json_data:
                    data_type = 'detection_result'
                    logger.info("Inferred type: detection_result")
                elif 'soil_moisture' in json_data or 'air_temp' in json_data:
                    data_type = 'sensor'
                    logger.info("Inferred type: sensor")
            
            if data_type == 'sensor':
                # Hi3861传感器数据
                sensor_data = json_data.get('data', {})
                # 如果data字段不存在，可能整个json就是数据
                if not sensor_data and 'soil_moisture' in json_data:
                    sensor_data = json_data
                    
                self.data_store.update_sensor(sensor_data)
                
                # 推送到WebSocket客户端
                if self.ws_server.loop and self.ws_server.loop.is_running():
                    asyncio.run_coroutine_threadsafe(
                        self.ws_server.broadcast({
                            'type': 'sensor_update',
                            'data': sensor_data,
                            'from': str(addr)
                        }),
                        self.ws_server.loop
                    )
                    # 通知 Agent Bridge
                    if self.ws_server.agent_bridge:
                        self.ws_server.agent_bridge.publish_event_threadsafe(
                            self.ws_server.loop, 'sensor_update', sensor_data
                        )
                    # E3-2: 写入传感器历史记录
                    if self.ws_server.memory_store:
                        asyncio.run_coroutine_threadsafe(
                            self.ws_server.memory_store.insert_sensor_record(
                                'default', sensor_data
                            ),
                            self.ws_server.loop,
                        )
                
            elif data_type == 'detection_result':
                # RK3588检测数据
                # 兼容不同的JSON结构
                detection_json = json_data.get('detection_data', json_data)
                location_id = json_data.get('location_id', 'unknown')
                
                # 保存检测数据
                self.data_store.current_detection_json = detection_json
                self.data_store.current_location_id = location_id
                
                count = detection_json.get('count', 0)
                logger.info(f"Received detection from location {location_id}: {count} objects")
                
                # 空检测（无病害场景）直接广播，不等待图片
                if count == 0:
                    empty_detection = {
                        'location_id': location_id,
                        'count': 0,
                        'detections': [],
                        'event_id': detection_json.get('event_id', ''),
                        'scenario': detection_json.get('scenario', json_data.get('scenario', '')),
                        'scene_desc': detection_json.get('scene_desc', json_data.get('scene_desc', '')),
                        'image_base64': '',
                        'timestamp': time.time()
                    }
                    if self.ws_server.loop and self.ws_server.loop.is_running():
                        asyncio.run_coroutine_threadsafe(
                            self.ws_server.broadcast({
                                'type': 'detection_update',
                                'data': empty_detection,
                            }),
                            self.ws_server.loop
                        )
                        if self.ws_server.agent_bridge:
                            self.ws_server.agent_bridge.publish_event_threadsafe(
                                self.ws_server.loop, 'detection_update', empty_detection
                            )
                
            else:
                logger.warning(f"Unknown JSON type: {data_type}")
                
        except json.JSONDecodeError as e:
            logger.error(f"JSON decode error: {e}")
        except Exception as e:
            logger.error(f"Error processing JSON data: {e}")
    
    def process_image_data(self, data: bytes, addr):
        """处理图片数据"""
        try:
            # 保存图片
            timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
            location_id = getattr(self.data_store, 'current_location_id', 'unknown')
            image_filename = f"detection_{location_id}_{timestamp}.jpg"
            image_path = os.path.join(Config.IMAGES_DIR, image_filename)
            
            # [重要修复] 停止写入文件，防止触发前端开发服务器(Live Server)的自动刷新
            # with open(image_path, 'wb') as f:
            #     f.write(data)
            
            # logger.info(f"Saved detection image: {image_filename} ({len(data)} bytes)")
            
            # 获取对应的检测JSON数据
            detection_json = getattr(self.data_store, 'current_detection_json', {})
            
            # 读取图片并转换为Base64
            image_base64 = base64.b64encode(data).decode('utf-8')
            
            # 更新数据存储
            detection_data = {
                'location_id': location_id,
                'count': detection_json.get('count', 0),
                'detections': detection_json.get('detections', []),
                'event_id': detection_json.get('event_id', ''),
                'scenario': detection_json.get('scenario', ''),
                'scene_desc': detection_json.get('scene_desc', ''),
                'disease_type': detection_json.get('disease_type', ''),
                'confidence': detection_json.get('confidence', 0),
                'image_path': image_filename,
                'image_base64': image_base64, # 添加Base64数据
                'timestamp': time.time()
            }
            
            self.data_store.update_detection(detection_data, image_filename)
            
            # 推送到WebSocket客户端
            if self.ws_server.loop and self.ws_server.loop.is_running():
                asyncio.run_coroutine_threadsafe(
                    self.ws_server.broadcast({
                        'type': 'detection_update',
                        'data': detection_data,
                        'from': str(addr)
                    }),
                    self.ws_server.loop
                )
                # 通知 Agent Bridge
                if self.ws_server.agent_bridge:
                    self.ws_server.agent_bridge.publish_event_threadsafe(
                        self.ws_server.loop, 'detection_update', detection_data
                    )
            
            # 智能播放音乐 (结合环境和病虫害)
            if self.ws_server.loop and self.ws_server.loop.is_running():
                asyncio.run_coroutine_threadsafe(
                    self.ws_server.play_smart_music(),
                    self.ws_server.loop
                )
            
        except Exception as e:
            logger.error(f"Error processing image data: {e}")


def _sleep_with_stop(stop_event, seconds: float):
    end_time = time.time() + seconds
    while time.time() < end_time:
        if stop_event.is_set():
            return
        time.sleep(0.2)


# 模拟场景轮转表：确保 care/fast_path/skip 等各种 Agent 路径都能被触发
_SIM_SCENARIOS = [
    ("normal",    (55, 70), (22, 28)),   # 正常 → skip
    ("care_dry",  (20, 40), (22, 28)),   # 土壤偏干 → care_agent
    ("care_hot",  (55, 70), (33, 38)),   # 温度偏高 → care_agent
    ("fast_path", (3,   9), (22, 28)),   # 土壤极干 → fast_path
    ("normal",    (55, 70), (22, 28)),   # 正常 → skip
    ("care_dry",  (25, 44), (22, 28)),   # 土壤偏干 → care_agent
]
_sim_scenario_idx = 0


def run_simulation(data_store, ws_server, stop_event):
    global _sim_scenario_idx
    logger.info("Starting simulation thread...")
    while not stop_event.is_set():
        try:
            # 按场景轮转生成数据，确保各 Agent 路径都能被触发
            name, soil_range, temp_range = _SIM_SCENARIOS[_sim_scenario_idx % len(_SIM_SCENARIOS)]
            _sim_scenario_idx += 1

            sim_data = {
                'soil_moisture': round(random.uniform(*soil_range), 1),
                'air_temp': round(random.uniform(*temp_range), 1),
                'air_humidity': round(random.uniform(40, 70), 1),
                'light_intensity': random.randint(150, 900),
                'watering': False,
            }
            logger.info(f"[simulation] scenario={name} soil={sim_data['soil_moisture']} temp={sim_data['air_temp']}")

            data_store.update_sensor(sim_data)

            if ws_server.loop and ws_server.loop.is_running():
                asyncio.run_coroutine_threadsafe(
                    ws_server.broadcast({
                        'type': 'sensor_update',
                        'data': sim_data,
                        'from': 'simulation'
                    }),
                    ws_server.loop
                )
                # ★ 关键修复：通知 AgentBridge，让 LangGraph Agent 参与决策
                if ws_server.agent_bridge:
                    ws_server.agent_bridge.publish_event_threadsafe(
                        ws_server.loop, 'sensor_update', sim_data
                    )

            _sleep_with_stop(stop_event, Config.SIM_SENSOR_INTERVAL)
        except Exception as e:
            logger.error(f"Simulation error: {e}")
            _sleep_with_stop(stop_event, Config.SIM_SENSOR_INTERVAL)

def run_websocket_server(ws_server):
    loop = asyncio.new_event_loop()
    asyncio.set_event_loop(loop)
    try:
        loop.run_until_complete(ws_server.start_websocket_server())
    except Exception as e:
        logger.error(f"WebSocket server error: {e}")
    finally:
        loop.close()

def main():
    logger.info("=" * 60)
    logger.info("  Smart Plant System - Server (ZhipuAI + Voice)")
    logger.info("=" * 60)
    stop_event = threading.Event()

    data_store = DataStore()
    music_player = MusicPlayer()
    ws_server = WebSocketServer(data_store, music_player)

    # 启动WebSocket
    ws_thread = threading.Thread(target=run_websocket_server, args=(ws_server,), daemon=True)
    ws_thread.start()
    
    # 启动模拟数据
    if Config.ENABLE_SIMULATION:
        sim_thread = threading.Thread(
            target=run_simulation,
            args=(data_store, ws_server, stop_event),
            daemon=True
        )
        sim_thread.start()
    
    time.sleep(2)
    
    # 启动TCP
    tcp_server = TCPServer(data_store, ws_server)

    def _handle_shutdown(_sig=None, _frame=None):
        if stop_event.is_set():
            return
        logger.info("Server shutting down...")
        stop_event.set()
        tcp_server.stop()
        ws_server.stop()

    signal.signal(signal.SIGINT, _handle_shutdown)
    if hasattr(signal, "SIGTERM"):
        signal.signal(signal.SIGTERM, _handle_shutdown)

    try:
        tcp_server.start()
    except KeyboardInterrupt:
        _handle_shutdown()
    except Exception as e:
        logger.error(f"Server error: {e}")

    ws_thread.join(timeout=5)

if __name__ == "__main__":
    main()