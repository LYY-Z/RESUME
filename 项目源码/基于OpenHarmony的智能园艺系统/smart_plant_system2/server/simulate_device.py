"""
智慧植物系统 - 单路模拟器 v2.0 (预设场景循环版)
连接到新系统 TCP:5000，每30秒切换一个典型场景循环发送

场景列表 (12个)：
  正常生长周期 / 极端干旱 / 过湿 / 高温 / 低温 /
  光照过强 / 光照不足 / 白粉病爆发 / 黑斑病 / 炭疽病 / 红蜘蛛病 / 蚜虫病

协议：
  传感器数据 → 纯 JSON 文本流（Hi3861 协议，首字节='{'）
  检测数据   → RK3588 二进制协议（大端序 length-prefixed packets）
"""
import socket
import json
import time
import random
import struct
import threading
import os

SERVER_IP   = os.getenv("SIM_SERVER_IP",   "127.0.0.1")
SERVER_PORT = int(os.getenv("SIM_SERVER_PORT",  "5000"))
SCENE_INTERVAL = float(os.getenv("SIM_SCENE_INTERVAL", "10"))  # 30秒切换

BASE_DIR  = os.path.dirname(os.path.abspath(__file__))
IMAGE_DIR = os.path.abspath(os.path.join(BASE_DIR, "..", "plant_disease_image"))
STOP_EVENT = threading.Event()

# ── 图片范围定义 ─────────────────────────────────────────────
DISEASE_IMAGE_RANGES = {
    "powdery_mildew": list(range(1,  26)),
    "black_spot":     list(range(31, 56)),
    "anthracnose":    list(range(61, 86)),
    "red_spider":     list(range(91, 116)),
    "aphid":          list(range(121, 146)),
}

DISEASE_NAMES_ZH = {
    "powdery_mildew": "白粉病",
    "black_spot":     "黑斑病",
    "anthracnose":    "炭疽病",
    "red_spider":     "红蜘蛛病",
    "aphid":          "蚜虫病",
}

# ── 预设场景定义 ──────────────────────────────────────────────
SCENARIOS = [
    {"name": "正常生长周期", "desc": "植物处于健康生长状态，传感器数据正常", "color": "#33ff66",
     "sensor": {"soil_moisture": 45, "air_temp": 26.0, "air_humidity": 65.0, "light_intensity": 800, "watering": False},
     "disease": None},
    {"name": "极端干旱",     "desc": "土壤湿度极低，植物面临严重缺水胁迫", "color": "#ff6633",
     "sensor": {"soil_moisture": 5,  "air_temp": 32.0, "air_humidity": 30.0, "light_intensity": 900, "watering": False},
     "disease": None},
    {"name": "过湿状态",     "desc": "土壤湿度过高，可能导致根部腐烂", "color": "#3388ff",
     "sensor": {"soil_moisture": 85, "air_temp": 24.0, "air_humidity": 80.0, "light_intensity": 400, "watering": False},
     "disease": None},
    {"name": "高温胁迫",     "desc": "温度过高，超出植物适宜生长范围", "color": "#ff3333",
     "sensor": {"soil_moisture": 40, "air_temp": 38.0, "air_humidity": 45.0, "light_intensity": 950, "watering": False},
     "disease": None},
    {"name": "低温寒冷",     "desc": "温度过低，植物可能受到冻伤", "color": "#00ccff",
     "sensor": {"soil_moisture": 50, "air_temp": 12.0, "air_humidity": 70.0, "light_intensity": 300, "watering": False},
     "disease": None},
    {"name": "光照过强",     "desc": "光照强度超过1000Lux，叶片可能灼伤", "color": "#ffcc00",
     "sensor": {"soil_moisture": 35, "air_temp": 30.0, "air_humidity": 55.0, "light_intensity": 1200, "watering": False},
     "disease": None},
    {"name": "光照不足",     "desc": "光照严重不足，影响光合作用", "color": "#8888aa",
     "sensor": {"soil_moisture": 42, "air_temp": 22.0, "air_humidity": 68.0, "light_intensity": 50, "watering": False},
     "disease": None},
    {"name": "白粉病爆发",   "desc": "检测到白粉病，置信度0.92，需紧急处理", "color": "#cc88ff",
     "sensor": {"soil_moisture": 48, "air_temp": 24.0, "air_humidity": 78.0, "light_intensity": 600, "watering": False},
     "disease": {"class": "powdery_mildew", "confidence": 0.92}},
    {"name": "黑斑病",       "desc": "检测到黑斑病，置信度0.85，建议及时治疗", "color": "#cc5533",
     "sensor": {"soil_moisture": 50, "air_temp": 26.0, "air_humidity": 75.0, "light_intensity": 650, "watering": False},
     "disease": {"class": "black_spot", "confidence": 0.85}},
    {"name": "炭疽病",       "desc": "检测到炭疽病，置信度0.88，发现病斑", "color": "#aa6633",
     "sensor": {"soil_moisture": 45, "air_temp": 25.0, "air_humidity": 72.0, "light_intensity": 700, "watering": False},
     "disease": {"class": "anthracnose", "confidence": 0.88}},
    {"name": "红蜘蛛病",     "desc": "检测到红蜘蛛，置信度0.79，叶片受到虫害", "color": "#ff5555",
     "sensor": {"soil_moisture": 40, "air_temp": 28.0, "air_humidity": 50.0, "light_intensity": 900, "watering": False},
     "disease": {"class": "red_spider", "confidence": 0.79}},
    {"name": "蚜虫病",       "desc": "检测到蚜虫，置信度0.83，需立即防治", "color": "#aaff44",
     "sensor": {"soil_moisture": 55, "air_temp": 22.0, "air_humidity": 68.0, "light_intensity": 500, "watering": False},
     "disease": {"class": "aphid", "confidence": 0.83}},
]

