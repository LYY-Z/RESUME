#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import rospy
import serial
import json
import threading
import time
from std_msgs.msg import String, Bool

class HeadDriverNode:
    def __init__(self):
        rospy.init_node('head_driver_node', anonymous=False)

        # 获取参数
        self.port = rospy.get_param('~port', '/dev/ttyUSB0')
        self.baud = rospy.get_param('~baud', 115200)
        self.sync_ears = rospy.get_param('~sync_ears', True)  # 默认左耳控制右耳
        self.last_cmd_region = "left"  # 记录最后一次发送的命令区域

        # 初始化串口
        try:
            self.ser = serial.Serial(self.port, self.baud, timeout=0.1)
            rospy.loginfo(f"Connected to serial port: {self.port}")
        except Exception as e:
            rospy.logerr(f"Failed to open serial port: {e}")
            exit(1)

        # 协议常量
        self.FRAME_HEADER_1 = 0xAA
        self.FRAME_HEADER_2 = 0x55
        
        # 下行指令
        self.CMD_SET_LED_EFFECT = 0x01
        self.CMD_SET_LED_COLOR = 0x02
        self.CMD_SET_LED_EFFECT_COLOR = 0x03
        self.CMD_SET_MOTOR = 0x04
        
        # 上行指令
        self.CMD_ACK = 0x00
        self.CMD_REPORT_NOSE = 0x10
        self.CMD_REPORT_MOTOR = 0x11
        self.CMD_REPORT_LED = 0x12

        # 映射表
        self.REGION_LEFT = 0x00
        self.REGION_RIGHT = 0x01
        self.REGION_ALL = 0xFF
        
        self.EAR_LEFT = 0x00
        self.EAR_RIGHT = 0x01
        
        self.AXIS_PITCH = 0x00
        self.AXIS_YAW = 0x01

        self.EFFECT_MAP = {
            "off": 0x00,
            "static": 0x01,
            "breathing": 0x02,
            "flowing": 0x03,
            "marquee": 0x04,
            "rainbow": 0x05,
            "custom": 0xFF
        }

        # 发布者
        self.pub_nose = rospy.Publisher('/head_control/nose_state', Bool, queue_size=10)
        self.pub_motor_state = rospy.Publisher('/head_control/ear_motor_state', String, queue_size=10)
        self.pub_led_state = rospy.Publisher('/head_control/ear_led_state', String, queue_size=10)
        self.pub_status = rospy.Publisher('/head_control/status', String, queue_size=10)

        # 订阅者
        rospy.Subscriber('/head_control/ear_led_command', String, self.led_cmd_callback)
        rospy.Subscriber('/head_control/ear_motor_command', String, self.motor_cmd_callback)

        # 启动串口读取线程
        self.serial_thread = threading.Thread(target=self.read_serial)
        self.serial_thread.daemon = True
        self.serial_thread.start()

        rospy.loginfo("Head Driver Node Started")

    def send_packet(self, cmd, data):
        """发送协议帧: AA 55 CMD LEN DATA... CS"""
        length = len(data)
        checksum = (cmd + length + sum(data)) & 0xFF
        
        packet = bytearray()
        packet.append(self.FRAME_HEADER_1)
        packet.append(self.FRAME_HEADER_2)
        packet.append(cmd)
        packet.append(length)
        packet.extend(data)
        packet.append(checksum)
        
        try:
            self.ser.write(packet)
            time.sleep(0.005) # 小延迟防止粘包
            return True
        except Exception as e:
            rospy.logerr(f"Serial write error: {e}")
            return False

    def led_cmd_callback(self, msg):
        """
        处理LED命令 (JSON格式)
        示例: {"region": "left", "effect": "rainbow", "speed": 50}
        """
        try:
            cmd_dict = json.loads(msg.data)
            region_str = cmd_dict.get("region", "left").lower()
            self.last_cmd_region = region_str
            effect_str = cmd_dict.get("effect", "static").lower()
            speed = int(cmd_dict.get("speed", 50))
            
            # 确定区域
            regions = []
            if region_str == "left":
                regions.append(self.REGION_LEFT)
            elif region_str == "right":
                regions.append(self.REGION_RIGHT)
            elif region_str == "all":
                regions.append(self.REGION_ALL)
            
            # 构造数据并发送
            for r in regions:
                # 处理自定义LED颜色 (custom)
                if effect_str == "custom":
                    start_index = int(cmd_dict.get("start_index", 0))
                    rgb_data = cmd_dict.get("rgb_data", []) # [r,g,b, r,g,b...]
                    count = len(rgb_data) // 3
                    
                    if count > 0:
                        data = [r, start_index, count]
                        data.extend(rgb_data)
                        self.send_packet(self.CMD_SET_LED_COLOR, data)
                        
                        # 同步逻辑
                        if self.sync_ears and r == self.REGION_LEFT and region_str == "left":
                            data[0] = self.REGION_RIGHT
                            self.send_packet(self.CMD_SET_LED_COLOR, data)
                    continue

                # 常规效果处理
                effect_id = self.EFFECT_MAP.get(effect_str, 0x01)
                data = [r, effect_id, speed]
                
                # 如果有颜色参数
                if "color" in cmd_dict:
                    color = cmd_dict["color"] # [R, G, B]
                    if len(color) == 3:
                        data.extend(color)
                        self.send_packet(self.CMD_SET_LED_EFFECT_COLOR, data)
                    else:
                        self.send_packet(self.CMD_SET_LED_EFFECT, data)
                else:
                    self.send_packet(self.CMD_SET_LED_EFFECT, data)
                
                # 同步逻辑 (如果开启同步且当前是左耳，自动发给右耳)
                if self.sync_ears and r == self.REGION_LEFT and region_str == "left":
                    data[0] = self.REGION_RIGHT
                    if "color" in cmd_dict:
                        self.send_packet(self.CMD_SET_LED_EFFECT_COLOR, data)
                    else:
                        self.send_packet(self.CMD_SET_LED_EFFECT, data)
                        
        except Exception as e:
            rospy.logerr(f"LED CMD Parse Error: {e}")

    def motor_cmd_callback(self, msg):
        """
        处理舵机命令 (JSON格式)
        示例: {"ear": "left", "axis": "pitch", "angle": 90, "speed": 40}
        """
        try:
            cmd_dict = json.loads(msg.data)
            ear_str = cmd_dict.get("ear", "left").lower()
            axis_str = cmd_dict.get("axis", "pitch").lower()
            angle = int(cmd_dict.get("angle", 50))
            speed = int(cmd_dict.get("speed", 50))
            
            ear_id = self.EAR_LEFT if ear_str == "left" else self.EAR_RIGHT
            axis_id = self.AXIS_PITCH if axis_str == "pitch" else self.AXIS_YAW
            
            data = [ear_id, axis_id, angle, speed]
            self.send_packet(self.CMD_SET_MOTOR, data)
            
        except Exception as e:
            rospy.logerr(f"Motor CMD Parse Error: {e}")

    def read_serial(self):
        """读取串口数据 (纯二进制协议处理)"""
        buffer = bytearray()
        
        while not rospy.is_shutdown():
            try:
                if self.ser.in_waiting > 0:
                    buffer.extend(self.ser.read(self.ser.in_waiting))
                
                packets = []
                # 循环处理缓冲区中的数据
                while len(buffer) >= 5: # 最小包长: Header(2) + Cmd(1) + Len(1) + CS(1)
                    # 1. 寻找帧头 0xAA 0x55
                    if buffer[0] != 0xAA or buffer[1] != 0x55:
                        # 如果不是帧头，丢弃第一个字节，继续寻找
                        buffer.pop(0)
                        continue
                    
                    # 2. 获取数据长度
                    length = buffer[3]
                    total_len = 5 + length
                    
                    # 3. 检查缓冲区数据是否足够
                    if len(buffer) < total_len:
                        # 数据不够，跳出循环等待更多数据
                        break
                        
                    # 4. 提取完整包
                    packet = buffer[:total_len]
                    packets.append(packet)
                    
                    # 5. 从缓冲区移除已处理的包
                    buffer = buffer[total_len:]
                
                # 优先处理ACK包，确保ACK在Report之前打印
                if packets:
                    # 0x00 is CMD_ACK
                    packets.sort(key=lambda p: 0 if p[2] == self.CMD_ACK else 1)
                    for p in packets:
                        self.parse_binary_packet(p)
                
                # 短暂休眠，避免占用过多CPU
                time.sleep(0.002)

            except Exception as e:
                rospy.logerr(f"Serial read error: {e}")
                time.sleep(1)

    def parse_binary_packet(self, packet):
        """解析二进制包"""
        cmd = packet[2]
        length = packet[3]
        data = packet[4:4+length]
        checksum = packet[-1]
        
        # 校验和验证
        calc_sum = (cmd + length + sum(data)) & 0xFF
        if calc_sum != checksum:
            rospy.logwarn(f"Checksum Error: Calc={calc_sum:02X} Recv={checksum:02X}")
            return

        if cmd == self.CMD_ACK:
            orig_cmd = data[0]
            status = data[1]
            status_str = "OK" if status == 0 else f"Error({status})"
            msg = f"ACK: Cmd=0x{orig_cmd:02X} Status={status_str}"
            
            # 终端打印
            rospy.loginfo(f"[RX] {msg}")
            # 发布状态
            self.pub_status.publish(msg)
            
        elif cmd == self.CMD_REPORT_NOSE:
            is_pressed = bool(data[0])
            state_str = "PRESSED" if is_pressed else "RELEASED"
            
            # 终端打印
            rospy.loginfo(f"[RX] Nose State: {state_str}")
            # 发布话题
            self.pub_nose.publish(is_pressed)
            
        elif cmd == self.CMD_REPORT_MOTOR:
            ear_id = data[0]
            axis_id = data[1]
            angle = data[2]
            
            ear_str = "left" if ear_id == 0 else "right"
            axis_str = "pitch" if axis_id == 0 else "yaw"
            
            # 终端打印
            rospy.loginfo(f"[RX] Motor Report: {ear_str} {axis_str} -> {angle}")
            
            report = {
                "ear": ear_str,
                "axis": axis_str,
                "angle": angle
            }
            self.pub_motor_state.publish(json.dumps(report))
            
        elif cmd == self.CMD_REPORT_LED:
            region = data[0]
            mode = data[1]
            
            if region == self.REGION_LEFT:
                region_str = "left"
            elif region == self.REGION_RIGHT:
                region_str = "right"
            elif region == self.REGION_ALL:
                region_str = "all"
            else:
                region_str = "unknown"
            
            # 反向查找效果名称
            mode_str = "unknown"
            for name, id in self.EFFECT_MAP.items():
                if id == mode:
                    mode_str = name
                    break
            
            # 终端打印
            rospy.loginfo(f"[RX] LED Report: {region_str} Mode={mode_str}({mode})")
            
            report = {
                "region": region_str,
                "mode": mode,
                "effect": mode_str
            }
            self.pub_led_state.publish(json.dumps(report))

if __name__ == '__main__':
    try:
        node = HeadDriverNode()
        rospy.spin()
    except rospy.ROSInterruptException:
        pass
