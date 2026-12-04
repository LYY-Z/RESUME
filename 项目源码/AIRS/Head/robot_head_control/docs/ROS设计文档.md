# 头部控制系统 - ROS软件设计文档

## 1. 系统概述

`robot_head_control` ROS功能包,负责头部硬件的上层控制,包括**耳朵LED**、**耳朵舵机**、**鼻子传感器**。

**核心功能**
- LED控制: 2耳×1颗WS2811
- 舵机控制: 4个舵机(2×2矩阵)
- 传感器监测: 鼻子触摸检测
- ACK优先: 自动排序应答和报告

---

## 2. 节点架构

**节点名称**: `head_driver_node`

**参数** (config/head_control.yaml)

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `~port` | string | /dev/head | 串口设备路径 (固定串口名) |
| `~baud` | int | 115200 | 波特率(勿改) |
| `~sync_ears` | bool | true | 左耳控制右耳同步 |

**话题接口**

| 话题 | 类型 | 方向 | 说明 |
|------|------|------|------|
| `/head_control/ear_led_command` | String | Sub | LED控制指令(JSON) |
| `/head_control/ear_motor_command` | String | Sub | 舵机控制指令(JSON) |
| `/head_control/status` | String | Pub | ACK应答 |
| `/head_control/ear_led_state` | String | Pub | LED状态报告(JSON) |
| `/head_control/ear_motor_state` | String | Pub | 舵机状态报告(JSON) |
| `/head_control/nose_state` | Bool | Pub | 鼻子触摸状态 |

---

## 3. 通信协议

### 3.1 JSON指令格式

**基础效果指令**
```json
{
    "region": "chest|left_arm|right_arm|chassis|all",
    "effect": "off|solid|breathing|flowing|marquee|rainbow",
    "speed": 0-100,    
}
```

**自定义颜色效果指令**
```json
{
    "region": "chest|left_arm|right_arm|chassis|all",
    "effect": "off|solid|breathing|flowing|marquee|rainbow",
    "speed": 0-100,    
    "color": [R, G, B]
}
```

**自定义颜色指令**

```json
{
    "region": "区域名称",
    "effect": "custom",
    "start_index": 0,
    "rgb_data": [R1,G1,B1]
}
```

**舵机指令**
```json
{
    "ear": "left|right",
    "axis": "pitch|yaw",
    "angle": 0-100,
    "speed": 0-100
}
```

### 3.2 协议映射

**耳朵区域**

| JSON字符串 | 协议ID | 说明 |
|-----------|--------|------|
| "left" | 0x00 | 左耳 1 LED |
| "right" | 0x01 | 右耳 1 LED |
| "all" | 0xFF | 两耳 2 LED |

**舵机轴向**

| JSON字符串 | 协议ID | 说明 |
|-----------|--------|------|
| "pitch" | 0x00 | 俯仰 (上下) |
| "yaw" | 0x01 | 偏航 (左右) |

**LED效果**: 同LED Control系统

---

## 4. 核心功能实现

### 4.1 LED控制

**协议封装**
```python
def led_cmd_callback(msg):
    data = json.loads(msg.data)
    region = map_region(data["region"])  # left->0x00
    effect = map_effect(data["effect"])  # breathing->0x02
    speed = data.get("speed", 50)
    color = data.get("color", [255,255,255])
    
    payload = [region, effect, speed, color[0], color[1], color[2]]
    send_packet(CMD_SET_LED_EFFECT_COLOR, payload)
```

### 4.2 舵机控制

**协议封装**
```python
def motor_cmd_callback(msg):
    data = json.loads(msg.data)
    ear = 0 if data["ear"]=="left" else 1
    axis = 0 if data["axis"]=="pitch" else 1
    angle = max(0, min(180, data["angle"]))
    speed = data.get("speed", 50)
    
    payload = [ear, axis, angle, speed]
    send_packet(CMD_SET_MOTOR, payload)
```

### 4.3 ACK优先排序

**问题**: 串口一次读取多个包时,ACK和状态报告混杂

**解决**: 在`read_serial`中对接收包排序

```python
packets = []  # 收集本轮所有包

# 提取所有完整帧
while len(buffer) >= 5:
    # ... 帧头检测、长度校验
    packet = buffer[:total_len]
    packets.append(packet)
    buffer = buffer[total_len:]

# ACK优先排序
packets.sort(key=lambda p: 0 if p[2]==CMD_ACK else 1)

# 依次解析
for pkt in packets:
    parse_binary_packet(pkt)
```

**效果**: 终端先显示ACK,再显示状态报告,逻辑清晰

### 4.4 反馈解析

**ACK应答**
```python
if cmd == CMD_ACK:
    orig_cmd = data[0]
    status = data[1]
    cmd_name = {0x01:"LED_EFFECT", 0x03:"LED_EFFECT_COLOR", 
                0x04:"MOTOR"}[orig_cmd]
    status_str = "OK" if status==0 else f"Error({status})"
    rospy.loginfo(f"[RX] ACK: {cmd_name} {status_str}")
```

**鼻子上报**
```python
elif cmd == CMD_REPORT_NOSE:
    state = data[0]  # 0/1
    self.pub_nose.publish(Bool(data=bool(state)))
```

**舵机上报**
```python
elif cmd == CMD_REPORT_MOTOR:
    ear_str = "left" if data[0]==0 else "right"
    axis_str = "pitch" if data[1]==0 else "yaw"
    angle = data[2]
    report = {"ear":ear_str, "axis":axis_str, "angle":angle}
    self.pub_motor_state.publish(json.dumps(report))
```

---

## 5. 数据流

```
上层应用
    ↓ JSON
/head_control/ear_led_command
/head_control/ear_motor_command
    ↓ callback
区域/轴向/效果映射
    ↓ send_packet
[AA 55 CMD LEN DATA... CS]
    ↓ serial.write
STM32执行
    ↓ 应答+报告
read_serial (ACK优先排序)
    ↓ 解析
/head_control/status (ACK)
/head_control/ear_led_state
/head_control/ear_motor_state
/head_control/nose_state
```
---

## 6. 使用示例

```bash
# LED控制
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"all\",\"effect\":\"rainbow\",\"speed\":30}'"

# 舵机控制
rostopic pub /head_control/ear_motor_command std_msgs/String \
  "data: '{\"ear\":\"left\",\"axis\":\"pitch\",\"angle\":45,\"speed\":60}'"
```