# ── 共享状态 ──────────────────────────────────────────────────
_current_scenario_idx = [0]


def _sleep_with_stop(seconds: float) -> None:
    end_time = time.time() + seconds
    while time.time() < end_time:
        if STOP_EVENT.is_set():
            return
        time.sleep(0.2)


def _connect_with_retry(label: str) -> "socket.socket | None":
    while not STOP_EVENT.is_set():
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            s.settimeout(5.0)
            s.connect((SERVER_IP, SERVER_PORT))
            s.settimeout(None)
            print(f"[{label}] 已连接 {SERVER_IP}:{SERVER_PORT}")
            return s
        except (ConnectionRefusedError, OSError) as e:
            print(f"[{label}] 连接失败: {e}，5秒后重试...")
            _sleep_with_stop(5)
    return None


def _send_json_stream(sock: socket.socket, payload: dict) -> None:
    """Hi3861协议：纯JSON文本（首字节='{'，服务器识别为JSON流）"""
    data = json.dumps(payload, ensure_ascii=False).encode("utf-8") + b"\n"
    sock.sendall(data)


def _send_rk3588_packet(sock: socket.socket, payload: bytes) -> None:
    sock.sendall(struct.pack("!I", len(payload)) + payload)


def _send_rk3588_message(sock: socket.socket, data_type: int, data_bytes: bytes) -> None:
    _send_rk3588_packet(sock, struct.pack("!I", data_type))
    _send_rk3588_packet(sock, struct.pack("!I", len(data_bytes)))
    _send_rk3588_packet(sock, data_bytes)


def _load_disease_images() -> dict:
    images = {}
    if not os.path.isdir(IMAGE_DIR):
        print(f"[img] 图片目录不存在: {IMAGE_DIR}")
        return images
    for disease, ranges in DISEASE_IMAGE_RANGES.items():
        disease_imgs = []
        for idx in ranges:
            path = os.path.join(IMAGE_DIR, f"p{idx}.jpg")
            if os.path.isfile(path):
                disease_imgs.append((path, idx))
        images[disease] = disease_imgs
        print(f"[img] {DISEASE_NAMES_ZH[disease]}: {len(disease_imgs)}张")
    return images


