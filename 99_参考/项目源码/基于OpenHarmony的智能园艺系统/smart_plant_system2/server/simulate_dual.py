"""
智慧植物系统 - 双路模拟器 v2.0 (预设场景循环版)
同时向新系统(TCP:5000)和旧系统(TCP:5001)发送完全相同的预设场景数据

场景数据每30秒循环切换，包含12种典型场景，数据连续合理。
同一份传感器+病虫害数据同时发送到两套系统，用于对比实验。
"""
import socket
import json
import time
import random
import struct
import threading
import os

NEW_HOST     = os.getenv("SIM_NEW_HOST",     "127.0.0.1")
OLD_HOST     = os.getenv("SIM_OLD_HOST",     "127.0.0.1")
NEW_TCP_PORT = int(os.getenv("SIM_NEW_TCP_PORT", "5000"))
OLD_TCP_PORT = int(os.getenv("SIM_OLD_TCP_PORT", "5001"))
SCENE_INTERVAL = float(os.getenv("SIM_SCENE_INTERVAL", "30"))

BASE_DIR  = os.path.dirname(os.path.abspath(__file__))
IMAGE_DIR = os.path.abspath(os.path.join(BASE_DIR, "..", "plant_disease_image"))
STOP_EVENT = threading.Event()
SIM_CONTROL_FILE = os.path.join(BASE_DIR, 'sim_control.txt')

# ── 图片范围 ─────────────────────────────────────────────────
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

# ── 预设场景 ──────────────────────────────────────────────────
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
_current_event_id = [f"evt-{int(time.time())}"]
_scenario_lock = threading.Lock()


def _make_event_id() -> str:
    return f"evt-{int(time.time() * 1000)}"


def _is_paused() -> bool:
    """检查 sim_control.txt 文件中是否为 pause 状态"""
    try:
        if os.path.isfile(SIM_CONTROL_FILE):
            with open(SIM_CONTROL_FILE) as f:
                return f.read().strip() == 'pause'
    except Exception:
        pass
    return False


def _sleep_with_stop(seconds: float) -> None:
    end_time = time.time() + seconds
    while time.time() < end_time:
        if STOP_EVENT.is_set():
            return
        if _is_paused():
            time.sleep(0.2)
            end_time = time.time() + 0.2  # 暂停时重置计时
        else:
            time.sleep(0.2)


def _connect_with_retry(label: str, host: str, port: int) -> "socket.socket | None":
    while not STOP_EVENT.is_set():
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            s.settimeout(5.0)
            s.connect((host, port))
            s.settimeout(None)
            print(f"[{label}] 已连接 {host}:{port}")
            return s
        except (ConnectionRefusedError, OSError) as e:
            print(f"[{label}] 连接失败: {e}，5秒后重试...")
            _sleep_with_stop(5)
    return None


def _send_json_stream(sock: socket.socket, payload: dict) -> None:
    """Hi3861协议：纯JSON文本，首字节必须是'{'"""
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
    """每隔 SCENE_INTERVAL 秒切换场景"""
    _sleep_with_stop(SCENE_INTERVAL)
    while not STOP_EVENT.is_set():
        with _scenario_lock:
            _current_scenario_idx[0] = (_current_scenario_idx[0] + 1) % len(SCENARIOS)
            _current_event_id[0] = _make_event_id()
            sc = SCENARIOS[_current_scenario_idx[0]]
        print(f"\n{'='*60}")
        print(f"[场景切换] → {sc['name']}  {sc['desc']}")
        print(f"{'='*60}\n")
        _sleep_with_stop(SCENE_INTERVAL)


def _send_sensor_once(label: str, host: str, port: int, sc: dict, event_id: str) -> bool:
    sock = _connect_with_retry(label, host, port)
    if not sock:
        return False
    try:
        payload = {
            "type": "sensor",
            "data": dict(sc["sensor"], scenario=sc["name"], scene_desc=sc["desc"], event_id=event_id),
        }
        _send_json_stream(sock, payload)
        print(f"[{label}] {sc['name']} | soil={sc['sensor']['soil_moisture']}% T={sc['sensor']['air_temp']}°C")
        return True
    except Exception as e:
        print(f"[{label}] 传感器发送错误: {e}")
        return False
    finally:
        try:
            sock.close()
        except Exception:
            pass


