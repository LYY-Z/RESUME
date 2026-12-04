import socket
import json
import time
import random
import struct

SERVER_IP = '127.0.0.1'
SERVER_PORT = 5000

def send_packet(sock, data_type, data_bytes):
    """发送数据包: [Type 4B][Len 4B][Data]"""
    header = struct.pack('<II', data_type, len(data_bytes))
    sock.sendall(header + data_bytes)

def simulate_hi3861():
    """模拟Hi3861传感器数据"""
    print(f"Connecting to {SERVER_IP}:{SERVER_PORT}...")
    
    while True:
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.connect((SERVER_IP, SERVER_PORT))
            print("Connected!")
            
            while True:
                # 模拟传感器数据
                data = {
                    "type": "sensor",
                    "data": {
                        "soil_moisture": random.randint(30, 80),
                        "air_temp": round(random.uniform(20, 35), 1),
                        "air_humidity": round(random.uniform(40, 70), 1),
                        "watering": False
                    }
                }
                
                json_str = json.dumps(data)
                send_packet(sock, 1, json_str.encode('utf-8'))
                print(f"Sent: {json_str}")
                
                time.sleep(2)
                
        except Exception as e:
            print(f"Connection error: {e}")
            time.sleep(5)
        finally:
            sock.close()

if __name__ == "__main__":
    simulate_hi3861()