def scene_cycle_thread() -> None:
    """每隔 SCENE_INTERVAL 秒切换到下一个场景"""
    _sleep_with_stop(SCENE_INTERVAL)
    while not STOP_EVENT.is_set():
        _current_scenario_idx[0] = (_current_scenario_idx[0] + 1) % len(SCENARIOS)
        sc = SCENARIOS[_current_scenario_idx[0]]
        print(f"\n{'='*55}")
        print(f"[场景切换] → {sc['name']}")
        print(f"  描述: {sc['desc']}")
        print(f"{'='*55}\n")
        _sleep_with_stop(SCENE_INTERVAL)


def simulate_sensor_stream() -> None:
    while not STOP_EVENT.is_set():
        sock = _connect_with_retry("sensor")
        if not sock:
            break
        try:
            while not STOP_EVENT.is_set():
                sc = SCENARIOS[_current_scenario_idx[0]]
                payload = {
                    "type": "sensor",
                    "data": dict(sc["sensor"], scenario=sc["name"], scene_desc=sc["desc"]),
                }
                _send_json_stream(sock, payload)
                print(f"[sensor] {sc['name']} | soil={sc['sensor']['soil_moisture']}% "
                      f"T={sc['sensor']['air_temp']}°C L={sc['sensor']['light_intensity']}Lux")
                _sleep_with_stop(SCENE_INTERVAL)
        except Exception as e:
            print(f"[sensor] 错误: {e}")
            _sleep_with_stop(5)
        finally:
            try: sock.close()
            except: pass


def simulate_detection_stream(disease_images: dict) -> None:
    while not STOP_EVENT.is_set():
        sock = _connect_with_retry("detection")
        if not sock:
            break
        try:
            while not STOP_EVENT.is_set():
                sc = SCENARIOS[_current_scenario_idx[0]]
                if sc["disease"] and disease_images:
                    dis_cls = sc["disease"]["class"]
                    conf    = sc["disease"]["confidence"]
                    imgs    = disease_images.get(dis_cls, [])
                    if imgs:
                        img_path, img_idx = random.choice(imgs)
                        with open(img_path, "rb") as f:
                            image_bytes = f.read()
                        det_payload = {
                            "type": "detection_result",
                            "location_id": "sim-001",
                            "detection_data": {
                                "count": 1,
                                "detections": [{
                                    "class": dis_cls,
                                    "confidence": round(conf + random.uniform(-0.03, 0.03), 2),
                                    "bbox": [50, 50, 200, 200],
                                }],
                                "image_ref": f"p{img_idx}",
                            },
                            "scenario": sc["name"],
                        }
                        _send_rk3588_message(sock, 1, json.dumps(det_payload).encode("utf-8"))
                        _send_rk3588_message(sock, 2, image_bytes)
                        print(f"[detection] {sc['name']} | {DISEASE_NAMES_ZH.get(dis_cls, dis_cls)} "
                              f"conf={conf:.2f} img=p{img_idx}")
                _sleep_with_stop(SCENE_INTERVAL)
        except Exception as e:
            print(f"[detection] 错误: {e}")
            _sleep_with_stop(5)
        finally:
            try: sock.close()
            except: pass


def main() -> None:
    print("=" * 60)
    print("  智慧植物系统 - 单路模拟器 v2.0 (预设场景循环)")
    print(f"  目标服务器: {SERVER_IP}:{SERVER_PORT}")
    print(f"  场景切换间隔: {SCENE_INTERVAL}s  共{len(SCENARIOS)}个场景")
    print("=" * 60)
    for i, sc in enumerate(SCENARIOS):
        print(f"  [{i+1:2d}] {sc['name']:12s} {sc['desc']}")
    print()

    disease_images = _load_disease_images()

    threads = [
        threading.Thread(target=scene_cycle_thread, daemon=True, name="scene-cycle"),
        threading.Thread(target=simulate_sensor_stream, daemon=True, name="sensor"),
        threading.Thread(target=simulate_detection_stream, args=(disease_images,), daemon=True, name="detection"),
    ]
    for t in threads:
        t.start()

    try:
        while any(t.is_alive() for t in threads):
            time.sleep(0.5)
    except KeyboardInterrupt:
        print("\n[main] 收到 Ctrl+C，正在停止...")
        STOP_EVENT.set()
        for t in threads:
            t.join(timeout=3)
        print("[main] 模拟器已停止")


if __name__ == "__main__":
    main()