def _send_detection_once(label: str, host: str, port: int, sc: dict, event_id: str, disease_images: dict) -> bool:
    sock = _connect_with_retry(label, host, port)
    if not sock:
        return False
    try:
        if sc["disease"] and disease_images:
            dis_cls = sc["disease"]["class"]
            conf = sc["disease"]["confidence"]
            imgs = disease_images.get(dis_cls, [])
            if not imgs:
                print(f"[{label}] 缺少 {dis_cls} 图片，跳过检测发送")
                return False
            img_path, img_idx = random.choice(imgs)
            with open(img_path, "rb") as f:
                image_bytes = f.read()
            det_payload = {
                "type": "detection_result",
                "location_id": "sim-dual",
                "detection_data": {
                    "count": 1,
                    "event_id": event_id,
                    "scenario": sc["name"],
                    "scene_desc": sc["desc"],
                    "disease_type": dis_cls,
                    "confidence": conf,
                    "detections": [{
                        "class": dis_cls,
                        "confidence": round(conf + random.uniform(-0.03, 0.03), 2),
                        "bbox": [50, 50, 200, 200],
                    }],
                },
            }
            _send_rk3588_message(sock, 1, json.dumps(det_payload).encode("utf-8"))
            _send_rk3588_message(sock, 2, image_bytes)
            print(f"[{label}] {sc['name']} | {DISEASE_NAMES_ZH.get(dis_cls, dis_cls)} conf={conf:.2f} img=p{img_idx}")
        else:
            healthy_payload = {
                "type": "detection_result",
                "location_id": "sim-dual",
                "detection_data": {
                    "count": 0,
                    "event_id": event_id,
                    "scenario": sc["name"],
                    "scene_desc": sc["desc"],
                    "detections": [],
                },
            }
            _send_rk3588_message(sock, 1, json.dumps(healthy_payload).encode("utf-8"))
            print(f"[{label}] {sc['name']} | 健康（无病害）")
        return True
    except Exception as e:
        print(f"[{label}] 检测发送错误: {e}")
        return False
    finally:
        try:
            sock.close()
        except Exception:
            pass


def stream_scene_to_server(label_prefix: str, host: str, port: int, disease_images: dict) -> None:
    """按 event_id 统一发送 sensor + detection，避免新旧系统与两类输入各自漂移。"""
    last_sent_event_id = None
    while not STOP_EVENT.is_set():
        with _scenario_lock:
            sc = SCENARIOS[_current_scenario_idx[0]]
            event_id = _current_event_id[0]

        if event_id == last_sent_event_id:
            _sleep_with_stop(0.2)
            continue

        sensor_ok = _send_sensor_once(f"{label_prefix}/sensor", host, port, sc, event_id)
        detect_ok = _send_detection_once(f"{label_prefix}/detect", host, port, sc, event_id, disease_images)
        if sensor_ok and detect_ok:
            last_sent_event_id = event_id
        else:
            _sleep_with_stop(1.0)


def sensor_stream_to(label: str, host: str, port: int) -> None:
    """向指定服务器发送传感器数据（JSON流协议）"""
    while not STOP_EVENT.is_set():
        sock = _connect_with_retry(label, host, port)
        if not sock:
            break
        try:
            while not STOP_EVENT.is_set():
                with _scenario_lock:
                    sc = SCENARIOS[_current_scenario_idx[0]]
                    event_id = _current_event_id[0]
                payload = {
                    "type": "sensor",
                    "data": dict(sc["sensor"], scenario=sc["name"], scene_desc=sc["desc"], event_id=event_id),
                }
                _send_json_stream(sock, payload)
                print(f"[{label}] {sc['name']} | soil={sc['sensor']['soil_moisture']}%"
                      f" T={sc['sensor']['air_temp']}°C")
                _sleep_with_stop(SCENE_INTERVAL)
        except Exception as e:
            print(f"[{label}] 错误: {e}")
            _sleep_with_stop(5)
        finally:
            try: sock.close()
            except: pass


