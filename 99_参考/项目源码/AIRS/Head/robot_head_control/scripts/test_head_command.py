#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import rospy
import json
import time
from std_msgs.msg import String

def test_head_control():
    rospy.init_node('test_head_command', anonymous=True)
    
    # 创建发布者
    pub_led = rospy.Publisher('/head_control/ear_led_command', String, queue_size=10)
    pub_motor = rospy.Publisher('/head_control/ear_motor_command', String, queue_size=10)
    
    # 等待连接建立
    rospy.sleep(1)
    rospy.loginfo("开始测试 Head Control...")

    # ==========================================
    # 1. 灯效测试 (LED Control)
    # ==========================================
    rospy.loginfo(">>> 测试 1: 灯效控制")

    # 1.1 左耳红色常亮
    cmd = {
        "region": "left",
        "effect": "static",
        "speed": 0,
        "color": [255, 0, 0]
    }
    rospy.loginfo(f"发送: 左耳红色常亮 -> {json.dumps(cmd)}")
    pub_led.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 1.2 右耳蓝色呼吸
    cmd = {
        "region": "right",
        "effect": "breathing",
        "color": [0, 0, 255]
    }
    rospy.loginfo(f"发送: 右耳蓝色呼吸 -> {json.dumps(cmd)}")
    pub_led.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 1.3 双耳彩虹模式 (同步测试)
    cmd = {
        "region": "all",
        "effect": "rainbow",
        "speed": 40
    }
    rospy.loginfo(f"发送: 双耳彩虹模式 -> {json.dumps(cmd)}")
    pub_led.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 1.4 跑马灯效果
    cmd = {
        "region": "left",
        "effect": "marquee",
        "speed": 80,
        "color": [0, 255, 0] # 绿色
    }
    rospy.loginfo(f"发送: 左耳绿色跑马灯 -> {json.dumps(cmd)}")
    pub_led.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 1.5 自定义LED数据 (Custom Mode)
    cmd = {
        "region": "left",
        "effect": "custom",
        "rgb_data": [
            255, 0, 0,   # LED 0: Red
            0, 255, 0,   # LED 1: Green
            0, 0, 255    # LED 2: Blue
        ],
        "start_index": 0
    }
    rospy.loginfo(f"发送: 左耳自定义数据(R,G,B) -> {json.dumps(cmd)}")
    pub_led.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 1.6 关闭所有灯光
    cmd = {
        "region": "all",
        "effect": "off"
    }
    rospy.loginfo(f"发送: 关闭所有灯光 -> {json.dumps(cmd)}")
    pub_led.publish(json.dumps(cmd))
    rospy.sleep(20)

    # ==========================================
    # 2. 舵机测试 (Motor Control)
    # ==========================================
    rospy.loginfo(">>> 测试 2: 舵机控制")

    # 2.1 左耳 Pitch 轴运动 (点头)
    # 移动到 0 度 (慢速)
    cmd = {"ear": "left", "axis": "pitch", "angle": 0, "speed": 20}
    rospy.loginfo(f"发送: 左耳Pitch -> 0度 (慢速)")
    pub_motor.publish(json.dumps(cmd))
    rospy.sleep(20) # 等待运动完成

    # 移动到 100 度 (快速)
    cmd = {"ear": "left", "axis": "pitch", "angle": 100, "speed": 80}
    rospy.loginfo(f"发送: 左耳Pitch -> 100度 (快速)")
    pub_motor.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 回到中间 50 度
    cmd = {"ear": "left", "axis": "pitch", "angle": 50, "speed": 50}
    rospy.loginfo(f"发送: 左耳Pitch -> 50度 (中速)")
    pub_motor.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 2.2 右耳 Yaw 轴运动 (摇头)
    cmd = {"ear": "right", "axis": "yaw", "angle": 80, "speed": 60}
    rospy.loginfo(f"发送: 右耳Yaw -> 80度")
    pub_motor.publish(json.dumps(cmd))
    rospy.sleep(20)

    cmd = {"ear": "right", "axis": "yaw", "angle": 20, "speed": 60}
    rospy.loginfo(f"发送: 右耳Yaw -> 20度")
    pub_motor.publish(json.dumps(cmd))
    rospy.sleep(20)

    # 归位
    cmd = {"ear": "right", "axis": "yaw", "angle": 50, "speed": 50}
    pub_motor.publish(json.dumps(cmd))
    rospy.sleep(20)
    
    rospy.loginfo("测试完成!")

if __name__ == '__main__':
    try:
        test_head_control()
    except rospy.ROSInterruptException:
        pass