def detection_stream_to(label: str, host: str, port: int, disease_images: dict) -> None:
    """向指定服务器发送检测数据（RK3588协议）
    
    每次发送都新建 TCP 连接并在发送完毕后立即关闭，避免持久连接在大图场景下触发
    WinError 10053 连接中止错误，同时保证传感器与检测线程的同步节奏。
    无病害场景发送 count=0 的空检测包，让前端及时清除病害显示。
    """
    while not STOP_EVENT.is_set():
        with _scenario_lock:
            sc = SCENARIOS[_current_scenario_idx[0]]
            event_id = _current_event_id[0]

        if sc["disease"] and disease_images:
            # ── 有病害场景：每次发送独立连接 ──────────────────────
            dis_cls = sc["disease"]["class"]
            conf    = sc["disease"]["confidence"]
            imgs    = disease_images.get(dis_cls, [])
            if imgs:
                sock = _connect_with_retry(label, host, port)
                if not sock:
                    break
                try:
                    img_path, img_idx = random.choice(imgs)
                    with open(img_path, "rb") as f:
                        image_bytes = f.read()
                    det_payload = {
                        "type": "detection_result",
                        "location_id": "sim-dual",
                        "detection_data": {
                            "count": 1,
                            "event_id": event_id,
                            "scenario": sc["name"],
                            "scene_desc": sc["desc"],
                            "disease_type": dis_cls,
                            "confidence": conf,
                            "detections": [{
                                "class": dis_cls,
                                "confidence": round(conf + random.uniform(-0.03, 0.03), 2),
                                "bbox": [50, 50, 200, 200],
                            }],
                        },
                    }
                    _send_rk3588_message(sock, 1, json.dumps(det_payload).encode("utf-8"))
                    _send_rk3588_message(sock, 2, image_bytes)
                    print(f"[{label}] {sc['name']} | {DISEASE_NAMES_ZH.get(dis_cls, dis_cls)} "
                          f"conf={conf:.2f} img=p{img_idx}")
                except Exception as e:
                    print(f"[{label}] 检测发送错误: {e}")
                finally:
                    try: sock.close()
                    except: pass
        else:
            # ── 无病害场景：发送空检测通知前端清除病害显示 ────────
            sock = _connect_with_retry(label, host, port)
            if not sock:
                break
            try:
                healthy_payload = {
                    "type": "detection_result",
                    "location_id": "sim-dual",
                    "detection_data": {
                        "count": 0,
                        "event_id": event_id,
                        "scenario": sc["name"],
                        "scene_desc": sc["desc"],
                        "detections": [],
                    },
                }
                _send_rk3588_message(sock, 1, json.dumps(healthy_payload).encode("utf-8"))
                print(f"[{label}] {sc['name']} | 健康（无病害）")
            except Exception as e:
                print(f"[{label}] 健康检测发送错误: {e}")
            finally:
                try: sock.close()
                except: pass

        _sleep_with_stop(SCENE_INTERVAL)


def main() -> None:
    print("=" * 65)
    print("  智慧植物系统 - 双路模拟器 v2.0 (预设场景循环)")
    print(f"  新系统 TCP: {NEW_HOST}:{NEW_TCP_PORT}")
    print(f"  旧系统 TCP: {OLD_HOST}:{OLD_TCP_PORT}")
    print(f"  场景切换间隔: {SCENE_INTERVAL}s  共 {len(SCENARIOS)} 个场景")
    print("=" * 65)
    for i, sc in enumerate(SCENARIOS):
        dis = f"  [{DISEASE_NAMES_ZH[sc['disease']['class']]} conf={sc['disease']['confidence']}]" if sc["disease"] else ""
        print(f"  [{i+1:2d}] {sc['name']:12s}{dis}")
    print()

    disease_images = _load_disease_images()

    threads = [
        threading.Thread(target=scene_cycle_thread, daemon=True, name="scene-cycle"),
        threading.Thread(target=stream_scene_to_server, args=("new", NEW_HOST, NEW_TCP_PORT, disease_images), daemon=True),
        threading.Thread(target=stream_scene_to_server, args=("old", OLD_HOST, OLD_TCP_PORT, disease_images), daemon=True),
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
        print("[main] 双路模拟器已停止")


if __name__ == "__main__":
    main()
